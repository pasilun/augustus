#ifndef FORK_VOICE_H
#define FORK_VOICE_H

#include "core/buffer.h"

/**
 * @file
 * "VOIC" save section: the Emperor's letters, so there is one voice in the game.
 *
 * A letter is either a notice, the body text of one of the game's own Emperor messages (a request,
 * a reminder, a delivery received, a warning), keyed by message type, date and param1; or a custom
 * letter, posted as a custom message for events the game has no message for (a gift, a reply).
 * The message dialog shows a notice's text in place of the game's canned text once it is ready,
 * and the game's text while it is pending or if it failed.
 *
 * Each letter keeps the guided replies he offered and whether the governor answered it.
 * When the table is full the oldest letter is reused.
 */

#define FORK_VOICE_MAX_LETTERS 32
#define FORK_VOICE_TEXT_LENGTH 800
#define FORK_VOICE_MAX_REPLIES 3
#define FORK_VOICE_REPLY_LENGTH 64
#define FORK_VOICE_REPLY_MONTHS 12

typedef enum {
    FORK_VOICE_NOTICE = 0,
    FORK_VOICE_CUSTOM = 1
} fork_voice_kind;

typedef enum {
    FORK_VOICE_PENDING = 0,
    FORK_VOICE_READY = 1,
    FORK_VOICE_FAILED = 2
} fork_voice_state;

typedef struct {
    int in_use;
    int sequence;           /**< Higher is newer */
    fork_voice_kind kind;
    fork_voice_state state;
    int message_type;       /**< NOTICE: city message type */
    int year;               /**< NOTICE: date of the city message */
    int month;
    int param1;             /**< NOTICE: param1 of the city message, e.g. the request id */
    int custom_id;          /**< CUSTOM: custom message id */
    int total_month;        /**< game_time_total_months() when written */
    int answered;
    int num_replies;
    char replies[FORK_VOICE_MAX_REPLIES][FORK_VOICE_REPLY_LENGTH];
    char text[FORK_VOICE_TEXT_LENGTH]; /**< Ready for rich text: paragraphs as @P, no other @ codes */
} fork_voice_letter;

void fork_voice_register(void);

/** Clears every letter (new game) */
void fork_voice_reset(void);

/** A pending notice letter for a city message. Returns its index. */
int fork_voice_add_notice(int message_type, int year, int month, int param1, int total_month);

/** A ready custom letter for a custom message. Returns its index. */
int fork_voice_add_custom(int custom_id, int total_month, const char *text);

fork_voice_letter *fork_voice_get(int index);

/** Index of the notice for this city message, -1 if none */
int fork_voice_find_notice(int message_type, int year, int month, int param1);

/** Index of the custom letter for this custom message, -1 if none */
int fork_voice_find_custom(int custom_id);

/** Index of the newest letter, -1 if none */
int fork_voice_latest(void);

/** Sets a letter's text, cleaned for rich text, and marks it ready */
void fork_voice_set_text(int index, const char *text);

/** Stores up to FORK_VOICE_MAX_REPLIES guided replies */
void fork_voice_set_replies(int index, int num_replies, char replies[][FORK_VOICE_REPLY_LENGTH]);

/** 1 if the letter is ready, not answered and at most FORK_VOICE_REPLY_MONTHS old */
int fork_voice_can_reply(int index, int now_total_month);

/** Converts text in place for rich text: newlines become paragraphs, stray @ codes are removed */
void fork_voice_to_rich_text(char *text, size_t size);

/** For the unit tests: the save section's functions */
void fork_voice_save(buffer *buf);
void fork_voice_load(buffer *buf, int version);
size_t fork_voice_size(void);

#endif // FORK_VOICE_H
