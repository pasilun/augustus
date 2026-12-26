#include "fork/screencheck.h"

#include "city/gods.h"
#include "city/view.h"
#include "city/warning.h"
#include "core/calc.h"
#include "core/config.h"
#include "figure/combat.h"
#include "figure/figure.h"
#include "figure/formation.h"
#include "figure/formation_layout.h"
#include "figure/formation_legion.h"
#include "fork/attack.h"
#include "fork/defence.h"
#include "fork/simulate.h"
#include "fork/visit.h"
#include "game/state.h"
#include "graphics/graphics.h"
#include "graphics/screen.h"
#include "graphics/screenshot.h"
#include "graphics/window.h"
#include "input/mouse.h"
#include "map/figure.h"
#include "map/grid.h"
#include "map/terrain.h"
#include "widget/sidebar/common.h"
#include "window/advisors.h"
#include "window/city.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

// Tries what the player has for his groups abroad, through the mouse and the windows (FORK.md "11.6z p8")

#define PANEL_BUTTONS (176 + 156) // where military.c draws the formations, and below them the way home
#define PANEL_BOTTOM (176 + 257)
#define LONGEST 2500 // ticks for a change of place

static const int SHIELDS[4] = { FORMATION_COLUMN, FORMATION_DOUBLE_LINE_1, FORMATION_DOUBLE_LINE_2, FORMATION_MOP_UP };
static const int OTHERS[5] = { FORMATION_SINGLE_LINE_1, FORMATION_SINGLE_LINE_2, FORMATION_DOUBLE_LINE_1, FORMATION_DOUBLE_LINE_2, FORMATION_MOP_UP };
static const int SHIELDS_AT[4][2] = { {33, 50}, {33, 0}, {83, 0}, {83, 50} };
static const int OTHERS_AT[5][2] = { {33, 0}, {83, 0}, {8, 50}, {58, 50}, {108, 50} };

static int is_shield(const formation *m)
{
    return fork_attack_formations_of(m) < 5;
}

static int layout_of(const formation *m, int button)
{
    return is_shield(m) ? SHIELDS[button] : OTHERS[button];
}

static void picture(const char *what, int tile)
{
    if (tile) {
        city_view_go_to_grid_offset(tile);
    }
    mouse_set_position(300, 300);
    window_draw(1);
    window_draw(1);
    graphics_save_screenshot(SCREENSHOT_DISPLAY);
    printf("{\"picture\":\"%s\"}\n", what);
    fflush(stdout);
    sleep(1); // the file's name is the time
}

static int man_of(int id)
{
    const formation *m = formation_get(id);
    for (int i = 0; m->in_use && i < MAX_FORMATION_FIGURES; i++) {
        const figure *f = figure_get(m->figures[i]);
        if (m->figures[i] && !figure_is_dead(f) && !f->is_ghost && fork_attack_group_at(f->grid_offset) == id) {
            return f->grid_offset;
        }
    }
    return 0;
}

static int men_of(int id)
{
    return formation_get(id)->in_use ? formation_legion_count_alive_soldiers(id) : 0;
}

// men who aren't where a legion's would be: soldier.c, FIGURE_ACTION_84_SOLDIER_AT_STANDARD
static int out_of_place(int id)
{
    const formation *m = formation_get(id);
    int wrong = 0;
    for (int i = 0; i < MAX_FORMATION_FIGURES; i++) {
        const figure *f = figure_get(m->figures[i]);
        int tile = map_grid_offset(m->standard_x + formation_layout_position_x(m->layout, i), m->standard_y + formation_layout_position_y(m->layout, i));
        wrong += m->figures[i] && !figure_is_dead(f) && !map_terrain_is(tile, TERRAIN_NOT_CLEAR) && (f->x != m->standard_x + formation_layout_position_x(m->layout, i) ||
            f->y != m->standard_y + formation_layout_position_y(m->layout, i));
    }
    return wrong;
}

static int wait_until_formed(int id)
{
    int ticks = 0;
    do {
        fork_background_tick();
    } while (++ticks < LONGEST && (out_of_place(id) || !formation_get(id)->is_halted));
    return out_of_place(id);
}

static int select_group(int id)
{
    window_city_show();
    fork_attackcheck_click(man_of(id), 0);
    return (int) formation_get_selected() == id && window_is(WINDOW_CITY_MILITARY);
}

static void press_formation(const formation *m, int button)
{
    const int *at = is_shield(m) ? SHIELDS_AT[button] : OTHERS_AT[button];
    fork_attackcheck_press(sidebar_common_get_x_offset_expanded() + at[0] + 20, PANEL_BUTTONS + at[1] + 20);
}

static void say(const formation *m, const char *what, int ok, int value)
{
    char text[200];
    snprintf(text, sizeof(text), "%s: %s", !is_shield(m) ? fork_attack_fights_as(m) == FIGURE_FORT_MOUNTED ? "horsemen" : "archers" : "legionaries", what);
    fork_attackcheck_check(text, ok, value);
}

static void try_group(int id, int tile)
{
    formation *m = formation_get(id);
    int wrong;
    say(m, "a click on a man selects the group", select_group(id), 0);
    game_state_toggle_paused();
    fork_attackcheck_click(tile, 0);
    int x = 0, y = 0, ordered = fork_attack_get_order(id, &x, &y);
    say(m, "an order while paused goes to the tile", ordered && game_state_is_paused() && map_grid_offset(x, y) == tile, ordered);
    game_state_toggle_paused();
    fork_background_tick();
    say(m, "the standard is there and is clicked", fork_attack_standard(tile, 0) && (fork_attack_group_at(tile) == id || map_has_figure_at(tile)), 0);
    wrong = wait_until_formed(id);
    say(m, "they stand as a legion would (men out of place)", !wrong, wrong);
    int count = is_shield(m) ? 4 : 5;
    for (int button = 0; button < count - 1; button++) {
        select_group(id);
        press_formation(m, button);
        say(m, "the button gives its formation", m->layout == layout_of(m, button), m->layout);
        wrong = wait_until_formed(id);
    say(m, "they stand in it (men out of place)", !wrong, wrong);
        if (m->layout == FORMATION_COLUMN || m->layout == FORMATION_DOUBLE_LINE_1) {
            select_group(id);
            picture(m->layout == FORMATION_COLUMN ? "in column" : "in line", tile);
        }
    }
    // the right-click window, whose place depends on its height: down the middle of a button until it answers
    int before = m->layout, shown;
    window_city_show();
    fork_attackcheck_click(man_of(id), 1);
    shown = window_is(WINDOW_BUILDING_INFO);
    picture("right-click", 0);
    for (int by = 60; shown && by < screen_height() - 60 && m->layout == before; by += 40) { // the window's place depends on the click
        for (int bx = 40; bx < sidebar_common_get_x_offset_expanded() && m->layout == before && window_is(WINDOW_BUILDING_INFO); bx += 60) {
            fork_attackcheck_press(bx, by);
        }
    }
    say(m, "a right click opens the window and its button works", shown && m->layout != before, m->layout);
    window_city_show();
    wait_until_formed(id);
}

static int nearest_legion(int id, int *distance)
{
    const formation *m = formation_get(id);
    int target = figure_combat_get_target_for_enemy(m->x_home, m->y_home);
    *distance = target ? calc_maximum_distance(m->x_home, m->y_home, figure_get(target)->x, figure_get(target)->y) : 0;
    return target;
}

static void try_mop_up(int id)
{
    formation *m = formation_get(id);
    int wrong, before, after, line = m->layout, target = nearest_legion(id, &before);
    select_group(id);
    press_formation(m, is_shield(m) ? 3 : 4);
    say(m, "mop up is ordered", m->layout == FORMATION_MOP_UP, m->layout);
    int hunting = 0;
    for (int i = 0; i < 100 && target; i++) {
        fork_background_tick();
    }
    for (int i = 0; i < MAX_FORMATION_FIGURES; i++) {
        int state = figure_get(m->figures[i])->action_state;
        hunting += m->figures[i] && (state == FIGURE_ACTION_154_ENEMY_FIGHTING || state == FIGURE_ACTION_150_ATTACK);
    }
    nearest_legion(id, &after);
    printf("{\"mop_up\":{\"enemy\":%d,\"distance\":[%d,%d],\"hunting\":%d}}\n", target, before, after, hunting);
    say(m, target ? "each man goes for the enemy" : "nobody is left: back to the line", target ? hunting >= men_of(id) - 1 : m->layout == line, hunting);
    formation_legion_change_layout(m, line);
    wrong = wait_until_formed(id);
    say(m, "back in line (men out of place)", !wrong, wrong);
}

static void try_lists(const int *ids, int count)
{
    fork_attackcheck_check("the lists have his groups and no legion", formation_get_num_legions() == count, formation_get_num_legions());
    int seen = 0;
    select_group(ids[0]);
    for (int i = 0; i < count; i++) {
        fork_attackcheck_press(sidebar_common_get_x_offset_expanded() + 136, 176 + 20);
        for (int j = 0; j < count; j++) {
            seen |= ((int) formation_get_selected() == ids[j]) << j;
        }
    }
    fork_attackcheck_check("the arrow goes through all of them", seen == (1 << count) - 1, seen);
    window_city_show();
    window_advisors_show_advisor(ADVISOR_MILITARY);
    picture("the advisor", 0);
    window_city_show();
}

static void try_home(int id, int other)
{
    formation *m = formation_get(id);
    int men = men_of(id), others = men_of(other), x, y, ticks = 0, had_x = m->standard_x, had_y = m->standard_y;
    select_group(id);
    fork_attackcheck_press(sidebar_common_get_x_offset_expanded() + 66 + 15, PANEL_BOTTOM + 15);
    say(m, "back to fort", fork_attack_leaves(m) && m->is_at_fort && !fork_attack_get_order(id, &x, &y), men);
    for (int i = 0; i < 60; i++) {
        fork_background_tick();
    }
    fork_attackcheck_press(sidebar_common_get_x_offset_expanded() + 66 + 15, PANEL_BOTTOM + 15);
    say(m, "the same button turns them back to their place", !fork_attack_leaves(m) && fork_attack_get_order(id, &x, &y) && x == had_x && y == had_y &&
        !wait_until_formed(id), out_of_place(id));
    select_group(id);
    fork_attackcheck_press(sidebar_common_get_x_offset_expanded() + 66 + 15, PANEL_BOTTOM + 15);
    while (men_of(id) && ticks++ < 4 * LONGEST) {
        fork_background_tick();
    }
    printf("{\"home\":{\"men\":%d,\"ticks\":%d,\"id\":%d,\"other\":%d,\"selected\":%d,\"window\":%d,\"had\":[%d,%d],\"standard\":[%d,%d]}}\n", men, ticks, id, other,
        formation_get_selected(), window_get_id(), had_x, had_y, m->standard_x, m->standard_y);
    fork_attackcheck_check("they are over the edge, the others where they were", !men_of(id) && men_of(other) == others && fork_attack_get_order(other, &x, &y), men_of(other));
    for (int i = 0; i < 60; i++) {
        fork_background_tick();
    }
    fork_attackcheck_check("a group that is gone is not selected", !formation_get_selected() && window_is(WINDOW_CITY), formation_get_selected());
}

void fork_controlcheck_field(const int *ids, int count, int tile, int legion)
{
    int places[MAX_FORMATION_FIGURES] = { 0 };
    for (int i = count - 1; i >= 0; i--) {
        try_group(ids[i], i ? map_grid_offset(map_grid_offset_to_x(tile), map_grid_offset_to_y(tile)) : tile);
        try_mop_up(ids[i]);
        if (i) { // out of the way of the next
            fork_attack_order(ids[i], formation_get(ids[i])->x_home + 7, formation_get(ids[i])->y_home + 7);
            wait_until_formed(ids[i]);
        }
    }
    const formation *m = formation_get(ids[0]), *home = formation_get(legion);
    int layout = m->layout, same = 0;
    for (int i = 0; i < MAX_FORMATION_FIGURES; i++) {
        places[i] = figure_get(m->figures[i])->grid_offset;
    }
    try_lists(ids, count);
    try_home(ids[count - 1], ids[0]);
    fork_attack_order(ids[0], m->x_home - 8, m->y_home - 8);
    wait_until_formed(ids[0]);
    // now a legion in the same place
    fork_attack_set_player_commands(0);
    map_tile to = { map_grid_offset_to_x(tile), map_grid_offset_to_y(tile), tile };
    formation_legion_change_layout(formation_get(legion), layout);
    formation_legion_move_to(formation_get(legion), &to);
    wait_until_formed(legion);
    fork_attack_set_player_commands(1);
    for (int i = 0; i < MAX_FORMATION_FIGURES; i++) {
        for (int j = 0; j < MAX_FORMATION_FIGURES; j++) {
            same += home->figures[j] && figure_get(home->figures[j])->grid_offset == places[i];
        }
    }
    fork_attackcheck_check("a legion in the same place stands on the same tiles (of 16)", same == 16, same);
}

void fork_controlcheck_visit(const char *his_save)
{
    fork_visit_group groups[3] = { { FORK_ATTACK_LEGIONARY, 16, 1, 80 }, { FORK_ATTACK_MOUNTED, 16, 1, 60 }, { FORK_ATTACK_ARCHER, 16, 1, 60 } };
    config_set(CONFIG_UI_SHOW_MILITARY_SIDEBAR, 1);
    fork_attackcheck_check("the soldiers came", fork_visit_go_groups(his_save, groups, 3) == 48, fork_visit_soldiers());
    fork_defence_set_active(0); // his legions stay at home
    formation_calculate_figures();
    city_god_spirit_of_mars_mark_used();
    int ids[3] = { 0 }, count = 0, tile = 0;
    for (int i = 1; i < formation_count(); i++) {
        if (fork_attack_may_select(i) && count < 3) {
            ids[count++] = i;
        }
    }
    for (int i = 0; i < 900; i++) {
        fork_background_tick();
        for (int j = 0; j < count; j++) {
            const formation *m = formation_get(ids[j]);
            int x, y;
            if (!fork_attack_get_order(ids[j], &x, &y) && man_of(ids[j])) { // they come one after the other and would go for the city
                fork_attack_order(ids[j], m->x_home, m->y_home);
            }
        }
    }
    const formation *m = formation_get(ids[0]);
    for (int search = 0; search < 6 * 100 && !tile; search++) { // open ground, with as much room as there is
        int room = 9 - search / 100, distance = 6 + search % 100;
        for (int offset = 0; offset < GRID_SIZE * GRID_SIZE && !tile; offset++) {
            int x = map_grid_offset_to_x(offset), y = map_grid_offset_to_y(offset), open = map_grid_is_inside(x, y, 1);
            if (!open || calc_maximum_distance(x, y, m->x_home, m->y_home) != distance) {
                continue;
            }
            for (int dy = -room; dy <= room && open; dy++) {
                for (int dx = -room; dx <= room && open; dx++) {
                    open = map_grid_is_inside(x + dx, y + dy, 1) && !map_terrain_is(map_grid_offset(x + dx, y + dy), TERRAIN_NOT_CLEAR);
                }
            }
            tile = open ? offset : 0;
        }
    }
    fork_attackcheck_check("there is open ground", tile != 0, tile);
    printf("{\"tile\":[%d,%d],\"group\":[%d,%d]}\n", map_grid_offset_to_x(tile), map_grid_offset_to_y(tile), m->x_home, m->y_home);
    if (!tile) {
        return;
    }
    for (int i = 0; i < 3; i++) {
        try_group(ids[i], tile);
        try_mop_up(ids[i]);
        if (i == 1) { // the last one stays, the first two make room
            fork_attack_order(ids[1], formation_get(ids[0])->x_home, formation_get(ids[0])->y_home + 6);
        } else if (!i) {
            fork_attack_order(ids[0], map_grid_offset_to_x(tile) - 6, map_grid_offset_to_y(tile) - 5);
        }
        wait_until_formed(ids[i]);
    }
    try_lists(ids, 3);
    picture("three groups in his city", tile);
    fork_foreigncheck("the opponent's city");
    try_home(ids[1], ids[0]);
    int morale = formation_get(ids[0])->morale;
    printf("{\"visit_home\":%d,\"morale\":%d}\n", fork_visit_home(), morale);
}
