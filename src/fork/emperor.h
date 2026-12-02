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
 * "EMPR" save section: review schedule, last favour, rank and salary seen, request states seen,
 * persona. Version 2 added the persona, rank and salary.
 */

void fork_emperor_register(void);

/** 1 if the emperor role has a provider; open play then keeps favour between months */
int fork_emperor_ai_enabled(void);

/** Monthly hook: records events and asks for a letter when one is due */
void fork_emperor_month_end(void);

int fork_emperor_letters_sent(void);

/** The governor sent a gift (GIFT_MODEST..GIFT_LAVISH) from his savings */
void fork_emperor_on_gift(int size, int cost);

/** The scenario's emperor change happened: the next persona takes over the chronicle */
void fork_emperor_on_emperor_change(void);

#endif // FORK_EMPEROR_H
