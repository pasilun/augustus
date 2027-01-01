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

/** For a battle on a field: this tile is the middle of what he defends, instead of his houses */
void fork_defence_set_camp(int x, int y);

/** How strong a legion or a group of attackers is: men, attack and defence of what they fight as, health and morale */
int fork_defence_strength(const formation *m);

typedef struct {
    int x, y;
    int open; // percent of the ground around it
    int from_houses; // tiles to the nearest house
    int enemy_days, own_days; // until the group of his that comes this way, and the farthest legion that is fit, can be there
} fork_defence_place;

/** The player's men have just come: he saw them march for months, so his fit legions stand on open ground outside already */
void fork_defence_await(void);

/** @return 1 if this tile isn't among or beside the houses */
int fork_defence_outside(int x, int y);

/** Open ground outside the houses on the way of those attackers who aren't in the city yet, the roomiest first. @return how many */
int fork_defence_places(fork_defence_place *places, int most);

#endif // FORK_DEFENCE_H
