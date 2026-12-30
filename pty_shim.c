// Minimal portable POSIX PTY shim for bssh (macOS & Linux).
// Keeps all process/PTY/termios syscalls isolated and zombie-free.
#if !defined(__APPLE__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif
#if defined(__APPLE__) && !defined(_DARWIN_C_SOURCE)
#define _DARWIN_C_SOURCE
#endif

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <pwd.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#ifdef __APPLE__
#include <util.h>
#include <libproc.h>
#include <sys/sysctl.h>
#include <sys/clonefile.h>
#include <mach/mach.h>
#elif defined(__linux__)
#include <pty.h>
#include <sys/sysinfo.h>
#endif
#include <sys/statvfs.h>
#include <sys/utsname.h>

static int bssh_open_pty_pair(int *master_fd, int *slave_fd, uint16_t rows, uint16_t cols) {
    struct winsize ws;
    memset(&ws, 0, sizeof(ws));
    ws.ws_row = rows > 0 ? rows : 24;
    ws.ws_col = cols > 0 ? cols : 80;

#ifdef __APPLE__
    if (openpty(master_fd, slave_fd, NULL, NULL, &ws) != 0) {
        return -errno;
    }
    return 0;
#else
    int mfd = posix_openpt(O_RDWR | O_NOCTTY);
    if (mfd < 0) {
        return -errno;
    }
    if (grantpt(mfd) != 0 || unlockpt(mfd) != 0) {
        int err = errno;
        close(mfd);
        return -err;
    }
    char slave_name[256];
    memset(slave_name, 0, sizeof(slave_name));
    if (ptsname_r(mfd, slave_name, sizeof(slave_name)) != 0) {
        int err = errno;
        close(mfd);
        return -err;
    }
    int sfd = open(slave_name, O_RDWR | O_NOCTTY);
    if (sfd < 0) {
        int err = errno;
        close(mfd);
        return -err;
    }
    (void)ioctl(mfd, TIOCSWINSZ, &ws);
    *master_fd = mfd;
    *slave_fd = sfd;
    return 0;
#endif
}

static void bssh_sleep_ms(int ms) {
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (long)(ms % 1000) * 1000000L;
    while (nanosleep(&ts, &ts) == -1 && errno == EINTR) {
    }
}

extern char **environ;

static const char *bssh_basename(const char *path) {
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}

// A shell somebody can log in to: executable, and not the placeholder of a locked service account.
static int bssh_usable_shell(const char *p) {
    if (!p || p[0] == '\0' || access(p, X_OK) != 0) {
        return 0;
    }
    const char *base = bssh_basename(p);
    return strcmp(base, "nologin") != 0 && strcmp(base, "false") != 0;
}

// The user's own shell: $SHELL, then the account database, then the platform default.
static const char *bssh_default_shell(const struct passwd *pw) {
    const char *env_shell = getenv("SHELL");
    if (bssh_usable_shell(env_shell)) {
        return env_shell;
    }
    if (pw && bssh_usable_shell(pw->pw_shell)) {
        return pw->pw_shell;
    }
#if defined(__APPLE__)
    if (bssh_usable_shell("/bin/zsh")) return "/bin/zsh";
#elif defined(__linux__)
    if (bssh_usable_shell("/bin/bash")) return "/bin/bash";
#endif
    return "/bin/sh";
}

// Only shells known to read a leading '-' as "login shell" get one; other programs keep their path.
static int bssh_is_login_shell(const char *base) {
    static const char *const known[] = {"sh", "bash", "zsh", "fish", "ksh", "dash", "ash", "csh", "tcsh"};
    for (size_t i = 0; i < sizeof(known) / sizeof(known[0]); i++) {
        if (strcmp(base, known[i]) == 0) {
            return 1;
        }
    }
    return 0;
}

static int bssh_env_missing(const char *key) {
    const char *v = getenv(key);
    return !v || v[0] == '\0';
}

static void bssh_free_env(char **env) {
    if (env) {
        for (size_t i = 0; env[i]; i++) free(env[i]);
        free(env);
    }
}

// Copies the daemon's environment for a shell, sets TERM and fills in HOME, USER, LOGNAME and SHELL
// where launchd or systemd left them out. Built before fork(): the child of a threaded process may
// not allocate or ask the account database.
static char **bssh_shell_env(const struct passwd *pw, const char *shell) {
    const char *keys[5] = {"TERM", "HOME", "USER", "LOGNAME", "SHELL"};
    const char *vals[5] = {
        "xterm-256color",
        pw && bssh_env_missing("HOME") ? pw->pw_dir : NULL,
        pw && bssh_env_missing("USER") ? pw->pw_name : NULL,
        pw && bssh_env_missing("LOGNAME") ? pw->pw_name : NULL,
        bssh_env_missing("SHELL") ? shell : NULL,
    };
    size_t n = 0;
    while (environ && environ[n]) n++;
    char **out = calloc(n + 6, sizeof(char *));
    if (!out) return NULL;
    size_t k = 0;
    for (size_t i = 0; i < n; i++) {
        int replaced = 0;
        for (int j = 0; j < 5; j++) {
            size_t len = strlen(keys[j]);
            if (vals[j] && strncmp(environ[i], keys[j], len) == 0 && environ[i][len] == '=') replaced = 1;
        }
        if (replaced) continue;
        out[k] = strdup(environ[i]);
        if (!out[k++]) {
            bssh_free_env(out);
            return NULL;
        }
    }
    for (int j = 0; j < 5; j++) {
        if (!vals[j]) continue;
        size_t len = strlen(keys[j]) + strlen(vals[j]) + 2;
        out[k] = malloc(len);
        if (!out[k]) {
            bssh_free_env(out);
            return NULL;
        }
        (void)snprintf(out[k++], len, "%s=%s", keys[j], vals[j]);
    }
    return out;
}

// Starts `shell_path` on a new terminal. An empty path means the user's own login shell, which also
// starts in the home directory when `cwd` is empty.
int32_t bssh_pty_spawn(
    const char *shell_path,
    const char *cwd,
    uint16_t rows,
    uint16_t cols,
    int32_t *out_master_fd,
    int32_t *out_child_pid
) {
    if (!out_master_fd || !out_child_pid) {
        return -EINVAL;
    }

    // Everything the child needs is prepared here, before fork().
    struct passwd pw_rec;
    struct passwd *pw = NULL;
    const size_t pw_cap = 16384;
    char *pw_buf = NULL;
    if (bssh_env_missing("HOME") || bssh_env_missing("USER") || bssh_env_missing("LOGNAME")
        || !bssh_usable_shell(getenv("SHELL"))) {
        pw_buf = malloc(pw_cap);
        if (!pw_buf) return -ENOMEM;
        if (getpwuid_r(getuid(), &pw_rec, pw_buf, pw_cap, &pw) != 0) pw = NULL;
    }
    const int own_shell = !shell_path || shell_path[0] == '\0';
    const char *user_shell = bssh_default_shell(pw);
    const char *sh = own_shell ? user_shell : shell_path;
    const char *home = !bssh_env_missing("HOME") ? getenv("HOME") : (pw ? pw->pw_dir : NULL);
    const char *dir = cwd && cwd[0] != '\0' ? cwd : (own_shell ? home : NULL);
    char login_name[16];
    const char *base = bssh_basename(sh);
    char *argv_exec[2] = {(char *)sh, NULL};
    if (bssh_is_login_shell(base)) {
        (void)snprintf(login_name, sizeof(login_name), "-%s", base);
        argv_exec[0] = login_name;
    }
    char **env = bssh_shell_env(pw, user_shell);
    if (!env) {
        free(pw_buf);
        return -ENOMEM;
    }

    int master_fd = -1;
    int slave_fd = -1;
    int rc = bssh_open_pty_pair(&master_fd, &slave_fd, rows, cols);
    if (rc != 0) {
        bssh_free_env(env);
        free(pw_buf);
        return (int32_t)rc;
    }

    // Set CLOEXEC and NONBLOCK on master fd
    int flags = fcntl(master_fd, F_GETFD, 0);
    if (flags >= 0) {
        (void)fcntl(master_fd, F_SETFD, flags | FD_CLOEXEC);
    }
    int fl = fcntl(master_fd, F_GETFL, 0);
    if (fl >= 0) {
        (void)fcntl(master_fd, F_SETFL, fl | O_NONBLOCK);
    }

    pid_t pid = fork();
    if (pid < 0) {
        int err = errno;
        close(master_fd);
        close(slave_fd);
        bssh_free_env(env);
        free(pw_buf);
        return -err;
    }

    if (pid == 0) {
        // Child process: establish new session & controlling terminal
        close(master_fd);
        (void)setsid();
        (void)ioctl(slave_fd, TIOCSCTTY, 0);

        struct winsize ws;
        memset(&ws, 0, sizeof(ws));
        ws.ws_row = rows > 0 ? rows : 24;
        ws.ws_col = cols > 0 ? cols : 80;
        (void)ioctl(slave_fd, TIOCSWINSZ, &ws);

        (void)dup2(slave_fd, STDIN_FILENO);
        (void)dup2(slave_fd, STDOUT_FILENO);
        (void)dup2(slave_fd, STDERR_FILENO);
        if (slave_fd > STDERR_FILENO) {
            close(slave_fd);
        }

        // Close inherited daemon sockets / pipes
        long max_fd = sysconf(_SC_OPEN_MAX);
        if (max_fd < 0 || max_fd > 1024) {
            max_fd = 1024;
        }
        for (int fd = 3; fd < (int)max_fd; fd++) {
            close(fd);
        }

        // Reset common signals to default for interactive shell
        signal(SIGPIPE, SIG_DFL);
        signal(SIGINT, SIG_DFL);
        signal(SIGQUIT, SIG_DFL);
        signal(SIGHUP, SIG_DFL);
        signal(SIGTERM, SIG_DFL);
        signal(SIGTSTP, SIG_DFL);

        if (dir && chdir(dir) != 0) {
            // A missing directory is no reason to refuse the shell: stay where the daemon runs.
        }
        environ = env;
        execvp(sh, argv_exec);
        _exit(127);
    }

    // Parent process
    close(slave_fd);
    bssh_free_env(env);
    free(pw_buf);
    *out_master_fd = (int32_t)master_fd;
    *out_child_pid = (int32_t)pid;
    return 0;
}

int32_t bssh_pty_read(int32_t fd, uint8_t *buf, uint32_t cap, int32_t timeout_ms) {
    if (fd < 0 || !buf || cap == 0) {
        return -1;
    }
    if (timeout_ms >= 0) {
        struct pollfd pfd;
        pfd.fd = fd;
        pfd.events = POLLIN;
        pfd.revents = 0;
        int prc;
        do {
            prc = poll(&pfd, 1, timeout_ms);
        } while (prc < 0 && errno == EINTR);
        if (prc == 0) {
            return 0;
        }
        if (prc < 0) {
            return -1;
        }
        if ((pfd.revents & POLLNVAL) != 0) {
            return -1;
        }
    }
    ssize_t n;
    do {
        n = read(fd, buf, (size_t)cap);
    } while (n < 0 && errno == EINTR);
    if (n > 0) {
        return (int32_t)n;
    }
    if (n == 0) {
        return -1;
    }
    if (errno == EAGAIN || errno == EWOULDBLOCK) {
        return 0;
    }
    // EIO is normal on Linux PTY master when slave closes
    return -1;
}

int32_t bssh_pty_write(int32_t fd, const uint8_t *buf, uint32_t len) {
    if (fd < 0 || (!buf && len > 0)) {
        return -1;
    }
    uint32_t written = 0;
    while (written < len) {
        ssize_t n = write(fd, buf + written, (size_t)(len - written));
        if (n > 0) {
            written += (uint32_t)n;
            continue;
        }
        if (n < 0 && errno == EINTR) {
            continue;
        }
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            struct pollfd pfd;
            pfd.fd = fd;
            pfd.events = POLLOUT;
            pfd.revents = 0;
            int prc = poll(&pfd, 1, 200);
            if (prc <= 0) {
                break;
            }
            continue;
        }
        return -1;
    }
    return (int32_t)written;
}

int32_t bssh_pty_resize(int32_t master_fd, uint16_t rows, uint16_t cols) {
    if (master_fd < 0) {
        return -1;
    }
    struct winsize ws;
    memset(&ws, 0, sizeof(ws));
    ws.ws_row = rows > 0 ? rows : 24;
    ws.ws_col = cols > 0 ? cols : 80;
    if (ioctl(master_fd, TIOCSWINSZ, &ws) != 0) {
        return -errno;
    }
    return 0;
}

int32_t bssh_pty_poll_exit(int32_t child_pid, int32_t *out_exit_code) {
    if (child_pid <= 0) {
        return -1;
    }
    int status = 0;
    pid_t r;
    do {
        r = waitpid((pid_t)child_pid, &status, WNOHANG);
    } while (r < 0 && errno == EINTR);
    if (r == 0) {
        return 0; // still running
    }
    if (r < 0) {
        return -1; // already reaped or invalid
    }
    int code = 0;
    if (WIFEXITED(status)) {
        code = WEXITSTATUS(status);
    } else if (WIFSIGNALED(status)) {
        code = 128 + WTERMSIG(status);
        if (code > 255) code = 255;
    }
    if (out_exit_code) {
        *out_exit_code = code;
    }
    return 1;
}

int32_t bssh_pty_kill(int32_t child_pid, int32_t master_fd) {
    if (master_fd >= 0) {
        close(master_fd);
    }
    if (child_pid <= 0) {
        return 0;
    }
    int status = 0;
    pid_t r = waitpid((pid_t)child_pid, &status, WNOHANG);
    if (r == (pid_t)child_pid || (r < 0 && errno == ECHILD)) {
        return 0;
    }

    // Signal entire process group + direct child
    (void)kill(-(pid_t)child_pid, SIGHUP);
    (void)kill((pid_t)child_pid, SIGHUP);
    (void)kill(-(pid_t)child_pid, SIGTERM);
    (void)kill((pid_t)child_pid, SIGTERM);

    for (int i = 0; i < 15; i++) {
        bssh_sleep_ms(10);
        r = waitpid((pid_t)child_pid, &status, WNOHANG);
        if (r == (pid_t)child_pid || (r < 0 && errno == ECHILD)) {
            return 0;
        }
    }

    // Hard kill & guaranteed reap (0 zombies!)
    (void)kill(-(pid_t)child_pid, SIGKILL);
    (void)kill((pid_t)child_pid, SIGKILL);
    do {
        r = waitpid((pid_t)child_pid, &status, 0);
    } while (r < 0 && errno == EINTR);
    return 0;
}

/* Ends both directions of a socket, which wakes threads blocked in recv or send on it. */
int32_t bssh_pty_shutdown_both(int32_t fd) {
    return shutdown(fd, SHUT_RDWR);
}

int32_t bssh_pty_close_fd(int32_t fd) {
    if (fd >= 0) {
        return close(fd);
    }
    return 0;
}

uint64_t bssh_pty_pid_rss_kb(int32_t pid) {
    if (pid <= 0) return 0;
#ifdef __APPLE__
    struct proc_taskinfo task;
    if (proc_pidinfo(pid, PROC_PIDTASKINFO, 0, &task, sizeof(task)) != sizeof(task)) return 0;
    return task.pti_resident_size / 1024;
#else
    char path[64];
    snprintf(path, sizeof(path), "/proc/%d/statm", pid);
    FILE *f = fopen(path, "re");
    if (!f) return 0;
    unsigned long pages = 0;
    int ok = fscanf(f, "%*s %lu", &pages);
    fclose(f);
    long size = sysconf(_SC_PAGESIZE);
    return ok == 1 && size > 0 ? (uint64_t)pages * (uint64_t)size / 1024 : 0;
#endif
}

// Both ends are nonblocking. A full pipe already has a pending wakeup.
int32_t bssh_pty_wake_pipe(int32_t *writer) {
    int p[2];
    if (pipe(p) != 0) return -1;
    for (int i = 0; i < 2; i++) {
        if (fcntl(p[i], F_SETFD, FD_CLOEXEC) < 0 || fcntl(p[i], F_SETFL, O_NONBLOCK) < 0) {
            close(p[0]);
            close(p[1]);
            return -1;
        }
    }
    *writer = p[1];
    return p[0];
}

void bssh_pty_wake(int32_t writer) {
    if (writer < 0) return;
    while (write(writer, "w", 1) < 0 && errno == EINTR) {}
}

int32_t bssh_pty_pid_alive(int32_t pid) {
    if (pid <= 0) {
        return 0;
    }
    if (kill((pid_t)pid, 0) == 0) {
        return 1;
    }
    return errno == EPERM ? 1 : 0;
}

int32_t bssh_pty_stop_pid(int32_t pid) {
    if (pid <= 0) {
        return 0;
    }
    if (kill((pid_t)pid, 0) != 0 && errno == ESRCH) {
        return 0;
    }
    (void)kill((pid_t)pid, SIGTERM);
    for (int i = 0; i < 150; i++) {
        bssh_sleep_ms(10);
        if (kill((pid_t)pid, 0) != 0 && errno == ESRCH) {
            return 0;
        }
    }
    (void)kill((pid_t)pid, SIGKILL);
    for (int i = 0; i < 50; i++) {
        bssh_sleep_ms(10);
        if (kill((pid_t)pid, 0) != 0 && errno == ESRCH) {
            return 0;
        }
    }
    return bssh_pty_pid_alive(pid) ? -1 : 0;
}

int32_t bssh_pty_poll_many(
    const int32_t *fds,
    uint32_t count,
    int32_t timeout_ms,
    uint8_t *ready_mask
) {
    if (count == 0 || !fds || !ready_mask) {
        if (timeout_ms > 0) {
            bssh_sleep_ms(timeout_ms);
        }
        return 0;
    }
    uint32_t n = count > 128 ? 128 : count;
    struct pollfd pfds[128];
    for (uint32_t i = 0; i < n; i++) {
        pfds[i].fd = fds[i];
        pfds[i].events = POLLIN;
        pfds[i].revents = 0;
        ready_mask[i] = 0;
    }
    int prc;
    do {
        prc = poll(pfds, (nfds_t)n, timeout_ms);
    } while (prc < 0 && errno == EINTR);
    if (prc <= 0) {
        return prc;
    }
    int32_t ready = 0;
    for (uint32_t i = 0; i < n; i++) {
        if ((pfds[i].revents & (POLLIN | POLLHUP | POLLERR | POLLNVAL)) != 0) {
            ready_mask[i] = 1;
            ready++;
        }
    }
    return ready;
}

// --- Slice 4: Sub-millisecond native OS telemetry (0 shell spawns!) ---

int32_t bssh_pty_sysinfo(
    uint32_t *out_load1_x100,
    uint32_t *out_load5_x100,
    uint32_t *out_cpu_cores,
    uint32_t *out_cpu_pct_x10,
    uint64_t *out_mem_total_mb,
    uint64_t *out_mem_free_mb,
    uint64_t *out_disk_free_gb,
    uint32_t *out_os_id,
    uint32_t *out_arch_id
) {
    double loads[3] = {0.0, 0.0, 0.0};
    if (getloadavg(loads, 3) < 0) {
        loads[0] = 0.0;
        loads[1] = 0.0;
    }
    long ncpu = sysconf(_SC_NPROCESSORS_ONLN);
    if (ncpu < 1) ncpu = 1;

    uint32_t load1 = (uint32_t)(loads[0] >= 0.0 ? (loads[0] * 100.0 + 0.5) : 0.0);
    uint32_t load5 = (uint32_t)(loads[1] >= 0.0 ? (loads[1] * 100.0 + 0.5) : 0.0);
    double pct_d = (loads[0] / (double)ncpu) * 1000.0;
    if (pct_d < 0.0) pct_d = 0.0;
    if (pct_d > 1000.0) pct_d = 1000.0;
    uint32_t cpu_pct_x10 = (uint32_t)(pct_d + 0.5);

    uint64_t mem_total_mb = 0;
    uint64_t mem_free_mb = 0;

#ifdef __APPLE__
    uint64_t memsize = 0;
    size_t mlen = sizeof(memsize);
    if (sysctlbyname("hw.memsize", &memsize, &mlen, NULL, 0) == 0) {
        mem_total_mb = memsize / (1024ULL * 1024ULL);
    }
    vm_statistics64_data_t vm;
    mach_msg_type_number_t vcount = HOST_VM_INFO64_COUNT;
    mach_port_t host = mach_host_self();
    kern_return_t rc = host_statistics64(host, HOST_VM_INFO64, (host_info64_t)&vm, &vcount);
    mach_port_deallocate(mach_task_self(), host);
    if (rc == KERN_SUCCESS) {
        long psz = sysconf(_SC_PAGESIZE);
        if (psz <= 0) psz = 4096;
        // free_count already includes speculative pages.
        uint64_t avail_pages = (uint64_t)vm.free_count + (uint64_t)vm.inactive_count;
        mem_free_mb = (avail_pages * (uint64_t)psz) / (1024ULL * 1024ULL);
    }
    if (mem_free_mb > mem_total_mb && mem_total_mb > 0) {
        mem_free_mb = mem_total_mb;
    }
#elif defined(__linux__)
    struct sysinfo si;
    if (sysinfo(&si) == 0) {
        uint64_t unit = (uint64_t)(si.mem_unit > 0 ? si.mem_unit : 1);
        mem_total_mb = ((uint64_t)si.totalram * unit) / (1024ULL * 1024ULL);
        mem_free_mb = (((uint64_t)si.freeram + (uint64_t)si.bufferram) * unit) / (1024ULL * 1024ULL);
    }
    int mfd = open("/proc/meminfo", O_RDONLY);
    if (mfd >= 0) {
        char mbuf[2048];
        ssize_t n = read(mfd, mbuf, sizeof(mbuf) - 1);
        close(mfd);
        if (n > 0) {
            mbuf[n] = '\0';
            const char *p = strstr(mbuf, "MemAvailable:");
            if (p) {
                p += 13;
                while (*p == ' ' || *p == '\t') p++;
                unsigned long long kb = strtoull(p, NULL, 10);
                if (kb > 0) {
                    mem_free_mb = (uint64_t)(kb / 1024ULL);
                }
            }
        }
    }
#endif

    uint64_t disk_free_gb = 0;
    struct statvfs sv;
    if (statvfs("/", &sv) == 0) {
        uint64_t frsize = (uint64_t)(sv.f_frsize > 0 ? sv.f_frsize : sv.f_bsize);
        disk_free_gb = ((uint64_t)sv.f_bavail * frsize) / (1024ULL * 1024ULL * 1024ULL);
    }

    uint32_t os_id = 0;
    uint32_t arch_id = 0;
    struct utsname u;
    if (uname(&u) == 0) {
        if (strcmp(u.sysname, "Darwin") == 0) os_id = 1;
        else if (strcmp(u.sysname, "Linux") == 0) os_id = 2;

        if (strcmp(u.machine, "arm64") == 0 || strcmp(u.machine, "aarch64") == 0) arch_id = 1;
        else if (strcmp(u.machine, "x86_64") == 0 || strcmp(u.machine, "amd64") == 0) arch_id = 2;
    }

    if (out_load1_x100) *out_load1_x100 = load1;
    if (out_load5_x100) *out_load5_x100 = load5;
    if (out_cpu_cores) *out_cpu_cores = (uint32_t)ncpu;
    if (out_cpu_pct_x10) *out_cpu_pct_x10 = cpu_pct_x10;
    if (out_mem_total_mb) *out_mem_total_mb = mem_total_mb;
    if (out_mem_free_mb) *out_mem_free_mb = mem_free_mb;
    if (out_disk_free_gb) *out_disk_free_gb = disk_free_gb;
    if (out_os_id) *out_os_id = os_id;
    if (out_arch_id) *out_arch_id = arch_id;
    return 0;
}

// Fast CoW directory/file clone (macOS APFS clonefile, clean -ENOTSUP fallback on Linux).
int32_t bssh_pty_clonefile(const char *src_path, const char *dst_path) {
    if (!src_path || !dst_path || src_path[0] == '\0' || dst_path[0] == '\0') {
        return -EINVAL;
    }
#ifdef __APPLE__
    if (clonefile(src_path, dst_path, 0) != 0) {
        return -errno;
    }
    return 0;
#else
    (void)src_path;
    (void)dst_path;
    return -ENOTSUP;
#endif
}

// Cleanly terminates an entire process group (SIGTERM -> SIGKILL).
int32_t bssh_pty_kill_pgid(int32_t pgid) {
    if (pgid <= 0) {
        return 0;
    }
    (void)kill(-(pid_t)pgid, SIGTERM);
    (void)kill((pid_t)pgid, SIGTERM);
    for (int i = 0; i < 15; i++) {
        bssh_sleep_ms(10);
        if (kill(-(pid_t)pgid, 0) != 0 && errno == ESRCH &&
            kill((pid_t)pgid, 0) != 0 && errno == ESRCH) {
            return 0;
        }
    }
    (void)kill(-(pid_t)pgid, SIGKILL);
    (void)kill((pid_t)pgid, SIGKILL);
    for (int i = 0; i < 20; i++) {
        bssh_sleep_ms(10);
        if (kill(-(pid_t)pgid, 0) != 0 && errno == ESRCH &&
            kill((pid_t)pgid, 0) != 0 && errno == ESRCH) {
            return 0;
        }
    }
    return 0;
}

// Signals a process group `-pgid` and `pgid` using portable signal kinds:
// kind 0 = probe (sig 0), kind 1 = SIGTERM, kind 2 = SIGKILL.
// Returns 1 if any target exists (or EPERM), 0 if ESRCH.
int32_t bssh_pty_signal_pgid(int32_t pgid, int32_t kind) {
    if (pgid <= 0) {
        return 0;
    }
    int sig = 0;
    if (kind == 1) {
        sig = SIGTERM;
    } else if (kind == 2) {
        sig = SIGKILL;
    } else if (kind != 0) {
        return -EINVAL;
    }
    int r1 = kill(-(pid_t)pgid, sig);
    int e1 = errno;
    int r2 = kill((pid_t)pgid, sig);
    int e2 = errno;
    if (r1 == 0 || r2 == 0) {
        return 1;
    }
    if ((r1 != 0 && e1 == EPERM) || (r2 != 0 && e2 == EPERM)) {
        return 1;
    }
    return 0;
}

// Spawns a command in its own process group (`setsid`), returning exact child PID and non-blocking stdout/stderr fds.
// `argv_nul` contains `argc` NUL-terminated strings concatenated back-to-back.
// Optional `stdin_bytes` (length `stdin_len`) are written to the child's stdin pipe and closed immediately.
int32_t bssh_pty_spawn_exec(
    const uint8_t *argv_nul,
    uint32_t argv_nul_len,
    uint32_t argc,
    const char *cwd,
    const uint8_t *stdin_bytes,
    uint32_t stdin_len,
    int32_t *out_pid,
    int32_t *out_stdout_fd,
    int32_t *out_stderr_fd
) {
    if (!argv_nul || argc == 0 || argc > 512 || !out_pid || !out_stdout_fd || !out_stderr_fd) {
        return -EINVAL;
    }
    char *argv_ptrs[513];
    uint32_t off = 0;
    for (uint32_t i = 0; i < argc; i++) {
        if (off >= argv_nul_len) {
            return -EINVAL;
        }
        argv_ptrs[i] = (char *)(argv_nul + off);
        while (off < argv_nul_len && argv_nul[off] != 0) {
            off++;
        }
        if (off >= argv_nul_len) {
            return -EINVAL;
        }
        off++; // skip NUL
    }
    argv_ptrs[argc] = NULL;

    int out_pipe[2] = {-1, -1};
    int err_pipe[2] = {-1, -1};
    int in_pipe[2] = {-1, -1};
    if (pipe(out_pipe) != 0) {
        return -errno;
    }
    if (pipe(err_pipe) != 0) {
        int e = errno;
        close(out_pipe[0]); close(out_pipe[1]);
        return -e;
    }
    if (stdin_len > 0 && stdin_bytes) {
        if (pipe(in_pipe) != 0) {
            int e = errno;
            close(out_pipe[0]); close(out_pipe[1]);
            close(err_pipe[0]); close(err_pipe[1]);
            return -e;
        }
    }

    pid_t pid = fork();
    if (pid < 0) {
        int e = errno;
        close(out_pipe[0]); close(out_pipe[1]);
        close(err_pipe[0]); close(err_pipe[1]);
        if (in_pipe[0] >= 0) { close(in_pipe[0]); close(in_pipe[1]); }
        return -e;
    }

    if (pid == 0) {
        (void)setsid();
        (void)setpgid(0, 0);

        if (in_pipe[0] >= 0) {
            (void)dup2(in_pipe[0], STDIN_FILENO);
        } else {
            int devnull = open("/dev/null", O_RDONLY);
            if (devnull >= 0) {
                (void)dup2(devnull, STDIN_FILENO);
                close(devnull);
            }
        }
        (void)dup2(out_pipe[1], STDOUT_FILENO);
        (void)dup2(err_pipe[1], STDERR_FILENO);

        long max_fd = sysconf(_SC_OPEN_MAX);
        if (max_fd < 0 || max_fd > 1024) max_fd = 1024;
        for (int fd = 3; fd < (int)max_fd; fd++) {
            close(fd);
        }

        signal(SIGPIPE, SIG_DFL);
        signal(SIGINT, SIG_DFL);
        signal(SIGTERM, SIG_DFL);

        if (cwd && cwd[0] != '\0') {
            (void)chdir(cwd);
        }
        execvp(argv_ptrs[0], argv_ptrs);
        _exit(127);
    }

    // Parent
    close(out_pipe[1]);
    close(err_pipe[1]);
    if (in_pipe[0] >= 0) {
        close(in_pipe[0]);
        (void)bssh_pty_write(in_pipe[1], stdin_bytes, stdin_len);
        close(in_pipe[1]);
    }

    int fl1 = fcntl(out_pipe[0], F_GETFL, 0);
    if (fl1 >= 0) (void)fcntl(out_pipe[0], F_SETFL, fl1 | O_NONBLOCK);
    int fd1 = fcntl(out_pipe[0], F_GETFD, 0);
    if (fd1 >= 0) (void)fcntl(out_pipe[0], F_SETFD, fd1 | FD_CLOEXEC);

    int fl2 = fcntl(err_pipe[0], F_GETFL, 0);
    if (fl2 >= 0) (void)fcntl(err_pipe[0], F_SETFL, fl2 | O_NONBLOCK);
    int fd2 = fcntl(err_pipe[0], F_GETFD, 0);
    if (fd2 >= 0) (void)fcntl(err_pipe[0], F_SETFD, fd2 | FD_CLOEXEC);

    *out_pid = (int32_t)pid;
    *out_stdout_fd = (int32_t)out_pipe[0];
    *out_stderr_fd = (int32_t)err_pipe[0];
    return 0;
}

// Fills `out` with this process's direct children and returns how many were stored.
static uint32_t bssh_list_children(pid_t *out, uint32_t cap) {
    uint32_t n = 0;
#ifdef __APPLE__
    int got = proc_listchildpids(getpid(), out, (int)(cap * sizeof(pid_t)));
    n = got > 0 ? (uint32_t)got : 0;
    if (n > cap) n = cap;
#elif defined(__linux__)
    DIR *d = opendir("/proc");
    if (!d) return 0;
    struct dirent *ent;
    pid_t self = getpid();
    while (n < cap && (ent = readdir(d)) != NULL) {
        if (ent->d_name[0] < '0' || ent->d_name[0] > '9') continue;
        char path[64];
        char buf[512];
        (void)snprintf(path, sizeof(path), "/proc/%.20s/stat", ent->d_name);
        int fd = open(path, O_RDONLY | O_CLOEXEC);
        if (fd < 0) continue;
        ssize_t r = read(fd, buf, sizeof(buf) - 1);
        close(fd);
        if (r <= 0) continue;
        buf[r] = 0;
        // The command name may itself contain ')' or spaces: parse after the last ')'.
        char *p = strrchr(buf, ')');
        char state = 0;
        int ppid = 0;
        if (p && sscanf(p + 1, " %c %d", &state, &ppid) == 2 && ppid == (int)self && state != 'Z') {
            out[n++] = (pid_t)atoi(ent->d_name);
        }
    }
    closedir(d);
#endif
    return n;
}

// Number of running direct children (shells, jobs and foreground commands).
int32_t bssh_pty_child_count(void) {
    pid_t kids[256];
    return (int32_t)bssh_list_children(kids, 256);
}

// Replaces this process image with `path`, keeping the PID so a supervisor sees no exit.
// Kills remaining children first and leaks no descriptor except stdio. Returns only on failure.
int32_t bssh_pty_reexec(const char *path, const uint8_t *argv_nul, uint32_t argv_nul_len, uint32_t argc) {
    char *argv_ptrs[513];
    uint32_t off = 0;
    if (!path || !argv_nul || argc == 0 || argc > 512) {
        return -EINVAL;
    }
    for (uint32_t i = 0; i < argc; i++) {
        argv_ptrs[i] = (char *)(argv_nul + off);
        while (off < argv_nul_len && argv_nul[off] != 0) off++;
        if (off >= argv_nul_len) return -EINVAL;
        off++;
    }
    argv_ptrs[argc] = NULL;
    if (access(path, X_OK) != 0) {
        return -errno;
    }

    pid_t kids[256];
    uint32_t n = bssh_list_children(kids, 256);
    for (uint32_t i = 0; i < n; i++) {
        if (kids[i] <= 1) continue;
        if (getpgid(kids[i]) == kids[i]) {
            (void)kill(-kids[i], SIGKILL);
        }
        (void)kill(kids[i], SIGKILL);
        (void)waitpid(kids[i], NULL, 0);
    }

    long max_fd = sysconf(_SC_OPEN_MAX);
    if (max_fd < 0 || max_fd > 65536) max_fd = 65536;
    for (int fd = 3; fd < (int)max_fd; fd++) {
        int fl = fcntl(fd, F_GETFD, 0);
        if (fl >= 0) (void)fcntl(fd, F_SETFD, fl | FD_CLOEXEC);
    }
    sigset_t none;
    sigemptyset(&none);
    (void)sigprocmask(SIG_SETMASK, &none, NULL);
    execv(path, argv_ptrs);
    return -errno;
}

// WebSockets can be quiet indefinitely. Keep the write limit for stalled readers.
int32_t bssh_pty_allow_idle_reads(int32_t fd) {
    struct timeval tv = {0, 0};
    return setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
}

// Read the kernel value so the live PTY regression test checks the actual socket.
int32_t bssh_pty_send_limit_ms(int32_t fd) {
    struct timeval tv;
    socklen_t len = sizeof(tv);
    if (getsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, &len) != 0) return -errno;
    return (int32_t)(tv.tv_sec * 1000 + tv.tv_usec / 1000);
}

// Bounds every later blocking send/recv on a socket (0 = no limit).
int32_t bssh_pty_socket_limit(int32_t fd, uint32_t limit_ms) {
    struct timeval tv;
    tv.tv_sec = (time_t)(limit_ms / 1000);
    tv.tv_usec = (suseconds_t)((limit_ms % 1000) * 1000);
    if (setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)) != 0) return -errno;
    if (setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv)) != 0) return -errno;
    return 0;
}

static int bssh_is_symlink_at(int dir, const char *name) {
    struct stat st;
    return fstatat(dir, name, &st, AT_SYMLINK_NOFOLLOW) == 0 && S_ISLNK(st.st_mode);
}

// Return a pinned parent descriptor and a single leaf. Only the caller-selected root
// may follow a link. Missing parents are created only for a write.
static int bssh_parent_beneath(const char *base, const char *rel, int create, char name[256]) {
    int rc = 0;
    if (!base || !rel || !rel[0] || rel[0] == '/') return -EINVAL;
    int dir = open(base, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (dir < 0) return -errno;

    const char *p = rel;
    for (;;) {
        const char *end = strchr(p, '/');
        size_t n = end ? (size_t)(end - p) : strlen(p);
        if (n == 0 || n >= 256 || (n == 1 && p[0] == '.') || (n == 2 && p[0] == '.' && p[1] == '.')) {
            (void)close(dir);
            return -EINVAL;
        }
        memcpy(name, p, n);
        name[n] = 0;
        if (!end) break;
        int next = openat(dir, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        if (next < 0 && errno == ENOENT) {
            if (!create) {
                (void)close(dir);
                return -ENOENT;
            }
            if (mkdirat(dir, name, 0755) == 0 || errno == EEXIST) {
                next = openat(dir, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
            }
        }
        if (next < 0) {
            rc = -errno;
            if (bssh_is_symlink_at(dir, name)) rc = -ELOOP;
            (void)close(dir);
            return rc;
        }
        (void)close(dir);
        dir = next;
        p = end + 1;
    }
    return dir;
}

static int bssh_regular_at(int dir, const char *name) {
    struct stat st;
    if (fstatat(dir, name, &st, AT_SYMLINK_NOFOLLOW) != 0) return -errno;
    if (S_ISLNK(st.st_mode)) return -ELOOP;
    if (S_ISDIR(st.st_mode)) return -EISDIR;
    return S_ISREG(st.st_mode) ? 0 : -EINVAL;
}

// Return an owned fd, never a pathname to reopen after checking it.
int32_t bssh_pty_open_beneath(const char *base, const char *rel) {
    char name[256];
    int dir = bssh_parent_beneath(base, rel, 0, name);
    if (dir < 0) return dir;
    int rc = bssh_regular_at(dir, name);
    if (!rc) {
        int fd = openat(dir, name, O_RDONLY | O_NONBLOCK | O_NOFOLLOW | O_CLOEXEC);
        struct stat st;
        if (fd < 0) rc = -errno;
        else if (fstat(fd, &st) < 0 || !S_ISREG(st.st_mode)) {
            close(fd);
            rc = -EINVAL;
        } else rc = fd;
    }
    close(dir);
    return rc;
}

int32_t bssh_pty_unlink_beneath(const char *base, const char *rel) {
    char name[256];
    int dir = bssh_parent_beneath(base, rel, 0, name);
    if (dir < 0) return dir;
    int rc = bssh_regular_at(dir, name);
    if (!rc && unlinkat(dir, name, 0) < 0) rc = -errno;
    close(dir);
    return rc;
}

// --delete enumerates children against the open directory, even if a name changes.
int32_t bssh_pty_sync_list(const char *base, const char *rel, uint64_t *handle) {
    int fd;
    if (!*rel) {
        fd = open(base, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    } else {
        char name[256];
        int dir = bssh_parent_beneath(base, rel, 0, name);
        if (dir < 0) return dir;
        fd = openat(dir, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        int saved = errno;
        close(dir);
        errno = saved;
    }
    if (fd < 0) return -errno;
    DIR *d = fdopendir(fd);
    if (!d) {
        int rc = -errno;
        close(fd);
        return rc;
    }
    *handle = (uintptr_t)d;
    return 0;
}

int32_t bssh_pty_sync_next(uint64_t handle, uint8_t *out, uint32_t cap, int32_t *is_dir) {
    DIR *d = (DIR *)(uintptr_t)handle;
    for (;;) {
        errno = 0;
        struct dirent *entry = readdir(d);
        if (!entry) return -errno;
        const char *name = entry->d_name;
        if (!strcmp(name, ".") || !strcmp(name, "..")) continue;
        struct stat st;
        if (fstatat(dirfd(d), name, &st, AT_SYMLINK_NOFOLLOW) < 0) return -errno;
        if (!S_ISDIR(st.st_mode) && !S_ISREG(st.st_mode)) continue;
        size_t n = strlen(name);
        if (n > cap) return -ENAMETOOLONG;
        memcpy(out, name, n);
        *is_dir = S_ISDIR(st.st_mode) ? 1 : 0;
        return (int32_t)n;
    }
}

void bssh_pty_sync_close(uint64_t handle) {
    closedir((DIR *)(uintptr_t)handle);
}

static int bssh_write_all(int fd, const uint8_t *data, size_t len) {
    while (len) {
        ssize_t n = write(fd, data, len);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return n ? -errno : -EIO;
        data += n;
        len -= (size_t)n;
    }
    return 0;
}

// A bundle supplies bytes directly. Streams and --back supply a private staged file.
static int bssh_place(const char *base, const char *rel, const char *src,
                      const uint8_t *data, size_t len, uint32_t mode) {
    char name[256], tmp[300];
    int dir = bssh_parent_beneath(base, rel, 1, name);
    if (dir < 0) return dir;
    int rc = bssh_regular_at(dir, name);
    if (rc == -ENOENT) rc = 0;
    int in = -1;
    if (!rc && src) {
        in = open(src, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
        if (in < 0) rc = -errno;
    }
    if (rc) {
        close(dir);
        return rc;
    }
    struct timespec now;
    (void)clock_gettime(CLOCK_REALTIME, &now);
    (void)snprintf(tmp, sizeof(tmp), ".bssh-back.%ld.%ld%09ld", (long)getpid(), (long)now.tv_sec, (long)now.tv_nsec);
    int out = openat(dir, tmp, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, (mode_t)(mode & 0777));
    if (out < 0) {
        rc = -errno;
    } else {
        if (!src) rc = bssh_write_all(out, data, len);
        else {
            uint8_t buf[65536];
            while (!rc) {
                ssize_t got = read(in, buf, sizeof(buf));
                if (got < 0 && errno == EINTR) continue;
                if (got < 0) rc = -errno;
                if (got <= 0) break;
                rc = bssh_write_all(out, buf, (size_t)got);
            }
        }
        if (!rc && fsync(out) < 0) rc = -errno;
        if (close(out) < 0 && !rc) rc = -errno;
        if (!rc && bssh_is_symlink_at(dir, name)) rc = -ELOOP;
        if (!rc && renameat(dir, tmp, dir, name) < 0) rc = -errno;
        if (rc) unlinkat(dir, tmp, 0);
    }
    if (in >= 0) close(in);
    close(dir);
    return rc;
}

int32_t bssh_pty_write_beneath(const char *base, const char *rel, const uint8_t *data, uint64_t len, uint32_t mode) {
    return bssh_place(base, rel, NULL, data, len, mode);
}

int32_t bssh_pty_place_beneath(const char *base, const char *rel, const char *src, uint32_t mode) {
    return bssh_place(base, rel, src, NULL, 0, mode);
}

int32_t bssh_pty_check_beneath(const char *base, const char *rel) {
    char name[256];
    int dir = bssh_parent_beneath(base, rel, 0, name);
    if (dir < 0) return dir == -ENOENT ? 0 : dir;
    int rc = bssh_regular_at(dir, name);
    close(dir);
    return rc == -ENOENT ? 0 : rc;
}

// Writes the first address of `host` as text into `out`. Returns its length or a negative value.
int32_t bssh_pty_resolve_host(const char *host, uint8_t *out, uint32_t cap) {
    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof(hints));
    hints.ai_socktype = SOCK_STREAM;
    if (!host || !out || cap < NI_MAXHOST) return -EINVAL;
    // IPv4 first: hubs usually listen there, and `localhost` often resolves to ::1 first.
    hints.ai_family = AF_INET;
    if (getaddrinfo(host, NULL, &hints, &res) != 0 || !res) {
        hints.ai_family = AF_UNSPEC;
        if (getaddrinfo(host, NULL, &hints, &res) != 0 || !res) return -ENOENT;
    }
    int rc = getnameinfo(res->ai_addr, res->ai_addrlen, (char *)out, cap, NULL, 0, NI_NUMERICHOST);
    freeaddrinfo(res);
    return rc == 0 ? (int32_t)strlen((char *)out) : -EINVAL;
}

// --- The user's own terminal (`bssh shell` / `bssh attach`) ---

static struct termios bssh_tty_saved;
static struct termios bssh_tty_raw;
static int bssh_tty_fd = -1;
static volatile sig_atomic_t bssh_tty_active = 0;
static int bssh_winch_pipe[2] = {-1, -1};

static int bssh_tty_apply(int fd, const struct termios *t) {
    int rc;
    do {
        rc = tcsetattr(fd, TCSANOW, t);
    } while (rc != 0 && errno == EINTR);
    return rc == 0 ? 0 : -errno;
}

// Puts the terminal back as it was. Idempotent, and async-signal-safe: also called from handlers.
int32_t bssh_tty_restore(void) {
    if (!bssh_tty_active) {
        return 0;
    }
    int saved_errno = errno;
    // A background process would be stopped for changing the terminal; exiting raw is worse.
    sigset_t ttou, old;
    sigemptyset(&ttou);
    sigaddset(&ttou, SIGTTOU);
    (void)sigprocmask(SIG_BLOCK, &ttou, &old);
    int rc = bssh_tty_apply(bssh_tty_fd, &bssh_tty_saved);
    (void)sigprocmask(SIG_SETMASK, &old, NULL);
    // Cleared last: a signal that lands before this line restores once more instead of not at all.
    bssh_tty_active = 0;
    errno = saved_errno;
    return rc;
}

static void bssh_tty_at_exit(void) {
    (void)bssh_tty_restore();
}

// Installed with SA_RESETHAND: raising the signal again ends the process the normal way.
static void bssh_tty_on_fatal(int sig) {
    (void)bssh_tty_restore();
    (void)raise(sig);
}

// Switches a terminal to raw mode, so every key reaches the remote shell. Does nothing when `fd` is
// no terminal. The old settings return through bssh_tty_restore, at exit and on fatal signals.
int32_t bssh_tty_enter_raw(int32_t fd) {
    static int hooked = 0;
    if (!isatty(fd) || bssh_tty_active) {
        return 0;
    }
    if (tcgetattr(fd, &bssh_tty_saved) != 0) {
        return -errno;
    }
    bssh_tty_raw = bssh_tty_saved;
    cfmakeraw(&bssh_tty_raw);
    bssh_tty_fd = fd;
    if (!hooked) {
        static const int fatal[] = {SIGHUP, SIGINT, SIGQUIT, SIGTERM, SIGABRT};
        hooked = 1;
        (void)atexit(bssh_tty_at_exit);
        for (size_t i = 0; i < sizeof(fatal) / sizeof(fatal[0]); i++) {
            struct sigaction sa, was;
            // Under nohup SIGHUP is ignored, and stays so.
            if (sigaction(fatal[i], NULL, &was) != 0 || was.sa_handler == SIG_IGN) continue;
            memset(&sa, 0, sizeof(sa));
            sa.sa_handler = bssh_tty_on_fatal;
            sa.sa_flags = SA_RESETHAND;
            sigemptyset(&sa.sa_mask);
            (void)sigaction(fatal[i], &sa, NULL);
        }
    }
    bssh_tty_active = 1;
    int rc = bssh_tty_apply(fd, &bssh_tty_raw);
    if (rc != 0) {
        bssh_tty_active = 0;
    }
    return rc;
}

// Raw mode turns Ctrl-C into a plain byte, which nobody reads while a connection attempt blocks.
// With `on` set, Ctrl-C is a signal for that time (and only Ctrl-C, not Ctrl-\ or Ctrl-Z).
int32_t bssh_tty_signals(int32_t on) {
    if (!bssh_tty_active) {
        return 0;
    }
    struct termios t = bssh_tty_raw;
    if (on) {
        t.c_lflag |= ISIG;
        t.c_cc[VINTR] = 3;
        t.c_cc[VQUIT] = _POSIX_VDISABLE;
        t.c_cc[VSUSP] = _POSIX_VDISABLE;
#ifdef VDSUSP
        t.c_cc[VDSUSP] = _POSIX_VDISABLE;
#endif
    }
    return bssh_tty_apply(bssh_tty_fd, &t);
}

// Window size of a terminal. Fails for anything else, and for terminals that report 0x0.
int32_t bssh_tty_get_winsize(int32_t fd, uint16_t *out_rows, uint16_t *out_cols) {
    struct winsize ws;
    memset(&ws, 0, sizeof(ws));
    if (!out_rows || !out_cols) {
        return -EINVAL;
    }
    if (ioctl(fd, TIOCGWINSZ, &ws) != 0) {
        return -errno;
    }
    if (ws.ws_row == 0 || ws.ws_col == 0) {
        return -ENOTTY;
    }
    *out_rows = ws.ws_row;
    *out_cols = ws.ws_col;
    return 0;
}

static void bssh_tty_on_winch(int sig) {
    int saved_errno = errno;
    (void)sig;
    ssize_t n = write(bssh_winch_pipe[1], "w", 1);
    (void)n; // A full pipe already wakes the reader.
    errno = saved_errno;
}

// Watches for window resizes. Returns a descriptor that becomes readable at once when one happens,
// so a poll() on it cannot miss a resize that lands just before the call. Safe to call again.
int32_t bssh_tty_install_winch(void) {
    if (bssh_winch_pipe[0] >= 0) {
        return bssh_winch_pipe[0];
    }
    int p[2];
    if (pipe(p) != 0) {
        return -errno;
    }
    for (int i = 0; i < 2; i++) {
        (void)fcntl(p[i], F_SETFD, FD_CLOEXEC);
        (void)fcntl(p[i], F_SETFL, O_NONBLOCK);
    }
    bssh_winch_pipe[0] = p[0];
    bssh_winch_pipe[1] = p[1];
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = bssh_tty_on_winch;
    sa.sa_flags = SA_RESTART;
    sigemptyset(&sa.sa_mask);
    if (sigaction(SIGWINCH, &sa, NULL) != 0) {
        return -errno;
    }
    return bssh_winch_pipe[0];
}

// Whether the window was resized since the last call. The pipe is the only flag: a resize during
// this call leaves a byte behind and is reported next time.
int32_t bssh_tty_take_winch(void) {
    char buf[64];
    int seen = 0;
    if (bssh_winch_pipe[0] < 0) {
        return 0;
    }
    while (read(bssh_winch_pipe[0], buf, sizeof(buf)) > 0) {
        seen = 1;
    }
    return seen;
}
