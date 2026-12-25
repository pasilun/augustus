#ifndef FORK_OPPONENT_CITY_H
#define FORK_OPPONENT_CITY_H

#include "input/mouse.h"

/*
 * The opponent in the player's own game (11.6z g), only with "opponent" on in features.json: his start save is copied
 * for this game, one Roman city on the empire map is his, and that city's panel sends the player's legions and calls
 * them home.
 */

/** Copies his city for a game that has no opponent yet, and sends his attack when the setting's months are over */
void fork_opponent_city_on_frame(void);

void fork_opponent_city_on_month_end(void);

/** Another game was loaded or begun: his city goes back to what it was then, in the next frame */
void fork_opponent_city_on_loaded(void);

/** The player's game is about to be saved: a copy of his city is kept with it */
void fork_opponent_city_on_saving(void);

/** @return the name of his city on the player's empire map, in UTF-8, for the letters */
const char *fork_opponent_city_name(void);

/** Draws the panel of the empire map if the city is his. @return 0 if it isn't */
int fork_opponent_city_draw_panel(int city_id, int x_min, int x_max, int y_max);

/** @return 1 if the button in his city's panel was clicked */
int fork_opponent_city_handle_mouse(const mouse *m, int city_id, int x_min, int x_max, int y_max);

/** @return the city on the empire map that is his, 0 if none */
int fork_opponent_city_id(void);

#endif // FORK_OPPONENT_CITY_H
