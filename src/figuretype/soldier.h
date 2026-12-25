#ifndef FIGURETYPE_SOLDIER_H
#define FIGURETYPE_SOLDIER_H

#include "figure/figure.h"
#include "figure/formation.h"

void figure_military_standard_action(figure *f);

/** fork: the pole and the flag of a standard */
void figure_military_standard_images(figure *f, const formation *m, figure_type type);

void figure_soldier_action(figure *f);

/** fork: 11.6z h, the picture of an attacker who looks like a soldier of a fort; dir is the one on the screen */
void figure_soldier_update_image_as(figure *f, figure_type type, int dir);

#endif // FIGURETYPE_SOLDIER_H
