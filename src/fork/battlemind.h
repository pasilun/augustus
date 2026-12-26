#ifndef FORK_BATTLEMIND_H
#define FORK_BATTLEMIND_H

#include <stdio.h>

/*
 * A mind outside the game leads the player's opponent in a battle to play (FORK_PLAYBATTLE_MIND=<folder>, tools/play/battle_mind.py).
 * The game writes N.png and then N.json, never waits, and carries out N.answer.json when it is there. It gets what a player sees.
 */

/** @return 1 if a mind leads the opponent */
int fork_battlemind_on(void);

/** Every look of the captain. tick: since the start, side: the one it leads, log: one JSON object a line */
void fork_battlemind_look(int tick, int side, FILE *log);

#endif // FORK_BATTLEMIND_H
