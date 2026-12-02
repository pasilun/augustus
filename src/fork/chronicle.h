#ifndef FORK_CHRONICLE_H
#define FORK_CHRONICLE_H

#include <stddef.h>

/**
 * @file
 * "CHRN" save section: the Emperor's chronicle of his dealings with the player, oldest first.
 * It becomes the cached part of every Emperor request, so it changes only by appending.
 * When full, the oldest entries are dropped.
 */

#define FORK_CHRONICLE_MAX_ENTRIES 100
#define FORK_CHRONICLE_TEXT_LENGTH 200

typedef enum {
    FORK_CHRONICLE_EVENT = 0,   /**< Something the game recorded, e.g. favour dropped */
    FORK_CHRONICLE_LETTER = 1,  /**< A summary of a letter the Emperor sent */
    FORK_CHRONICLE_REPLY = 2    /**< The governor's reply, in his own words */
} fork_chronicle_kind;

typedef struct {
    int year;
    int month;
    fork_chronicle_kind kind;
    char text[FORK_CHRONICLE_TEXT_LENGTH];
} fork_chronicle_entry;

void fork_chronicle_register(void);

void fork_chronicle_add(int year, int month, fork_chronicle_kind kind, const char *text);

int fork_chronicle_count(void);

/** index 0 is the oldest entry */
const fork_chronicle_entry *fork_chronicle_get(int index);

/** The whole chronicle as text, one entry per line. Caller frees. */
char *fork_chronicle_to_text(void);

#endif // FORK_CHRONICLE_H
