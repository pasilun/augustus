#ifndef FORK_DEFENCE_H
#define FORK_DEFENCE_H

#include "figure/formation.h"

/*
 * The opponent leads his legions while the player attacks his city (11.6z e). A few rules, no model: a battle is too
 * fast for one. He gives only the orders a player could give: move, formation, return to fort.
 */

/** Gives the day's orders; does nothing outside a visit. Called whenever the legions are updated */
void fork_defence_update(void);

/** On by default, only during a visit. Off: his legions have no leader */
void fork_defence_set_active(int on);

/** @return 1 if the legion can fight today: with too little morale it stays in its fort until it has recovered (50 there, 30 outside) */
int fork_defence_is_fit(const formation *m);

/** The middle of the inhabited houses. @return how many there are, 0 for none */
int fork_defence_middle_of_city(int *x, int *y);

/** For checks: his attack on the player's city is answered as in a duel, when nobody commands */
void fork_defence_set_everywhere(int on);

/** How strong a legion or a group of attackers is: men, attack and defence of what they fight as, health and morale */
int fork_defence_strength(const formation *m);

#endif // FORK_DEFENCE_H
