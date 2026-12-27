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

/**
 * With "opponent_leads" in features.json it also leads his soldiers in the war between the cities: his legions while the player attacks
 * his city, and those he sends against the player's, but not for a raid. Each battle has a folder battle-<number> in the visit folder
 * (tools/play/battle_mind.py --war), with a log.jsonl. Code leads (defence.c, conquest.c) until the first answer, all groups the mind
 * hasn't ordered, and everybody when no enemy is near or the answers are late, can't be read or stay out.
 */
void fork_battlemind_on_frame(void);

#endif // FORK_BATTLEMIND_H
