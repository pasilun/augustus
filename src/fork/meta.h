#ifndef FORK_META_H
#define FORK_META_H

/**
 * @file
 * "META" save section: which fork build created a save and how often it was saved.
 * Mostly for debugging bug reports.
 */

void fork_meta_register(void);

/** Fork version that first created this game */
const char *fork_meta_created_with(void);

/** How many times this game has been saved */
int fork_meta_save_count(void);

#endif // FORK_META_H
