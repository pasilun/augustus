#define _GNU_SOURCE // program_invocation_short_name
#include "fork/opponent_lock.h"

#include "cJSON/cJSON.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/file.h>
#include <time.h>
#include <unistd.h>
#ifdef __APPLE__
#include <libproc.h>
#endif

#define PATH_SIZE 1000
#define STEP_MS 20

static char held[PATH_SIZE]; // the lock's file; empty: none

static const char *own_name(void)
{
#ifdef __APPLE__
    return getprogname();
#else
    return program_invocation_short_name;
#endif
}

// the process is there and still the program that wrote its number down
static int is_alive(int pid, const char *name)
{
    if (kill(pid, 0) != 0 && errno == ESRCH) {
        return 0;
    }
    char now[256] = "";
#ifdef __APPLE__
    proc_name(pid, now, sizeof(now));
#else
    char path[64];
    snprintf(path, sizeof(path), "/proc/%d/comm", pid);
    FILE *fp = fopen(path, "r");
    if (fp) {
        if (!fgets(now, sizeof(now), fp)) {
            *now = 0;
        }
        fclose(fp);
    }
#endif
    size_t length = strlen(name);
    return !*now || strncasecmp(now, name, length < 15 ? length : 15) == 0; // the system keeps 15 letters
}

// reads and changes the file at once. @return 1 if done, 0 if somebody else has the lock
static int change(const char *path, int want)
{
    int fd = open(path, O_RDWR | O_CREAT | O_CLOEXEC, 0644);
    if (fd < 0) {
        return 0;
    }
    int done = 0;
    if (flock(fd, LOCK_EX | LOCK_NB) == 0) { // never waits in here: a stopped program could hold it
        char text[400] = "";
        ssize_t length = read(fd, text, sizeof(text) - 1);
        text[length > 0 ? length : 0] = 0;
        cJSON *root = cJSON_Parse(text);
        const cJSON *pid = cJSON_GetObjectItemCaseSensitive(root, "pid");
        const cJSON *name = cJSON_GetObjectItemCaseSensitive(root, "name");
        int owner = cJSON_IsNumber(pid) ? pid->valueint : 0;
        int ours = owner == (int) getpid();
        done = want ? owner <= 0 || ours || !is_alive(owner, cJSON_IsString(name) ? name->valuestring : "") : ours;
        cJSON_Delete(root);
        if (done) {
            *text = 0;
            if (want) {
                snprintf(text, sizeof(text), "{\"pid\": %d, \"name\": \"%.100s\"}\n", (int) getpid(), own_name());
            }
            length = (ssize_t) strlen(text);
            done = ftruncate(fd, 0) == 0 && pwrite(fd, text, (size_t) length, 0) == length;
        }
    }
    close(fd); // and with it flock's
    return done;
}

int fork_opponent_lock_take(const char *save, int wait_ms)
{
    fork_opponent_lock_release();
    char path[PATH_SIZE];
    if (snprintf(path, sizeof(path), "%s.lock", save) >= (int) sizeof(path)) {
        return 0;
    }
    for (int waited = 0; !change(path, 1); waited += STEP_MS) {
        if (waited >= wait_ms) {
            return 0;
        }
        struct timespec step = { 0, STEP_MS * 1000000L };
        nanosleep(&step, 0);
    }
    strcpy(held, path);
    return 1;
}

void fork_opponent_lock_release(void)
{
    // somebody may be looking at the file just now; if it never works, the lock ends with this process
    for (int tries = 0; *held && !change(held, 0) && tries < 50; tries++) {
        struct timespec step = { 0, 2000000L };
        nanosleep(&step, 0);
    }
    *held = 0;
}

static int clock_pid;

void fork_opponent_clock_watch(int pid)
{
    clock_pid = pid;
}

static int clock_ended;

void fork_opponent_clock_end(int ended)
{
    clock_ended = ended;
}

int fork_opponent_clock_write(const char *folder, const char *save, int month, const char *turn, int back)
{
    char path[PATH_SIZE], temporary[PATH_SIZE];
    if (snprintf(path, sizeof(path), "%sclock", folder) >= (int) sizeof(path) ||
        snprintf(temporary, sizeof(temporary), "%sclock.new", folder) >= (int) sizeof(temporary)) {
        return 0;
    }
    FILE *fp = fopen(temporary, "w");
    if (!fp) {
        return 0;
    }
    int ok = fprintf(fp, "{\"month\": %d, \"save\": \"%s\", \"pid\": %d, \"turn\": \"%s\", \"back\": %d%s}\n", month, save,
        clock_pid ? clock_pid : (int) getpid(), turn, back, clock_ended ? ", \"ended\": true" : "") > 0;
    ok = fclose(fp) == 0 && ok;
    return ok && rename(temporary, path) == 0;
}
