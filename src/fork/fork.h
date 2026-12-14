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

/** Called while drawing the city view's foreground: the spend meter */
void fork_draw_city_overlay(void);

/** Called once when the game exits */
void fork_shutdown(void);

#endif // FORK_FORK_H
