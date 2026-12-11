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

#endif // FORK_CONTROLS_H
