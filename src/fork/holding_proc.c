#include "fork/holding_proc.h"

#include "core/log.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

extern char **environ;

static struct {
    pid_t pid;
    int to_child;
    int from_child;
    holding_line_reader reader;
    holding_proc_state state;
    int restarts;
    int restarts_total;
    int awaited_seq;
    double deadline;
    char last_command[HOLDING_PROTO_MAX_LINE];
} data = { 0, -1, -1 };

static double now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1000000.0;
}

static int executable_path(char *out, int size)
{
#ifndef __APPLE__
    // The kernel's own link: right even if the binary was rebuilt (renamed "... (deleted)") during the session
    snprintf(out, size, "/proc/self/exe");
    return access(out, X_OK) == 0;
#else
    char raw[PATH_MAX];
    uint32_t len = sizeof(raw);
    if (_NSGetExecutablePath(raw, &len) != 0) {
        return 0;
    }
    char real[PATH_MAX];
    if (!realpath(raw, real) || (int) strlen(real) >= size) {
        return 0;
    }
    strcpy(out, real);
    return 1;
#endif
}

static void close_fd(int *fd)
{
    if (*fd >= 0) {
        close(*fd);
        *fd = -1;
    }
}

static void stop_child(void)
{
    close_fd(&data.to_child);
    close_fd(&data.from_child);
    if (data.pid > 0) {
        kill(data.pid, SIGKILL);
        waitpid(data.pid, 0, 0);
        data.pid = 0;
    }
    holding_line_reader_reset(&data.reader);
}

static int env_skip(const char *entry)
{
    static const char *SKIP[] = { "FORK_SELFTEST", "FORK_SIMULATE=", "FORK_HOLDING_CHILD=", "FORK_LOGIC_ONLY=",
        "SDL_VIDEODRIVER=", "SDL_AUDIODRIVER=", "FORK_PLAYLOG=", "FORK_SCREENCHECK", "FORK_FRAMELOG", 0 };
    for (int i = 0; SKIP[i]; i++) {
        if (strncmp(entry, SKIP[i], strlen(SKIP[i])) == 0) {
            return 1;
        }
    }
    return 0;
}

static int start_child(void)
{
    char exe[PATH_MAX];
    char cwd[PATH_MAX];
    if (!executable_path(exe, sizeof(exe)) || !getcwd(cwd, sizeof(cwd))) {
        log_error("Holdings v3: cannot find the game's own binary", 0, 0);
        return 0;
    }
    int down[2], up[2]; // down: game -> child (child's fd 3); up: child -> game (child's fd 4)
    if (pipe(down) != 0) {
        return 0;
    }
    if (pipe(up) != 0) {
        close(down[0]);
        close(down[1]);
        return 0;
    }
    fcntl(down[1], F_SETFD, FD_CLOEXEC);
    fcntl(up[0], F_SETFD, FD_CLOEXEC);
    fcntl(up[0], F_SETFL, fcntl(up[0], F_GETFL) | O_NONBLOCK);
    signal(SIGPIPE, SIG_IGN);

    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, down[0], 3);
    posix_spawn_file_actions_adddup2(&actions, up[1], 4);
    posix_spawn_file_actions_addopen(&actions, 1, "/dev/null", O_WRONLY, 0);
    posix_spawn_file_actions_addopen(&actions, 2, "/dev/null", O_WRONLY, 0);
    posix_spawn_file_actions_addopen(&actions, 0, "/dev/null", O_RDONLY, 0);

    // Its own environment: the background flags, and nothing of a self-test or experiment
    int n = 0;
    while (environ[n]) {
        n++;
    }
    char **env = calloc(n + 8, sizeof(char *));
    int k = 0;
    for (int i = 0; i < n; i++) {
        if (!env_skip(environ[i])) {
            env[k++] = environ[i];
        }
    }
    env[k++] = "FORK_HOLDING_CHILD=1";
    env[k++] = "FORK_SIMULATE=holding";
    env[k++] = "FORK_LOGIC_ONLY=1";
    env[k++] = "SDL_VIDEODRIVER=dummy";
    env[k++] = "SDL_AUDIODRIVER=dummy";
    env[k++] = "FORK_PLAYLOG=0";
    env[k] = 0;
    char *argv[] = { exe, cwd, 0 };
    posix_spawnattr_t attr;
    posix_spawnattr_init(&attr);
#ifdef POSIX_SPAWN_CLOEXEC_DEFAULT
    // macOS: only the fds named above reach the child (the child also closes the rest itself)
    posix_spawnattr_setflags(&attr, POSIX_SPAWN_CLOEXEC_DEFAULT);
#endif
    pid_t pid;
    int rc = posix_spawn(&pid, exe, &actions, &attr, argv, env);
    posix_spawnattr_destroy(&attr);
    posix_spawn_file_actions_destroy(&actions);
    free(env);
    close(down[0]);
    close(up[1]);
    if (rc != 0) {
        close(down[1]);
        close(up[0]);
        log_error("Holdings v3: cannot start the background copy", strerror(rc), 0);
        return 0;
    }
    data.pid = pid;
    data.to_child = down[1];
    data.from_child = up[0];
    holding_line_reader_reset(&data.reader);
    log_info("Holdings v3: background copy started", 0, (int) pid);
    return 1;
}

static int write_line(const char *line)
{
    size_t len = strlen(line);
    const char *p = line;
    while (len > 0) {
        ssize_t w = write(data.to_child, p, len);
        if (w < 0) {
            if (errno == EINTR) {
                continue;
            }
            return 0;
        }
        p += w;
        len -= (size_t) w;
    }
    return write(data.to_child, "\n", 1) == 1;
}

static int dispatch(void)
{
    if (data.pid <= 0 && !start_child()) {
        return 0;
    }
    if (!write_line(data.last_command)) {
        return 0;
    }
    data.deadline = now_ms() + HOLDING_PROC_DEADLINE_MS;
    data.state = HOLDING_PROC_BUSY;
    return 1;
}

static void retry_or_fail(const char *why)
{
    stop_child();
    if (data.restarts >= HOLDING_PROC_MAX_RESTARTS) {
        data.state = HOLDING_PROC_FAILED;
        log_error("Holdings v3: the background copy failed for good", why, data.restarts);
        return;
    }
    data.restarts++;
    data.restarts_total++;
    log_error("Holdings v3: restarting the background copy", why, data.restarts);
    if (!dispatch()) {
        retry_or_fail("could not start");
    }
}

int holding_proc_send(const holding_command *c)
{
    if (data.state != HOLDING_PROC_IDLE) {
        return 0;
    }
    if (!holding_proto_write_command(c, data.last_command, sizeof(data.last_command))) {
        return 0;
    }
    data.awaited_seq = c->seq;
    if (!dispatch()) {
        retry_or_fail("could not send");
        return data.state == HOLDING_PROC_BUSY;
    }
    return 1;
}

int holding_proc_poll(holding_report *r)
{
    if (data.state != HOLDING_PROC_BUSY) {
        return 0;
    }
    char buf[4096];
    for (;;) {
        ssize_t n = read(data.from_child, buf, sizeof(buf));
        if (n > 0) {
            holding_line_reader_feed(&data.reader, buf, (int) n);
            continue;
        }
        if (n == 0) { // the child closed its end: take a last report it wrote, else start again
            static char last[HOLDING_PROTO_MAX_LINE];
            while (holding_line_reader_next(&data.reader, last, sizeof(last))) {
                holding_report got;
                if (holding_proto_parse_report(last, &got) && got.seq == data.awaited_seq) {
                    *r = got;
                    stop_child();
                    data.state = HOLDING_PROC_IDLE;
                    data.restarts = 0;
                    return 1;
                }
            }
            retry_or_fail("the background copy exited");
            return 0;
        }
        if (errno == EINTR) {
            continue;
        }
        break; // EAGAIN: nothing more now
    }
    static char line[HOLDING_PROTO_MAX_LINE];
    while (holding_line_reader_next(&data.reader, line, sizeof(line))) {
        holding_report got;
        if (holding_proto_parse_report(line, &got) && got.seq == data.awaited_seq) {
            *r = got;
            data.state = HOLDING_PROC_IDLE;
            data.restarts = 0; // three crashes in one quarter freeze it, not three in a session
            return 1;
        }
    }
    int status;
    if (data.pid > 0 && waitpid(data.pid, &status, WNOHANG) == data.pid) {
        data.pid = 0;
        retry_or_fail("the background copy died");
        return 0;
    }
    if (now_ms() > data.deadline) {
        retry_or_fail("the background copy missed its deadline");
    }
    return 0;
}

holding_proc_state holding_proc_status(void)
{
    return data.state;
}

int holding_proc_restarts(void)
{
    return data.restarts;
}

int holding_proc_restarts_total(void)
{
    return data.restarts_total;
}

void holding_proc_reset(void)
{
    if (data.state == HOLDING_PROC_BUSY) {
        stop_child(); // its quarter belongs to a city no longer open; it may still be writing the out file
    }
    data.state = HOLDING_PROC_IDLE;
    data.restarts = 0;
}

void holding_proc_debug_kill(void)
{
    if (data.pid > 0) {
        kill(data.pid, SIGKILL);
    }
}

void holding_proc_shutdown(void)
{
    if (data.to_child >= 0) {
        write_line("{\"seq\":0,\"cmd\":\"quit\"}");
    }
    close_fd(&data.to_child); // EOF also ends it
    if (data.pid > 0) {
        for (int i = 0; i < 20; i++) { // up to 200 ms for a clean exit
            if (waitpid(data.pid, 0, WNOHANG) == data.pid) {
                data.pid = 0;
                break;
            }
            usleep(10000);
        }
    }
    stop_child();
    data.state = HOLDING_PROC_IDLE;
}
