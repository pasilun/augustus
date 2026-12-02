#ifndef FORK_FORK_H
#define FORK_FORK_H

/**
 * @file
 * Entry points from Augustus into the fork. Every hook into upstream code calls one of these,
 * so upstream merges only ever touch a handful of one-line calls.
 */

/** Called once at startup: registers save sections and initializes fork modules */
void fork_init(void);

/** Called when a new scenario starts (not when a save is loaded) */
void fork_new_game(void);

/** Called at the end of each game month, after ratings and before the monthly autosave */
void fork_on_month_end(void);

/** Called every frame after the game ticks: hands finished AI responses to the game */
void fork_on_frame(void);

/** The governor sent the Emperor a gift of the given size (GIFT_MODEST..GIFT_LAVISH) */
void fork_on_gift_sent(int size, int cost);

/** The scenario's emperor change just happened */
void fork_on_emperor_change(void);

/** 1 if open play should keep favour instead of resetting it every month */
int fork_keeps_favour(void);

/** Called once when the game exits */
void fork_shutdown(void);

#endif // FORK_FORK_H
