#ifndef FORK_DUEL_H
#define FORK_DUEL_H

#include <stddef.h>

/*
 * A long test game without a human (11.6z k7, tools/agent/duel.py): the player's city is played in the background by the
 * autopilot, and yet the opponent is there. Only with FORK_DUEL set beside FORK_SIMULATE.
 */

/** @return 1 if this is the player's city of a duel */
int fork_duel_on(void);

/** @return 1 in a background run in which there is no opponent: his own city, and the autopilot's games */
int fork_duel_nobody_there(void);

/** @return 1 if view, clock and orders rest just now: always in fork_duel_nobody_there(), in a duel but for the agent's tool
    (the autopilot tries things out by playing on and loading, and nobody outside must hear of that) */
int fork_duel_rests(void);

/** The process that the opponent's program is to watch: the duel's, as the game is started anew for each month. 0 if none */
int fork_duel_pid(void);

/** The agent's tool "duel": frame | battle | state | send <formation ids> | raid <formation ids> | home | spy. Answers with one JSON line */
void fork_duel_tool(const char *arg, char *out, size_t size);

#endif // FORK_DUEL_H
