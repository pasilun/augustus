#ifndef FORK_HOLDING_VANILLA_H
#define FORK_HOLDING_VANILLA_H

#include "building/type.h"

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

struct building;
/** The briefing lists a building's fire risk / damage as building up (the audit uses the same test). */
int holding_vanilla_fire_watch(const struct building *b);
int holding_vanilla_collapse_watch(const struct building *b);

/** The map's letter for one tile (the legend is in the briefing's map). */
char holding_vanilla_tile_char(int x, int y);
/** The part of the map the city covers (at most 72 tiles a side, around the houses). */
void holding_vanilla_city_window(int *x0, int *y0, int *x1, int *y1);

/** Why a size x size plot at x,y is not clear land, or 0 if it is. */
const char *holding_vanilla_why_not_clear(int x, int y, int size);
/** Docks, wharves and shipyards stand half in the water. */
int holding_vanilla_on_shore(building_type type);
/** The plot is clear and the game would place the type there. */
int holding_vanilla_fits(building_type type, int x, int y, int size);
/** The side of the plot a building takes. A warehouse's own part is one tile of its nine. */
int holding_vanilla_size(building_type type);
int holding_vanilla_land_suits(building_type type, int x, int y);
/** Why the game would not place the type at x,y (its whole footprint, a fort's ground too), or 0 if the land allows it. */
const char *holding_vanilla_why_not(building_type type, int x, int y, int size);
/** Why the city can't have one more of the type anywhere (forts: the legions, the mess hall), or 0. */
const char *holding_vanilla_city_refuses(building_type type);
/** The building rotation (0-3) in which a fort's ground fits beside a fort at x,y, or -1. */
int holding_vanilla_fort_turn(int x, int y);
struct cJSON;
/** Drags a road, aqueduct, wall, housing, clearing... from x1,y1 to x2,y2 of the order, as a player drags it. */
void holding_vanilla_drag(building_type type, const char *label, const struct cJSON *order, char *report, size_t size);

#endif // FORK_HOLDING_VANILLA_H
