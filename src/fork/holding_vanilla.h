#ifndef FORK_HOLDING_VANILLA_H
#define FORK_HOLDING_VANILLA_H

#include <stddef.h>

/**
 * @file
 * Empire mode step 2 experiment, the vanilla version: the model sees the city as a text map of the overlays a
 * player reads (water, houses lacking water, roads, services) with lists of problem tiles, and gives orders at
 * exact tiles with the player's own tools (build, road, aqueduct, housing, clear, repair, festival, tax, wages,
 * priority). Used by FORK_SIMULATE's FORK_SIM_GOVERNANCE=map or map-careless.
 */

void holding_vanilla_briefing(char *buf, size_t size);
const char *holding_vanilla_rules(void);
/** Carries out the model's JSON orders; one line per order in report. Returns the number of orders read. */
int holding_vanilla_execute(const char *answer, char *report, size_t size);

#endif // FORK_HOLDING_VANILLA_H
