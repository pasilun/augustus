#ifndef FORK_OPPONENT_KEPT_H
#define FORK_OPPONENT_KEPT_H

/*
 * The opponent's city is a file of its own, so with each of the player's saved games a copy of it is kept, and with it the
 * memory of the program that plays it (tools/agent/opponent.py): <folder>kept/<his file>/<number>.svx, .legions, .memory
 * and .mind (11.6z k5). When a game is loaded, the game puts his city back and the clock's "turn" changes; "back" is the
 * number from which the program takes its memory. No game code here, so that the unit tests can use it.
 */

#define FORK_OPPONENT_KEPT 120 // copies for each of his cities, the newest
#define FORK_OPPONENT_TURN 40

/** Copies his city as it is now. @return the copy's number, 0 if that failed */
int fork_opponent_kept_keep(const char *folder, const char *city);

/** Puts back the copy with that number, or the oldest there is. @return the number used, 0 if there is none */
int fork_opponent_kept_restore(const char *folder, const char *city, int number);

/** A game was loaded, or his city has come: the program must not go on from what it remembers */
void fork_opponent_turn_new(int back);

/** The same text for all processes of a duel, in which no game is loaded (11.6z k7) */
void fork_opponent_turn_set(const char *text);

const char *fork_opponent_turn(void);

int fork_opponent_turn_back(void);

#endif // FORK_OPPONENT_KEPT_H
