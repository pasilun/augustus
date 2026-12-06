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

/**
 * The empire window's trade list (sidebar): each old city is an entry of its own beside the trade cities. Index
 * is the old city's index; all are 0 and none are listed with the switch off.
 */
int fork_empire_sidebar_count(void);
/** Whether old city i is listed under the list's current filters */
int fork_empire_sidebar_matches(int i);
/** Order of two entries when one is an old city (province: 1 + index, 0: trade city, whose id is city_id) */
int fork_empire_sidebar_compare(int by_name, int reversed, int city_a, int prov_a, int city_b, int prov_b);
/** Draws the entry in the game's own look (banner, rows) in the box x, y, width, height */
void fork_empire_sidebar_draw(int i, int x, int y, int width, int height, int focused);
/** Selects the province on the map and opens its panel */
void fork_empire_sidebar_click(int i);
/** Self-test and screen check */
int fork_empire_province_debug_select(int index);
int fork_empire_province_debug_markers(int *x, int *y, int max);

#endif // FORK_EMPIRE_PROVINCE_H
