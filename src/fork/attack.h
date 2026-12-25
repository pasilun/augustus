#ifndef FORK_ATTACK_H
#define FORK_ATTACK_H

/*
 * Orders for soldiers who attack a city (11.6z a): a formation of attackers is told where to stand, instead of the
 * game picking its target. Orders are not saved with the game.
 */

/**
 * Orders a formation of attackers to a place. The formation stands on the nearest tile with room for it.
 * @return 1 if ordered, 0 if refused: no such attackers, no room near the tile, or no way there over land
 */
int fork_attack_order(int formation_id, int x, int y);

/** @return 1 if the formation has an order; x and y are then the tile where it is to stand */
int fork_attack_get_order(int formation_id, int *x, int *y);

void fork_attack_clear_order(int formation_id);
void fork_attack_clear_all(void);

#endif // FORK_ATTACK_H
