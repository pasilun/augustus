#ifndef FORK_EMPEROR_H
#define FORK_EMPEROR_H

/**
 * @file
 * The Emperor (M1): writes letters through the "emperor" AI role. He reviews the governor every
 * interval_months (stretched by the budget governor), writes a first letter a month into a new
 * game, and writes early when favour moves sharply or one of his requests is sent, missed or
 * ignored. Every event and letter goes into the chronicle, which is the cached part of his prompt.
 * Letters are runtime custom messages; his only action is a favour change capped to +-3.
 *
 * He is the game's own Emperor with a voice: the vanilla notices (requests, salary, rank, gifts,
 * emperor change) still come from the game, and he writes about them. Each emperor change brings
 * the next persona (Tiberius, Trajan, Nero, Vespasian), who inherits the chronicle.
 *
 * The governor can answer his latest letter once, with a guided reply he offered or his own
 * words, for a messenger fee (see fork/reply.c for the window).
 *
 * "EMPR" save section: review schedule, last favour, rank and salary seen, request states seen,
 * persona, latest letter and its guided replies. Version 2 added persona, rank and salary;
 * version 3 the latest letter.
 */

void fork_emperor_register(void);

/** 1 if the emperor role has a provider; open play then keeps favour between months */
int fork_emperor_ai_enabled(void);

/** Monthly hook: records events and asks for a letter when one is due */
void fork_emperor_month_end(void);

int fork_emperor_letters_sent(void);

/** Custom message id of his latest letter, 0 if none */
int fork_emperor_latest_letter(void);

/** 1 if this custom message is his latest letter and the governor has not answered it */
int fork_emperor_can_reply(int custom_message_id);

/** Guided answers he offered with his latest letter */
int fork_emperor_num_reply_options(void);
const char *fork_emperor_reply_option(int index);

/** The messenger fee in denarii, paid from the treasury */
int fork_emperor_reply_fee(void);
int fork_emperor_can_afford_reply(void);

/**
 * Sends the governor's answer to the latest letter (UTF-8; cleaned and cut to length here):
 * pays the fee, records it in the chronicle and asks for his answer at once.
 * Returns 0 if there is nothing to answer, no money for the fee or no text.
 */
int fork_emperor_send_reply(const char *text);

/** The governor sent a gift (GIFT_MODEST..GIFT_LAVISH) from his savings */
void fork_emperor_on_gift(int size, int cost);

/** The scenario's emperor change happened: the next persona takes over the chronicle */
void fork_emperor_on_emperor_change(void);

#endif // FORK_EMPEROR_H
