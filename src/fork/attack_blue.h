#ifndef FORK_ATTACK_BLUE_H
#define FORK_ATTACK_BLUE_H

#include "figure/figure.h"
#include "graphics/color.h"
#include "graphics/renderer.h"

/*
 * Attackers who look like the player's horsemen, javelin throwers and archers wear blue instead of red, as Caesar's
 * legionaries do (11.6z p3). The blue soldiers are copies in memory of the player's own pictures; no file is written.
 * Only with "opponent" on. Drawing only: the image ids of the figures stay.
 */

/** The pictures of the game or of the extra assets are about to go to the graphics card: copy the soldiers among them */
void fork_attack_blue_copy(const image_atlas_data *atlas);

/** @return 1 if the figure was drawn in blue, 0 if it is to be drawn as always */
int fork_attack_blue_draw(const figure *f, int x, int y, color_t color, float scale);

/** The flag (cart image) of a standard. @return 0 if it is a legion's, and to be drawn as always */
int fork_attack_blue_flag(int formation_id, int image_id, int x, int y, float scale);

#endif // FORK_ATTACK_BLUE_H
