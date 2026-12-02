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
 * "EMPR" save section: review schedule, last favour and request states seen.
 */

void fork_emperor_register(void);

/** 1 if the emperor role has a provider; open play then keeps favour between months */
int fork_emperor_ai_enabled(void);

/** Monthly hook: records events and asks for a letter when one is due */
void fork_emperor_month_end(void);

int fork_emperor_letters_sent(void);

#endif // FORK_EMPEROR_H
