#ifndef FORK_CONTROLS_H
#define FORK_CONTROLS_H

#include <stddef.h>

/**
 * @file
 * The governor's controls, step 2 of FORK.md "Plan: the governor plays through the game's own screens and
 * controls": the player's own tools, generated from the game's tables. Place any building the scenario allows at an
 * exact tile (a refusal names the reason and the nearest plots that fit), drag anything a player drags, every labour
 * sector, festivals by god and size, trade routes and each good's trade setting, warehouse and granary orders, a
 * building on or off, salary, donations, gifts to Caesar, tax and wages. Every effect goes through the game's own
 * functions. Used by the look loop with FORK_SIM_CONTROLS=1.
 */

/** The orders sheet: every order and every name the game allows here (building names, sectors, gods, goods, cities). */
const char *controls_menu(void);

/** Carries out {"orders":[...]}; one line per order in report. Returns the number of orders read. */
int controls_execute(const char *answer, char *report, size_t size);

/**
 * The same in a process that is itself a throwaway copy of the city, without a further copy for each order. Returns 1 if
 * this copy is now just what controls_execute would have made of the city: a single order that cuts no house off.
 */
int controls_execute_in_copy(const char *answer, char *report, size_t size);

/** The sites screen: the plots where the game would accept the named building, near cx,cy if has_tile. */
int controls_sites(const char *what, int has_tile, int cx, int cy, char *buf, size_t size);

/** Builds a type at an exact tile as the build order does (checks, charges); appends a line. Returns 1 if built. */
int controls_build_type(int type, int x, int y, char *report, size_t size);

/** Appends '; it fits at (x,y), ...' with up to three plots near x,y where the type fits with a road beside it. */
void controls_suggest(int type, int x, int y, char *report, size_t size);

/** The sites screen for a building type, if the province allows it. */
/** For the overlay fit_NAME: 0-9, the tiles of trees to clear (9 or more) before the type fits with its north corner at x,y; '.' never. */
char controls_plot_char(int type, int x, int y);
int controls_sites_for_type(int type, char *buf, size_t size);

/**
 * The dry run: the steps of "plan":[...] in the answer, tried in order on the city, reported step by step with the
 * total cost and workers, then the city is put back from a copy. Returns the number of steps (0: no plan).
 */
int controls_dry_run(const char *answer, char *report, size_t size);

/** A building type from its name in the build menu (as the build order reads it); 0 if none. */
int controls_type_named(const char *name);

/** The build menu's name for a type, or "?". */
const char *controls_type_name(int type);

#endif // FORK_CONTROLS_H
