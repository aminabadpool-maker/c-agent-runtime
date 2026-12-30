#define _POSIX_C_SOURCE 200809L
#include "c_agent_runner.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static uint64_t now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u;
}

static void set_nonblock(int fd) {
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags >= 0) {
        (void)fcntl(fd, F_SETFL, flags | O_NONBLOCK);
    }
}

static void drain_pipe(int fd, char *buf, size_t cap, size_t *used) {
    uint8_t tmp[4096];
    for (;;) {
        ssize_t n = read(fd, tmp, sizeof(tmp));
        if (n > 0) {
            size_t space = cap - *used;
            size_t copy_n = ((size_t)n < space) ? (size_t)n : space;
            if (copy_n > 0) {
                memcpy(buf + *used, tmp, copy_n);
                *used += copy_n;
            }
        } else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) {
            break;
        } else {
            break;
        }
    }
}

int c_agent_run_tool(const c_agent_run_opts_t *opts, c_agent_run_result_t *out) {
    if (!opts || !opts->bin || !opts->argv || !opts->argv[0] || !out) {
        return C_AGENT_ERR_INVALID_ARG;
    }

    memset(out, 0, sizeof(*out));
    out->exit_code = -1;

    int pipefd[2];
    if (pipe(pipefd) != 0) {
        return C_AGENT_ERR_IO;
    }

    uint64_t start_ms = now_ms();
    pid_t pid = fork();
    if (pid < 0) {
        close(pipefd[0]);
        close(pipefd[1]);
        return C_AGENT_ERR_IO;
    }

    if (pid == 0) {
        (void)setpgid(0, 0);
        close(pipefd[0]);
        if (dup2(pipefd[1], STDOUT_FILENO) < 0 || dup2(pipefd[1], STDERR_FILENO) < 0) {
            _exit(127);
        }
        close(pipefd[1]);
        execvp(opts->bin, opts->argv);
        _exit(127);
    }

    (void)setpgid(pid, pid);
    close(pipefd[1]);
    set_nonblock(pipefd[0]);

    size_t cap = (opts->max_output_bytes > 0) ? opts->max_output_bytes : 65536u;
    char *buf = (char *)malloc(cap + 1u);
    if (!buf) {
        kill(-pid, SIGKILL);
        (void)waitpid(pid, NULL, 0);
        close(pipefd[0]);
        return C_AGENT_ERR_BOUNDS;
    }

    size_t used = 0;
    int status = 0;
    int exited = 0;

    while (!exited) {
        uint8_t tmp[4096];
        for (;;) {
            ssize_t n = read(pipefd[0], tmp, sizeof(tmp));
            if (n > 0) {
                size_t space = cap - used;
                size_t copy_n = ((size_t)n < space) ? (size_t)n : space;
                if (copy_n > 0) {
                    memcpy(buf + used, tmp, copy_n);
                    used += copy_n;
                }
            } else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
                break;
            } else {
                break;
            }
        }

        drain_pipe(pipefd[0], buf, cap, &used);

        pid_t w = waitpid(pid, &status, WNOHANG);
        if (w == pid) {
            exited = 1;
            break;
        }

        uint64_t elapsed = now_ms() - start_ms;
        if (opts->timeout_ms > 0 && elapsed >= (uint64_t)opts->timeout_ms) {
            kill(-pid, SIGKILL);
            while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
            out->timed_out = 1;
            exited = 1;
            break;
        }

        struct pollfd pfd = { .fd = pipefd[0], .events = POLLIN };
        (void)poll(&pfd, 1, 10);

        elapsed = now_ms() - start_ms;
        if (opts->timeout_ms > 0 && elapsed >= opts->timeout_ms) {
            out->timed_out = 1;
            kill(-pid, SIGKILL);
            (void)waitpid(pid, &status, 0);
            exited = 1;
            break;
        }

        struct timespec req = { .tv_sec = 0, .tv_nsec = 5000000L };
        nanosleep(&req, NULL);
    }

    for (;;) {
        ssize_t n = read(pipefd[0], buf + used, cap - used);
        if (n <= 0) {
            break;
        }
        used += (size_t)n;
        if (used >= cap) {
            break;
        }
    }
    close(pipefd[0]);

    buf[used] = '\0';
    out->output = buf;
    out->output_len = used;
    out->elapsed_ms = now_ms() - start_ms;

    if (WIFEXITED(status)) {
        out->exit_code = WEXITSTATUS(status);
    } else if (WIFSIGNALED(status)) {
        out->term_signal = WTERMSIG(status);
    }

    return C_AGENT_OK;
}

void c_agent_run_result_free(c_agent_run_result_t *res) {
    if (!res) {
        return;
    }
    free(res->output);
    res->output = NULL;
    res->output_len = 0;
}
