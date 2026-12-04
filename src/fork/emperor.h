#ifndef FORK_EMPEROR_H
#define FORK_EMPEROR_H

#include "core/lang.h"

/**
 * @file
 * The Emperor (M1), through the "emperor" AI role. There is one Emperor: the game's own.
 *
 * One voice: when the game posts one of its Emperor messages (a tribute request, a reminder, a
 * delivery received or late, a refusal, his anger or respect, his legion, a rescue loan, a new
 * emperor), he writes the text of that message. The message keeps its title, its facts (goods,
 * amounts, deadlines) and its Dispatch button; his words replace the canned text once they arrive,
 * and the canned text stays if they never do (see fork/voice.h). Events the game has no message
 * for (his welcome, a gift, a promotion, a salary above rank, his answer to the governor) bring a
 * custom message, "A letter from Caesar", with a one-line fact as its subtitle. There are no
 * regular reviews: he writes only when something happened. His character comes from a hidden
 * persona that changes with each emperor; he never uses a personal name.
 *
 * He acts too (the plan's "The Emperor acts"): a hidden trust from 0 to 100 that deeds move
 * (fork/emperor_rules.h), and one action per letter from a legal menu the game builds: praise,
 * warn, extend a deadline, forgive an ignored request, and in open play a demand he chooses,
 * which becomes a real game request with his letter as its text. The game sizes every demand.
 * All favour from one letter stays within +-FORK_LETTER_FAVOUR_CAP.
 *
 * The governor can answer any of his letters from the last 12 months once, for a messenger fee.
 * His letter goes into the message list; if no answer comes after a retry, the fee is refunded
 * and a notice says so. Failed requests are retried once and never fail silently.
 *
 * "EMPR" save section, version 4: trust, action timers, persona, rank and salary seen, request
 * tracking, his own demands. Versions 1-3 load with trust at the start value.
 */

void fork_emperor_register(void);

/** 1 if the emperor role has a provider; open play then keeps favour between months */
int fork_emperor_ai_enabled(void);

/** Monthly hook: records events, writes his welcome, and in open play may review for a demand */
void fork_emperor_month_end(void);

/** Every city message, from city_message_post: he voices his own notices */
void fork_emperor_on_city_message(int message_type, int param1, int param2);

/**
 * The message dialog's text for a standard message: his words if this is one of his notices and
 * they are ready, else msg unchanged.
 */
const lang_message *fork_emperor_message_text(const lang_message *msg, int text_id, int year, int month,
    int param1);

int fork_emperor_letters_sent(void);

/** His hidden trust, for tests and debugging */
int fork_emperor_trust(void);

/** Letters asked for and not yet answered by the AI */
int fork_emperor_pending_letters(void);

/**
 * The letter shown in a message window: custom_id for a custom message (else 0), or the standard
 * message's text id, date and param1. Returns a letter index, -1 if the message is not his.
 */
int fork_emperor_letter_for_message(int custom_id, int text_id, int year, int month, int param1);

/** Index of his newest letter, -1 if none */
int fork_emperor_latest_letter(void);

/** 1 if the governor can still answer this letter */
int fork_emperor_can_reply(int letter);

/** Guided answers he offered with that letter */
int fork_emperor_num_reply_options(int letter);
const char *fork_emperor_reply_option(int letter, int index);

/** The messenger fee in denarii, paid from the treasury */
int fork_emperor_reply_fee(void);
int fork_emperor_can_afford_reply(void);

/** 1 if the governor's words ask for more time, which makes the extend action legal */
int fork_emperor_asks_for_time(const char *words);

/**
 * Sends the governor's answer to a letter (UTF-8; cleaned and cut to length here): pays the fee,
 * posts it as "Your letter to Caesar", records it in the chronicle and asks for his answer at once.
 * Returns 0 if the letter cannot be answered, there is no money for the fee or no text.
 */
int fork_emperor_send_reply(int letter, const char *text);

/** The governor sent a gift (GIFT_MODEST..GIFT_LAVISH) from his savings */
void fork_emperor_on_gift(int size, int cost);

/** The scenario's emperor change happened: the next persona takes over the chronicle */
void fork_emperor_on_emperor_change(void);

/**
 * He writes a letter about something another module did (a holding granted, a procurator's report).
 * fact is its subtitle, occasion what happened, for his prompt and his chronicle. Returns 0 if his AI
 * is off, so the caller posts a plain message instead.
 */
int fork_emperor_write_about(const char *fact, const char *occasion);
/** Moves his trust by delta (clamped 0-100) and notes why in his chronicle */
void fork_emperor_adjust_trust(int delta, const char *why);

/** Debug: sets his trust (0-100) */
void fork_emperor_debug_trust(int trust);
/** Debug: the next letter he starts fails on every attempt, through the real failure path */
void fork_emperor_debug_fail_next(void);
/** Debug: he writes now with this action; returns 0 if sent, else why it was refused */
const char *fork_emperor_debug_write(const char *action);

#endif // FORK_EMPEROR_H
