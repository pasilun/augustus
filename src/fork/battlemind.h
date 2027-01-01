#ifndef FORK_BATTLEMIND_H
#define FORK_BATTLEMIND_H

#include <stdio.h>

/*
 * A mind outside the game leads the player's opponent in a battle to play (FORK_PLAYBATTLE_MIND=<folder>, tools/play/battle_mind.py).
 * The game writes N.png and then N.json, never waits, and carries out N.answer.json when it is there. It gets what a player sees.
 */

/** @return 1 if a mind leads the opponent */
int fork_battlemind_on(void);

/** @return 1 if a second mind leads the other side too (FORK_PLAYBATTLE_MIND2=<folder>, tools/play/field_duel.py) */
int fork_battlemind_both(void);

/** In a battle of two minds: once either is due both get a look, and the game waits for both answers, so that the faster one has no advantage.
    side: of the first mind */
void fork_battlemind_look_both(int tick, int side, FILE *log);

/** Every look of the captain. tick: since the start, side: the one it leads, log: one JSON object a line */
void fork_battlemind_look(int tick, int side, FILE *log);

/**
 * With "opponent_leads" in features.json it also leads his soldiers in the war between the cities: his legions while the player attacks
 * his city, and those he sends against the player's, but not for a raid. Each battle has a folder battle-<number> in the visit folder
 * (tools/play/battle_mind.py --war), with a log.jsonl. Code leads (defence.c, conquest.c) until the first answer, all groups the mind
 * hasn't ordered, and everybody when no enemy is near or the answers are late, can't be read or stay out.
 */
void fork_battlemind_on_frame(void);

/** With FORK_OPPONENT_THOUGHTS=1, a developer's display: what the mind saw, why and what it ordered, over the city during a battle of the war */
void fork_battlemind_draw(void);

#endif // FORK_BATTLEMIND_H
