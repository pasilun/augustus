#include "fork/screencheck.h"

#include "assets/assets.h"
#include "city/view.h"
#include "city/warning.h"
#include "core/calc.h"
#include "core/dir.h"
#include "figure/figure.h"
#include "figure/formation.h"
#include "figure/formation_legion.h"
#include "fork/absence.h"
#include "fork/attack.h"
#include "fork/battlemind.h"
#include "fork/battlebench.h"
#include "city/victory.h"
#include "fork/conquest.h"
#include "fork/conquest_state.h"
#include "fork/defence.h"
#include "fork/expedition.h"
#include "fork/expedition_state.h"
#include "fork/fork.h"
#include "fork/opponent.h"
#include "fork/opponent_state.h"
#include "fork/opponent_city.h"
#include "fork/opponent_ledger.h"
#include "fork/opponent_mind.h"
#include "fork/opponent_trade.h"
#include "fork/features.h"
#include "fork/raid.h"
#include "fork/react.h"
#include "fork/simulate.h"
#include "fork/spy.h"
#include "fork/visit.h"
#include "game/file.h"
#include "graphics/screenshot.h"
#include "graphics/window.h"
#include "map/grid.h"
#include "map/terrain.h"
#include "scenario/custom_messages.h"
#include "scenario/invasion.h"
#include "widget/city/city.h"
#include "window/city.h"
#include "building/building.h"
#include "building/warehouse.h"
#include "city/figures.h"
#include "city/military.h"
#include "game/state.h"
#include "game/time.h"
#include "city/data_private.h"
#include "city/finance.h"
#include "city/gods.h"
#include "city/population.h"
#include "city/ratings.h"
#include "core/file.h"
#include "core/encoding.h"
#include "core/random.h"
#include "building/construction.h"
#include "city/labor.h"
#include "city/message.h"
#include "core/image.h"
#include "empire/city.h"
#include "empire/empire.h"
#include "empire/object.h"
#include "empire/trade_prices.h"
#include "empire/trade_route.h"
#include "graphics/screen.h"
#include "input/mouse.h"
#include "window/advisors.h"
#include "window/building_info.h"
#include "window/empire.h"
#include "window/message_dialog.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static int failures;

static int go(const char *his_save, int soldiers) // half legionaries, half infantry
{
    int kinds[FORK_ATTACK_KINDS] = { 0 };
    kinds[FORK_ATTACK_INFANTRY] = soldiers / 2;
    kinds[FORK_ATTACK_LEGIONARY] = soldiers - soldiers / 2;
    return fork_visit_go(his_save, kinds);
}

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

int fork_attackcheck_click(int grid_offset, int right)
{
    return click(grid_offset, right);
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

static struct {
    int people;
    int buildings;
    int soldiers;
} his_left; // his city as the last visit left it

static int count_his_city(void)
{
    his_left.people = city_population();
    his_left.buildings = count_buildings(0);
    his_left.soldiers = city_figures_soldiers();
    return 0; // only read
}

// FORK_ATTACKCHECK_HIS=<save>: visits to his city (11.6z c), one step a frame so that a picture can be drawn
static void check_visits(const char *his_save, int frame)
{
    static int visit, asked, own_people, own_buildings, log_before;
    static int visits_done, own_month, his_month;
    if (frame == 6) {
        own_people = city_population();
        check("a save that isn't there leaves him in his own city", !go("nothing.svx", 48) &&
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
        own_month = game_time_total_months();
        int came = go(visit == 1 ? his_save : 0, asked);
        his_month = game_time_total_months();
        printf("{\"visit\":%d,\"go_seconds\":%.3f}\n", visit, seconds() - start);
        check("the asked number of soldiers came", came == asked && fork_visit_soldiers() == asked, came);
        check("the player commands them", fork_attack_player_commands(), 1);
        if (visit > 1) {
            check("his city has the people it was left with", city_population() == his_left.people, city_population());
            check("his city has the buildings it was left with", count_buildings(0) == his_left.buildings,
                count_buildings(0));
            check("his city has the soldiers it was left with", city_figures_soldiers() == his_left.soldiers,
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
            check("his city's file opens to be counted", fork_visit_quietly(0, count_his_city) == 0, visit);
            return;
        }
        count_his_city();
        int standing = 0;
        for (unsigned int i = 1; i < figure_count(); i++) {
            const figure *f = figure_get(i);
            standing += f->type == FIGURE_ENEMY_CAESAR_LEGIONARY && !figure_is_dead(f);
        }
        int away = game_time_total_months() - his_month;
        double start = seconds();
        int home = fork_visit_home();
        printf("{\"visit\":%d,\"home_seconds\":%.3f}\n", visit, seconds() - start);
        check("as many came home as were standing", home == standing, home);
        check("the player is in his own city", !fork_visit_active() && !fork_attack_player_commands() &&
            game_time_total_months() == own_month + away, city_population());
        printf("{\"months_away\":%d,\"own_people\":[%d,%d],\"own_buildings\":[%d,%d]}\n", away, own_people, city_population(),
            own_buildings, count_buildings(0));
        // one line a month, and one if he opened a letter
        check("the play log got the months at home (value: lines)", log_lines() - log_before >= away, log_lines() - log_before);
        if (visit == 1) {
            game_file_write_saved_game("after.svx");
            game_file_load_saved_game("before.svx");
            game_file_write_saved_game("control.svx"); // what a plain save, load and save changes
        }
        if (visit >= 5) { // a fifth that ended by itself doesn't come here
            visits_done = 1;
            own_people = city_population();
            // the end by itself: every soldier falls
            go(0, 5);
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
        check("the soldiers came", go(his_save, 48) == 48, fork_visit_soldiers());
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
        int in_the_way = 20; // they attack who stands in their way
        for (int j = 1; j < formation_count(); j++) {
            const formation *legion = formation_get(j);
            int distance = calc_maximum_distance(m->x_home, m->y_home, legion->x_home, legion->y_home);
            if (legion->in_use && legion->is_legion && legion->num_figures > 0 && !legion->in_distant_battle &&
                !legion->is_at_fort && distance < in_the_way) {
                in_the_way = distance;
                to_x = legion->x_home;
                to_y = legion->y_home;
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
        if (!m->in_use || !m->is_legion) {
            continue;
        }
        if (m->in_distant_battle) { // home from Caesar's battle, all of them new
            for (int n = 0; n < MAX_FORMATION_FIGURES; n++) {
                if (m->figures[n]) {
                    figure_delete(figure_get(m->figures[n]));
                }
            }
            m->num_figures = 0;
            m->in_distant_battle = 0;
        }
        m->is_at_fort = 1;
        m->empire_service = m->cursed_by_mars = 0;
        m->has_military_training = 1;
        for (int men = m->num_figures; men < MAX_FORMATION_FIGURES; men++) {
            figure *f = figure_create(m->figure_type, m->x, m->y, DIR_0_TOP);
            f->formation_id = i;
            f->formation_at_rest = 1;
            f->action_state = FIGURE_ACTION_81_SOLDIER_GOING_TO_FORT;
        }
        m->months_low_morale = m->months_very_low_morale = 0;
        formation_change_morale(m, 100); // the most a trained legion can have
    }
    formation_calculate_figures();
}

void fork_attackcheck_fill_forts(void)
{
    fill_forts();
}

static struct {
    int attackers_lost;
    int defenders_lost;
    int contact; // the tick of the first blow against a legion
} battle_data;

// counts the fallen, and at the first blow how many of his men stand in formation
static void follow_battle(int tick)
{
    static char fallen[10000];
    int fighting = 0;
    for (unsigned int i = 1; i < figure_count() && i < sizeof(fallen); i++) {
        const figure *f = figure_get(i);
        int attacker = f->type == FIGURE_ENEMY_CAESAR_LEGIONARY;
        int dead = f->state == FIGURE_STATE_ALIVE && f->action_state == FIGURE_ACTION_149_CORPSE &&
            (attacker || figure_is_legion(f));
        if (dead && !fallen[i]) {
            battle_data.attackers_lost += attacker;
            battle_data.defenders_lost += !attacker;
        }
        fallen[i] = dead;
        fighting += attacker && f->action_state == FIGURE_ACTION_150_ATTACK && figure_is_legion(figure_get(f->opponent_id));
    }
    if (!fighting || battle_data.contact) {
        return;
    }
    battle_data.contact = tick;
    int out = 0, standing = 0, column = 0;
    for (int i = 1; i < formation_count(); i++) {
        const formation *m = formation_get(i);
        if (m->in_use && m->is_legion && !m->in_distant_battle && !m->is_at_fort) {
            out += m->num_figures;
            standing += m->is_halted ? m->num_figures : 0;
            column += m->is_halted && m->layout == FORMATION_COLUMN ? m->num_figures : 0;
        }
    }
    printf("{\"contact\":%d,\"out\":%d,\"standing\":%d,\"in_column\":%d}\n", tick, out, standing, column);
}

static void picture(int grid_offset)
{
    city_warning_clear_all();
    window_city_show();
    city_view_go_to_grid_offset(grid_offset);
    window_draw(1);
    graphics_save_screenshot(SCREENSHOT_DISPLAY);
    sleep(1); // the file's name is the time
}

void fork_attackcheck_picture(int grid_offset)
{
    picture(grid_offset);
}

// FORK_ATTACKCHECK_PICTURES=1: the attackers on the march, just before contact, the thickest of the fight, the end
static void take_pictures(int tick)
{
    static int taken, most, where;
    const char *wanted = getenv("FORK_ATTACKCHECK_PICTURES");
    if (!wanted || !*wanted) {
        return;
    }
    int attacker = 0, nearest = 999, fighting = 0, at = 0;
    for (unsigned int i = 1; i < figure_count(); i++) {
        const figure *f = figure_get(i);
        if (f->state != FIGURE_STATE_ALIVE || f->is_ghost || f->type != FIGURE_ENEMY_CAESAR_LEGIONARY || figure_is_dead(f)) {
            continue;
        }
        attacker = f->grid_offset;
        if (f->action_state == FIGURE_ACTION_150_ATTACK) {
            fighting++;
            at = f->grid_offset;
        }
        for (int j = 1; j < formation_count(); j++) {
            const formation *m = formation_get(j);
            if (m->in_use && m->is_legion && m->num_figures > 0 && !m->is_at_fort) {
                int distance = calc_maximum_distance(f->x, f->y, m->x_home, m->y_home);
                nearest = distance < nearest ? distance : nearest;
                if (distance == nearest && !taken) {
                    where = map_grid_offset(m->x_home, m->y_home);
                }
                if (distance == nearest && taken == 1) {
                    where = map_grid_offset((m->x_home + f->x) / 2, (m->y_home + f->y) / 2);
                }
            }
        }
    }
    if (tick < 0) {
        picture(where);
    } else if (!taken && tick > 700 && attacker) {
        picture(attacker);
        taken = 1;
    } else if (taken == 1 && nearest <= 7) {
        picture(where);
        taken = 2;
    } else if (taken == 2 && fighting >= most + 8) { // a new one each time it gets thicker; the last is kept
        most = fighting;
        where = at;
        picture(where);
    }
}

// FORK_ATTACKCHECK_FIELD=<attackers' heavy kind> <battles at once>;<battle>;<battle>..., see battlebench.h: his six full legions against six groups of 16
static void check_field(const char *his_save, const char *text)
{
    int heavy = FORK_ATTACK_INFANTRY, kinds[FORK_ATTACK_KINDS] = { 0 };
    sscanf(text, "%d", &heavy);
    fork_defence_set_active(0);
    kinds[FORK_ATTACK_JAVELIN] = kinds[FORK_ATTACK_MOUNTED] = kinds[FORK_ATTACK_ARCHER] = 16;
    kinds[heavy] = 48;
    check("the soldiers came", fork_visit_go(his_save, kinds) == 96, fork_visit_soldiers());
    fill_forts();
    city_god_spirit_of_mars_mark_used();
    // every battle in a process of its own, from the same moment: the city is loaded only once
    char *list = strdup(text), *rest = list;
    int limit = 1, running = 0;
    sscanf(strsep(&rest, ";"), "%*d %d", &limit);
    limit = limit < 1 ? 1 : limit > 6 ? 6 : limit;
    fflush(stdout);
    for (char *battle; (battle = strsep(&rest, ";"));) {
        if (running == limit) {
            wait(0);
            running--;
        }
        pid_t child = fork();
        if (!child) {
            alarm(60);
            static char lines[1 << 20]; // without a buffer of our own the C library keeps its small one, and lines were cut in two
            setvbuf(stdout, lines, _IOFBF, sizeof(lines)); // the lines of one battle stay together
            fork_battlebench_run(battle);
            fflush(stdout);
            _exit(0);
        }
        running += child > 0;
    }
    while (wait(0) > 0) {
    }
    free(list);
    exit(0);
}

// FORK_ATTACKCHECK_BATTLE=<soldiers>,<route>,<led>,<full forts>,<months, else 3> in his city; route 0 is the middle for a month and
// then the nearest fort, route 1 the nearest fort first and the middle in the second month
static void check_battle(const char *his_save, const char *battle)
{
    int soldiers = 48, route = 0, led = 1, full = 0, months = 3;
    sscanf(battle, "%d,%d,%d,%d,%d", &soldiers, &route, &led, &full, &months);
    fork_defence_set_active(led);
    check("the soldiers came", go(his_save, soldiers) == soldiers, fork_visit_soldiers());
    if (full) {
        fill_forts();
        city_god_spirit_of_mars_mark_used(); // he would kill 10 attackers in every run
        fork_background_tick();
    }
    print_battle("start");
    for (int tick = 0; tick < months * 800 && fork_visit_soldiers(); tick++) {
        if (tick >= 100 && tick % 50 == 0) {
            order_all((tick / 800 == 1) != (route == 1) || tick / 800 == 2);
        }
        fork_background_tick();
        follow_battle(tick);
        take_pictures(tick);
        if (tick % 400 == 399) {
            char when[20];
            snprintf(when, sizeof(when), "month %.1f", (tick + 1) / 800.0);
            print_battle(when);
        }
    }
    print_battle("end");
    take_pictures(-1);
    printf("{\"attackers_lost\":%d,\"defenders_lost\":%d,\"buildings\":%d,\"burning\":%d,\"contact\":%d}\n",
        battle_data.attackers_lost, battle_data.defenders_lost, count_buildings(0), count_buildings(1),
        battle_data.contact);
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

static int expedition_alive(int id)
{
    return formation_get(id)->in_use ? formation_legion_count_alive_soldiers(id) : 0;
}

static void expedition_save_and_load(void)
{
    game_file_write_saved_game("march.svx");
    fork_new_game(); // forget it, so that it can only come from the file
    check("the march is saved and loaded", game_file_load_saved_game("march.svx") == FILE_LOAD_SUCCESS &&
        fork_expedition.phase, fork_expedition.months_left);
}

// Caesar's battle: the first legion with men is his; prints its men and place every month
static int walking_men(const int *ids, int count)
{
    int walking = 0;
    for (int i = 0; i < count; i++) {
        const formation *m = formation_get(ids[i]);
        for (int n = 0; n < m->num_figures; n++) {
            int action = figure_get(m->figures[n])->action_state;
            walking += action == FIGURE_ACTION_87_SOLDIER_GOING_TO_DISTANT_BATTLE ||
                action == FIGURE_ACTION_88_SOLDIER_RETURNING_FROM_DISTANT_BATTLE;
        }
    }
    return walking;
}

static int caesars_legion, caesars_series[40], caesars_months, series_month;
static void caesar_month(void)
{
    if (caesars_legion && caesars_months < 40) {
        caesars_series[caesars_months++] = expedition_alive(caesars_legion) * 10 +
            formation_get(caesars_legion)->in_distant_battle;
    }
    series_month = game_time_total_months();
}

static void caesar_tick(void) // in the months that are played when the player comes home
{
    if (game_time_total_months() != series_month) {
        caesar_month();
    }
}

// people, buildings, treasury, ruins
static void read_own(int *is)
{
    is[0] = city_population();
    is[1] = count_buildings(0);
    is[2] = city_finance_treasury();
    is[3] = count_buildings(1);
}

// the same city as it was when the battle opened, played on without coming home
static void compare_with_no_visit(int months, const int *is)
{
    int alone[4];
    game_file_write_saved_game("home.svx");
    if (game_file_load_saved_game("visit/own-city.svx") != FILE_LOAD_SUCCESS) {
        check("the city as it was opens", 0, 0);
    }
    window_city_show();
    for (int i = 0; i < months * 800; i++) {
        fork_background_tick();
    }
    read_own(alone);
    printf("{\"months\":%d,\"people_buildings_treasury_burning\":{\"came_home\":[%d,%d,%d,%d],\"stayed\":[%d,%d,%d,%d]}}\n", months,
        is[0], is[1], is[2], is[3], alone[0], alone[1], alone[2], alone[3]);
    // the treasury follows random numbers that are not part of a save
    check("people and buildings are as if he had stayed (value: people)", alone[0] == is[0] && alone[1] == is[1], alone[0]);
    game_file_load_saved_game("home.svx");
    window_city_show();
}

// one expedition from a fresh load; caesar: 0 none, 1 he wins his battle, 2 he loses it, with his legion in it
static void run_expedition(const char *save, const char *his_save, int saving, int dying, int caesar, int with_ours)
{
    int ids[FORK_EXPEDITION_MAX_LEGIONS], sent[FORK_EXPEDITION_MAX_LEGIONS], left[FORK_EXPEDITION_MAX_LEGIONS];
    int count = 0, home = 0, others = 0, all = 0;
    printf("{\"expedition\":{\"save_and_load\":%d,\"all_die\":%d,\"caesar\":%d,\"ours\":%d}}\n", saving, dying, caesar,
        with_ours);
    game_file_load_saved_game(save);
    window_city_show();
    for (int i = 1; i < formation_count(); i++) {
        formation *m = formation_get(i);
        if (!m->in_use || !m->is_legion || m->in_distant_battle) {
            continue;
        }
        m->empire_service = 0;
        all += expedition_alive(i);
        printf("{\"legion\":%d,\"type\":%d,\"men\":%d,\"morale\":%d,\"trained\":%d}\n", i, m->figure_type,
            expedition_alive(i), m->morale, m->has_military_training);
    }
    caesars_legion = caesars_months = 0;
    if (caesar) {
        for (int i = 1; i < formation_count() && !caesars_legion; i++) {
            if (formation_get(i)->in_use && formation_get(i)->is_legion && expedition_alive(i) >= 4 &&
                !formation_get(i)->in_distant_battle) {
                caesars_legion = i;
            }
        }
        city_military_init_distant_battle(caesar == 1 ? 2 : 250);
        for (int i = 0; i < 16; i++) { // his battle comes while the player's legions are away
            city_military_process_distant_battle();
        }
        formation_get(caesars_legion)->empire_service = 1;
        formation_legions_dispatch_to_distant_battle();
        printf("{\"caesars_legion\":%d,\"months_to_battle\":%d}\n", caesars_legion,
            city_military_months_until_distant_battle());
    }
    int stay = 0;
    for (int i = formation_count() - 1; i > 0; i--) { // the last legion with men stays, all others go
        formation *m = formation_get(i);
        if (m->in_use && m->is_legion && !m->in_distant_battle && expedition_alive(i)) {
            m->empire_service = stay != 0;
            stay = stay ? stay : i;
        }
    }
    int asked = with_ours ? fork_expedition_start(his_save) : 0;
    for (int i = 0; i < fork_expedition.count; i++) {
        ids[count] = fork_expedition.legions[i].formation_id;
        sent[count] = expedition_alive(ids[count]);
        home += sent[count++];
    }
    for (int i = 1; i < formation_count(); i++) {
        const formation *m = formation_get(i);
        others += m->in_use && m->is_legion && !fork_expedition_has(i) && (!m->in_distant_battle || i == caesars_legion) ?
            expedition_alive(i) : 0;
    }
    if (with_ours) {
        check("sent and stayed are all", asked == home && home + others == all && home > 0, asked);
        check("a second one is refused", !fork_expedition_start(his_save), 0);
    }
    int left_in = game_time_total_months();
    for (int month = 1; month <= (with_ours ? 12 : 6) &&
            (!with_ours || fork_expedition.phase != FORK_EXPEDITION_ARRIVED); month++) {
        fork_background_run_month(0);
        window_city_show();
        if (caesar && month == 2) { // his march is too long here for a battle in time, so its end is called directly
            if (caesar == 2) {
                formation_legions_kill_in_distant_battle(100);
            } else {
                formation_legions_kill_in_distant_battle(50);
                formation_legions_return_from_distant_battle();
            }
            formation_calculate_figures();
        }
        caesar_month();
        printf("{\"month_out\":%d,\"still_walking_in_the_city\":%d}\n", month, walking_men(ids, count));
        if (with_ours && fork_expedition.months_left == 2 && (saving == 1)) {
            expedition_save_and_load();
            window_city_show();
            saving++;
        }
    }
    if (with_ours) {
        check("they arrive three months after the order", fork_expedition.phase == FORK_EXPEDITION_ARRIVED &&
            game_time_total_months() == left_in + FORK_EXPEDITION_MARCH_MONTHS, game_time_total_months() - left_in);
        check("none of them is in the city during the battle", !walking_men(ids, count), walking_men(ids, count));
        int month = game_time_total_months();
        fork_expedition_on_frame();
        int began = fork_absence_now();
        check("the battle opens with those who were sent", fork_visit_active() && fork_visit_soldiers() == home,
            fork_visit_soldiers());
        int groups = 0, right = 0, formations[FORK_EXPEDITION_MAX_LEGIONS] = { 0 }, expected[FORK_EXPEDITION_MAX_LEGIONS] = { 0 };
        for (int i = 1; i < formation_count(); i++) {
            const formation *m = formation_get(i);
            if (m->in_use && fork_attack_get_kind(i) && groups < count) {
                int men = 0;
                for (unsigned int n = 1; n < figure_count(); n++) {
                    men += figure_get(n)->state == FIGURE_STATE_ALIVE && figure_get(n)->formation_id == i;
                }
                right += men == sent[groups];
                printf("{\"group\":%d,\"kind\":%d,\"men\":%d,\"morale\":%d,\"trained\":%d}\n", i, fork_attack_get_kind(i),
                    men, m->morale, m->has_military_training);
                formations[groups++] = i;
            }
        }
        check("one group for each legion, with its men", right == count && groups == count, groups);
        for (int tick = 0; !dying && tick < 2400 && fork_visit_soldiers(); tick++) {
            if (tick >= 100 && tick % 50 == 0) {
                order_all(1);
            }
            fork_background_tick();
        }
        int away = (fork_absence_now() - began + 400) / 800;
        for (int i = 0; i < count; i++) { // one more falls in the first group, two in the second and so on
            int fall = i + 1;
            for (unsigned int n = 1; n < figure_count(); n++) {
                figure *f = figure_get(n);
                if (f->state != FIGURE_STATE_ALIVE || f->formation_id != formations[i] || figure_is_dead(f) ||
                    f->type != FIGURE_ENEMY_CAESAR_LEGIONARY) {
                    continue;
                }
                if (fall-- > 0) {
                    f->action_state = FIGURE_ACTION_149_CORPSE;
                } else {
                    expected[i] += !dying;
                }
            }
        }
        int survivors = fork_visit_soldiers();
        if (dying) {
            for (unsigned int i = 1; i < figure_count(); i++) {
                figure *f = figure_get(i);
                if (f->type == FIGURE_ENEMY_CAESAR_LEGIONARY) {
                    f->action_state = FIGURE_ACTION_149_CORPSE;
                }
            }
            survivors = 0;
            window_city_show();
            fork_visit_on_frame();
        } else if (fork_visit_active()) {
            fork_absence_watch(caesar_tick);
            survivors = fork_visit_home();
            fork_absence_watch(0);
        }
        int alive = 0, matching = 0;
        for (int i = 0; i < count; i++) {
            left[i] = expedition_alive(ids[i]);
            matching += left[i] == expected[i];
            alive += left[i];
            printf("{\"legion\":%d,\"sent\":%d,\"survivors\":%d,\"remembered\":%d}\n", ids[i], sent[i], left[i],
                fork_expedition.phase ? fork_expedition.legions[i].men : 0);
        }
        check("each legion has the survivors of its own group (value: legions)", matching == count, matching);
        check("the fallen are gone from their legions", !fork_visit_active() && alive == survivors, alive);
        check("the battle's months passed in his own city too", game_time_total_months() == month + away, away);
        if (away) {
            int is[4];
            read_own(is);
            compare_with_no_visit(away, is);
        }
        window_city_show();
        for (int m = 1; alive && m <= FORK_EXPEDITION_MARCH_MONTHS; m++) {
            fork_background_run_month(0);
            window_city_show();
            caesar_month();
            if (m == 2 && saving) {
                expedition_save_and_load();
                window_city_show();
            }
        }
        int same = 0, still_away = 0;
        for (int i = 0; i < count; i++) {
            same += expedition_alive(ids[i]) == left[i];
            still_away += formation_get(ids[i])->in_distant_battle;
        }
        check("each legion is home with its survivors", !fork_expedition.phase && !still_away && same == count, same);
        for (int months = 1; months <= 5; months++) {
            fork_background_run_month(0);
            caesar_month();
            printf("{\"month_back\":%d,\"still_walking_in_the_city\":%d}\n", months, walking_men(ids, count));
        }
        check("after five months all are in their forts", !walking_men(ids, count), walking_men(ids, count));
        if (dying) {
            for (int months = 0; months < 10; months++) {
                fork_background_run_month(0);
            }
            int recruits = 0;
            for (int i = 0; i < count; i++) {
                recruits += expedition_alive(ids[i]);
            }
            check("recruits come to the empty forts within a year", recruits > 0, recruits);
        }
    }
    while (caesar && caesars_months < 24) {
        fork_background_run_month(0);
        caesar_month();
    }
}

// FORK_ATTACKCHECK_EXPEDITION=1: the player's legions go to his city and come home (11.6z d)
static void check_expeditions(const char *save, const char *his_save)
{
    char own[FILE_NAME_MAX];
    snprintf(own, sizeof(own), "%s", dir_get_file_at_location(save, PATH_LOCATION_SAVEGAME));
    run_expedition(own, his_save, 0, 0, 0, 1);
    run_expedition(own, his_save, 1, 0, 0, 1);
    run_expedition(own, his_save, 0, 1, 0, 1);
    run_expedition(own, "nothing.svx", 0, 0, 0, 0);
    for (int caesar = 1; caesar <= 2; caesar++) {
        int alone[40];
        run_expedition(own, his_save, 0, 0, caesar, 0);
        memcpy(alone, caesars_series, sizeof(alone));
        run_expedition(own, his_save, 0, 0, caesar, 1);
        int same = 0;
        for (int i = 0; i < 24; i++) {
            same += alone[i] == caesars_series[i];
            printf("%s[%d,%d]", i ? "," : "{\"caesars_men_and_away_alone_and_with_ours\":[", alone[i], caesars_series[i]);
        }
        printf("]}\n");
        check("Caesar's battle goes the same with and without ours (value: months)", same == 24, same);
    }
    printf("{\"done\":true,\"failures\":%d}\n", failures);
    fflush(stdout);
    exit(failures != 0);
}

// his legions at home, as the city on the screen has them
static int legions_at_home(int *men)
{
    int all = 0;
    memset(men, 0, 1000 * sizeof(int));
    for (int i = 1; i < formation_count() && i < 1000; i++) {
        const formation *m = formation_get(i);
        if (m->in_use && m->is_legion && !m->in_distant_battle) {
            all += men[i] = expedition_alive(i);
        }
    }
    return all;
}

static int at_home_after[1000];
static int read_his_city(void)
{
    legions_at_home(at_home_after);
    return 0; // only read: the file stays as it is
}

static void opponent_save_and_load(const char *stage)
{
    int phase = fork_opponent.phase, months = fork_opponent.months_left, ours = fork_expedition.phase;
    game_file_write_saved_game("stage.svx");
    fork_new_game(); // forget it, so that it can only come from the file
    int ok = !fork_opponent.phase && game_file_load_saved_game("stage.svx") == FILE_LOAD_SUCCESS;
    window_city_show();
    printf("{\"saved_and_loaded\":\"%s\"}\n", stage);
    check("the attack is saved and loaded", ok && fork_opponent.phase == phase && fork_opponent.months_left == months &&
        fork_expedition.phase == ours, phase);
}

static int his_soldiers_here(int *groups_right)
{
    int all = 0;
    *groups_right = 0;
    for (int i = 0; i < fork_opponent.count; i++) {
        const fork_opponent_legion *legion = &fork_opponent.legions[i];
        int men = 0;
        for (unsigned int n = 1; n < figure_count(); n++) {
            const figure *f = figure_get(n);
            men += f->state == FIGURE_STATE_ALIVE && !figure_is_dead(f) && fork_opponent_is_his(f) &&
                f->formation_id == legion->formation_id;
        }
        all += men;
        *groups_right += men == legion->sent && fork_attack_get_kind(legion->formation_id) == (fork_attack_kind) legion->kind;
    }
    return all;
}

// a visit while his legions are away: they must be missing, and the attack goes on as before
static void visit_while_away(const int *before)
{
    static int men[1000];
    int kinds[FORK_ATTACK_KINDS] = { 0, 8, 8 }, right = 0, here = his_soldiers_here(&right), after_right = 0;
    check("a visit during his attack", fork_visit_go(0, kinds) == 16, fork_visit_soldiers());
    int all = legions_at_home(men), wrong = 0, expected = 0;
    int lent[1000] = { 0 };
    for (int i = 0; i < fork_expedition.count; i++) { // his city's own list
        lent[fork_expedition.legions[i].formation_id] = 1;
    }
    for (int i = 0; i < 1000; i++) {
        wrong += men[i] != (lent[i] ? 0 : before[i]);
        expected += lent[i] ? 0 : before[i];
    }
    check("in his city those legions are missing, the others are there", !wrong && all == expected &&
        fork_expedition.count > 0, all);
    fork_visit_home();
    check("back home his soldiers stand as before", his_soldiers_here(&after_right) == here && after_right == right, here);
}

// the player sends every legion he has at the nearest of the attackers
static void defend(void)
{
    for (int i = 1; i < formation_count(); i++) {
        formation *m = formation_get(i);
        if (!m->in_use || !m->is_legion || m->in_distant_battle || !m->num_figures) {
            continue;
        }
        int nearest = 40;
        const figure *target = 0;
        for (unsigned int n = 1; n < figure_count(); n++) {
            const figure *f = figure_get(n);
            if (f->state == FIGURE_STATE_ALIVE && !f->is_ghost && !figure_is_dead(f) && fork_opponent_is_his(f)) {
                int distance = calc_maximum_distance(m->x_home, m->y_home, f->x, f->y);
                if (distance < nearest) {
                    nearest = distance;
                    target = f;
                }
            }
        }
        if (target) {
            map_tile tile = { target->x, target->y, target->grid_offset };
            formation_legion_move_to(m, &tile);
        }
    }
}

// the player's own legions fight in his city: nobody gives orders, two months, then home
static void own_battle(int sent)
{
    check("the player's own legions arrived in his city", fork_visit_soldiers() == sent, fork_visit_soldiers());
    for (int tick = 0; tick < 1600 && fork_visit_soldiers(); tick++) {
        if (tick >= 100 && tick % 50 == 0) {
            order_all(1);
        }
        fork_background_tick();
    }
    if (fork_visit_active()) {
        fork_visit_home();
    }
}

static int came_in, came_men;
static void watch_him(void) // his army comes while the player is away
{
    if (fork_opponent.phase == FORK_OPPONENT_HERE && !came_in) {
        int right;
        came_in = game_time_total_months();
        came_men = his_soldiers_here(&right);
    }
}

// FORK_ATTACKCHECK_OPPONENT=<save and load at each stage><the player's legions march too><the player defends><he comes
// during the player's battle>, e.g. 1010
static void check_opponent(const char *save, const char *his_save, const char *mode)
{
    static int before[1000];
    int *after = at_home_after;
    int saving = mode[0] == '1', ours = mode[0] && mode[1] == '1';
    int defending = mode[0] && mode[1] && mode[2] == '1';
    int during = strlen(mode) > 3 && mode[3] == '1'; // he sets out a month after the player's legions
    char own[FILE_NAME_MAX];
    snprintf(own, sizeof(own), "%s", dir_get_file_at_location(save, PATH_LOCATION_SAVEGAME));
    game_file_load_saved_game(his_save);
    fill_forts(); // the test's own help: six full legions, whatever the save holds
    fork_background_tick();
    int all = legions_at_home(before);
    game_file_write_saved_game("his-filled.svx");
    printf("{\"opponent\":{\"save_and_load\":%d,\"both\":%d,\"defending\":%d,\"at_home\":%d}}\n", saving, ours,
        defending, all);
    game_file_load_saved_game(own);
    window_city_show();
    city_god_spirit_of_mars_mark_used(); // he would kill 10 of them
    int own_sent = 0, own_ids[FORK_EXPEDITION_MAX_LEGIONS], own_count = 0;
    if (ours) {
        int stay = 0;
        for (int i = formation_count() - 1; i > 0; i--) {
            formation *m = formation_get(i);
            if (m->in_use && m->is_legion && !m->in_distant_battle && expedition_alive(i)) {
                m->empire_service = stay >= 3;
                stay++;
            }
        }
        own_sent = fork_expedition_start("his-filled.svx");
        for (; own_count < fork_expedition.count; own_count++) {
            own_ids[own_count] = fork_expedition.legions[own_count].formation_id;
        }
        check("the player's legions leave", own_sent > 0, own_sent);
    }
    if (during) {
        fork_background_run_month(0);
        window_city_show();
    }
    int people = city_population(), order = game_time_total_months();
    check("no attack without a city", fork_opponent_attack("nothing.svx", 3) == FORK_OPPONENT_NO_CITY &&
        !fork_opponent_away() && city_population() == people, 0);
    double start = seconds();
    int sent = fork_opponent_attack("his-filled.svx", 3);
    printf("{\"attack_seconds\":%.3f}\n", seconds() - start);
    check("he sends three legions", sent > 0 && fork_opponent.count == 3 && city_population() == people, sent);
    check("a second attack is refused", fork_opponent_attack(0, 1) == FORK_OPPONENT_NOT_NOW, 0);
    fork_opponent_state gone = fork_opponent;
    int listed = 0;
    for (int i = 0; i < gone.count; i++) {
        listed += gone.legions[i].sent;
        check("each is a whole legion of his", gone.legions[i].sent == before[gone.legions[i].his_formation_id], gone.legions[i].sent);
    }
    visit_while_away(before);
    // visit_while_away has checked that the rest is all of before minus those away
    printf("{\"at_home_before\":%d,\"sent\":%d,\"stayed\":%d}\n", all, listed, all - listed);
    int phase = 0, own_phase = 0, months = 0, visited = 0, most = 0, own_home = 0, imperial = 0;
    int survivors[FORK_OPPONENT_MAX_LEGIONS] = { 0 };
    for (int tick = 0; months < 40 && (fork_opponent_away() || fork_expedition.phase); tick++) {
        if (fork_opponent.phase == FORK_OPPONENT_HERE && defending && tick % 50 == 0) {
            defend();
        }
        int month = game_time_total_months();
        fork_background_tick();
        window_city_show();
        imperial += city_figures_imperial_soldiers();
        if (fork_opponent.phase != phase) {
            int left = 0, right = 0;
            phase = fork_opponent.phase;
            for (int i = 0; i < fork_opponent.count; i++) {
                left += survivors[i] = fork_opponent.legions[i].men;
            }
            printf("{\"month\":%d,\"his_phase\":%d,\"men\":%d}\n", months, phase, left);
            if (phase == FORK_OPPONENT_HERE) {
                int here = his_soldiers_here(&right);
                check("he comes three months after his order", game_time_total_months() == order + FORK_OPPONENT_MARCH_MONTHS,
                    game_time_total_months() - order);
                check("as many arrive as were sent, one group for each legion, of its kind", here == sent && right == 3, here);
            }
            if (saving && phase) {
                opponent_save_and_load(phase == FORK_OPPONENT_OUT ? "out" : phase == FORK_OPPONENT_HERE ? "here" :
                    phase == FORK_OPPONENT_HOMEWARD ? "homeward" : "returned");
                if (phase == FORK_OPPONENT_HERE) {
                    int here = his_soldiers_here(&right);
                    check("they are all still there after loading", here == sent && right == 3, here);
                }
            }
        }
        if (phase == FORK_OPPONENT_HERE && tick % 20 == 0) {
            int fighting = 0, at = 0;
            for (unsigned int i = 1; i < figure_count(); i++) {
                const figure *f = figure_get(i);
                if (f->state == FIGURE_STATE_ALIVE && !f->is_ghost && !figure_is_dead(f) && fork_opponent_is_his(f) &&
                    f->action_state == FIGURE_ACTION_150_ATTACK) {
                    fighting++;
                    at = f->grid_offset;
                }
            }
            if (fighting >= most + 4 && getenv("FORK_ATTACKCHECK_PICTURES")) {
                most = fighting;
                printf("{\"picture\":true,\"fighting\":%d}\n", fighting);
                picture(at);
            }
        }
        if (game_time_total_months() != month) {
            months++;
            int right;
            printf("{\"month\":%d,\"his_phase\":%d,\"his_men_here\":%d,\"leaving\":%d,\"our_phase\":%d,\"soldiers\":%d,"
                "\"people\":%d,\"buildings\":%d}\n", months, fork_opponent.phase, his_soldiers_here(&right),
                fork_opponent.leaving, fork_expedition.phase, city_figures_soldiers(), city_population(), count_buildings(0));
            if (phase == FORK_OPPONENT_HERE && !visited++) {
                visit_while_away(before);
            }
            if (saving && phase == FORK_OPPONENT_HERE && visited == 2) {
                opponent_save_and_load("in the middle of the fight");
            }
        }
        int was_away = fork_opponent_away();
        fork_opponent_on_frame();
        if (was_away && !fork_opponent_away()) { // his file now, before recruits come in the player's own battle there
            check("his city's file opens", fork_visit_quietly(0, read_his_city) == 0, 0);
        }
        fork_expedition_on_frame();
        if (fork_visit_active()) {
            int before_battle = fork_opponent.phase;
            fork_absence_watch(during ? watch_him : 0);
            own_battle(own_sent);
            fork_absence_watch(0);
            window_city_show();
            if (during) {
                int groups;
                check("he set out before the battle and came during it, all of them, three months after his order", came_in ==
                    order + FORK_OPPONENT_MARCH_MONTHS && came_men == sent && before_battle != FORK_OPPONENT_HERE, came_men);
                printf("{\"home_again\":%d,\"his_phase\":%d,\"his_men_here\":%d,\"people\":%d,\"buildings\":%d}\n",
                    game_time_total_months() - order, fork_opponent.phase, his_soldiers_here(&groups), city_population(), count_buildings(0));
                check("the player comes home into it", fork_opponent.phase == FORK_OPPONENT_HERE && his_soldiers_here(&groups), 0);
                phase = fork_opponent.phase;
            }
        }
        if (ours && own_phase == FORK_EXPEDITION_HOMEWARD && !fork_expedition.phase) {
            for (int i = 0; i < own_count; i++) {
                own_home += expedition_alive(own_ids[i]);
            }
            check("the player's own survivors came home", 1, own_home);
        } else if (ours && fork_expedition.phase == FORK_EXPEDITION_HOMEWARD && own_phase != FORK_EXPEDITION_HOMEWARD) {
            int men = 0;
            for (int i = 0; i < own_count; i++) {
                men += fork_expedition.legions[i].men;
            }
            printf("{\"own_survivors\":%d,\"own_sent\":%d}\n", men, own_sent);
        }
        own_phase = fork_expedition.phase;
    }
    check("the attack is over", !fork_opponent_away() && !fork_expedition.phase, months);
    check("Caesar's own soldiers were never counted", !imperial, imperial);
    for (int i = 0; i < gone.count; i++) {
        int id = gone.legions[i].his_formation_id;
        printf("{\"legion\":%d,\"sent\":%d,\"survivors\":%d,\"in_his_file\":%d}\n", id, gone.legions[i].sent, survivors[i], after[id]);
        check("the legion is back in his file with its survivors", after[id] == survivors[i], after[id]);
    }
    int others = 0;
    for (int i = 1; !ours && i < 1000; i++) {
        int went = 0;
        for (int n = 0; n < gone.count; n++) {
            went |= gone.legions[n].his_formation_id == i;
        }
        others += !went && after[i] != before[i];
    }
    check("his other legions are as before (not checked when the player's fight there)", !others, others);
    printf("{\"done\":true,\"failures\":%d}\n", failures);
    fflush(stdout);
    exit(failures != 0);
}

// a press and release of the real mouse on whatever window is open
static void press(int x, int y)
{
    mouse_set_inside_window(1);
    mouse_set_window_focus(1);
    mouse_set_position(x, y);
    window_draw(0);
    mouse_set_left_down(1);
    window_draw(0);
    mouse_set_left_down(0);
    window_draw(0);
}

void fork_attackcheck_press(int x, int y)
{
    press(x, y);
}

int fork_attackcheck_check(const char *what, int ok, int value)
{
    check(what, ok, value);
    return ok;
}

static void press_ok(void) // in the game's yes/no window
{
    press((screen_width() - 640) / 2 + 80 + 192 + 20, (screen_height() - 480) / 2 + 90 + 100 + 13);
}

static void press_panel_button(void)
{
    press(screen_width() / 2 - 130, screen_height() - 36);
}

static void press_purpose(int raid) // in the list over the panel's button
{
    press(screen_width() / 2 - 385 + 50, screen_height() - 49 - (20 * 2 + 24) + 17 + 20 * raid);
}

static void screenshot(void)
{
    mouse_set_position(5, 5);
    city_warning_clear_all();
    window_draw(1);
    graphics_save_screenshot(SCREENSHOT_DISPLAY);
    sleep(1); // the file's name is the time
}

// opens the empire map and clicks the city on it
static int select_city(int city_id)
{
    const empire_object *object = empire_object_get(empire_city_get(city_id)->empire_object_id);
    window_empire_show();
    window_draw(1);
    empire_clear_selected_object();
    empire_set_coordinates(0, object->x - 300, object->y - 250);
    window_draw(1);
    for (int y = 30; y < screen_height() - 150; y += 8) {
        for (int x = 30; x < screen_width() - 30; x += 8) {
            if (empire_get_hovered_object(x - 16, y - 16) == object->id + 1) {
                press(x, y);
                if ((int) empire_selected_object() == object->id + 1) {
                    return 1;
                }
            }
        }
    }
    return 0;
}

// what the player could have changed
static int rule_sum(void)
{
    int sum = city_finance_tax_percentage() * 1000003 + city_labor_wages() * 7919 + city_finance_treasury() * 31;
    for (int i = 1; i < building_count(); i++) {
        const building *b = building_get(i);
        sum = sum * 33 + b->state * 7 + b->type;
    }
    for (int i = 0; i < 9; i++) {
        sum = sum * 33 + city_labor_category(i)->priority;
    }
    return sum;
}

// tax arrows, wage arrows and a labour category on the advisors' pages; few, as each click draws the window for real
static void press_controls(void)
{
    static const int places[][2] = { { 188, 87 }, { 188, 87 }, { 388, 365 }, { 388, 365 }, { 300, 92 } };
    window_id id = window_get_id();
    for (int i = 0; i < 5 && window_is(id); i++) {
        press((screen_width() - 640) / 2 + places[i][0], (screen_height() - 480) / 2 + places[i][1]);
    }
}

// down the middle and the left of the window
static void press_building(void)
{
    window_id id = window_get_id();
    for (int y = 60; y < screen_height() - 40 && window_is(id); y += 16) {
        press((screen_width() - 160) / 2, y);
    }
}

static void panel_months(int *months, int *attacked, int until_visit)
{
    for (int tick = 0; tick < 20000; tick++) {
        int month = game_time_total_months();
        fork_background_tick();
        window_city_show();
        fork_opponent_city_on_frame();
        fork_opponent_on_frame();
        fork_expedition_on_frame();
        *months += !fork_visit_active() && game_time_total_months() != month;
        if (fork_opponent_away() && !*attacked) {
            *attacked = *months;
        }
        if (until_visit ? fork_visit_active() : fork_opponent_away()) {
            return;
        }
    }
}

// FORK_ATTACKCHECK_PANEL=1, with "opponent" on in features.json: sends and calls home by clicks on the empire map
static void check_panel(void)
{
    check("the setting is on and he has a city on the map", fork_features.opponent && fork_opponent_city_id() > 0,
        fork_opponent_city_id());
    if (failures) {
        exit(1);
    }
    printf("{\"his_city\":\"%s\",\"file\":\"%s\"}\n", fork_opponent_city_name(), fork_opponent_city.file);
    int id = fork_opponent_city_id(), marked = 0, months = fork_opponent_city.months, attacked = 0;
    for (int i = 1; i < formation_count(); i++) {
        formation_get(i)->empire_service = 0;
    }
    check("his city is selected by a click", select_city(id), id);
    press(screen_width() / 2 - 300, screen_height() - 36); // where it would be, left of the spy's
    check("no legion marked: no button", window_is(WINDOW_EMPIRE) && !fork_expedition.phase, 0);
    for (int i = 1; i < formation_count(); i++) {
        if (formation_get(i)->in_use && formation_get(i)->is_legion && marked < 3 && expedition_alive(i)) {
            formation_toggle_empire_service(i);
            marked++;
        }
    }
    int men = fork_expedition_marked_soldiers();
    city_military_update_totals();
    screenshot();
    press_panel_button();
    check("the button opens a list: attack or raid", window_is(WINDOW_SELECT_LIST) && !fork_expedition.phase, men);
    screenshot();
    press_purpose(getenv("FORK_ATTACKCHECK_PANEL")[0] == '2');
    check("the choice asks first", window_is(WINDOW_POPUP_DIALOG) && !fork_expedition.phase, men);
    screenshot();
    press_ok();
    check("they go for what was chosen", fork_raid.armies[FORK_RAID_PLAYER].raiding == (getenv("FORK_ATTACKCHECK_PANEL")[0] == '2'), 0);
    check("after yes they leave", fork_expedition.phase == FORK_EXPEDITION_OUT && window_is(WINDOW_EMPIRE), men);
    check("they no longer count as marked for Caesar", city_military_empire_service_legions() == 0, city_military_empire_service_legions());
    screenshot(); // on the march
    const city_message *letter = 0;
    for (int i = 0; i < city_message_count(); i++) {
        if (city_message_get(i)->message_type == MESSAGE_CUSTOM_MESSAGE) {
            const city_message *other = city_message_get(i);
            int newer = !letter || other->sequence > letter->sequence;
            letter = newer ? other : letter;
        }
    }
    check("a letter tells of it", letter != 0, 0);
    if (letter) {
        window_city_show();
        window_message_dialog_show_custom_message(letter->param1, letter->year, letter->month);
        screenshot();
    }
    window_city_show();
    panel_months(&months, &attacked, 1);
    check("the battle opens", fork_visit_active() && fork_visit_soldiers() > 0, fork_visit_soldiers());
    int before = rule_sum();
    building_construction_set_type(BUILDING_HOUSE_VACANT_LOT, 0);
    check("no building is picked", building_construction_type() == BUILDING_NONE, building_construction_type());
    building_construction_set_type(BUILDING_CLEAR_LAND, 0);
    check("nor clearing land", building_construction_type() == BUILDING_NONE, building_construction_type());
    static const advisor_type advisors[] = { ADVISOR_LABOR, ADVISOR_FINANCIAL };
    for (int i = 0; i < 2; i++) {
        window_advisors_show_advisor(advisors[i]);
        window_draw(1);
        press_controls();
        check("an advisor's page is open and clicks change nothing", window_is(WINDOW_ADVISORS) && rule_sum() == before,
            advisors[i]);
        window_city_show();
    }
    for (int n = 0; n < 3 * building_count(); n++) {
        static int looked[3];
        int i = n / 3, kind = n % 3;
        static const building_type types[] = { BUILDING_WAREHOUSE, BUILDING_FORT_AUXILIA_INFANTRY, BUILDING_PREFECTURE };
        const building *b = building_get(i);
        if (b->state == BUILDING_STATE_IN_USE && b->type == types[kind] && !looked[kind]++) {
            window_building_info_show(b->grid_offset);
            window_draw(1);
            press_building();
            check("clicks in a building's window change nothing", rule_sum() == before, b->type);
            window_city_show();
        }
    }
    int ours = 0;
    for (int i = 0; i < empire_object_count() && !ours; i++) {
        int city = empire_object_get(i)->type == EMPIRE_OBJECT_CITY ? empire_city_get_for_object(i) : 0;
        ours = city && empire_city_get(city)->type == EMPIRE_CITY_OURS ? city : 0;
    }
    int here = fork_visit_soldiers();
    check("the city is selected on his map", select_city(ours), ours);
    screenshot();
    press_panel_button();
    check("the button asks first", window_is(WINDOW_POPUP_DIALOG) && fork_visit_active(), here);
    screenshot();
    press_ok();
    check("after yes the player is home and the men are on their way", !fork_visit_active() &&
        (window_is(WINDOW_CITY) || window_is(WINDOW_MESSAGE_DIALOG)) && fork_expedition.phase == FORK_EXPEDITION_HOMEWARD, fork_expedition.months_left);
    select_city(id);
    screenshot();
    window_city_show();
    // the same clicks do change something at home
    before = rule_sum();
    window_advisors_show_advisor(ADVISOR_FINANCIAL);
    window_draw(1);
    press_controls();
    check("at home the same clicks do rule", rule_sum() != before, 0);
    building_construction_set_type(BUILDING_CLEAR_LAND, 0);
    check("at home clearing land is picked", building_construction_type() == BUILDING_CLEAR_LAND, 0);
    building_construction_clear_type();
    window_city_show();
    if (fork_features.opponent_attack_after_months) {
        if (!fork_opponent_away() && !fork_opponent_city.attacked) {
            panel_months(&months, &attacked, 0);
        }
        attacked = attacked ? attacked : months;
        printf("{\"months_here\":%d,\"months_in_the_game\":%d}\n", attacked, fork_opponent_city.months);
        check("his attack comes after the setting's months", fork_opponent_city.attacked &&
            attacked == fork_features.opponent_attack_after_months, attacked);
    }
    printf("{\"done\":true,\"failures\":%d}\n", failures);
    fflush(stdout);
    exit(failures != 0);
}

// defenders who are hurt while nobody fights them hand to hand: by missiles
static int hurt_from_afar(int *damage, int *killed)
{
    static short last[10000];
    int hits = 0;
    for (unsigned int i = 1; i < figure_count() && i < 10000; i++) {
        const figure *f = figure_get(i);
        int now = f->state == FIGURE_STATE_ALIVE && figure_is_legion(f) ? f->damage : 0;
        if (now > last[i] && f->action_state != FIGURE_ACTION_150_ATTACK && !f->num_attackers) {
            hits++;
            *damage += now - last[i];
            *killed += f->action_state == FIGURE_ACTION_149_CORPSE;
        }
        last[i] = now;
    }
    return hits;
}

// FORK_ATTACKCHECK_KINDS=1: 16 of each kind come alone and are sent to a place 8 tiles from a legion at its fort (11.6z h)
static void check_kinds(const char *his_save)
{
    static const char *names[] = { "", "legionary", "infantry", "javelin", "mounted", "archer" };
    fork_defence_set_active(0);
    for (int kind = 1; kind < FORK_ATTACK_KINDS; kind++) {
        int kinds[FORK_ATTACK_KINDS] = { 0 };
        kinds[kind] = 16;
        fork_visit_go(his_save, kinds);
        fill_forts();
        city_god_spirit_of_mars_mark_used();
        int id = 0;
        for (int i = 1; i < formation_count(); i++) {
            id = formation_get(i)->in_use && fork_attack_get_kind(i) ? i : id;
        }
        const figure *walker = figure_get(formation_get(id)->figures[0]);
        int walked = 0, ticks = 0, hits = 0, damage = 0, killed = 0, contact = 0, ordered = 0, thrown = 0, last_x = 0, last_y = 0;
        for (int tick = 0; tick < 5000 && fork_visit_soldiers() && !contact; tick++) {
            for (int i = 1; tick >= 100 && !ordered && i < formation_count(); i++) {
                const formation *fort = formation_get(i);
                for (int k = 0; k < 9 && fort->in_use && fort->is_legion && !ordered; k++) {
                    int x = fort->x_home + (k % 3 - 1) * 8, y = fort->y_home + (k / 3 - 1) * 8;
                    ordered = k != 4 && fork_attack_order(id, x, y);
                }
            }
            fork_background_tick();
            hits += hurt_from_afar(&damage, &killed);
            thrown += formation_get(id)->missile_fired == 6;
            if (walker->action_state == FIGURE_ACTION_153_ENEMY_MARCHING && !walker->is_ghost) {
                walked += last_x && (walker->x != last_x || walker->y != last_y);
                ticks += last_x != 0;
            }
            last_x = walker->is_ghost ? 0 : walker->x;
            last_y = walker->y;
            for (unsigned int i = 1; i < figure_count(); i++) {
                const figure *f = figure_get(i);
                contact |= f->state == FIGURE_STATE_ALIVE && f->type == FIGURE_ENEMY_CAESAR_LEGIONARY &&
                    f->action_state == FIGURE_ACTION_150_ATTACK && figure_is_legion(figure_get(f->opponent_id)) ? tick : 0;
            }
        }
        const figure_properties *props = fork_attack_properties(walker);
        printf("{\"kind\":\"%s\",\"fights_as\":%d,\"attack\":%d,\"health\":%d,\"tiles\":%d,\"ticks\":%d,\"tiles_per_100_ticks\":%.1f,"
            "\"throwing_ticks\":%d,\"hits_before_contact\":%d,\"damage\":%d,\"killed\":%d,\"contact\":%d,\"left\":%d}\n", names[kind],
            fork_attack_fights_as(formation_get(id)), props->attack_value, props->max_damage, walked, ticks,
            ticks ? 100.0 * walked / ticks : 0, thrown, hits, damage, killed, contact, fork_visit_soldiers());
        int throws = kind == FORK_ATTACK_JAVELIN || kind == FORK_ATTACK_ARCHER;
        check("throwers hurt from afar, the others don't", ordered && (hits > 0) == throws, hits);
        if (fork_visit_active()) {
            fork_visit_home();
        }
    }
    printf("{\"done\":true,\"failures\":%d}\n", failures);
    fflush(stdout);
    exit(failures != 0);
}

// every soldier of a city's legions, followed by his own number: who came, who fell, who was gone in between
typedef struct {
    int start, recruits, fallen, gone;
    unsigned char seen[10000]; // 1 alive, 2 a corpse
    unsigned short number[10000];
    unsigned char action[10000];
    int formation[10000];
} soldier_book;

static int book(soldier_book *b, int first)
{
    int alive = 0;
    for (unsigned int i = 1; i < 10000; i++) {
        const figure *f = i < figure_count() ? figure_get(i) : 0;
        int there = f && f->state == FIGURE_STATE_ALIVE && figure_is_legion(f);
        int corpse = there && f->action_state == FIGURE_ACTION_149_CORPSE;
        if (b->seen[i] && (!there || b->number[i] != f->created_sequence)) {
            b->gone += b->seen[i] == 1;
            if (b->seen[i] == 1) {
                printf("{\"gone\":%d,\"action_before\":%d,\"formation\":%d,\"in_it\":%d,\"now\":[%d,%d,%d,%d,%d,%d]}\n", i, b->action[i], b->formation[i],
                    formation_get(b->formation[i])->num_figures, game_time_total_months(), f ? f->state : -1, f ? f->type : -1, f ? f->action_state : -1, f ? f->x : -1, f ? f->y : -1);
            }
            b->seen[i] = 0;
        }
        if (there && !b->seen[i] && !corpse) {
            b->recruits += !first;
            b->seen[i] = 1;
            b->number[i] = f->created_sequence;
        }
        b->action[i] = there ? f->action_state : 0;
        b->formation[i] = there ? (int) f->formation_id : 0;
        if (corpse && b->seen[i] == 1) {
            b->fallen++;
            b->seen[i] = 2;
        }
        alive += there && !corpse;
    }
    b->start = first ? alive : b->start;
    return alive;
}

static soldier_book our_book, his_book;
static int our_alive; // at the last look: during a visit his city is on the screen
static int his_alive;
static int read_his_book(void)
{
    his_alive = book(&his_book, !his_book.start);
    return 0;
}

static int away_men(void)
{
    int men = 0;
    for (int i = 0; i < fork_expedition.count; i++) {
        men += fork_expedition.legions[i].men;
    }
    return men;
}

// one line of the table; both cities must add up: start + recruits - fallen at home - lost away = now
static void loop_stage(const char *stage, int sent, int his_sent)
{
    if (!fork_visit_active()) {
        fork_visit_quietly(0, read_his_book);
    }
    our_alive = fork_visit_active() ? our_alive : book(&our_book, 0);
    int ours = our_alive;
    his_alive = fork_visit_active() ? book(&his_book, 0) : his_alive;
    int right, here = fork_visit_active() ? 0 : his_soldiers_here(&right), his_away = 0;
    for (int i = 0; i < fork_opponent.count; i++) {
        his_away += fork_opponent.legions[i].men;
    }
    printf("{\"stage\":\"%s\",\"month\":%d,\"ours\":{\"all\":%d,\"sent\":%d,\"away\":%d,\"in_his_city\":%d,\"recruits\":%d,"
        "\"fallen_at_home\":%d,\"lost_away\":%d},\"his\":{\"all\":%d,\"sent\":%d,\"away\":%d,\"in_our_city\":%d,\"recruits\":%d,"
        "\"fallen_at_home\":%d,\"lost_away\":%d}}\n", stage, game_time_total_months(), ours, sent, away_men(),
        fork_visit_soldiers(), our_book.recruits, our_book.fallen, our_book.gone, his_alive, his_sent, his_away, here,
        his_book.recruits, his_book.fallen, his_book.gone);
    check("the player's soldiers add up", our_book.start + our_book.recruits - our_book.fallen - our_book.gone == ours, ours);
    check("his soldiers add up", his_book.start + his_book.recruits - his_book.fallen - his_book.gone == his_alive, his_alive);
}

// attackers who fell since the last call; first = 1 only looks at who lies there already
static int fallen_attackers(int first)
{
    static unsigned char seen[10000];
    int fallen = 0;
    for (unsigned int i = 1; i < 10000; i++) {
        const figure *f = i < figure_count() ? figure_get(i) : 0;
        int corpse = f && f->state == FIGURE_STATE_ALIVE && f->type == FIGURE_ENEMY_CAESAR_LEGIONARY &&
            f->action_state == FIGURE_ACTION_149_CORPSE;
        fallen += corpse && !seen[i] && !first;
        seen[i] = corpse;
    }
    return fallen;
}

// the thickest of the different kinds on the map: a tile with as many kinds as possible near it
static int mixed_tile(int *kinds_there)
{
    int best = 0;
    *kinds_there = 0;
    for (int i = 1; i < formation_count(); i++) {
        const formation *m = formation_get(i);
        if (!m->in_use || !fork_attack_get_kind(i) || !tile_of(i)) {
            continue;
        }
        int seen[FORK_ATTACK_KINDS] = { 0 }, kinds = 0;
        for (int j = 1; j < formation_count(); j++) {
            const formation *o = formation_get(j);
            if (o->in_use && fork_attack_get_kind(j) && tile_of(j) && !figure_get(o->figures[0])->is_ghost &&
                calc_maximum_distance(m->x_home, m->y_home, o->x_home, o->y_home) <= 8) {
                kinds += !seen[fork_attack_get_kind(j)]++;
            }
        }
        if (kinds > *kinds_there) {
            *kinds_there = kinds;
            best = tile_of(i);
        }
    }
    return best;
}

static int watched_fell;
static void watch_books(void) // the months that are played when the player comes home
{
    our_alive = book(&our_book, 0);
    watched_fell += fork_opponent.phase == FORK_OPPONENT_HERE ? fallen_attackers(0) : 0;
}

// FORK_ATTACKCHECK_LOOP=1, with "opponent" on and an attack after some months: both armies out at once, then a year (11.6z h)
static void check_loop(void)
{
    int id = fork_opponent_city_id(), at_start = game_time_total_months();
    check("the setting is on and he has a city on the map", fork_features.opponent && id > 0, id);
    our_book.start = book(&our_book, 1);
    fork_visit_quietly(0, read_his_book);
    int types[FIGURE_TYPE_MAX] = { 0 };
    for (int i = 1; i < formation_count(); i++) { // one legion of each type goes
        formation *m = formation_get(i);
        m->empire_service = 0;
        if (m->in_use && m->is_legion && expedition_alive(i)) {
            printf("{\"legion\":%d,\"type\":%d,\"men\":%d,\"goes\":%d}\n", i, m->figure_type, expedition_alive(i), !types[m->figure_type]);
            if (!types[m->figure_type]++) {
                formation_toggle_empire_service(i);
            }
        }
    }
    int sent = fork_expedition_marked_soldiers(), his_sent = 0;
    loop_stage("start", 0, 0);
    check("his city is selected by a click", select_city(id), id);
    press_panel_button();
    press_purpose(0);
    press_ok();
    check("sent by clicks", fork_expedition.phase == FORK_EXPEDITION_OUT && sent > 0, sent);
    window_city_show();
    loop_stage("sent", sent, 0);
    int phase = 0, own = fork_expedition.phase, saved = 0, here_since = 0, visited = 0, pictured = 0, his_fell = 0;
    for (int tick = 0; tick < 60 * 800 && (!visited || fork_opponent_away() || fork_expedition.phase || !fork_opponent_city.attacked); tick++) {
        if (fork_opponent.phase == FORK_OPPONENT_HERE && tick % 50 == 0) {
            defend();
        }
        fork_background_tick();
        window_city_show();
        our_alive = book(&our_book, 0);
        if (phase == FORK_OPPONENT_HERE) {
            his_fell += fallen_attackers(0);
        }
        fork_opponent_city_on_frame();
        if (fork_opponent.phase != phase && fork_opponent.phase != FORK_OPPONENT_RETURNED) {
            int before = phase, left = 0;
            phase = fork_opponent.phase;
            if (phase == FORK_OPPONENT_OUT) {
                for (int i = 0; i < fork_opponent.count; i++) {
                    his_sent += fork_opponent.legions[i].sent;
                    printf("{\"his_legion\":%d,\"kind\":%d,\"men\":%d}\n", i, fork_opponent.legions[i].kind, fork_opponent.legions[i].sent);
                }
            } else if (phase == FORK_OPPONENT_HERE) {
                fallen_attackers(1);
            }
            for (int i = 0; i < fork_opponent.count; i++) {
                left += fork_opponent.legions[i].men;
            }
            loop_stage(phase == FORK_OPPONENT_OUT ? "his army leaves" : phase == FORK_OPPONENT_HERE ? "his army is here" :
                phase == FORK_OPPONENT_HOMEWARD ? "his army marches home" : "his army is home", sent, his_sent);
            if (before == FORK_OPPONENT_HERE) {
                check("his survivors and his fallen are those he sent (value: fallen)", left + his_fell == his_sent, his_fell);
            }
        } else if (fork_opponent.phase == FORK_OPPONENT_RETURNED) {
            fork_opponent_on_frame();
            phase = 0;
            loop_stage("his army is home", sent, his_sent);
        }
        here_since += fork_opponent.phase == FORK_OPPONENT_HERE;
        if (!saved && here_since > 200 && fork_expedition.phase) { // his army fights here, the player's is on its way
            char file[FORK_OPPONENT_CITY_FILE];
            int right = 0, ours = away_men(), here = his_soldiers_here(&right), months = fork_opponent_city.months;
            snprintf(file, sizeof(file), "%s", fork_opponent_city.file);
            saved = game_file_write_saved_game("loop.svx");
            fork_new_game();
            saved = saved && !fork_opponent.phase && game_file_load_saved_game("loop.svx") == FILE_LOAD_SUCCESS;
            window_city_show();
            check("saved and loaded with both armies out", saved && away_men() == ours && his_soldiers_here(&right) == here &&
                fork_opponent_city.months == months && !strcmp(file, fork_opponent_city.file) && months > 0, here);
            fallen_attackers(1);
            loop_stage("saved and loaded", sent, his_sent);
        }
        fork_expedition_on_frame();
        if (fork_visit_active()) {
            visited = 1;
            loop_stage("the player's army is in his city", sent, his_sent);
            check("all who were sent arrive", fork_visit_soldiers() == sent, fork_visit_soldiers());
            int fell = fallen_attackers(1), hits = 0, damage = 0, killed = 0, most = 1;
            for (int t = 0; t < 3000 && fork_visit_soldiers() > sent / 3; t++) {
                if (t >= 100 && t % 50 == 0) {
                    order_all(t >= 1800); // together to the middle, then to the forts
                }
                fork_background_tick();
                window_city_show();
                book(&his_book, 0);
                fell += fallen_attackers(0);
                hits += hurt_from_afar(&damage, &killed);
                int kinds, tile = t > 300 && t % 25 == 0 ? mixed_tile(&kinds) : 0;
                if (tile && kinds > most) {
                    most = kinds;
                    printf("{\"picture_of_kinds\":%d,\"tick\":%d}\n", kinds, t);
                    picture(tile);
                    pictured++;
                }
            }
            printf("{\"hits_from_afar\":%d,\"damage\":%d,\"killed\":%d,\"fallen\":%d}\n", hits, damage, killed, fell);
            int ours = 0, standing = fork_visit_soldiers();
            for (int i = 0; i < empire_object_count() && !ours; i++) {
                int city = empire_object_get(i)->type == EMPIRE_OBJECT_CITY ? empire_city_get_for_object(i) : 0;
                ours = city && empire_city_get(city)->type == EMPIRE_CITY_OURS ? city : 0;
            }
            loop_stage("before the call home", sent, his_sent);
            int here_before = fork_opponent.phase;
            watched_fell = 0;
            fork_absence_watch(watch_books);
            if (fork_visit_active()) {
                check("his map shows the city", select_city(ours), ours);
                press_panel_button();
                press_ok();
            }
            fork_absence_watch(0);
            his_fell += watched_fell;
            printf("{\"his_phase\":[%d,%d],\"his_fallen_meanwhile\":%d}\n", here_before, fork_opponent.phase, watched_fell);
            check("called home by clicks", !fork_visit_active() && fork_expedition.phase == FORK_EXPEDITION_HOMEWARD, standing);
            window_city_show();
            loop_stage("called home", sent, his_sent);
            check("survivors and fallen are those who were sent (value: fled)", away_men() + fell == sent, away_men() - standing);
            check("lost away are those who fell there", our_book.gone == fell, our_book.gone);
            if (fork_opponent.phase == FORK_OPPONENT_HERE) {
                fallen_attackers(1);
            }
        }
        if (own == FORK_EXPEDITION_HOMEWARD && !fork_expedition.phase) {
            loop_stage("the player's army is home", sent, his_sent);
        }
        own = fork_expedition.phase;
    }
    check("both armies are home", visited && fork_opponent_city.attacked && !fork_opponent_away() && !fork_expedition.phase,
        game_time_total_months() - at_start);
    check("the save on the way was made", saved, saved);
    check("pictures were taken", pictured > 0, pictured);
    for (int tick = 0, month = game_time_total_months(); tick < 13 * 1600 && game_time_total_months() < month + 12; tick++) {
        fork_background_tick();
        window_city_show();
        our_alive = book(&our_book, 0);
        fork_opponent_city_on_frame();
        fork_opponent_on_frame();
        fork_expedition_on_frame();
    }
    loop_stage("a year later", sent, his_sent);
    int walking = 0;
    for (unsigned int i = 1; i < figure_count(); i++) {
        const figure *f = figure_get(i);
        walking += f->state == FIGURE_STATE_ALIVE && figure_is_legion(f) && f->is_ghost;
    }
    check("nobody is left outside the city", !walking, walking);
    check("the city lives", city_population() > 0, city_population());
    printf("{\"done\":true,\"failures\":%d}\n", failures);
    fflush(stdout);
    exit(failures != 0);
}

static int his_treasury, take_from_him;
static int read_his_treasury(void)
{
    his_treasury = city_finance_treasury();
    return 0;
}

static int empty_his_treasury(void)
{
    city_finance_treasury_add(-city_finance_treasury());
    return ++take_from_him;
}

static const city_message *last_letter(void)
{
    const city_message *letter = 0;
    for (int i = 0; i < city_message_count(); i++) {
        const city_message *m = city_message_get(i);
        if (m->message_type == MESSAGE_CUSTOM_MESSAGE && (!letter || m->sequence > letter->sequence)) {
            letter = m;
        }
    }
    return letter;
}

static void show_letter(void)
{
    const city_message *letter = last_letter();
    window_city_show();
    if (letter) {
        window_message_dialog_show_custom_message(letter->param1, letter->year, letter->month);
        screenshot();
    }
    window_city_show();
}

static void trade_save_and_load(void)
{
    fork_opponent_trade_state before = fork_opponent_trade;
    game_file_write_saved_game("trade.svx");
    fork_new_game(); // forget it, so that it can only come from the file
    int ok = !fork_opponent_trade.clock && game_file_load_saved_game("trade.svx") == FILE_LOAD_SUCCESS;
    window_city_show();
    check("the move is saved and loaded", ok && !memcmp(&before, &fork_opponent_trade, sizeof(before)), before.kind);
}

// one line: what was traded on each route since the last call, as "route.resource.buying": units, and the amounts
static void print_trade(int month)
{
    static int last[50][RESOURCE_MAX][2];
    int limits = 0, income = 0;
    printf("{\"month\":%d,\"date\":%d,\"trade\":{", month, game_time_total_months());
    const char *comma = "";
    for (int route = 1; route < trade_route_count() && route < 50; route++) {
        for (int r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
            for (int buying = 0; buying < 2; buying++) {
                int now = trade_route_traded(route, r, buying), was = last[route][r][buying];
                int units = now < was ? now : now - was; // a new year starts at 0
                last[route][r][buying] = now;
                limits = limits * 31 + trade_route_limit(route, r, buying);
                if (units) {
                    printf("%s\"%d.%d.%d\":%d", comma, route, r, buying, units);
                    comma = ",";
                    income += buying ? units * trade_price_sell(r, 1) : 0;
                }
            }
        }
    }
    printf("},\"exports\":%d,\"limits\":%d,\"treasury\":%d,\"people\":%d}\n", income, limits, city_finance_treasury(),
        city_population());
}

static int listed_price(const fork_opponent_trade_option *options, int count, int kind, int route, int resource)
{
    int price = 0;
    for (int i = 0; i < count; i++) {
        price = options[i].kind == kind && options[i].route_id == route &&
            (kind == FORK_OPPONENT_TRADE_BLOCKADE || options[i].resource == resource) ? options[i].price : price;
    }
    return price;
}

// FORK_ATTACKCHECK_TRADE=<0 none, 1 squeeze, 2 blockade>,<save and load>,<pictures>, with "opponent" on (11.6z i)
static void check_trade(const char *mode)
{
    int kind = 0, saving = 0, pictures = 0, route = 0, resource = 0;
    sscanf(mode, "%d,%d,%d", &kind, &saving, &pictures);
    int earned = fork_opponent_trade_best_export(&route, &resource);
    check("he has a city, and the player sells something", fork_opponent_city_id() && earned, earned);
    if (failures) {
        exit(1);
    }
    static fork_opponent_trade_option options[200];
    int count = fork_opponent_trade_options(options, 200), price = 0;
    price = listed_price(options, count, kind, route, resource);
    fork_visit_quietly(0, read_his_treasury);
    int before = his_treasury, limit = trade_route_limit(route, resource, 1);
    printf("{\"options\":%d,\"route\":%d,\"resource\":%d,\"amount\":%d,\"price\":%d,\"his_treasury\":%d}\n", count, route,
        resource, limit, price, before);
    if (kind) {
        int paid = fork_opponent_trade_move(kind, route, resource);
        check("he pays the listed price", paid == price && price >= 500, paid);
        check("one move at a time", fork_opponent_trade_move(kind, route, resource) == FORK_OPPONENT_TRADE_NOT_NOW &&
            !fork_opponent_trade_options(options, 200), 0);
    } else {
        fork_visit_quietly(0, read_his_treasury); // the same loading as a move
    }
    fork_visit_quietly(0, read_his_treasury);
    check("it left his treasury once", before - his_treasury == (kind ? price : 0), before - his_treasury);
    if (pictures) {
        show_letter();
    }
    int months = kind == FORK_OPPONENT_TRADE_BLOCKADE ? 6 : 12, ordered = fork_opponent_trade.clock;
    print_trade(0);
    random_fix_stdlib_seed(1);
    random_generate_pool();
    for (int month = 1; month <= 26; month++) {
        fork_background_run_month(0);
        print_trade(month);
        if (!kind && fork_features.opponent_trade_after_months && !fork_opponent_trade.tried) {
            fork_opponent_trade_on_frame();
            if (fork_opponent_trade.tried) {
                check("the setting's move comes in its month", month == fork_features.opponent_trade_after_months &&
                    fork_opponent_trade.kind == FORK_OPPONENT_TRADE_SQUEEZE, month);
            }
        }
        if (kind && month == 2) {
            int now = trade_route_limit(route, resource, 1);
            check("the amount is reduced", now == (kind == FORK_OPPONENT_TRADE_SQUEEZE ? limit / 2 : 0), now);
            check("the route is still open", empire_city_is_trade_route_open(route), 0);
        }
        if (pictures && month == 4) {
            select_city(empire_city_get_for_trade_route(route));
            press(570, 79); // or by the first line of the list, if the city is off the map's visible part
            screenshot();
            window_city_show();
        }
        if (kind && month == months + 2) {
            check("the move is over", !fork_opponent_trade.kind, trade_route_limit(route, resource, 1));
            // the prices go by the amounts, which are the routes' own again
            count = fork_opponent_trade_options(options, 200);
            int now = listed_price(options, count, kind, route, resource);
            check("the same city again costs twice as much", now == 2 * price, now);
            int clock = fork_opponent_trade.clock;
            fork_opponent_trade.clock = ordered + 35;
            count = fork_opponent_trade_options(options, 200);
            now = listed_price(options, count, kind, route, resource);
            check("also 35 months after the order", now == 2 * price, now);
            fork_opponent_trade.clock = ordered + 36;
            count = fork_opponent_trade_options(options, 200);
            now = listed_price(options, count, kind, route, resource);
            check("after 36 months it costs what it did", now == price, now);
            fork_opponent_trade.clock = clock;
            if (pictures) {
                show_letter();
            }
        }
        if (saving && (month == 1 || month == 5 || month == months + 3)) {
            trade_save_and_load();
        }
    }
    if (kind) {
        fork_visit_quietly(0, empty_his_treasury);
        count = fork_opponent_trade_options(options, 200);
        int asked = count ? fork_opponent_trade_move(options[count - 1].kind, options[count - 1].route_id,
            options[count - 1].resource) : 0;
        check("without money he is refused", asked == FORK_OPPONENT_TRADE_NO_MONEY && !fork_opponent_trade.kind, asked);
    }
    printf("{\"done\":true,\"failures\":%d}\n", failures);
    fflush(stdout);
    exit(failures != 0);
}

// what a spy should see, counted by figures and buildings one by one
static fork_spy_facts counted;
static int count_city(void)
{
    memset(&counted, 0, sizeof(counted));
    char away[1000] = { 0 };
    for (unsigned int i = 1; i < figure_count(); i++) {
        const figure *f = figure_get(i);
        if (f->state != FIGURE_STATE_ALIVE || !figure_is_legion(f) || figure_is_dead(f)) {
            continue;
        }
        if (formation_get(f->formation_id)->in_distant_battle) {
            counted.men_away++;
            counted.legions_away += !away[f->formation_id]++;
        } else {
            counted.men_home++;
            counted.home[f->type == FIGURE_FORT_LEGIONARY ? 1 : f->type == FIGURE_FORT_INFANTRY ? 2 :
                f->type == FIGURE_FORT_JAVELIN ? 3 : f->type == FIGURE_FORT_MOUNTED ? 4 : 5]++;
        }
    }
    for (int i = 1; i < building_count(); i++) {
        const building *b = building_get(i);
        int there = b->state == BUILDING_STATE_IN_USE && !b->prev_part_building_id;
        counted.towers += there && b->type == BUILDING_TOWER;
        counted.gatehouses += there && b->type == BUILDING_GATEHOUSE;
        counted.forts += there && building_is_fort(b->type);
        counted.people += b->state == BUILDING_STATE_IN_USE && building_is_house(b->type) ? b->house_population : 0;
    }
    counted.treasury = city_finance_treasury();
    return 0;
}

static unsigned int his_file_sum(int *length)
{
    char path[100];
    snprintf(path, sizeof(path), "visit/%s", fork_opponent_city.file);
    unsigned int sum = 2166136261u;
    *length = 0;
    FILE *fp = fopen(dir_get_file_at_location(path, PATH_LOCATION_SAVEGAME), "rb");
    for (int c; fp && (c = fgetc(fp)) != EOF; ++*length) {
        sum = (sum ^ (unsigned int) c) * 16777619u;
    }
    if (fp) {
        fclose(fp);
    }
    return sum;
}

static void press_spy_button(int alone)
{
    press(screen_width() / 2 + (alone ? -115 : 40), screen_height() - 36); // the trade's button is to its right
}

static void letter_text(char *text, int size)
{
    const city_message *letter = last_letter();
    *text = 0;
    if (letter) {
        encoding_to_utf8(custom_messages_get_text(custom_messages_get(letter->param1)), text, size, 0);
    }
}

// a month in the player's city with everything of the opponent's
static void spy_month(void)
{
    for (int month = game_time_total_months(), tick = 0; tick < 3000 && game_time_total_months() == month; tick++) {
        fork_background_tick();
        window_city_show();
        if (fork_opponent.phase == FORK_OPPONENT_HERE && tick % 50 == 0) {
            defend();
        }
    }
    fork_opponent_on_frame();
    fork_spy_on_frame();
}

static void has(const char *what, const char *text, const char *format, int number)
{
    char part[100];
    if (!number && !strncmp(format, "%d", 2)) {
        snprintf(part, sizeof(part), "no%s", format + 2);
    } else {
        snprintf(part, sizeof(part), format, number);
    }
    check(what, strstr(text, part) != 0, number);
}

// sends one by clicks, waits, and compares the letter with his file
static void spy_round(int caught, int saving, int pictures)
{
    int id = fork_opponent_city_id(), before = city_finance_treasury(), length = 0, length_after = 0;
    int marked = fork_expedition_marked_soldiers() > 0 && !fork_expedition.phase;
    fork_spy_force(caught);
    check("his city is selected by a click", select_city(id), id);
    if (pictures) {
        screenshot();
    }
    press_spy_button(!marked);
    check("the button asks first", window_is(WINDOW_POPUP_DIALOG) && !fork_opponent_spy.away, 0);
    if (pictures) {
        screenshot();
    }
    press_ok();
    check("after yes he is away and paid", fork_opponent_spy.away && before - city_finance_treasury() == FORK_SPY_PRICE,
        before - city_finance_treasury());
    press_spy_button(!marked);
    check("only one at a time", window_is(WINDOW_EMPIRE) && before - city_finance_treasury() == FORK_SPY_PRICE, 0);
    if (pictures) {
        screenshot();
    }
    window_city_show();
    const city_message *old = last_letter();
    int sequence = old ? old->sequence : -1, months = 0;
    unsigned int sum = 0;
    while (fork_opponent_spy.away && months < 6) {
        sum = his_file_sum(&length);
        spy_month();
        months++;
        if (saving && months == 1) {
            fork_opponent_spy_state state = fork_opponent_spy;
            game_file_write_saved_game("spy.svx");
            fork_new_game();
            int ok = !fork_opponent_spy.away && game_file_load_saved_game("spy.svx") == FILE_LOAD_SUCCESS;
            window_city_show();
            check("saved and loaded while he is away", ok && !memcmp(&state, &fork_opponent_spy, sizeof(state)),
                state.months_left);
        }
    }
    unsigned int sum_after = his_file_sum(&length_after);
    check("the letter comes after three months", months == 3 && last_letter() && (int) last_letter()->sequence != sequence, months);
    check("his file is the same byte for byte (value: bytes)", length > 1000 && length == length_after && sum == sum_after, length);
    char text[1000];
    letter_text(text, sizeof(text));
    printf("{\"letter\":\"%s\"}\n", text);
    if (caught) {
        check("the letter says he was caught", strstr(text, "seized") && !strstr(text, "soldiers"), 0);
        check("it is remembered with its date", fork_opponent_spy.caught == 1 && fork_opponent_spy.caught_year == game_time_year() &&
            fork_opponent_spy.caught_month == game_time_month(), fork_opponent_spy.caught);
    } else {
        fork_visit_quietly(0, count_city);
        printf("{\"men_home\":%d,\"kinds\":[%d,%d,%d,%d,%d],\"legions_away\":%d,\"men_away\":%d,\"forts\":%d,\"towers\":%d,"
            "\"gatehouses\":%d,\"people\":%d,\"treasury\":%d}\n", counted.men_home, counted.home[1], counted.home[2], counted.home[3],
            counted.home[4], counted.home[5], counted.legions_away, counted.men_away, counted.forts, counted.towers,
            counted.gatehouses, counted.people, counted.treasury);
        has("soldiers at home", text, counted.men_home ? "stand %d soldiers ready" : "stands not one soldier", counted.men_home);
        has("infantry", text, counted.home[2] ? "%d infantrym" : "In ", counted.home[2]);
        has("javelin throwers", text, counted.home[3] ? "%d javelin" : "In ", counted.home[3]);
        has("horsemen", text, counted.home[4] ? "%d horsem" : "In ", counted.home[4]);
        has("archers", text, counted.home[5] ? "%d archer" : "In ", counted.home[5]);
        has("legions away", text, counted.legions_away ? "Away from the city: %d legion" : "No legion is away", counted.legions_away);
        has("men away", text, counted.legions_away ? "with %d m" : "No legion is away", counted.men_away);
        has("forts", text, "%d fort", counted.forts);
        has("towers", text, "%d tower", counted.towers);
        has("gatehouses", text, "%d gatehouse", counted.gatehouses);
        has("people", text, "About %d people", (counted.people + 50) / 100 * 100);
        has("treasury", text, "about %d Dn", counted.treasury < 10000 ? (counted.treasury + 50) / 100 * 100 :
            (counted.treasury + 500) / 1000 * 1000);
    }
    if (pictures || caught) {
        show_letter();
    }
}

static int read_him(void)
{
    his_treasury = city_finance_treasury();
    return 0;
}

// FORK_ATTACKCHECK_SPY=1, with "opponent" on (11.6z j)
static void check_spy(void)
{
    check("the setting is on and he has a city on the map", fork_opponent_city_id() > 0, fork_opponent_city_id());
    int marked = 0;
    for (int i = 1; i < formation_count(); i++) {
        formation *m = formation_get(i);
        m->empire_service = 0;
        if (m->in_use && m->is_legion && marked < 3 && expedition_alive(i)) {
            formation_toggle_empire_service(i);
            marked++;
        }
    }
    spy_round(0, 0, 1);
    spy_round(1, 1, 0);
    int sent = fork_opponent_attack(0, 3);
    check("three of his legions leave", sent > 0 && fork_opponent.count == 3, sent);
    spy_round(0, 1, 0);
    check("the letter knew of all three", counted.legions_away >= 3, counted.legions_away);
    // without money: the game's own limit is a debt of 5,000
    int treasury = city_finance_treasury();
    city_finance_treasury_add(-5000 - treasury);
    select_city(fork_opponent_city_id());
    press_spy_button(fork_expedition_marked_soldiers() == 0);
    press_ok();
    check("without money he stays", !fork_opponent_spy.away && city_finance_treasury() == -5000, city_finance_treasury());
    city_finance_treasury_add(treasury + 5000);
    window_city_show();
    // his spy
    char text[1000], part[100];
    fork_visit_quietly(0, read_him);
    int before = his_treasury;
    fork_spy_force(0);
    count_city();
    int result = fork_spy_his(text, sizeof(text));
    fork_visit_quietly(0, read_him);
    printf("{\"his_report\":\"%s\"}\n", text);
    check("his spy is paid from his treasury", result == 1 && before - his_treasury == FORK_SPY_PRICE, before - his_treasury);
    has("our soldiers", text, "stand %d soldiers ready", counted.men_home);
    has("our forts", text, "%d fort", counted.forts);
    snprintf(part, sizeof(part), "%d tower%s and %d gatehouse", counted.towers, counted.towers == 1 ? "" : "s", counted.gatehouses);
    check("our towers and gatehouses", strstr(text, part) != 0, counted.towers);
    has("our people", text, "About %d people", (counted.people + 50) / 100 * 100);
    fork_spy_force(1);
    const city_message *old = last_letter();
    int sequence = old ? old->sequence : -1;
    result = fork_spy_his(text, sizeof(text));
    check("caught: no report, but a letter", result == FORK_SPY_CAUGHT && !*text && (int) last_letter()->sequence != sequence, result);
    letter_text(text, sizeof(text));
    printf("{\"letter\":\"%s\"}\n", text);
    fork_visit_quietly(0, empty_his_treasury);
    check("without money he sends none", fork_spy_his(text, sizeof(text)) == FORK_SPY_NO_MONEY, 0);
    fork_spy_neighbour(text, sizeof(text));
    printf("{\"neighbour\":\"%s\"}\n", text);
    check("a neighbour doesn't count soldiers", *text && !strstr(text, "soldiers ready"), 0);
    printf("{\"done\":true,\"failures\":%d}\n", failures);
    fflush(stdout);
    exit(failures != 0);
}

// FORK_ATTACKCHECK_SPY=2: two years with spies both ways, both armies out, his attack and his trade move of the settings
static void check_all_levers(void)
{
    int spies = 0, his = 0, battles = 0, trades = 0, attacks = 0, sent = 0;
    for (int i = 1; i < formation_count(); i++) {
        formation *m = formation_get(i);
        m->empire_service = 0;
        if (m->in_use && m->is_legion && sent < 3 && expedition_alive(i)) {
            formation_toggle_empire_service(i);
            sent++;
        }
    }
    sent = fork_expedition_start(0);
    for (int month = 1; month <= 24; month++) {
        spies += fork_spy_can_send() && fork_spy_send();
        spy_month();
        int attacked = fork_opponent_city.attacked, tried = fork_opponent_trade.tried;
        fork_opponent_city_on_frame();
        fork_opponent_trade_on_frame();
        attacks += fork_opponent_city.attacked > attacked;
        trades += fork_opponent_trade.tried > tried;
        if (month % 5 == 0) {
            char text[1000];
            his += fork_spy_his(text, sizeof(text)) >= 0;
        }
        fork_expedition_on_frame();
        if (fork_visit_active()) {
            battles++;
            for (int t = 0; t < 1500 && fork_visit_soldiers(); t++) {
                if (t >= 100 && t % 50 == 0) {
                    order_all(0);
                }
                fork_background_tick();
                window_city_show();
            }
            fork_visit_home();
            window_city_show();
        }
        printf("{\"month\":%d,\"treasury\":%d,\"people\":%d,\"away\":%d,\"his_phase\":%d,\"trade\":%d,\"spy_months\":%d,\"caught\":%d}\n",
            month, city_finance_treasury(), city_population(), fork_expedition.phase, fork_opponent.phase,
            fork_opponent_trade.kind, fork_opponent_spy.away ? fork_opponent_spy.months_left : -1, fork_opponent_spy.caught);
    }
    check("the player's legions marched and fought", sent > 0 && battles == 1, sent);
    check("his attack came", attacks == 1, attacks);
    check("his trade move came", trades == 1, trades);
    check("spies were sent (value)", spies >= 5, spies);
    check("his spies too (value)", his >= 3, his);
    check("the city lives", city_population() > 0, city_population());
    printf("{\"done\":true,\"failures\":%d}\n", failures);
    fflush(stdout);
    exit(failures != 0);
}

// 12 months and until all are home, with tools/agent/opponent.py beside the game: FORK_ATTACKCHECK_LIVING=1; 2 when it is
// killed on the way (11.6z k4)
static struct {
    int month;
    int people;
    int treasury;
    int year;
    int sundries[2]; // this year, last year
    int legions_away;
    int men;
    int letters;
} him;

static int look_at_him(void)
{
    fork_spy_facts facts;
    fork_spy_look(&facts);
    him.month = game_time_total_months();
    him.people = facts.people;
    him.treasury = facts.treasury;
    him.year = game_time_year();
    him.sundries[0] = city_finance_overview_this_year()->expenses.sundries;
    him.sundries[1] = city_finance_overview_last_year()->expenses.sundries;
    him.legions_away = facts.legions_away;
    him.men = facts.men_home + facts.men_away;
    him.letters = 0;
    for (int i = 0; i < city_message_count(); i++) {
        him.letters += city_message_get(i)->message_type == MESSAGE_CUSTOM_MESSAGE;
    }
    return 0;
}

static int look_for_month(int month, double wait) // the program may need a moment
{
    double start = seconds();
    int result = fork_visit_quietly(0, look_at_him);
    while (result >= 0 && him.month < month && seconds() - start < wait) {
        usleep(100000);
        result = fork_visit_quietly(0, look_at_him);
    }
    return result;
}

// what he paid is still in his books after the program has played on (they only grow within a year)
static void check_books(int paid_year, int sundries)
{
    int now = him.sundries[him.year != paid_year];
    check("the payment is still in his books a month later", now >= sundries, now - sundries);
}

static void check_living(int killed)
{
    int id = fork_opponent_city_id(), marked = 0, letters = 0, paid = 0, bribe = 0, battles = 0, came = 0, met = 0;
    check("the setting is on and he has a city on the map", fork_features.opponent && id > 0, id);
    if (failures) {
        exit(1);
    }
    fork_visit_write_clock();
    int start = game_time_total_months() - fork_opponent_city.months, wait = killed ? 0 : 10;
    fork_visit_quietly(0, look_at_him);
    int his_start = him.month, people = him.people, treasury = him.treasury, away = him.legions_away;
    int his_letters = him.letters, returned = 0, lost = 0, sent = 0, spied = 0, before_return = 0, books = 0, books_year = 0;
    for (int i = 1; i < formation_count(); i++) {
        formation *m = formation_get(i);
        m->empire_service = 0;
        if (m->in_use && m->is_legion && marked < 3 && expedition_alive(i)) {
            formation_toggle_empire_service(i);
            marked++;
        }
    }
    int ours = fork_expedition_start(0);
    fork_spy_force(0);
    for (int month = 1; month <= 24 && (month <= 12 || fork_opponent_away() || fork_expedition.phase || fork_opponent_spy.away); month++) {
        for (int now = game_time_total_months(), tick = 0; tick < 3000 && game_time_total_months() == now; tick++) {
            fork_background_tick();
            window_city_show();
            if (fork_opponent.phase == FORK_OPPONENT_HERE && tick % 50 == 0) {
                defend();
            }
        }
        fork_opponent_city_on_frame();
        if (fork_opponent.phase == FORK_OPPONENT_RETURNED) {
            look_for_month(his_start + fork_opponent_city.months, wait);
            before_return = him.men;
            lost = sent;
            for (int i = 0; i < fork_opponent.count; i++) {
                lost -= fork_opponent.legions[i].men;
            }
            fork_opponent_on_frame();
            fork_visit_quietly(0, look_at_him);
            check("his army is back in his file, the fallen are gone (value: fallen)", fork_opponent.phase == FORK_OPPONENT_NONE &&
                him.legions_away == away && him.men == before_return - lost, lost);
            returned = 1;
        }
        if (month == 1) {
            check("a spy is sent", fork_spy_send(), 0);
        } else if (month == 2) { // without waiting for the program: they may meet
            sent = fork_opponent_attack(0, 3);
            check("his attack leaves", sent > 0, sent);
        } else if (month == 3) {
            int route_id = 0, resource = 0;
            look_for_month(his_start + fork_opponent_city.months, wait);
            int before = him.treasury;
            bribe = fork_opponent_trade_best_export(&route_id, &resource) ?
                fork_opponent_trade_move(FORK_OPPONENT_TRADE_SQUEEZE, route_id, resource) : 0;
            fork_visit_quietly(0, look_at_him);
            check("the squeeze is paid from his treasury", bribe > 0 && (killed || before - him.treasury == bribe), before - him.treasury);
        } else if (month == 6) {
            char text[1000];
            paid = fork_spy_his(text, sizeof(text)) >= 0 ? FORK_SPY_PRICE : 0;
            check("his spy is paid", paid > 0, paid);
        }
        if (month == 3 || month == 6) {
            fork_visit_quietly(0, look_at_him);
            books = him.sundries[0];
            books_year = him.year;
        } else if (!killed && (month == 4 || month == 7)) {
            look_for_month(his_start + fork_opponent_city.months, wait);
            check_books(books_year, books);
        }
        int spy = fork_opponent_spy.away;
        fork_spy_on_frame();
        if (spy && !fork_opponent_spy.away) {
            char text[1000];
            letter_text(text, sizeof(text));
            spied = strstr(text, "soldiers ready") || strstr(text, "not one soldier");
            printf("{\"letter\":\"%s\"}\n", text);
        }
        for (int tries = 0; tries < 40 && fork_expedition.phase == FORK_EXPEDITION_ARRIVED && !fork_visit_active(); tries++) {
            fork_expedition_on_frame();
            met += !fork_visit_active();
        }
        if (fork_visit_active()) {
            battles++;
            check("the player's men are in his city", fork_visit_soldiers() == ours, fork_visit_soldiers());
            for (int t = 0; t < 1500 && fork_visit_soldiers(); t++) {
                if (t >= 100 && t % 50 == 0) {
                    order_all(0);
                }
                fork_background_tick();
                window_city_show();
            }
            fork_visit_home();
            window_city_show();
        }
        if (!killed && month > 2 && fork_opponent.phase != FORK_OPPONENT_NONE) {
            look_for_month(his_start + fork_opponent_city.months, wait);
            if (him.legions_away != away + 3) {
                check("his three legions stay away in his file", 0, him.legions_away);
            }
        } else {
            usleep(killed ? 300000 : 900000);
        }
        fork_visit_quietly(0, look_at_him);
        came |= fork_opponent.phase >= FORK_OPPONENT_HERE;
        printf("{\"month\":%d,\"his_month\":%d,\"lived\":%d,\"people\":%d,\"treasury\":%d,\"men\":%d,\"away\":%d,\"sundries\":%d,"
            "\"phase\":%d,\"our_phase\":%d}\n", fork_opponent_city.months, him.month - his_start, fork_opponent_city.lived, him.people,
            him.treasury, him.men, him.legions_away, him.sundries[0], fork_opponent.phase, fork_expedition.phase);
    }
    int months = fork_opponent_city.months;
    look_for_month(his_start + months, wait);
    letters = him.letters - his_letters;
    check("the months add up", months == game_time_total_months() - start && months >= 12, months);
    if (!killed) {
        check("his city is at the same month", him.month - his_start == months, him.month - his_start);
    }
    check("his city has changed (value: people)", him.people != people && him.treasury != treasury, him.people - people);
    check("his attack came and is home", came && returned, came);
    check("the spy reported", spied, spied);
    check("one battle in his city", battles == 1, battles);
    check("his file has no letters of the player's", letters == 0, letters);
    printf("{\"done\":true,\"failures\":%d,\"bribe\":%d,\"spy\":%d,\"waited_frames\":%d}\n", failures, bribe, paid, met);
    fflush(stdout);
    exit(failures != 0);
}

// Months with tools/agent/opponent.py --mind beside the game, he decides (11.6z k5): FORK_ATTACKCHECK_MIND=<months>[,<go back
// after them to this month>,<seconds a month for his answers>]. The player sends spies and once his men; each order is counted in his books
static void mind_look(void)
{
    fork_visit_quietly(0, look_at_him);
}

static int mind_file(const char *folder, const char *name, char *text, size_t size)
{
    char path[1300];
    snprintf(path, sizeof(path), "%s/%s", folder, name);
    FILE *fp = fopen(path, "rb");
    size_t length = fp ? fread(text, 1, size - 1, fp) : 0;
    text[length] = 0;
    if (fp) {
        fclose(fp);
    }
    return (int) length;
}

static int own_men(void)
{
    fork_spy_facts facts;
    fork_spy_look(&facts);
    return facts.men_home + facts.men_away;
}

static void shift_hidden(int by) // what only a spy could see
{
    city_finance_treasury_add(by);
    city_data.population.population += by;
    city_data.resource.food_supply_months += by;
    for (int i = 1; i < formation_count(); i++) {
        formation *m = formation_get(i);
        if (m->in_use && m->is_legion) {
            m->in_distant_battle = !m->in_distant_battle;
            m->morale += by > 0 ? 1 : -1;
        }
    }
}

// The view may hold nothing hidden of the player's city: it stays the same, letter by letter, when all of that is another. Digits
// aren't compared, as an army that was seen may by right have as many men as there are. @return 1 if it tells, -1 if a spy's
// report wouldn't have changed either, then this shows nothing
static int view_tells(void)
{
    static char report[2][sizeof(fork_opponent_mind.report)];
    int tells = 0;
    for (int tries = 0; tries < 5; tries++) { // his own means may change meanwhile, by the program
        char *before = fork_opponent_mind_view_text();
        fork_spy_his_report(0, report[0], sizeof(report[0]));
        shift_hidden(3777);
        char *shifted = fork_opponent_mind_view_text();
        fork_spy_his_report(0, report[1], sizeof(report[1]));
        shift_hidden(-3777);
        char *after = fork_opponent_mind_view_text();
        int quiet = !strcmp(before, after);
        tells = !strcmp(report[0], report[1]) ? -1 : strcmp(before, shifted) != 0 || strstr(before, "\"spy_report\"");
        free(before);
        free(shifted);
        free(after);
        if (quiet) {
            break;
        }
    }
    return tells;
}

static void check_mind(const char *settings)
{
    int months = atoi(settings), back = strchr(settings, ',') ? atoi(strchr(settings, ',') + 1) : 0;
    const char *third = strrchr(settings, ',');
    double wait = third && third != strchr(settings, ',') ? atof(third + 1) : 1.5;
    int counts[6][2] = { { 0 } }, orders = 0, tells = 0, letters = city_message_count(), saved_events = 0, wrong_books = 0;
    int limit = months, went_back = 0, last = fork_opponent_mind.n.answered, events = 0, twice = 0;
    static fork_opponent_mind_state then, before_same;
    static char memory[4000000], kept[4000000];
    struct { int month, people, treasury, men, clock, kept; } was = { 0 };
    char folder[1100] = "", name[200];
    check("he decides", fork_features.opponent_decides && fork_opponent_city_id(), 0);
    for (int month = 1; month <= limit; month++) {
        for (int i = 0; month == 4 && !went_back && i < formation_count(); i++) {
            formation *m = formation_get(i);
            if (i && m->in_use && m->is_legion && !m->empire_service && i < 6) {
                formation_toggle_empire_service(i);
            }
        }
        if (month == 4 && !went_back) {
            check("the player's men march (value)", fork_expedition_start(0) > 0, fork_expedition.count);
        }
        if (month % 5 == 0) {
            fork_spy_send();
        }
        int before_men = 0, fallen = 0;
        spy_month();
        if (fork_opponent.phase == FORK_OPPONENT_RETURNED) {
            mind_look();
            before_men = him.men;
            for (int i = 0; i < fork_opponent.count; i++) {
                fallen += fork_opponent.legions[i].sent - fork_opponent.legions[i].men;
            }
            fork_opponent_on_frame();
            mind_look();
            check("his army is back, the fallen are gone (value: fallen)", him.men == before_men - fallen, fallen);
        }
        for (int i = 0; i < 20 && fork_expedition.phase == FORK_EXPEDITION_ARRIVED && !fork_visit_active(); i++) {
            fork_expedition_on_frame();
        }
        if (fork_visit_active()) {
            for (int t = 0; t < 1500 && fork_visit_soldiers(); t++) {
                if (t >= 100 && t % 50 == 0) {
                    order_all(0);
                }
                fork_background_tick();
                window_city_show();
            }
            fork_visit_home();
            window_city_show();
        }
        for (double begin = seconds(); seconds() - begin < wait;) { // he answers in his own time
            usleep(100000);
            fork_opponent_city_on_frame();
            if (!fork_opponent_mind_read_orders()) {
                continue;
            }
            mind_look();
            int treasury = him.treasury, away = him.legions_away, move = fork_opponent_mind.n.move;
            for (int i = 0; i < 2 && fork_opponent_mind.n.waiting; i++) {
                fork_opponent_mind_on_frame();
            }
            if (fork_opponent_mind.n.waiting) {
                break; // his city was in use: next month
            }
            mind_look();
            int price = move == FORK_OPPONENT_MOVE_ATTACK || move == FORK_OPPONENT_MOVE_RAID ? 0 : fork_opponent_mind.n.price;
            static const char *causes[] = { "", "attack", "squeeze", "blockade", "spy", "raid" };
            char city[FILE_NAME_MAX];
            int paid = 0; // by the ledger: between two looks at his city the program may have played a month
            int written = fork_opponent_ledger_last(fork_visit_path(fork_opponent_city.file, city), causes[move], &paid);
            paid = fork_opponent_mind.n.done ? paid : 0;
            int right = (!fork_opponent_mind.n.done || (written && paid == price)) && (him.legions_away > away) ==
                (fork_opponent_mind.n.done && (move == FORK_OPPONENT_MOVE_ATTACK || move == FORK_OPPONENT_MOVE_RAID));
            wrong_books += !right;
            orders++;
            twice += fork_opponent_mind.n.order == last;
            last = fork_opponent_mind.n.order;
            counts[move][fork_opponent_mind.n.done]++;
            printf("{\"order\":%d,\"move\":%d,\"done\":%d,\"text\":\"%s\",\"paid\":%d,\"looks\":%d,\"books\":%d}\n", last, move,
                fork_opponent_mind.n.done, fork_opponent_mind.answer, paid, treasury - him.treasury, right);
            if (month % 4 == 0 || orders == 2) { // saved and loaded in the same month: nothing lost, nothing twice
                before_same = fork_opponent_mind;
                game_file_write_saved_game("mind-same.svx");
                game_file_load_saved_game("mind-same.svx");
                window_city_show();
                fork_opponent_city_on_frame();
                mind_look();
                check("saved and loaded: orders and events are the same (his money: the ledger)",
                    !memcmp(&before_same, &fork_opponent_mind, sizeof(then)), fork_opponent_mind.n.order);
            }
        }
        for (int i = 0; i < fork_opponent_mind.n.event_count; i++) {
            fork_opponent_event *event = &fork_opponent_mind.n.events[i];
            twice += i && event->number != event[-1].number + 1;
            if (event->number > events) {
                events = event->number;
                printf("{\"event\":%d,\"kind\":%d,\"values\":[%d,%d,%d,%d],\"month\":%d}\n", event->number, event->kind,
                    event->values[0], event->values[1], event->values[2], event->values[3], month);
            }
        }
        if (!*fork_opponent_mind.report && view_tells()) {
            char *text = fork_opponent_mind_view_text();
            tells++;
            printf("{\"tells\":%s}\n", text);
            free(text);
        }
        mind_look();
        printf("{\"month\":%d,\"clock\":%d,\"his_month\":%d,\"people\":%d,\"treasury\":%d,\"men\":%d,\"away\":%d,\"own_men\":%d}\n", month,
            fork_opponent_city.months, him.month, him.people, him.treasury, him.men, him.legions_away, own_men());
        if (getenv("FORK_ATTACKCHECK_PICTURES") && month == months / 2) { // the player's city, and his on the empire map
            window_city_show();
            screenshot();
            select_city(fork_opponent_city_id());
            screenshot();
            window_city_show();
        }
        if (back && !went_back && month == back) {
            usleep(1500000); // he is up to date, and nothing more is on its way
            mind_look();
            check("a game is saved", game_file_write_saved_game("mind-back.svx"), fork_opponent_city.kept);
            was.month = him.month, was.people = him.people, was.treasury = him.treasury, was.men = him.men;
            was.clock = fork_opponent_city.months, was.kept = fork_opponent_city.kept;
            then = fork_opponent_mind;
            saved_events = fork_opponent_mind.n.last_event;
        }
        if (back && !went_back && month == months) {
            went_back = 1;
            limit += 6;
            events = saved_events;
            check("the earlier game is loaded", game_file_load_saved_game("mind-back.svx") == FILE_LOAD_SUCCESS, was.kept);
            window_city_show();
            fork_opponent_city_on_frame();
            mind_look();
            check("his date is that month's", him.month == was.month && fork_opponent_city.months == was.clock, him.month - was.month);
            check("his people", him.people == was.people, him.people);
            check("his treasury", him.treasury == was.treasury, him.treasury);
            check("his men", him.men == was.men, him.men);
            check("his orders and events in the game", !memcmp(&then, &fork_opponent_mind, sizeof(then)), then.n.order);
            last = then.n.answered;
            usleep(1000000);
            mind_file("visit", "state", folder, sizeof(folder));
            folder[strcspn(folder, "\n")] = 0;
            for (int i = 0; i < 2; i++) {
                snprintf(name, sizeof(name), "%s/%s", fork_opponent_city.file, i ? "mind.json" : "memory.pickle");
                int length = mind_file(folder, name, memory, sizeof(memory));
                snprintf(name, sizeof(name), "%s/%d.%s", fork_opponent_city.file, was.kept, i ? "mind" : "memory");
                int same = mind_file("visit/kept", name, kept, sizeof(kept)) == length && length && !memcmp(memory, kept, length);
                check(i ? "his memory of the rival (value: bytes)" : "the autopilot's memory (value: bytes)", same, length);
            }
            fork_opponent_city.kept = 0;
        }
    }
    static const char *names[] = { "none", "attack", "squeeze", "blockade", "spy", "raid" };
    for (int i = 1; i < 6; i++) {
        printf("{\"kind\":\"%s\",\"done\":%d,\"refused\":%d}\n", names[i], counts[i][1], counts[i][0]);
    }
    mind_look();
    check("no order or event came twice or was lost", twice == 0, twice);
    check("every order's money and men are in his file", wrong_books == 0, wrong_books);
    check("no hidden number in the view before a spy's report", tells == 0, tells);
    check("letters came (value)", city_message_count() > letters, city_message_count() - letters);
    printf("{\"done\":true,\"failures\":%d,\"orders\":%d,\"counts\":%d}\n", failures, orders, went_back);
    fflush(stdout);
    exit(failures != 0);
}

// ---- the player hurts his trade (11.6z m) ----

static struct {
    int month;
    int route; // his best export
    int resource;
    int earned;
    int limit;
    int open;
    fork_trade_mark mark;
} theirs;

static int look_at_trade(void)
{
    if (theirs.month < 0) {
        theirs.earned = fork_opponent_trade_best_export(&theirs.route, &theirs.resource);
    }
    theirs.mark = fork_trade_marked;
    theirs.limit = trade_route_limit(theirs.route, theirs.resource, 1);
    int city_id = empire_city_get_for_trade_route(theirs.route);
    theirs.open = city_id && empire_city_get(city_id)->is_open;
    print_trade(theirs.month);
    return 0;
}

static void hurt_frame(void)
{
    window_city_show();
    fork_opponent_city_on_frame();
    fork_opponent_trade_on_frame();
}

// opens the list and picks a line; 1 if the yes/no window came. Then yes
static int press_trade(int index, int count, int pictures)
{
    int marked = fork_expedition_marked_soldiers() > 0;
    select_city(fork_opponent_city_id());
    if (pictures) {
        screenshot();
    }
    press(screen_width() / 2 + (marked ? 275 : 120), screen_height() - 36);
    if (!window_is(WINDOW_SELECT_LIST)) {
        return 0;
    }
    if (pictures) {
        screenshot();
    }
    press(screen_width() / 2 + (marked ? 165 : 10) + 50, screen_height() - 49 - (20 * count + 24) + 17 + 20 * index);
    if (!window_is(WINDOW_POPUP_DIALOG)) {
        return 0;
    }
    if (pictures) {
        screenshot();
    }
    press_ok();
    return 1;
}

static int view_has(const char *kind)
{
    char *text = fork_opponent_mind_view_text(), key[50];
    snprintf(key, sizeof(key), "\"%s\"", kind);
    char *found = strstr(text, key);
    if (found) {
        while (found > text && *found != '{') {
            found--;
        }
        printf("{\"event\":%.*s}}\n", (int) strcspn(found, "}"), found);
    }
    free(text);
    return found != 0;
}

// FORK_ATTACKCHECK_HURT=<0 none, 1 squeeze, 2 blockade>,<saves and going back>,<pictures>,<seconds to wait for the program>
static void check_hurt(const char *mode)
{
    int kind = 0, saving = 0, pictures = 0, wait = 0;
    sscanf(mode, "%d,%d,%d,%d", &kind, &saving, &pictures, &wait);
    random_fix_stdlib_seed(1);
    random_generate_pool();
    hurt_frame();
    fork_visit_write_clock();
    look_for_month(0, 0);
    int start = him.month;
    theirs.month = -1;
    fork_visit_quietly(0, look_at_trade);
    int limit = theirs.limit, before = city_finance_treasury();
    fork_player_trade_choice choices[FORK_PLAYER_TRADE_CHOICES];
    int count = fork_player_trade_choices(choices), index = -1;
    for (int i = 0; i < count; i++) {
        printf("{\"choice\":\"%s %s\",\"kind\":%d,\"price\":%d}\n", choices[i].city, choices[i].good, choices[i].move.kind,
            choices[i].move.price);
        index = choices[i].move.kind == (kind ? kind : 1) && choices[i].move.route_id == theirs.route &&
            (kind == 2 || choices[i].move.resource == theirs.resource) ? i : index;
    }
    printf("{\"route\":%d,\"resource\":%d,\"earned\":%d,\"limit\":%d}\n", theirs.route, theirs.resource, theirs.earned, limit);
    check("his best export is among at most six choices", index >= 0 && count <= FORK_PLAYER_TRADE_CHOICES, count);
    if (index < 0) {
        exit(1);
    }
    int price = choices[index].move.price;
    if (kind) {
        city_finance_treasury_add(-6000 - before);
        int asked = press_trade(index, count, 0);
        check("without money he is refused, and pays nothing", asked && !fork_player_trade.move.kind &&
            city_finance_treasury() == -6000, city_finance_treasury());
        city_finance_treasury_add(before + 6000);
        asked = press_trade(index, count, pictures);
        check("the clicks reach the question and the move", asked && fork_player_trade.move.kind == kind, asked);
        check("paid once, at the listed price", before - city_finance_treasury() == price, before - city_finance_treasury());
        if (pictures) {
            screenshot();
        }
        check("no second move while it runs", !press_trade(index, count, 0) && !fork_player_trade_choices(choices) &&
            before - city_finance_treasury() == price, 0);
        check("he hears of it", view_has("trade_hurt"), 0);
    }
    window_city_show();
    int length = kind == 2 ? 6 : 12, went_back = 0;
    for (int month = 1; month <= 26; month++) {
        fork_background_run_month(0);
        hurt_frame();
        fork_visit_write_clock();
        if (wait) {
            check("his city lives on", look_for_month(start + month, wait) == 0 && him.month == start + month, him.month - start - month);
            hurt_frame();
        }
        theirs.month = month;
        fork_visit_quietly(0, look_at_trade);
        if (kind) {
            int holds = month >= 2 && month < length + 2;
            int right = theirs.mark.kind == (holds ? kind : 0) && (wait ||
                theirs.limit == (!holds ? limit : kind == 2 ? 0 : limit / 2)) && theirs.open;
            check("his city's amount is as it should be", right, month);
        }
        if (kind && month == length + 2) {
            check("he hears that it is over", !fork_player_trade.move.kind && view_has("trade_free"), 0);
            count = fork_player_trade_choices(choices);
            check("the next costs twice as much", count && (wait || choices[index].move.price == 2 * price), choices[index].move.price);
            int clock = fork_player_trade.move.clock;
            fork_player_trade.move.clock = 36;
            fork_player_trade_choices(choices);
            check("after 36 months it costs what it did", wait || choices[index].move.price == price, choices[index].move.price);
            fork_player_trade.move.clock = clock;
        }
        if (saving && (month == 1 || month == 4)) {
            game_file_write_saved_game(month == 1 ? "hurt-1.svx" : "hurt-4.svx");
        }
        int back = !saving ? 0 : month == 5 && !went_back ? 1 : month == length + 3 && went_back == 1 ? 4 : 0;
        if (back) {
            int ledger = city_finance_treasury();
            fork_new_game();
            game_file_load_saved_game(back == 1 ? "hurt-1.svx" : "hurt-4.svx");
            hurt_frame();
            fork_visit_quietly(0, look_at_trade);
            check("back in an earlier game: his city is as it was then", fork_player_trade.move.kind == kind &&
                fork_player_trade.move.clock == back && theirs.mark.kind == (back == 4 ? kind : 0), back);
            printf("{\"treasury\":%d,\"then\":%d}\n", ledger, city_finance_treasury());
            month = back;
            went_back++;
        }
    }
    printf("{\"done\":true,\"failures\":%d}\n", failures);
    fflush(stdout);
    exit(failures != 0);
}

// the garrison is cut to this many men, or left as it is (-1)
static void garrison(int men)
{
    if (men < 0) {
        return;
    }
    fill_forts();
    int left = men;
    for (unsigned int i = 1; i < figure_count(); i++) {
        figure *f = figure_get(i);
        if (f->state == FIGURE_STATE_ALIVE && figure_is_legion(f) && left-- <= 0) {
            figure_delete(f);
        }
    }
    formation_calculate_figures();
}

// the city around the held place, without a message
static void picture_of_place(const char *what)
{
    window_city_show();
    city_view_go_to_grid_offset(map_grid_offset(fork_conquest.x + fork_conquest.size / 2, fork_conquest.y + fork_conquest.size / 2));
    screenshot();
    printf("{\"picture\":\"%s\"}\n", what);
}

static void show_and_save(const char *what)
{
    show_letter();
    screenshot();
    printf("{\"picture\":\"%s\"}\n", what);
    window_city_show();
}

// one line a day: who stands near the place and which soldiers of the city still count (FORK_ATTACKCHECK_TRACE)
static void print_day(void)
{
    static int last = -1;
    int day = game_time_total_months() * 16 + game_time_day();
    if (!getenv("FORK_ATTACKCHECK_TRACE") || day == last) {
        return;
    }
    last = day;
    int there = 0, groups = 0;
    static char text[3000];
    size_t used = 0;
    *text = 0;
    for (unsigned int i = 1; i < figure_count(); i++) {
        const figure *f = figure_get(i);
        there += f->state == FIGURE_STATE_ALIVE && !figure_is_dead(f) && f->type == FIGURE_ENEMY_CAESAR_LEGIONARY &&
            fork_conquest_state_distance(f->x, f->y) <= 3;
    }
    for (int i = 1; i < formation_count() && used < sizeof(text) - 100; i++) {
        const formation *m = formation_get(i);
        int distance = fork_conquest_state_distance(m->x_home, m->y_home);
        if (m->in_use && m->num_figures > 0 && fork_attack_get_kind(i)) {
            groups++;
            int x = 0, y = 0, ordered = fork_attack_get_order(i, &x, &y);
            used += snprintf(text + used, sizeof(text) - used, " a%d:%dm@%d>%d", i, m->num_figures, distance,
                ordered ? fork_conquest_state_distance(x, y) : -1);
        } else if (fork_defence_is_fit(m)) {
            used += snprintf(text + used, sizeof(text) - used, " D%d:%dm@%d%s,mor%d", i, formation_legion_count_alive_soldiers(i),
                distance, m->is_at_fort ? "fort" : "out", m->morale);
        }
    }
    printf("{\"day\":%d,\"place\":%d,\"count\":%d,\"attackers\":%d,\"groups\":%d,\"there\":%d,\"who\":\"%s\"}\n", day % 1600, fork_conquest.place, fork_conquest.days,
        fork_visit_soldiers(), groups, there, text);
}

// The player's men in his city until it is taken or they go home, by the rules of a duel. @return the days it was held at most
// where each group of attackers is: men, men on the way, waiting, fighting, chasing or fleeing, their order, the distance to the place to be held
static void print_groups(int day)
{
    printf("{\"groups_on_day\":%d,\"defenders\":%d,\"groups\":[", day, city_figures_soldiers());
    for (int i = 1, n = 0; i < formation_count(); i++) {
        const formation *m = formation_get(i);
        if (!m->in_use || m->is_legion || !fork_attack_get_kind(i) || m->num_figures <= 0) {
            continue;
        }
        int doing[5] = { 0 }, x = 0, y = 0, ordered = fork_attack_get_order(i, &x, &y);
        for (int k = 0; k < MAX_FORMATION_FIGURES; k++) {
            int state = m->figures[k] ? figure_get(m->figures[k])->action_state : 0;
            doing[0] += state == FIGURE_ACTION_153_ENEMY_MARCHING;
            doing[1] += state == FIGURE_ACTION_151_ENEMY_INITIAL;
            doing[2] += state == FIGURE_ACTION_150_ATTACK;
            doing[3] += state == FIGURE_ACTION_154_ENEMY_FIGHTING;
            doing[4] += state == FIGURE_ACTION_148_FLEEING;
        }
        printf("%s{\"id\":%d,\"kind\":%d,\"men\":%d,\"morale\":%d,\"at\":[%d,%d],\"order\":[%d,%d,%d],\"holds\":%d,\"march_wait_fight_chase_flee\":[%d,%d,%d,%d,%d],\"to_place\":%d}",
            n++ ? "," : "", i, fork_attack_get_kind(i), m->num_figures, m->morale, m->x_home, m->y_home, ordered, x, y, fork_attack_holds(m),
            doing[0], doing[1], doing[2], doing[3], doing[4], fork_conquest_state_distance(m->x_home, m->y_home));
    }
    printf("]}\n");
}

// a frame of the game with a mind beside it: FORK_ATTACKCHECK_PACE=<ms a tick>, 80 is about the speed of play
static void minded_frame(void)
{
    const char *pace = getenv("FORK_ATTACKCHECK_PACE");
    if (pace) {
        window_city_show();
        fork_battlemind_on_frame();
        usleep((unsigned int) atoi(pace) * 1000);
    }
}

static int conquer(int route, int came, int pictures)
{
    int nearest = 999, tick;
    int most = 0, start = game_time_total_months(), days = 0, first = -1;
    for (tick = 0; fork_visit_active() && !fork_conquest_won(); tick++) {
        int men = fork_visit_soldiers();
        if (!men || (!fork_conquest_holds() && (men * 3 <= came || game_time_total_months() - start >= (getenv("FORK_ATTACKCHECK_MONTHS") ? atoi(getenv("FORK_ATTACKCHECK_MONTHS")) : 4)))) {
            break;
        }
        if (tick >= 100 && tick % 50 == 0 && tick < 800) {
            order_all(route == 1); // the first month as the route says, then by the rule
        } else if (tick >= 800 && tick % 50 == 0) {
            fork_conquest_lead();
        }
        fork_background_tick();
        minded_frame();
        for (unsigned int i = 1; tick % 50 == 0 && tick >= 800 && i < figure_count(); i++) {
            const figure *f = figure_get(i);
            int distance = fork_conquest_is_attacker(f) ? fork_conquest_state_distance(f->x, f->y) : 999;
            nearest = distance < nearest ? distance : nearest;
        }
        if (getenv("FORK_ATTACKCHECK_TRACE") && tick % 100 == 0) {
            print_groups(tick / 50);
        }
        window_city_show();
        print_day();
        if (getenv("FORK_ATTACKCHECK_TRACE") && tick % 400 == 0) {
            print_battle("trace");
        }
        if (fork_conquest.days != days) {
            days = fork_conquest.days;
            most = days > most ? days : most;
            if (days == 1 && first < 0) {
                first = tick / 50;
                printf("{\"held_from_day\":%d,\"men\":%d}\n", first, men);
            }
            if (pictures && days == 10) { // all who are left have come by then
                picture_of_place("senate held");
                show_and_save("senate held, with the message");
            }
        }
    }
    print_groups(tick / 50);
    printf("{\"nearest_to_the_place\":%d,\"day\":%d}\n", nearest, tick / 50); // after the first month
    return most;
}

// what the spy names and what the player's list offers, from the same books
static int print_goods(void)
{
    int year = trade_route_get_history_years_stored() ? 1 : 0;
    for (int route = 1; route < trade_route_count(); route++) {
        for (int r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
            int sold = trade_route_history_traded(route, r, 1, year), bought = trade_route_history_traded(route, r, 0, year);
            if (sold > 0 || bought > 0) {
                printf("{\"route\":%d,\"good\":\"%s\",\"sold\":%d,\"bought\":%d,\"open\":%d}\n", route, (const char *) resource_get_data(r)->text,
                    sold, bought, trade_route_was_open(route, year));
            }
        }
    }
    cJSON *root = cJSON_CreateObject();
    fork_player_trade_write_known(root);
    char *text = cJSON_PrintUnformatted(root);
    printf("{\"known\":%s}\n", text);
    free(text);
    cJSON_Delete(root);
    fork_spy_facts facts;
    fork_spy_look(&facts);
    printf("{\"spy\":[\"%s\",\"%s\"]}\n", (const char *) resource_get_data(facts.goods[0])->text,
        (const char *) resource_get_data(facts.goods[1])->text);
    return 1;
}

static void conquest_battle(const char *his_save, int attackers, int defenders, int route)
{
    check("the soldiers came", go(his_save, attackers) == attackers, fork_visit_soldiers());
    int number = getenv("FORK_ATTACKCHECK_START") ? atoi(getenv("FORK_ATTACKCHECK_START")) : 0; // other random numbers: another course
    if (number) {
        random_fix_stdlib_seed((unsigned int) number);
    }
    for (int i = 0; i < number * 37; i++) {
        random_generate_next();
    }
    garrison(defenders);
    const char *archers = getenv("FORK_ATTACKCHECK_ARCHERS"); // so many of the groups, as archers
    for (int i = 1, n = archers ? atoi(archers) : 0; n > 0 && i < formation_count(); i++) {
        if (formation_get(i)->in_use && !formation_get(i)->is_legion && fork_attack_get_kind(i)) {
            fork_attack_set_kind(i, FORK_ATTACK_ARCHER);
            n--;
        }
    }
    if (defenders >= 0) {
        city_god_spirit_of_mars_mark_used();
    }
    fork_background_tick();
    fork_spy_facts facts;
    fork_spy_look(&facts);
    int home = facts.men_home, start = game_time_total_months();
    int most = conquer(route, attackers, 0), won = fork_conquest_won();
    int left = fork_visit_soldiers();
    fork_spy_look(&facts);
    printf("{\"battle\":{\"attackers\":%d,\"defenders\":%d,\"route\":%d,\"taken\":%d,\"attackers_lost\":%d,\"defenders_left\":%d,"
        "\"months\":%d,\"held\":%d}}\n", attackers, home, route, won, attackers - left, facts.men_home,
        game_time_total_months() - start, most);
    printf("{\"reactions\":{\"shields\":%d,\"charges\":%d,\"reached\":%d,\"rests\":%d,\"away\":%d,\"relieved\":%d}}\n", fork_react_count.shields,
        fork_react_count.charges, fork_react_count.reached, fork_react_count.rests, fork_react_count.away, fork_react_count.relieved);
}

static void live_frame(void)
{
    window_city_show();
    fork_opponent_city_on_frame();
    fork_opponent_mind_on_frame();
    fork_opponent_on_frame();
    fork_expedition_on_frame();
}

static void conquest_ours(int route, int defenders)
{
    fill_forts();
    int before_x, before_y, middle_x = 0, middle_y = 0;
    city_view_get_camera(&before_x, &before_y);
    printf("{\"camera_at_first\":[%d,%d]}\n", before_x, before_y);
    fork_defence_middle_of_city(&middle_x, &middle_y); // where a player might be looking
    city_view_go_to_grid_offset(map_grid_offset(middle_x, middle_y));
    city_view_set_scale(150);
    city_view_get_camera(&before_x, &before_y);
    game_state_set_overlay(OVERLAY_WATER);
    for (int i = 1; i < formation_count(); i++) {
        formation_get(i)->empire_service = 1;
    }
    live_frame();
    int sent = fork_expedition_start(0);
    check("96 men set out", sent == 96, sent);
    for (int tick = 0; tick < 4 * 800 && !fork_visit_active(); tick++) {
        fork_background_tick();
        live_frame();
    }
    check("they are in his city", fork_visit_active(), fork_visit_soldiers());
    int came = fork_visit_soldiers();
    garrison(defenders);
    conquer(route, came, 1);
    int camera_x, camera_y, own_x, own_y;
    city_view_get_camera(&camera_x, &camera_y);
    printf("{\"ours\":{\"came\":%d,\"standing\":%d,\"held\":%d}}\n", came, fork_visit_soldiers(), fork_conquest.days);
    check("the city is held for 16 days", fork_conquest_won(), fork_conquest.days);
    window_city_show();
    fork_visit_on_frame(); // as in the game: the visit ends by itself
    city_view_get_camera(&own_x, &own_y);
    check("the view at home is the one he left", own_x == before_x && own_y == before_y, own_x);
    check("with his zoom and his overlay", city_view_get_scale() == 150 && game_state_overlay() == OVERLAY_WATER,
        city_view_get_scale());
    game_state_reset_overlay();
    printf("{\"camera\":{\"before_he_left\":[%d,%d],\"in_his_city\":[%d,%d],\"at_home\":[%d,%d]}}\n", before_x, before_y, camera_x,
        camera_y, own_x, own_y);
    check("the visit is over and the city taken", !fork_visit_active() && fork_conquest_over(), fork_conquest.taken);
    int letters = 0;
    for (int i = 0; i < city_message_count(); i++) {
        const city_message *m = city_message_get(i);
        custom_message_t *c = m->message_type == MESSAGE_CUSTOM_MESSAGE ? custom_messages_get(m->param1) : 0;
        static char title[300];
        if (c) {
            encoding_to_utf8(custom_messages_get_title(c), title, sizeof(title), 0);
            printf("{\"letter\":\"%s\"}\n", title);
            if (strstr(title, " is yours")) {
                letters++;
                window_message_dialog_show_custom_message(m->param1, m->year, m->month);
                screenshot();
                window_city_show();
            }
        }
    }
    check("one letter says so", letters == 1, letters);
    char path[FILE_NAME_MAX], text[300] = "";
    live_frame();
    fork_visit_write_clock();
    FILE *fp = fopen(fork_visit_path("clock", path), "r");
    if (fp) {
        if (!fgets(text, sizeof(text), fp)) {
            *text = 0;
        }
        fclose(fp);
    }
    check("the clock tells his program", strstr(text, "\"ended\": true") != 0, 0);
    char *view = fork_opponent_mind_view_text();
    check("so does the view, without a move", strstr(view, "\"ended\":true") && strstr(view, "\"moves\":[]"), 0);
    free(view);
    check("nothing more goes there or comes from there", !fork_expedition_start(0) && !fork_spy_can_send() &&
        fork_opponent_attack(0, 3) == FORK_OPPONENT_NOT_NOW, 0);
    game_file_write_saved_game("taken.svx");
    game_file_load_saved_game("taken.svx");
    check("a saved game knows it", fork_conquest_over(), fork_conquest.taken);
    int until = game_time_total_months() + 6;
    while (game_time_total_months() < until && city_victory_state() != VICTORY_STATE_LOST) {
        fork_background_tick();
        live_frame();
    }
    int men = 0;
    for (int i = 1; i < formation_count(); i++) {
        men += formation_get(i)->in_use && formation_get(i)->is_legion ? formation_legion_count_alive_soldiers(i) : 0;
    }
    check("the player's city plays on for six months and his men are home", !fork_expedition.phase &&
        game_time_total_months() == until && !fork_visit_active(), men);
    printf("{\"people\":%d,\"soldiers\":%d}\n", city_population(), men);
    if (fork_conquest_over() && getenv("FORK_ATTACKCHECK_PICTURES")) {
        select_city(fork_opponent_city_id());
        screenshot();
    }
}

// the player sends every legion that is home to the place his city is held at, as soon as somebody holds it
static void march_to_place(void)
{
    static int told;
    for (int i = 1; fork_conquest.days && i < formation_count(); i++) {
        formation *m = formation_get(i);
        if (!m->in_use || !m->is_legion || m->in_distant_battle || !m->num_figures) {
            continue;
        }
        if (told < 6) {
            told++;
            printf("{\"legion\":%d,\"men\":%d,\"morale\":%d,\"tiles_from_place\":%d,\"count\":%d}\n", i, m->num_figures, m->morale,
                fork_conquest_state_distance(m->x, m->y), fork_conquest.days);
        }
        map_tile tile = { fork_conquest.x - 2, fork_conquest.y - 2, map_grid_offset(fork_conquest.x - 2, fork_conquest.y - 2) };
        formation_legion_move_to(m, &tile);
    }
}

// <the player's legions are away><they come home in the middle: 1 at the end of the month, 2 the day the count begins><save and load in the middle><they defend; after coming home: they march to the senate>
static void conquest_his(const char *his_save, const char *mode)
{
    char own[FILE_NAME_MAX] = "before.svx";
    int away = mode[0] == '1', back = away && mode[1] != '0', saving = away && mode[2] == '1', defending = (!away || back) && mode[3] == '1';
    game_file_write_saved_game("conquest-own.svx");
    game_file_load_saved_game(his_save);
    fill_forts();
    fork_background_tick();
    game_file_write_saved_game("his-filled.svx");
    game_file_load_saved_game("conquest-own.svx");
    window_city_show();
    fill_forts();
    city_god_spirit_of_mars_mark_used();
    fork_background_tick();
    game_file_write_saved_game(own);
    int sent = fork_opponent_attack("his-filled.svx", 3);
    check("he sends 48", sent == 48, sent);
    int days = 0, most = 0, broken = 0, months = game_time_total_months(), saved = 0, men_left = 0;
    for (int tick = 0; game_time_total_months() < months + 14 && !fork_conquest.taken && fork_opponent.phase != FORK_OPPONENT_HOMEWARD &&
        fork_opponent_away(); tick++) {
        if (away && fork_opponent.phase == FORK_OPPONENT_OUT && fork_opponent.months_left == 1 && !fork_expedition.phase) {
            for (int i = 1; i < formation_count(); i++) {
                formation_get(i)->empire_service = 1;
            }
            check("the player's legions leave", fork_expedition_start(0) > 0, 0);
            fork_expedition.months_left = 30;
        }
        if (defending && fork_opponent.phase == FORK_OPPONENT_HERE && tick % 50 == 0) {
            if (away) {
                march_to_place();
            } else {
                defend();
            }
        }
        fork_background_tick();
        window_city_show();
        if (fork_conquest.days == days) {
            continue;
        }
        broken += fork_conquest.days < days && days > 0;
        if (fork_conquest.days < days) {
            printf("{\"broken_after\":%d,\"men_back\":%d}\n", days, !fork_expedition.phase);
        }
        days = fork_conquest.days;
        most = days > most ? days : most;
        if (days == 1) {
            printf("{\"held_from\":[%d,%d],\"men\":%d,\"place\":%d}\n", game_time_total_months() - months, game_time_day(),
                fork_opponent.legions[0].men + fork_opponent.legions[1].men + fork_opponent.legions[2].men, fork_conquest.place);
            if (most == 1) {
                show_and_save("held");
            }
            if (mode[1] == '2' && fork_expedition.phase) { // home the same day
                fork_expedition.phase = FORK_EXPEDITION_HOMEWARD;
                fork_expedition.months_left = 1;
                fork_expedition_on_month_end();
                printf("{\"home_at_once\":%d}\n", !fork_expedition.phase);
            } else if (back && fork_expedition.phase) { // home with the end of this month
                fork_expedition.phase = FORK_EXPEDITION_HOMEWARD;
                fork_expedition.months_left = 1;
            }
        }
        if (saving && days == 7 && !saved++) {
            opponent_save_and_load("in the middle of the count");
            check("the count is the same after loading", fork_conquest.days == 7 && fork_conquest_holds(), fork_conquest.days);
        }
    }
    for (int i = 0; i < fork_opponent.count; i++) {
        men_left += fork_opponent.legions[i].men;
    }
    printf("{\"his\":{\"mode\":\"%s\",\"taken\":%d,\"most_days\":%d,\"broken\":%d,\"months\":%d,\"his_men\":%d}}\n", mode, fork_conquest.taken,
        most, broken, game_time_total_months() - months, men_left);
    if (fork_conquest.taken != FORK_CONQUEST_BY_OPPONENT) {
        return;
    }
    show_and_save("lost");
    for (int tick = 0; tick < 200 && window_is(WINDOW_CITY); tick++) {
        fork_background_tick();
    }
    check("the game ends the mission as lost", city_victory_state() == VICTORY_STATE_LOST && !window_is(WINDOW_CITY), city_victory_state());
    for (int n = 0; n < 3; n++) { // the picture first, then the words
        press(screen_width() / 2, screen_height() / 2);
        screenshot();
    }
    check("an earlier save loads", game_file_load_saved_game(own) == FILE_LOAD_SUCCESS && !fork_conquest.taken, fork_conquest.taken);
    window_city_show();
    int until = game_time_total_months() + 3;
    for (int tick = 0; tick < 3000 && game_time_total_months() < until; tick++) {
        fork_background_tick();
    }
    check("and plays on", game_time_total_months() == until && city_victory_state() != VICTORY_STATE_LOST && !fork_conquest.taken,
        city_population());
}

// he attacks with 48 men, and the player's legions, so many men, defend by the rules of defence.c
static void attack_minded(const char *his_save, int defenders)
{
    game_file_write_saved_game("minded-own.svx");
    game_file_load_saved_game(his_save);
    fill_forts();
    fork_background_tick();
    game_file_write_saved_game("his-filled.svx");
    game_file_load_saved_game("minded-own.svx");
    window_city_show();
    fill_forts();
    city_god_spirit_of_mars_mark_used();
    garrison(defenders);
    int start = game_time_total_months(), sent = fork_opponent_attack("his-filled.svx", 3), here = 0, left = 0, days = 0;
    check("he sends 48", sent == 48, sent);
    fork_defence_set_everywhere(1);
    while (game_time_total_months() < start + 14 && !fork_conquest.taken && fork_opponent.phase != FORK_OPPONENT_HOMEWARD && fork_opponent_away()) {
        fork_background_tick();
        if (fork_opponent.phase == FORK_OPPONENT_HERE) {
            if (!here++) {
                garrison(defenders); // nobody new in the months of the march
            }
            minded_frame();
            left = fork_opponent.legions[0].men + fork_opponent.legions[1].men + fork_opponent.legions[2].men;
            days = fork_conquest.days > days ? fork_conquest.days : days;
        }
    }
    printf("{\"minded\":{\"his_men\":%d,\"his_left\":%d,\"defenders\":%d,\"defenders_left\":%d,\"days_here\":%d,\"held\":%d,\"taken\":%d}}\n", sent, left,
        defenders, city_figures_soldiers(), here / 50, days, fork_conquest.taken);
}

// ---- raids on warehouses (11.6z o) ----

static void stock_of(int store, int *goods) // of one warehouse, or of all with 0
{
    memset(goods, 0, RESOURCE_MAX * sizeof(int));
    for (int i = 1; i < building_count(); i++) {
        building *b = building_get(i);
        for (int r = RESOURCE_MIN; b->type == BUILDING_WAREHOUSE && b->state == BUILDING_STATE_IN_USE && (!store || i == store) && r < RESOURCE_MAX; r++) {
            goods[r] += building_warehouse_get_amount(b, r);
        }
    }
}

static int worth_of(const int *goods)
{
    int worth = 0;
    for (int r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        worth += goods[r] * trade_price_base_sell(r);
    }
    return worth;
}

static int differ(const int *before, const int *after, const int *goods) // is after = before + goods?
{
    int wrong = 0;
    for (int r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        wrong += before[r] + goods[r] != after[r];
    }
    return wrong;
}

static void print_raid_goods(const char *what, const int *goods)
{
    char text[300];
    fork_raid_goods_text(goods, text, sizeof(text));
    printf("{\"%s\":\"%s\",\"loads\":%d,\"worth\":%d}\n", what, text, fork_raid_state_sum(goods), worth_of(goods));
}

static void print_stores(void)
{
    for (int i = 1; i < building_count(); i++) {
        const building *b = building_get(i);
        int goods[RESOURCE_MAX], far = 999;
        stock_of(i, goods);
        if (b->type != BUILDING_WAREHOUSE || !fork_raid_state_sum(goods)) {
            continue;
        }
        for (int j = 1; j < formation_count(); j++) {
            const formation *m = formation_get(j);
            int distance = m->in_use && m->is_legion ? calc_maximum_distance(b->x, b->y, m->x, m->y) : far;
            far = distance < far ? distance : far;
        }
        printf("{\"store\":%d,\"loads\":%d,\"worth\":%d,\"tiles_to_fort\":%d}\n", i, fork_raid_state_sum(goods), worth_of(goods), far);
    }
}

static int answered; // days on which legions were out of their forts while raiders were in the city
static int first_day, last_seen, set_out = -1, reached = -1; // in days since the raiders came; reached: a legion within 3 tiles of a group

static void print_raid_day(void)
{
    static int last = -1;
    int day = game_time_total_months() * 16 + game_time_day(), x = 0, y = 0;
    if (day == last) {
        return;
    }
    last = day;
    int near = fork_raid_seen_at(&x, &y), out = 0;
    first_day = first_day ? first_day : day;
    last_seen = day;
    static char text[3000];
    size_t used = 0;
    *text = 0;
    for (int i = 1; i < formation_count() && used < sizeof(text) - 100; i++) {
        const formation *m = formation_get(i);
        if (m->in_use && m->num_figures > 0 && (fork_attack_get_kind(i) || (m->is_legion && !m->in_distant_battle))) {
            used += snprintf(text + used, sizeof(text) - used, " %s%d:%dm(%d,%d)>(%d,%d)%s", m->is_legion ? "D" : "a", i, m->num_figures, m->x_home,
                m->y_home, m->is_legion ? m->standard_x : m->destination_x, m->is_legion ? m->standard_y : m->destination_y, m->is_legion && m->is_at_fort ? "fort" : "");
            out += m->is_legion && !m->is_at_fort;
            for (int n = 1; m->is_legion && reached < 0 && n < formation_count(); n++) {
                const formation *raiders = formation_get(n);
                if (raiders->in_use && raiders->num_figures > 0 && fork_attack_get_kind(n) && (raiders->x_home || raiders->y_home) &&
                    fork_conquest_tiles_between(m->x_home, m->y_home, raiders->x_home, raiders->y_home, 1) <= 3) {
                    reached = day - first_day;
                }
            }
        }
    }
    answered += near && out;
    set_out = set_out < 0 && out ? day - first_day : set_out;
    if (getenv("FORK_ATTACKCHECK_TRACE")) {
        printf("{\"day\":%d,\"store\":%d,\"held\":%d,\"near\":%d,\"who\":\"%s\"}\n", day % 1600, fork_raid.store, fork_raid_state_days(fork_raid.store), near, text);
    }
}

// one tick of a raid by the rule; route 1: the first month to the nearest fort, 2: to the middle. Compares the store as it loads
static void raid_tick(int tick, int route, int side, int *took)
{
    int before[RESOURCE_MAX], after[RESOURCE_MAX], store = fork_raid.store;
    if (tick % 50 == 0 && side == FORK_RAID_PLAYER) {
        fork_conquest_lead(); // as in a duel
    }
    if (route && tick >= 100 && tick < 800 && tick % 5 == 0) {
        order_all(route == 1);
    }
    stock_of(store, before);
    int over = fork_raid.over;
    fork_background_tick();
    window_city_show();
    follow_battle(tick);
    print_raid_day();
    if (!over && fork_raid.over == FORK_RAID_LOADED) {
        stock_of(store, after);
        memcpy(took, fork_raid.armies[side].goods, RESOURCE_MAX * sizeof(int));
        print_raid_goods("loaded", took);
        printf("{\"left_in_it\":%d,\"tick\":%d}\n", fork_raid_state_sum(after), tick);
        check("the goods missing in the store are those carried off", store && !differ(after, before, took), fork_raid_state_sum(took));
    }
}

static int his_stock[RESOURCE_MAX];
static int read_his_stock(void)
{
    stock_of(0, his_stock);
    return 0;
}

static void raid_letters(void)
{
    for (int i = 0; i < city_message_count(); i++) {
        const city_message *m = city_message_get(i);
        custom_message_t *c = m->message_type == MESSAGE_CUSTOM_MESSAGE ? custom_messages_get(m->param1) : 0;
        if (c) {
            printf("{\"letter\":\"%s\",\"text\":\"%s\"}\n", (const char *) custom_messages_get_title(c), (const char *) custom_messages_get_text(c));
        }
    }
}

static void raid_result(const char *side, int route, int came, int left, int months, const int *took)
{
    printf("{\"raid\":{\"side\":\"%s\",\"route\":%d,\"came\":%d,\"raiders_lost\":%d,\"defenders_lost\":%d,\"months\":%d,\"loads\":%d,\"worth\":%d,"
        "\"set_out\":%d,\"reached\":%d,\"days\":%d,\"end\":%d}}\n", side, route, came, came - left, battle_data.defenders_lost, months, fork_raid_state_sum(took), worth_of(took), set_out, reached, last_seen - first_day,
        fork_raid.over);
}

// the player's 48 raid his city, with so many of his men at home, and come home
static void raid_ours(int route, int defenders)
{
    fill_forts();
    int marked = 0, took[RESOURCE_MAX] = { 0 }, lost[RESOURCE_MAX] = { 0 };
    for (int i = 1; i < formation_count(); i++) {
        formation *m = formation_get(i);
        m->empire_service = m->in_use && m->is_legion && marked++ < 3;
    }
    live_frame();
    int sent = fork_expedition_start_raid(0);
    check("48 men set out to raid", sent == 48, sent);
    game_file_write_saved_game("raid.svx");
    game_file_load_saved_game("raid.svx");
    window_city_show();
    check("a saved game knows what they are sent for", fork_raid.armies[FORK_RAID_PLAYER].raiding, 0);
    for (int tick = 0; tick < 4 * 800 && !fork_visit_active(); tick++) {
        fork_background_tick();
        live_frame();
    }
    int came = fork_visit_soldiers(), start = game_time_total_months();
    check("they are in his city", fork_visit_active() && fork_raid_is_raid(), came);
    garrison(defenders);
    city_god_spirit_of_mars_mark_used();
    print_stores();
    for (int tick = 0; !fork_raid_over() && fork_visit_soldiers() * 3 > came && game_time_total_months() - start < 4; tick++) {
        raid_tick(tick, route, FORK_RAID_PLAYER, took);
    }
    int left = fork_visit_soldiers();
    raid_result("ours", route, came, left, game_time_total_months() - start, took);
    fork_visit_home();
    window_city_show();
    int carried[RESOURCE_MAX];
    memcpy(carried, fork_raid.armies[FORK_RAID_PLAYER].goods, sizeof(carried));
    check("what they carry home is what they took, as far as the men can", fork_raid_state_sum(carried) <= fork_raid_state_sum(took) &&
        (left < came / 2 || fork_raid_state_sum(carried) == fork_raid_state_sum(took)), fork_raid_state_sum(carried));
    print_raid_goods("on the way", carried);
    int before[RESOURCE_MAX] = { 0 }, after[RESOURCE_MAX];
    for (int tick = 0; tick < 5 * 800 && fork_expedition.phase; tick++) {
        stock_of(0, before);
        fork_background_tick();
        live_frame();
    }
    stock_of(0, after);
    const fork_raid_army *army = &fork_raid.armies[FORK_RAID_PLAYER];
    int arrived[RESOURCE_MAX];
    for (int r = 0; r < RESOURCE_MAX; r++) {
        arrived[r] = after[r] - before[r];
        lost[r] = carried[r] - arrived[r];
    }
    print_raid_goods("stored", arrived);
    print_raid_goods("no room", lost);
    check("home: stored and lost for room are what they carried", army->home == fork_raid_state_sum(carried) &&
        army->stored == fork_raid_state_sum(arrived), army->home - army->stored);
    raid_letters();
    char *view = fork_opponent_mind_view_text();
    printf("{\"his_view\":%.1500s}\n", strstr(view, "\"events\"") ? strstr(view, "\"events\"") - 0 : view);
    check("he hears of it", !fork_raid_state_sum(took) || strstr(view, "\"raided\"") != 0, 0);
    free(view);
}

// his 48 raid the player's city, where 96 are at home and nobody commands them (or no answer), and come home
static void raid_his(const char *his_save, int route, int answer)
{
    int took[RESOURCE_MAX] = { 0 }, carried[RESOURCE_MAX] = { 0 };
    game_file_write_saved_game("raid-own.svx");
    game_file_load_saved_game(his_save);
    fill_forts();
    fork_background_tick();
    game_file_write_saved_game("his-filled.svx");
    game_file_load_saved_game("raid-own.svx");
    window_city_show();
    fill_forts();
    city_god_spirit_of_mars_mark_used();
    fork_defence_set_everywhere(answer);
    int sent = fork_opponent_raid("his-filled.svx", 3);
    check("he sends 48 to raid", sent == 48 && fork_raid.armies[FORK_RAID_OPPONENT].raiding, sent);
    int start = 0, saved = 0, left = 0;
    for (int tick = 0; tick < 4 * 800 && fork_opponent.phase == FORK_OPPONENT_OUT; tick++) {
        fork_background_tick();
        window_city_show();
    }
    check("they are here", fork_opponent.phase == FORK_OPPONENT_HERE, fork_opponent.phase);
    garrison(answer > 1 ? answer : 96);
    print_stores();
    start = game_time_total_months();
    for (int tick = 0; fork_opponent.phase == FORK_OPPONENT_HERE; tick++) {
        raid_tick(tick, route, FORK_RAID_OPPONENT, took);
        if (!saved && fork_raid_state_days(fork_raid.store) == 4) {
            saved = 1;
            game_file_write_saved_game("raid.svx");
            game_file_load_saved_game("raid.svx");
            window_city_show();
            check("saved and loaded in the middle of the count", fork_raid_state_days(fork_raid.store) == 4 && fork_raid_is_raid(), 4);
        }
    }
    for (int i = 0; i < fork_opponent.count; i++) {
        left += fork_opponent.legions[i].men;
    }
    raid_result("his", route, sent, left, game_time_total_months() - start, took);
    memcpy(carried, fork_raid.armies[FORK_RAID_OPPONENT].goods, sizeof(carried));
    print_raid_goods("on the way", carried);
    for (int tick = 0; tick < 5 * 800 && fork_opponent.phase == FORK_OPPONENT_HOMEWARD; tick++) {
        fork_background_tick();
        window_city_show();
    }
    int before[RESOURCE_MAX], arrived[RESOURCE_MAX];
    fork_visit_quietly(0, read_his_stock);
    memcpy(before, his_stock, sizeof(before));
    window_city_show();
    fork_opponent_on_frame();
    fork_visit_quietly(0, read_his_stock);
    for (int r = 0; r < RESOURCE_MAX; r++) {
        arrived[r] = his_stock[r] - before[r];
    }
    const fork_raid_army *army = &fork_raid.armies[FORK_RAID_OPPONENT];
    print_raid_goods("stored", arrived);
    check("home: stored and lost for room are what they carried", !fork_opponent.phase && army->home == fork_raid_state_sum(carried) &&
        army->stored == fork_raid_state_sum(arrived), army->home - army->stored);
    raid_letters();
    char *view = fork_opponent_mind_view_text();
    printf("{\"his_view\":%.1500s}\n", strstr(view, "\"events\"") ? strstr(view, "\"events\"") : view);
    free(view);
}

// a battle the player commands himself, sent to attack: a warehouse his men hold is robbed all the same
static int loading[2][RESOURCE_MAX]; // all warehouses just before and just after the raiders load
static void note_loading(int before_loading)
{
    stock_of(0, loading[!before_loading]);
}

static void on_carts(int *goods)
{
    memset(goods, 0, RESOURCE_MAX * sizeof(int));
    for (unsigned int i = 1; i < figure_count(); i++) {
        const figure *f = figure_get(i);
        if (f->state == FIGURE_STATE_ALIVE && (f->type == FIGURE_CART_PUSHER || f->type == FIGURE_WAREHOUSEMAN || f->type == FIGURE_DOCKER) && f->resource_id < RESOURCE_MAX) {
            goods[f->resource_id] += f->loads_sold_or_carrying;
        }
    }
}

static void raid_by_hand(const char *his_save)
{
    fork_raid_state_send(FORK_RAID_PLAYER, 0);
    check("the soldiers came", go(his_save, 48) == 48 && !fork_raid_is_raid(), fork_visit_soldiers());
    garrison(0);
    int best = 0, most = 0, goods[RESOURCE_MAX], before[RESOURCE_MAX] = { 0 }, after[RESOURCE_MAX], carts[2][RESOURCE_MAX];
    for (int i = 1; i < building_count(); i++) {
        stock_of(i, goods);
        if (worth_of(goods) > most) {
            most = worth_of(goods);
            best = i;
        }
    }
    int letters = city_message_count(), offset = building_warehouse_get_main_grid_offset(building_get(best));
    fork_raid_watch(note_loading);
    for (int tick = 0; tick < 3200 && !fork_raid.armies[FORK_RAID_PLAYER].taken; tick++) {
        int x = 0, y = 0;
        for (int i = 1; tick % 50 == 0 && i < formation_count(); i++) {
            if (fork_attack_get_kind(i)) {
                fork_conquest_order_near(i, map_grid_offset_to_x(offset), map_grid_offset_to_y(offset), 3, &x, &y);
            }
        }
        stock_of(0, before);
        on_carts(carts[0]);
        fork_background_tick();
        window_city_show();
    }
    fork_raid_watch(0);
    on_carts(carts[1]);
    stock_of(0, after); // of all his warehouses: more than one may be in reach
    memcpy(goods, fork_raid.armies[FORK_RAID_PLAYER].goods, sizeof(goods));
    print_raid_goods("loaded", goods);
    // in the same tick a cart or a docker can unload in a warehouse that has just got room: that load must be gone from him
    int explained = 1;
    for (int r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        int moved = loading[0][r] - before[r] + after[r] - loading[1][r];
        if (goods[r] || moved) {
            printf("{\"good\":%d,\"before_tick\":%d,\"before_loading\":%d,\"after_loading\":%d,\"after_tick\":%d,\"carried\":%d,\"city_moved\":%d,"
                "\"on_carts\":[%d,%d]}\n", r, before[r], loading[0][r], loading[1][r], after[r], goods[r], moved, carts[0][r], carts[1][r]);
        }
        explained &= !goods[r] || moved == carts[0][r] - carts[1][r];
        before[r] += moved;
    }
    check("held for 8 days and robbed, the goods missing are those they carry", explained && fork_raid_state_sum(goods) > 0 && !differ(after, before, goods),
        fork_raid_state_sum(goods));
    check("a letter says so and they are not sent home", city_message_count() > letters && !fork_raid_over(), city_message_count() - letters);
    raid_letters();
    fork_visit_home();
}

// FORK_ATTACKCHECK_CONQUEST=goods | ours,<route>,<defenders or -1> | his,<4 digits, see conquest_his> | battle,<attackers>,<defenders or -1>,<route> (11.6z l)
// raidhand | raidours,<route>,<his men at home> | raidhis,<route>,<0: nobody answers, 1: 96 at home do, else so many> (11.6z o)
// minded,<defenders> (attack_minded; with FORK_ATTACKCHECK_PACE a mind may lead his men, here and in battle: opponent_leads)
static void check_conquest(const char *his_save, const char *mode)
{
    int attackers = 48, defenders = -1, route = 0;
    check("the opponent is on in features.json", fork_features.opponent, 0);
    if (!strcmp(mode, "goods")) {
        fork_visit_quietly(0, print_goods);
    } else if (sscanf(mode, "ours,%d,%d", &route, &defenders) == 2) {
        conquest_ours(route, defenders);
    } else if (!strncmp(mode, "his,", 4) && strlen(mode) == 8) {
        conquest_his(his_save, mode + 4);
    } else if (sscanf(mode, "minded,%d", &defenders) == 1) {
        attack_minded(his_save, defenders);
    } else if (!strcmp(mode, "controls")) {
        fork_controlcheck_visit(his_save);
    } else if (!strcmp(mode, "raidhand")) {
        raid_by_hand(his_save);
    } else if (sscanf(mode, "raidours,%d,%d", &route, &defenders) == 2) { // <route>,<his men at home>
        raid_ours(route, defenders);
    } else if (sscanf(mode, "raidhis,%d,%d", &route, &defenders) == 2) { // <route>,<the legions at home answer>
        raid_his(his_save, route, defenders);
    } else if (sscanf(mode, "battle,%d,%d,%d", &attackers, &defenders, &route) == 3) {
        conquest_battle(his_save, attackers, defenders, route);
    }
    printf("{\"done\":true,\"failures\":%d}\n", failures);
    fflush(stdout);
    exit(failures != 0);
}

static void too_late(int signal_number)
{
    (void) signal_number;
    static const char text[] = "{\"check\":\"the check ends in time (FORK_ATTACKCHECK_SECONDS)\",\"ok\":0,\"value\":0}\n";
    if (write(STDOUT_FILENO, text, sizeof(text) - 1) < 0) {
        _exit(3);
    }
    _exit(2);
}

// a check that stands still says so, and one without the game's pictures doesn't start
static void prepare(void)
{
    const char *limit = getenv("FORK_ATTACKCHECK_SECONDS");
    setvbuf(stdout, 0, _IOLBF, 0); // what came before stays readable
    signal(SIGALRM, too_late);
    alarm(limit && atoi(limit) > 0 ? (unsigned int) atoi(limit) : 600);
    if (image_get(assets_lookup_image_id(ASSET_UI_EMP_PANEL_HOR))->width <= 0) {
        check("the assets folder is found (next to the program, a link to res/assets)", 0, 0);
        exit(1);
    }
}

void fork_attackcheck_on_frame(void)
{
    static int frame;
    const char *save = getenv("FORK_ATTACKCHECK");
    if (!save || !*save) {
        fork_playbattle_on_frame();
        return;
    }
    if (!frame) {
        prepare();
    }
    const char *his_save = getenv("FORK_ATTACKCHECK_HIS");
    const char *months = getenv("FORK_ATTACKCHECK_PLAY");
    frame++;
    if (months && *months && frame > 5) {
        check_playing_on(his_save, atoi(months));
        return;
    }
    const char *panel = getenv("FORK_ATTACKCHECK_PANEL");
    if (panel && *panel && frame > 5) {
        if (frame > 8) {
            check_panel();
        }
        return;
    }
    const char *loop = getenv("FORK_ATTACKCHECK_LOOP");
    if (loop && *loop && frame > 5) {
        if (frame > 8) {
            check_loop();
        }
        return;
    }
    const char *trade = getenv("FORK_ATTACKCHECK_TRADE");
    if (trade && *trade && frame > 5) {
        if (frame > 8) {
            check_trade(trade);
        }
        return;
    }
    const char *hurt = getenv("FORK_ATTACKCHECK_HURT");
    if (hurt && *hurt && frame > 5) {
        if (frame > 8) {
            check_hurt(hurt);
        }
        return;
    }
    const char *spy = getenv("FORK_ATTACKCHECK_SPY");
    if (spy && *spy && frame > 5) {
        if (frame > 8) {
            if (atoi(spy) == 2) {
                check_all_levers();
            } else {
                check_spy();
            }
        }
        return;
    }
    const char *living = getenv("FORK_ATTACKCHECK_LIVING");
    if (living && *living && frame > 5) {
        if (frame > 8) {
            check_living(atoi(living) == 2);
        }
        return;
    }
    const char *mind = getenv("FORK_ATTACKCHECK_MIND");
    if (mind && *mind && frame > 5) {
        if (frame > 8) {
            check_mind(mind);
        }
        return;
    }
    const char *conquest = getenv("FORK_ATTACKCHECK_CONQUEST");
    if (his_save && *his_save && conquest && *conquest && frame > 5) {
        if (frame > 8) {
            check_conquest(his_save, conquest);
        }
        return;
    }
    const char *kinds = getenv("FORK_ATTACKCHECK_KINDS");
    if (his_save && *his_save && kinds && *kinds && frame > 5) {
        check_kinds(his_save);
        return;
    }
    const char *expedition = getenv("FORK_ATTACKCHECK_EXPEDITION");
    if (his_save && *his_save && expedition && *expedition && frame > 5) {
        check_expeditions(save, his_save);
        return;
    }
    const char *opponent = getenv("FORK_ATTACKCHECK_OPPONENT");
    if (his_save && *his_save && opponent && *opponent && frame > 5) {
        check_opponent(save, his_save, opponent);
        return;
    }
    const char *battlefield = getenv("FORK_ATTACKCHECK_FIELD");
    if (his_save && *his_save && battlefield && *battlefield && frame > 5) {
        check_field(his_save, battlefield);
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
        if ((his_save && *his_save) || (months && *months) || getenv("FORK_ATTACKCHECK_PANEL") || getenv("FORK_ATTACKCHECK_LOOP") ||
            getenv("FORK_ATTACKCHECK_TRADE") || getenv("FORK_ATTACKCHECK_SPY") || getenv("FORK_ATTACKCHECK_LIVING") || getenv("FORK_ATTACKCHECK_MIND") || getenv("FORK_ATTACKCHECK_HURT")) {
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
