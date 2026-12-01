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

#endif // FORK_FORK_H
