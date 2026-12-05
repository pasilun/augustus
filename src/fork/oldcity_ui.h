#ifndef FORK_OLDCITY_UI_H
#define FORK_OLDCITY_UI_H

#include "input/hotkey.h"
#include "input/mouse.h"

/** The "Old city" button in the city view, right of Holdings, and its window */
void fork_oldcity_draw_city_button(void);
int fork_oldcity_handle_city_input(const mouse *m, const hotkeys *h);
void fork_oldcity_show_window(void);

#endif // FORK_OLDCITY_UI_H
