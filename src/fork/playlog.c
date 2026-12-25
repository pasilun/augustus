#include "fork/playlog.h"

#include "core/dir.h"
#include "core/log.h"
#include "fork/visit.h"
#include "game/time.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static struct {
    FILE *fp;
    int failed;
    char path[512];
} data;

static int enabled(void)
{
    const char *value = getenv("FORK_PLAYLOG");
    const char *background = getenv("FORK_SIMULATE"); // a background copy never writes the player's log
    return !fork_visit_active() && !(value && strcmp(value, "0") == 0) && !(background && *background);
}

/** FORK_PLAYLOG may name another file in the savegame directory (the self-test's own) */
static const char *file_name(void)
{
    const char *value = getenv("FORK_PLAYLOG");
    if (value && *value && strcmp(value, "1") != 0 && !strchr(value, '/') && !strchr(value, '\\')) {
        return value;
    }
    return "fork_play.jsonl";
}

static FILE *open_file(void)
{
    if (data.fp || data.failed) {
        return data.fp;
    }
    const char *path = dir_append_location(file_name(), PATH_LOCATION_SAVEGAME);
    if (path) {
        snprintf(data.path, sizeof(data.path), "%s", path);
        data.fp = fopen(data.path, "a");
    }
    if (!data.fp) {
        data.failed = 1;
        data.path[0] = 0;
        log_error("Play log: unable to open", file_name(), 0);
    }
    return data.fp;
}

void fork_playlog_begin(fork_playlog_line *l, const char *event)
{
    char wall[32];
    time_t now = time(0);
    struct tm *local = localtime(&now);
    if (!local || !strftime(wall, sizeof(wall), "%Y-%m-%d %H:%M:%S", local)) {
        wall[0] = 0;
    }
    fork_playlog_line_begin(l, wall, game_time_year(), game_time_month() + 1, event);
}

void fork_playlog_write(fork_playlog_line *l)
{
    const char *text = fork_playlog_line_end(l);
    if (!enabled()) {
        return;
    }
    FILE *fp = open_file();
    if (fp) {
        fputs(text, fp);
        fputc('\n', fp);
        fflush(fp); // a crash should not lose the evening
    }
}

void fork_playlog_note(const char *event, const char *key, const char *value)
{
    fork_playlog_line l;
    fork_playlog_begin(&l, event);
    if (key) {
        fork_playlog_line_str(&l, key, value);
    }
    fork_playlog_write(&l);
}

const char *fork_playlog_path(void)
{
    return data.path;
}

void fork_playlog_close(void)
{
    if (data.fp) {
        fclose(data.fp);
        data.fp = 0;
    }
}
