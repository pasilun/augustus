#include "fork/screencheck.h"

#include "city/view.h"
#include "city/warning.h"
#include "core/calc.h"
#include "core/dir.h"
#include "figure/figure.h"
#include "figure/formation.h"
#include "figure/formation_legion.h"
#include "fork/attack.h"
#include "fork/simulate.h"
#include "game/file.h"
#include "graphics/screenshot.h"
#include "graphics/window.h"
#include "map/grid.h"
#include "map/terrain.h"
#include "scenario/invasion.h"
#include "widget/city/city.h"
#include "window/city.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

static void check(const char *what, int ok, int value)
{
    printf("{\"check\":\"%s\",\"ok\":%d,\"value\":%d}\n", what, ok, value);
    fflush(stdout);
    failures += !ok;
}

// a click with the mouse where the tile is on the screen, through the city's own input functions
static int click(int grid_offset, int right)
{
    int x0, y0, width, height;
    city_view_go_to_grid_offset(grid_offset);
    city_view_get_viewport(&x0, &y0, &width, &height);
    for (int y = y0 + 60; y < y0 + height - 60; y += 5) {
        for (int x = x0 + 60; x < x0 + width - 60; x += 5) {
            view_tile view;
            if (!city_view_pixels_to_view_tile(x, y, &view) || city_view_tile_to_grid_offset(&view) != grid_offset) {
                continue;
            }
            mouse m;
            hotkeys h;
            memset(&m, 0, sizeof(m));
            memset(&h, 0, sizeof(h));
            m.x = x;
            m.y = y;
            m.is_inside_window = m.window_has_focus = 1;
            m.left.went_down = m.left.is_down = !right;
            m.right.went_up = right;
            if (formation_get_selected()) {
                widget_city_handle_input_military(&m, &h, formation_get_selected());
            } else {
                widget_city_handle_input(&m, &h);
            }
            return 1;
        }
    }
    return 0;
}

static int tile_of(int formation_id)
{
    const formation *m = formation_get(formation_id);
    for (int i = 0; i < MAX_FORMATION_FIGURES; i++) {
        const figure *f = figure_get(m->figures[i]);
        if (m->figures[i] && f->state == FIGURE_STATE_ALIVE && !figure_is_dead(f)) {
            return f->grid_offset;
        }
    }
    return 0;
}

static void check_clicks(void)
{
    int group = 0, legion = 0;
    for (int i = 1; i < formation_count(); i++) {
        const formation *m = formation_get(i);
        if (m->in_use && m->is_legion && !legion && !m->in_distant_battle && tile_of(i)) {
            legion = i;
        } else if (m->in_use && m->figure_type == FIGURE_ENEMY_CAESAR_LEGIONARY && tile_of(i)) {
            group = i; // the last: the spirit of Mars strikes the first
        }
    }
    check("a group and a legion are on the map", group && legion, group);
    if (!group || !legion) {
        return;
    }
    group = fork_attack_group_at(tile_of(group)); // at the map's edge groups stand on the same tile
    fork_attack_set_player_commands(0);
    click(tile_of(group), 0);
    check("switch off: a click on the group selects nothing", !formation_get_selected(), formation_get_selected());
    click(tile_of(legion), 0);
    check("switch off: a click on a legion selects it", (int) formation_get_selected() == legion,
        formation_get_selected());
    window_city_show();
    fork_attack_set_player_commands(1);
    int clicked = click(tile_of(legion), 0);
    check("a click on a legion selects nothing", clicked && !formation_get_selected(), formation_get_selected());
    window_city_military_show(legion); // as the fort, the advisor's menu and the hotkey do
    check("a legion can't be selected from a window", !formation_get_selected(), formation_get_selected());
    int standard = formation_get(legion)->standard_x, at_fort = formation_get(legion)->is_at_fort;
    map_tile elsewhere = { 60, 60, map_grid_offset(60, 60) };
    formation_legion_move_to(formation_get(legion), &elsewhere);
    formation_legion_return_home_all();
    check("a legion takes no order", formation_get(legion)->standard_x == standard &&
        formation_get(legion)->is_at_fort == at_fort, legion);
    click(tile_of(group), 0);
    check("a click on the group selects it", (int) formation_get_selected() == group &&
        window_is(WINDOW_CITY_MILITARY), formation_get_selected());
    click(tile_of(group), 1);
    check("a right click leaves", !formation_get_selected() && window_is(WINDOW_CITY), formation_get_selected());
    click(tile_of(group), 0);
    int x, y, water = 0;
    for (int offset = 0; offset < GRID_SIZE * GRID_SIZE && !water; offset++) {
        x = map_grid_offset_to_x(offset);
        y = map_grid_offset_to_y(offset);
        if (map_grid_is_inside(x, y, 1) && map_terrain_is(offset, TERRAIN_WATER) && !fork_attack_order(group, x, y)) {
            water = offset;
        }
    }
    fork_attack_clear_order(group);
    city_warning_clear_all();
    clicked = water && click(water, 0);
    check("a refused order warns and keeps the group", clicked && city_has_warnings() &&
        (int) formation_get_selected() == group && !fork_attack_get_order(group, &x, &y), water);
    const formation *m = formation_get(group);
    int target = 0;
    for (int distance = 20; distance < 40 && !target; distance++) {
        for (int offset = 0; offset < GRID_SIZE * GRID_SIZE && !target; offset++) {
            x = map_grid_offset_to_x(offset);
            y = map_grid_offset_to_y(offset);
            if (map_grid_is_inside(x, y, 8) && calc_maximum_distance(x, y, m->x_home, m->y_home) == distance &&
                !map_terrain_is(offset, TERRAIN_NOT_CLEAR) && fork_attack_order(group, x, y)) {
                target = offset;
            }
        }
    }
    fork_attack_clear_order(group);
    int from_x = m->x_home, from_y = m->y_home;
    clicked = target && click(target, 0);
    check("a click on the map gives the order", clicked && fork_attack_get_order(group, &x, &y) &&
        !formation_get_selected(), target);
    fork_background_run_month(0);
    fork_background_run_month(0);
    check("the group walked to the place (value: tiles left)", m->num_figures > 0 &&
        calc_maximum_distance(m->x_home, m->y_home, x, y) <= 4,
        calc_maximum_distance(m->x_home, m->y_home, x, y));
    printf("{\"group\":%d,\"from\":[%d,%d],\"ordered\":[%d,%d],\"at\":[%d,%d],\"soldiers\":%d}\n", group, from_x,
        from_y, x, y, m->x_home, m->y_home, m->num_figures);
    window_city_show(); // closes any message
    click(tile_of(group), 0);
    check("selected again for the picture", (int) formation_get_selected() == group, formation_get_selected());
}

void fork_attackcheck_on_frame(void)
{
    static int frame;
    const char *save = getenv("FORK_ATTACKCHECK");
    if (!save || !*save) {
        return;
    }
    frame++;
    if (frame == 5) {
        fork_background_setup(); // no autosaves
        if (game_file_load_saved_game(dir_get_file_at_location(save, PATH_LOCATION_SAVEGAME)) != FILE_LOAD_SUCCESS) {
            check("load the save", 0, 0);
            exit(1);
        }
        window_city_show();
        scenario_invasion_start_from_action(INVASION_TYPE_CAESAR, 48, 0, FORMATION_ATTACK_BEST_BUILDINGS,
            ENEMY_11_CAESAR);
    } else if (frame == 10) {
        for (int i = 0; i < 100; i++) {
            fork_background_tick();
        }
        window_city_show();
        check_clicks();
    } else if (frame > 10 && frame < 15 && formation_get_selected()) {
        city_view_go_to_grid_offset(tile_of(formation_get_selected())); // a mouse in the corner scrolls the map
    } else if (frame == 15) {
        graphics_save_screenshot(SCREENSHOT_DISPLAY);
        printf("{\"done\":true,\"failures\":%d}\n", failures);
        fflush(stdout);
        exit(failures != 0);
    }
}
