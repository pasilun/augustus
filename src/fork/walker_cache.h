#ifndef FORK_WALKER_CACHE_H
#define FORK_WALKER_CACHE_H

#include <stddef.h>

/**
 * @file
 * Cache of walker voice lines, keyed by walker type and situation (the vanilla phrase they would
 * say, and the city's mood in five steps). Lines expire after a game year so the city's news
 * reaches them; when full, the least recently used line goes. Pure code, for the unit tests.
 * Not saved: voices are words only, and a loaded game simply asks again.
 */

#define FORK_WALKER_CACHE_SIZE 64
#define FORK_WALKER_LINE_LENGTH 200
#define FORK_WALKER_LINE_MONTHS 12

typedef struct {
    int figure_type;
    int phrase;         /**< The vanilla phrase number in text group 130 */
    int mood_step;      /**< City happiness / 20, 0..4 */
} fork_walker_key;

void fork_walker_cache_clear(void);

/** The cached line for key, or 0 if none or expired. Marks it used. */
const char *fork_walker_cache_get(const fork_walker_key *key, int now_month);

void fork_walker_cache_put(const fork_walker_key *key, const char *line, int now_month);

int fork_walker_cache_count(void);

/**
 * Cleans a model's line for the info window: game character set, no surrounding quotes or
 * Markdown, newlines to spaces, at most two sentences and FORK_WALKER_LINE_LENGTH - 1 bytes.
 * Works in place. Returns 0 if nothing usable is left.
 */
int fork_walker_clean_line(char *line);

#endif // FORK_WALKER_CACHE_H
