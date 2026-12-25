#ifndef FORK_OPPONENT_LOCK_H
#define FORK_OPPONENT_LOCK_H

/*
 * The game's side of tools/agent/opponent.py, which plays the opponent's city beside the game (FORK.md "11.6z k2"): the
 * lock on his saved game and the clock it follows. No game code here, so that the unit tests can use it.
 */

/**
 * Takes the lock on a saved game; the one held before is given back first.
 * @param wait_ms How long to wait if a living process holds it
 * @return 1 if it is ours, 0 if somebody else has it or the file can't be written
 */
int fork_opponent_lock_take(const char *save, int wait_ms);

/** Gives back what is held, if anything */
void fork_opponent_lock_release(void);

/** Writes the clock into the folder ("" or with a slash at its end). @return 1 if that worked */
int fork_opponent_clock_write(const char *folder, const char *save, int month);

#endif // FORK_OPPONENT_LOCK_H
