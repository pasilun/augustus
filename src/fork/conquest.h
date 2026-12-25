#ifndef FORK_CONQUEST_H
#define FORK_CONQUEST_H

#include "figure/figure.h"

/*
 * A city can be taken, by the same rule for both sides (11.6z l), only with "opponent" on in features.json: attackers
 * stand at the senate (without one the forum, else the middle of the houses) for 16 days, at least 8 of them, while the fit
 * soldiers of the city near it are fewer than a quarter of them.
 */

/** Once a day: counts, tells the player, and ends it when the city is taken */
void fork_conquest_update(void);

/** @return 1 while a count is running and enough attackers still stand there: they don't go home */
int fork_conquest_holds(void);

/** @return 1 if the player has just taken the city he fights in: the visit is to end */
int fork_conquest_won(void);

/** Orders each group of the attackers to the place, except those that soldiers of the city are near enough to fight */
void fork_conquest_lead(void);

/** @return 1 if this is a living soldier of the army that attacks the open city */
int fork_conquest_is_attacker(const figure *f);

/** @return how many tiles lie between a tile and a square place, 1 for beside it */
int fork_conquest_tiles_between(int x, int y, int place_x, int place_y, int size);

/**
 * Orders a group to within 3 tiles of a square place, unless it has such an order.
 * @param x,y A tile where another group found room is tried first; 0 for none. The tile of this order comes back
 * @return 0 if there is no way or no room; it keeps the order it had
 */
int fork_conquest_order_near(int formation_id, int place_x, int place_y, int size, int *x, int *y);

/** The opponent's city has been taken by the player: its governor does nothing any more */
int fork_conquest_over(void);

/** The visit ends, his city is still open. @return 1 if the player has taken it */
int fork_conquest_end_visit(void);

/** The player is back in his own city: the other one is his from now on */
void fork_conquest_set_taken(void);

/** The letter on it */
void fork_conquest_tell_taken(void);

#endif // FORK_CONQUEST_H
