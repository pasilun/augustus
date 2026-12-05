#ifndef FORK_CITIZEN_FINDER_H
#define FORK_CITIZEN_FINDER_H

#include "fork/citizens.h"

/**
 * @file
 * Finding the notable citizens (plan: "Finding the notable citizens"). Each citizen walks as one
 * of the walkers their building already sends out (a temple's priest, a market's trader, a
 * warehouseman, a villa's patrician, a workshop's cart pusher); the name is a read-only tag, so walker
 * behaviour and saves are unchanged. A "Citizens" button above the spend meter opens a panel that
 * lists them by urgency, with Go to (their building) and Follow (the camera moves with their walker,
 * resting on the building while they are at home, until the player moves the camera or presses Esc).
 */

/** The walker carrying this citizen's name, 0 if none is out (they are at home) */
int fork_finder_walker(const fork_citizen *c);

/** The notable citizen a walker carries, 0 if none */
const fork_citizen *fork_finder_citizen_for_walker(int figure_id);
/**
 * In the game's own walker info window (hook at the end of draw_normal_figure() in window/building/figures.c):
 * who this walker is, if a notable citizen, and what troubles him. Plain ints, no building_info_context.
 */
void fork_figure_info_draw(int figure_id, int x_offset, int y_offset, int width_blocks);
/** New game or load: stops following and forgets every walker tag */
void fork_finder_reset(void);

#endif // FORK_CITIZEN_FINDER_H
