#ifndef FORK_EMPIRE_PROVINCE_H
#define FORK_EMPIRE_PROVINCE_H

#include "input/hotkey.h"
#include "input/mouse.h"

/**
 * @file
 * Empire mode step 1: old cities as provinces on the empire map, and the panel of standing orders shown in the
 * bottom bar when one is clicked (switch empire_provinces). Called from the hooks in fork.c.
 */

void fork_empire_province_draw_markers(int x_offset, int y_offset);
void fork_empire_province_draw_foreground(int x_min, int x_max, int y_max);
int fork_empire_province_handle_input(const mouse *m, const hotkeys *h);
/** A province's panel is shown: the game's own city info is not drawn under it */
int fork_empire_province_replaces_info(void);

/** Self-test and screen check */
int fork_empire_province_debug_select(int index);
int fork_empire_province_debug_markers(int *x, int *y, int max);

#endif // FORK_EMPIRE_PROVINCE_H
