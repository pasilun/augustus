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

/** The clock names this process instead of the game's own, for a duel (11.6z k7) */
void fork_opponent_clock_watch(int pid);

/**
 * Writes the clock into the folder ("" or with a slash at its end).
 * @param turn Another text each time the player's game was loaded or his opponent came (opponent_kept.h)
 * @param back The number of the kept copy the game went back to with it, 0 for none
 * @return 1 if that worked
 */
/** From now on the clock says whether his governorship has ended (11.6z l) */
void fork_opponent_clock_end(int ended);
int fork_opponent_clock_write(const char *folder, const char *save, int month, const char *turn, int back);

#endif // FORK_OPPONENT_LOCK_H
