#ifndef FORK_EXPEDITION_H
#define FORK_EXPEDITION_H

#include "fork/visit.h"

/*
 * The player's own legions attack the opponent's city (11.6z d): those marked for Empire service march off as to one of
 * Caesar's battles, fight in the opponent's city (visit.c) and come home with their losses. Nothing in the game starts
 * an expedition yet, only the check in attackcheck.c.
 */

/**
 * Sends the legions that are marked for Empire service, in their forts and not away for Caesar.
 * @param his_save The opponent's saved game; 0 for his city as the last visit left it
 * @return the number of soldiers sent, or 0 if there are none or an expedition is already under way
 */
int fork_expedition_start(const char *his_save);

/** @return 1 if the legion is away on the player's expedition: Caesar's battles leave it alone */
int fork_expedition_has(int formation_id);

void fork_expedition_on_month_end(void);

/** Opens the battle once the legions have arrived and the player looks at his city */
void fork_expedition_on_frame(void);

/** The player is back in his own city; the groups in the order they were sent, with who survived */
void fork_expedition_on_battle_over(const fork_visit_group *groups, int count);

#endif // FORK_EXPEDITION_H
