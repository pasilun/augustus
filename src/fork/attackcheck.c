#include "fork/screencheck.h"

#include "city/view.h"
#include "city/warning.h"
#include "core/calc.h"
#include "core/dir.h"
#include "figure/figure.h"
#include "figure/formation.h"
#include "figure/formation_legion.h"
#include "fork/attack.h"
#include "fork/defence.h"
#include "fork/simulate.h"
#include "fork/visit.h"
#include "game/file.h"
#include "graphics/screenshot.h"
#include "graphics/window.h"
#include "map/grid.h"
#include "map/terrain.h"
#include "scenario/invasion.h"
#include "widget/city/city.h"
#include "window/city.h"
#include "building/building.h"
#include "city/figures.h"
#include "city/finance.h"
#include "city/population.h"
#include "city/ratings.h"
#include "core/file.h"
#include "core/random.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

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

static double seconds(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec / 1e9;
}

static int count_buildings(int ruins)
{
    int count = 0;
    for (int i = 1; i < building_count(); i++) {
        const building *b = building_get(i);
        count += b->state == BUILDING_STATE_IN_USE && (b->type == BUILDING_BURNING_RUIN) == ruins;
    }
    return count;
}

static int log_lines(void)
{
    FILE *fp = fopen("fork_play.jsonl", "r");
    int lines = 0;
    for (int c; fp && (c = fgetc(fp)) != EOF;) {
        lines += c == '\n';
    }
    if (fp) {
        fclose(fp);
    }
    return lines;
}

// a soldier's group next to the first fort that takes an order; returns the formation
static int order_to_fort(void)
{
    for (int i = formation_count() - 1; i > 0; i--) {
        if (!fork_attack_may_select(i)) {
            continue;
        }
        for (int j = 1; j < formation_count(); j++) {
            const formation *fort = formation_get(j);
            if (fort->in_use && fort->is_legion && fork_attack_order(i, fort->x_home + 3, fort->y_home + 3)) {
                return i;
            }
        }
    }
    return 0;
}

// FORK_ATTACKCHECK_HIS=<save>: visits to his city (11.6z c), one step a frame so that a picture can be drawn
static void check_visits(const char *his_save, int frame)
{
    static int visit, asked, own_people, own_buildings, his_people, his_buildings, his_soldiers, log_before;
    static int visits_done;
    if (frame == 6) {
        own_people = city_population();
        check("a save that isn't there leaves him in his own city", !fork_visit_go("nothing.svx", 48) &&
            !fork_visit_active() && city_population() == own_people, city_population());
    }
    if (frame < 7 || visits_done) {
        return;
    }
    int step = (frame - 7) % 8;
    if (step == 0) {
        visit++;
        asked = visit == 2 ? 100 : 48;
        own_people = city_population();
        own_buildings = count_buildings(0);
        if (visit == 1) {
            game_file_write_saved_game("before.svx");
        }
        log_before = log_lines();
        double start = seconds();
        int came = fork_visit_go(visit == 1 ? his_save : 0, asked);
        printf("{\"visit\":%d,\"go_seconds\":%.3f}\n", visit, seconds() - start);
        check("the asked number of soldiers came", came == asked && fork_visit_soldiers() == asked, came);
        check("the player commands them", fork_attack_player_commands(), 1);
        if (visit > 1) {
            check("his city has the people it was left with", city_population() == his_people, city_population());
            check("his city has the buildings it was left with", count_buildings(0) == his_buildings,
                count_buildings(0));
            check("his city has the soldiers it was left with", city_figures_soldiers() == his_soldiers,
                city_figures_soldiers());
        }
    } else if (step < 4 && visit == 1) { // a mouse in the corner scrolls the map
        for (int i = 1; i < formation_count(); i++) {
            if (fork_attack_may_select(i)) {
                city_view_go_to_grid_offset(tile_of(i));
            }
        }
    } else if (step == 4 && visit == 1) {
        graphics_save_screenshot(SCREENSHOT_DISPLAY);
    } else if (step == 5) {
        int people = city_population(), buildings = count_buildings(0), defenders = city_figures_soldiers();
        for (int i = 0; i < 100; i++) {
            fork_background_tick();
        }
        int group = order_to_fort();
        check("a group is ordered to a fort", group != 0, group);
        for (int month = 0; month < (visit <= 2 ? 3 : 1); month++) {
            fork_background_run_month(0);
        }
        check("no save is written in his city", !game_file_quicksave() && !game_file_make_yearly_autosave() &&
            !game_file_write_saved_game("player.svx") && !file_exists("player.svx", 0), 0);
        printf("{\"visit\":%d,\"people\":[%d,%d],\"buildings\":[%d,%d],\"defenders\":[%d,%d],"
            "\"attackers\":[%d,%d],\"burning\":%d}\n", visit, people, city_population(), buildings,
            count_buildings(0), defenders, city_figures_soldiers(), asked, fork_visit_soldiers(), count_buildings(1));
    } else if (step == 6) {
        if (!fork_visit_active()) {
            check("the visit was over by itself", 1, visit);
            return;
        }
        his_people = city_population();
        his_buildings = count_buildings(0);
        his_soldiers = city_figures_soldiers();
        int standing = 0;
        for (unsigned int i = 1; i < figure_count(); i++) {
            const figure *f = figure_get(i);
            standing += f->type == FIGURE_ENEMY_CAESAR_LEGIONARY && !figure_is_dead(f);
        }
        double start = seconds();
        int home = fork_visit_home();
        printf("{\"visit\":%d,\"home_seconds\":%.3f}\n", visit, seconds() - start);
        check("as many came home as were standing", home == standing, home);
        check("the player is in his own city", !fork_visit_active() && !fork_attack_player_commands() &&
            city_population() == own_people && count_buildings(0) == own_buildings, city_population());
        check("the play log got no line on the visit (value: lines)", log_lines() == log_before,
            log_lines() - log_before);
        if (visit == 1) {
            game_file_write_saved_game("after.svx");
            game_file_load_saved_game("before.svx");
            game_file_write_saved_game("control.svx"); // what a plain save, load and save changes
        }
        if (visit == 5) {
            visits_done = 1;
            own_people = city_population();
            // the end by itself: every soldier falls
            fork_visit_go(0, 5);
            for (unsigned int i = 1; i < figure_count(); i++) {
                figure *f = figure_get(i);
                if (f->type == FIGURE_ENEMY_CAESAR_LEGIONARY) {
                    f->action_state = FIGURE_ACTION_149_CORPSE;
                }
            }
            fork_visit_on_frame();
            check("with no soldiers left he is home by himself", !fork_visit_active() &&
                city_population() == own_people, city_population());
            printf("{\"done\":true,\"failures\":%d}\n", failures);
            fflush(stdout);
            exit(failures != 0);
        }
    }
}

// FORK_ATTACKCHECK_PLAY=<months>: comes home from a visit, or only saves and loads (no FORK_ATTACKCHECK_HIS), saves as
// home.svx and plays on in the same process; the lines and saves of the two must be the same
static void check_playing_on(const char *his_save, int months)
{
    if (his_save && *his_save) {
        check("the soldiers came", fork_visit_go(his_save, 48) == 48, fork_visit_soldiers());
        for (int i = 0; i < 100; i++) {
            fork_background_tick();
        }
        check("a group is ordered to a fort", order_to_fort() != 0, 0);
        for (int month = 0; month < 3; month++) {
            fork_background_run_month(0);
        }
        int home = fork_visit_home();
        check("home again", home >= 0, home);
    } else {
        game_file_write_saved_game("control.svx");
        game_file_load_saved_game("control.svx");
        window_city_show();
    }
    game_file_write_saved_game("home.svx");
    // random numbers that are not part of a save, and of which a visit has used some: the C library's and the pool
    random_fix_stdlib_seed(1);
    random_generate_pool();
    for (int month = 1; month <= months; month++) {
        fork_background_run_month(0);
        printf("{\"month\":%d,\"people\":%d,\"treasury\":%d,\"buildings\":%d,\"ruins\":%d,\"soldiers\":%d,"
            "\"culture\":%d,\"prosperity\":%d,\"peace\":%d,\"favor\":%d,\"figures\":%d,\"random\":%u}\n", month,
            city_population(), city_finance_treasury(), count_buildings(0), count_buildings(1),
            city_figures_soldiers(), city_rating_culture(), city_rating_prosperity(), city_rating_peace(),
            city_rating_favor(), figure_count(), (unsigned int) random_short());
    }
    game_file_write_saved_game("played.svx");
    printf("{\"done\":true,\"failures\":%d}\n", failures);
    fflush(stdout);
    exit(failures != 0);
}

static void print_battle(const char *when)
{
    printf("{\"when\":\"%s\",\"people\":%d,\"buildings\":%d,\"attackers\":%d,\"defenders\":%d,\"legions\":[", when,
        city_population(), count_buildings(0), fork_visit_soldiers(), city_figures_soldiers());
    int first = 1;
    for (int i = 1; i < formation_count(); i++) {
        const formation *m = formation_get(i);
        if (!m->in_use || !m->is_legion) {
            continue;
        }
        int nearest = 999, fighting = 0;
        for (int j = 1; j < formation_count(); j++) {
            const formation *a = formation_get(j);
            if (a->in_use && a->figure_type == FIGURE_ENEMY_CAESAR_LEGIONARY && a->num_figures > 0) {
                int distance = calc_maximum_distance(m->x_home, m->y_home, a->x_home, a->y_home);
                nearest = distance < nearest ? distance : nearest;
            }
        }
        for (int j = 0; j < MAX_FORMATION_FIGURES; j++) {
            fighting += m->figures[j] && figure_get(m->figures[j])->action_state == FIGURE_ACTION_150_ATTACK;
        }
        printf("%s{\"type\":%d,\"men\":%d,\"at_fort\":%d,\"morale\":%d,\"nearest\":%d,\"fighting\":%d}",
            first ? "" : ",", m->figure_type, m->num_figures, m->is_at_fort, m->morale, nearest, fighting);
        first = 0;
    }
    printf("]}\n");
}

// every group to the city's middle, or to the fort with soldiers nearest to it
static void order_all(int to_fort)
{
    int count = 0, x = 0, y = 0;
    for (int i = 1; i < building_count(); i++) {
        const building *b = building_get(i);
        if (b->state == BUILDING_STATE_IN_USE && b->house_size && b->house_population) {
            x += b->x;
            y += b->y;
            count++;
        }
    }
    x /= count ? count : 1;
    y /= count ? count : 1;
    for (int i = 1; i < formation_count(); i++) {
        const formation *m = formation_get(i);
        if (!m->in_use || m->figure_type != FIGURE_ENEMY_CAESAR_LEGIONARY || m->num_figures <= 0) {
            continue;
        }
        int to_x = x, to_y = y, nearest = 999;
        for (int j = 1; to_fort && j < formation_count(); j++) {
            const formation *fort = formation_get(j);
            int distance = calc_maximum_distance(m->x_home, m->y_home, fort->x, fort->y);
            if (fort->in_use && fort->is_legion && fort->num_figures > 0 && distance < nearest) {
                nearest = distance;
                to_x = fort->x;
                to_y = fort->y;
            }
        }
        for (int radius = 0, done = 0; radius <= 12 && !done; radius += 3) { // room for them near it
            for (int k = 0; k < 9 && !done; k++) {
                done = fork_attack_order(i, to_x + (k % 3 - 1) * radius, to_y + (k / 3 - 1) * radius);
            }
        }
    }
}

// what if his forts were full and his men in good spirits?
static void fill_forts(void)
{
    for (int i = 1; i < formation_count(); i++) {
        formation *m = formation_get(i);
        if (!m->in_use || !m->is_legion || m->in_distant_battle) {
            continue;
        }
        for (int men = m->num_figures; men < MAX_FORMATION_FIGURES; men++) {
            figure *f = figure_create(m->figure_type, m->x, m->y, DIR_0_TOP);
            f->formation_id = i;
            f->formation_at_rest = 1;
            f->action_state = FIGURE_ACTION_81_SOLDIER_GOING_TO_FORT;
        }
        m->morale = 85;
        m->months_low_morale = m->months_very_low_morale = 0;
    }
    formation_calculate_figures();
}

// FORK_ATTACKCHECK_BATTLE=<soldiers>,<route>,<led>,<full forts>: three months in his city; route 0 is the middle for a month and
// then the nearest fort, route 1 the nearest fort first and the middle in the second month
static void check_battle(const char *his_save, const char *battle)
{
    int soldiers = 48, route = 0, led = 1, full = 0;
    sscanf(battle, "%d,%d,%d,%d", &soldiers, &route, &led, &full);
    fork_defence_set_active(led);
    check("the soldiers came", fork_visit_go(his_save, soldiers) == soldiers, fork_visit_soldiers());
    if (full) {
        fill_forts();
        fork_background_tick();
    }
    print_battle("start");
    for (int tick = 0; tick < 3 * 800 && fork_visit_soldiers(); tick++) {
        if (tick >= 100 && tick % 200 == 100) {
            order_all((tick / 800 == 1) != (route == 1) || tick / 800 == 2);
        }
        fork_background_tick();
        if (tick % 400 == 399) {
            char when[20];
            snprintf(when, sizeof(when), "month %.1f", (tick + 1) / 800.0);
            print_battle(when);
        }
    }
    print_battle("end");
    // the player's orders to his legions
    int moved = 0;
    for (int i = 1; i < formation_count(); i++) {
        formation *m = formation_get(i);
        if (m->in_use && m->is_legion && m->num_figures > 0 && fork_attack_player_commands()) {
            int x = m->standard_x, y = m->standard_y, layout = m->layout, home = m->is_at_fort;
            map_tile tile = { m->x_home + 2, m->y_home, map_grid_offset(m->x_home + 2, m->y_home) };
            formation_legion_move_to(m, &tile);
            formation_legion_change_layout(m, layout ? 0 : 1);
            formation_legion_return_home(m);
            moved += x != m->standard_x || y != m->standard_y || layout != m->layout || home != m->is_at_fort;
        }
    }
    check("the player can't order his legions", !moved, moved);
    printf("{\"done\":true,\"failures\":%d}\n", failures);
    fflush(stdout);
    exit(failures != 0);
}

void fork_attackcheck_on_frame(void)
{
    static int frame;
    const char *save = getenv("FORK_ATTACKCHECK");
    if (!save || !*save) {
        return;
    }
    const char *his_save = getenv("FORK_ATTACKCHECK_HIS");
    const char *months = getenv("FORK_ATTACKCHECK_PLAY");
    frame++;
    if (months && *months && frame > 5) {
        check_playing_on(his_save, atoi(months));
        return;
    }
    const char *battle = getenv("FORK_ATTACKCHECK_BATTLE");
    if (his_save && *his_save && battle && *battle && frame > 5) {
        check_battle(his_save, battle);
        return;
    }
    if (his_save && *his_save && frame > 5) {
        check_visits(his_save, frame);
        return;
    }
    if (frame == 5) {
        fork_background_setup(); // no autosaves
        if (game_file_load_saved_game(dir_get_file_at_location(save, PATH_LOCATION_SAVEGAME)) != FILE_LOAD_SUCCESS) {
            check("load the save", 0, 0);
            exit(1);
        }
        window_city_show();
        if ((his_save && *his_save) || (months && *months)) {
            return;
        }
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
