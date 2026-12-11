#ifndef FORK_SCREENS_H
#define FORK_SCREENS_H

#include "fork/screens_parse.h"

#include <stddef.h>

/**
 * @file
 * The game's screens as text, for the governor's look loop (FORK.md "Plan: the governor plays through the game's
 * own screens and controls", step 1): the top bar a player glances at every turn, and each screen he can open
 * (advisors, overlays over a rectangle, the map, a building's info panel, stores, the empire's trade routes).
 * Everything is read from the game's own data; nothing here changes the city.
 */

/**
 * The top bar: date, treasury, people, ratings against the scenario's targets, where the city lies on the map,
 * and the dated messages the player has not seen: those after *messages_seen (a message sequence number; -1 on
 * the first turn shows the last three months'). Updates *messages_seen; 0 leaves the messages out.
 */
void screens_top_bar(char *buf, size_t size, int *messages_seen);

/** Appends the screen a look asks for. Returns the number of characters added (0 if nothing could be shown). */
int screens_render(const screen_look *look, char *buf, size_t size);

/** The messages after *seen (a sequence number), grouped by title with counts; updates *seen. */
void screens_messages_summary(char *buf, size_t size, int *seen);

/** One goods chain, step by step: producers, workshops (workers, road, raw stock), warehouses, markets. */
void screens_chain_status(int good, char *buf, size_t size);

/** The game month now, as year * 12 + month (for messages_since). */
int screens_game_month(void);

#endif // FORK_SCREENS_H
