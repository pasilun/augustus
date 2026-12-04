#ifndef FORK_HOLDINGS_UI_H
#define FORK_HOLDINGS_UI_H

#include "input/hotkey.h"
#include "input/mouse.h"

/** The Holdings button in the city view, right of the Citizens button */
void fork_holdings_draw_city_button(void);
int fork_holdings_handle_city_input(const mouse *m, const hotkeys *h);

/** The holdings panel: each holding's loyalty, next arrival, focus, tax, governor and open choices */
void fork_holdings_show_panel(void);

/** The empire map: a pennant on each holding, and a "manage" button when one is selected */
void fork_holdings_draw_empire_markers(int x_offset, int y_offset);
void fork_holdings_draw_empire_foreground(int x_min, int x_max, int y_max);
int fork_holdings_handle_empire_input(const mouse *m, const hotkeys *h);

#endif // FORK_HOLDINGS_UI_H
