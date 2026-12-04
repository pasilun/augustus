#ifndef FORK_PLAYLOG_H
#define FORK_PLAYLOG_H

/**
 * The play log: one JSON line per notable event in fork_play.jsonl in the savegame directory, so QA can
 * write the Playtest Log from what happened rather than from memory. Local only, never uploaded.
 * FORK_PLAYLOG=0 turns it off; FORK_PLAYLOG=<name> writes <name> instead (the self-test does). AI cost is not here: ai_requests.jsonl has it.
 *
 * A line: {"time":"2026-12-04 20:31:07","year":-267,"month":3,"event":"citizen_deed","name":"Julia",...}
 * The line builder (playlog_line.c) has no game code, so the unit tests use it.
 */

#include <stddef.h>

#define FORK_PLAYLOG_LINE_LENGTH 768

typedef struct {
    char text[FORK_PLAYLOG_LINE_LENGTH];
    size_t length;
    int cut;                    /**< A field did not fit and was left out */
} fork_playlog_line;

void fork_playlog_line_begin(fork_playlog_line *l, const char *wall_time, int year, int month, const char *event);
void fork_playlog_line_str(fork_playlog_line *l, const char *key, const char *value);
void fork_playlog_line_int(fork_playlog_line *l, const char *key, int value);
/** Closes the object; returns the finished line, without a newline */
const char *fork_playlog_line_end(fork_playlog_line *l);

// ---- Game side (playlog.c) ----

/** Starts a line stamped with the wall clock and the game date */
void fork_playlog_begin(fork_playlog_line *l, const char *event);
/** Ends the line and appends it to the file */
void fork_playlog_write(fork_playlog_line *l);
/** An event with at most one text field (key may be 0) */
void fork_playlog_note(const char *event, const char *key, const char *value);
/** The file's path, empty until the first line is written */
const char *fork_playlog_path(void);
void fork_playlog_close(void);

#endif // FORK_PLAYLOG_H
