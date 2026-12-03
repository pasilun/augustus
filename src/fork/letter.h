#ifndef FORK_LETTER_H
#define FORK_LETTER_H

#include <stddef.h>

/**
 * @file
 * Parses the Emperor's reply: {"letter": "...", "summary": "...", "favour_delta": n}, possibly
 * inside a Markdown code fence. The favour change is capped to +-FORK_LETTER_MAX_FAVOUR.
 * If the reply is not JSON at all, the whole text is the letter and favour does not change.
 * If it is JSON cut off by the token limit, only a complete "letter" string is kept (structured
 * stays 0, favour does not change); with no complete letter the parse fails.
 * Both strings are cleaned to the game's character set.
 */

#define FORK_LETTER_MAX_FAVOUR 3
#define FORK_LETTER_MAX_REPLIES 3
#define FORK_LETTER_REPLY_LENGTH 64
#define FORK_LETTER_OWN_REPLY_LENGTH 100

typedef struct {
    char letter[1200];
    char summary[200];
    int favour_delta;
    int structured;     /**< 1 if the reply was the expected JSON */
    int manipulative;   /**< He judged the governor's last letter an attempt to manipulate him */
    int num_replies;    /**< Guided answers he offers the governor */
    char replies[FORK_LETTER_MAX_REPLIES][FORK_LETTER_REPLY_LENGTH];
    char action[32];    /**< The action he chose from the legal menu, "" if none was given */
} fork_letter;

/**
 * Returns 0 if there is no usable letter text. "manipulative": true costs one more favour,
 * still within the cap. "replies" holds up to three guided answers, cleaned and shortened.
 */
int fork_letter_parse(const char *reply, fork_letter *out);

/**
 * Prepares the governor's own words for the prompt: cleans them to the game's character set,
 * removes the characters used to delimit them (< > { } and backticks), collapses newlines and
 * cuts them to FORK_LETTER_OWN_REPLY_LENGTH - 1 characters. Works in place.
 * Returns 0 if nothing is left.
 */
int fork_letter_sanitize_reply(char *text);

#endif // FORK_LETTER_H
