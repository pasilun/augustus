#ifndef FORK_HOLDING_PLAY_H
#define FORK_HOLDING_PLAY_H

#include "building/building.h"
#include "building/type.h"

#include <stddef.h>

/**
 * @file
 * Empire mode step 2 experiment: an old city governed by a language model with the player's own toolkit.
 * The game finds building sites on the map (blocks of land by a road, with what lies there), writes a briefing a
 * player would read off the advisors, and carries out the model's orders through the game's own placement rules.
 * Used by FORK_SIMULATE's FORK_SIM_GOVERNANCE=llm; nothing here touches the main game.
 */

#define HOLDING_PLAY_MAX_SITES 10
#define HOLDING_PLAY_MAX_ORDERS 8

typedef struct {
    char label;          /**< 'A'.. */
    int x, y;            /**< centre */
    int x0, y0, x1, y1;  /**< the block */
    int free_lots;       /**< clear tiles within two of a road: room for houses */
    int fountain_water;  /**< of those, in a reservoir's range (a fountain would water them) */
    int well_water;      /**< houses here with a well */
    int houses;
    int people;
    int dry_houses;      /**< houses whose info panel says they lack water */
    int dry_people;
    int meadow;          /**< clear meadow tiles by a road (farms) */
    int rock;            /**< rock tiles (mines, quarries need it next door) */
    int trees;           /**< tree tiles (timber) */
    int water_edge;      /**< tiles next to open water (clay pits, reservoirs) */
} holding_play_site;

/** Finds up to max sites, the most useful first. Returns the number found. */
int holding_play_find_sites(holding_play_site *out, int max);

/** Writes the briefing (advisors' figures, what houses lack, the city's buildings, the sites) into buf. */
void holding_play_briefing(char *buf, size_t size, const holding_play_site *sites, int n_sites);

/** The rules sheet and the order format: the system text for the governor. */
const char *holding_play_rules(void);

/**
 * Carries out a model's answer ({"orders":[...],"why":".."}) against the sites. Writes one line per order with
 * what the game did into report (fed back next quarter). Returns the number of orders the game carried out.
 */
int holding_play_execute(const char *answer, const holding_play_site *sites, int n_sites, char *report, size_t size);

/** The building a model's name stands for (well, wheat_farm, temple_ceres...), BUILDING_NONE if none. */
building_type holding_play_buildable_type(const char *name);

/** The reason the house's info panel would give (house_evolution.c text ids). */
int holding_play_house_reason(building *b);

#endif // FORK_HOLDING_PLAY_H
