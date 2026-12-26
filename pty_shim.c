// Minimal portable POSIX PTY shim for bssh (macOS & Linux).
// Keeps all process/PTY/termios syscalls isolated and zombie-free.
#if !defined(__APPLE__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif
#if defined(__APPLE__) && !defined(_DARWIN_C_SOURCE)
#define _DARWIN_C_SOURCE
#endif

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#ifdef __APPLE__
#include <util.h>
#elif defined(__linux__)
#include <pty.h>
#endif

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
    int master_fd = -1;
    int slave_fd = -1;
    int rc = bssh_open_pty_pair(&master_fd, &slave_fd, rows, cols);
    if (rc != 0) {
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

    const char *sh = (shell_path && shell_path[0] != '\0') ? shell_path : "/bin/sh";

    pid_t pid = fork();
    if (pid < 0) {
        int err = errno;
        close(master_fd);
        close(slave_fd);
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

        if (cwd && cwd[0] != '\0') {
            (void)chdir(cwd);
        }
        (void)setenv("TERM", "xterm-256color", 1);

        char *argv_exec[2];
        argv_exec[0] = (char *)sh;
        argv_exec[1] = NULL;
        execvp(sh, argv_exec);
        _exit(127);
    }

    // Parent process
    close(slave_fd);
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

int32_t bssh_pty_close_fd(int32_t fd) {
    if (fd >= 0) {
        return close(fd);
    }
    return 0;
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
