#ifndef FORK_ABSENCE_H
#define FORK_ABSENCE_H

/*
 * The player's city while he is in the opponent's (11.6z k1): the months of the battle are played in it at once when he
 * comes home, nobody governing and nothing drawn, and a letter says what became of it.
 */

/** @return the moment in the city on the screen, in ticks */
int fork_absence_now(void);

/** Plays the ticks spent away, rounded to whole months, in the player's city and posts the letter. */
void fork_absence_catch_up(int ticks_away);

/** @return 1 while those months are played: no saves, no sounds */
int fork_absence_running(void);

/** For the checks: called after every tick of those months */
void fork_absence_watch(void (*on_tick)(void));

#endif // FORK_ABSENCE_H
