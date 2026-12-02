#ifndef FORK_LETTER_H
#define FORK_LETTER_H

#include <stddef.h>

/**
 * @file
 * Parses the Emperor's reply: {"letter": "...", "summary": "...", "favour_delta": n}, possibly
 * inside a Markdown code fence. The favour change is capped to +-FORK_LETTER_MAX_FAVOUR.
 * If the reply is not that JSON, the whole text is the letter and favour does not change.
 * Both strings are cleaned to the game's character set.
 */

#define FORK_LETTER_MAX_FAVOUR 3

typedef struct {
    char letter[1200];
    char summary[200];
    int favour_delta;
    int structured;     /**< 1 if the reply was the expected JSON */
} fork_letter;

/** Returns 0 if there is no usable letter text */
int fork_letter_parse(const char *reply, fork_letter *out);

#endif // FORK_LETTER_H
