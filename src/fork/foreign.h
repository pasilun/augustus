#ifndef FORK_FOREIGN_H
#define FORK_FOREIGN_H

#include "input/hotkey.h"
#include "window/building/common.h"

/*
 * The player leads attackers, so the city on the screen is the opponent's (11.6z p17): a visit, or a battle in which he is blue. He
 * looks at it and moves the view, but has no controls of a city and isn't told its numbers. Asked only where the player's input is
 * handled and where windows are drawn, never by the simulation. FORK.md "11.6z p17" lists the places.
 */

int fork_foreign_city(void);

/** @return 1 if the advisor may be shown: abroad only the military one, with his own groups */
int fork_foreign_advisor(int advisor);

/** @return 1 if the empire map may be shown: on a visit the men are called home there, in a battle to play there is no use for it */
int fork_foreign_empire_map(void);

/** @return the keys, abroad without those that build, change or show the city */
const hotkeys *fork_foreign_keys(const hotkeys *h);

/** @return 1 if the open window is about the opponent's city and not one of the player's own groups */
int fork_foreign_window(const building_info_context *c);

/** Draws a building's name and its usual description, as the game's own windows do, and nothing about its state */
void fork_foreign_draw_building(building_info_context *c);

#endif // FORK_FOREIGN_H
