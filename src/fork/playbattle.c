#include "fork/screencheck.h"

#include "city/gods.h"
#include "city/view.h"
#include "city/warning.h"
#include "core/calc.h"
#include "core/config.h"
#include "core/dir.h"
#include "core/string.h"
#include "figure/figure.h"
#include "figure/formation.h"
#include "fork/attack.h"
#include "fork/battlebench.h"
#include "fork/battlemind.h"
#include "fork/defence.h"
#include "fork/features.h"
#include "fork/react.h"
#include "fork/simulate.h"
#include "fork/visit.h"
#include "game/file.h"
#include "game/settings.h"
#include "game/state.h"
#include "game/time.h"
#include "graphics/screenshot.h"
#include "graphics/window.h"
#include "input/mouse.h"
#include "map/grid.h"
#include "map/point.h"
#include "scenario/invasion.h"
#include "widget/sidebar/common.h"
#include "widget/sidebar/military.h"
#include "window/city.h"
#include "window/popup_dialog.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/*
 * A battle that the player leads himself, in the normal game loop: tools/play/battle.sh, FORK.md "11.6z p7". Does nothing without
 *   FORK_PLAYBATTLE=<1 to 5>
 *   FORK_PLAYBATTLE_SAVE    the save with the field, in the game's folder
 *   FORK_PLAYBATTLE_LOG     a file for what he orders, one JSON object a line
 *   FORK_PLAYBATTLE_NUMBER  who stands at which end
 *   FORK_PLAYBATTLE_MIND    a folder through which a mind outside the game leads the enemy (battlemind.h)
 *   FORK_PLAYBATTLE_MIND2   and another one for the other side: nobody plays, the game begins by itself and quits at the end
 *   FORK_PLAYBATTLE_TRY=1 (2: the archers alone, 3: every control, controlcheck.c; 34: beginning with group 4; 4: right clicks on the enemy and on his own; 5: the controls of the city, foreigncheck.c)   tries it without a player: clicks, pictures, and then quits
 */

#define LOOK 13 // ticks between two looks of the enemy's captain, as in the tests
#define SPEED 60
#define LAST_DAY 60 // of a battle of two minds

static const char *const KINDS[] = { "legionaries", "infantry", "javelins", "horsemen", "archers" };
static const char *const LAYOUTS[] = { "column", "double line 1", "double line 2", "single line 1", "single line 2", "tortoise", "mop up", "at rest" };

static struct {
    int battle;
    int yours; // your side of the field
    int number;
    int start; // the game's tick at the start
    int last_look, last_day;
    int over;
    window_id last_window;
    FILE *log;
    struct {
        int x, y, layout, home;
    } orders[10];
    int paused, speed;
    int broken[2][10];
    int width; // of the view when the field was shown
} data;

static int now(void)
{
    return (game_time_total_months() * 16 + game_time_day()) * 50 + game_time_tick();
}

static const char *kind_name(int type)
{
    switch (type) {
        case FIGURE_FORT_LEGIONARY: return KINDS[0];
        case FIGURE_FORT_INFANTRY: return KINDS[1];
        case FIGURE_FORT_JAVELIN: return KINDS[2];
        case FIGURE_FORT_MOUNTED: return KINDS[3];
        default: return KINDS[4];
    }
}

static void log_head(void)
{
    int tick = now() - data.start;
    fprintf(data.log, "{\"day\":%.1f,\"tick\":%d,", tick / 50.0, tick);
}

static void log_men(const char *what)
{
    fork_battlebench_group_info g;
    log_head();
    fprintf(data.log, "\"what\":\"%s\"", what);
    for (int whose = 0; whose < 2; whose++) {
        int side = whose ? !data.yours : data.yours;
        fprintf(data.log, ",\"%s\":[", whose ? "his" : "yours");
        for (int i = 0; fork_battlebench_group(side, i, &g); i++) {
            const formation *m = formation_get(g.id);
            fprintf(data.log, "%s{\"group\":%d,\"kind\":\"%s\",\"men\":%d,\"fighting\":%d,\"morale\":%d,\"broken\":%d,\"at\":[%d,%d],\"formation\":\"%s\"}",
                i ? "," : "", i + 1, kind_name(g.kind), g.men, g.fighting, m->morale, g.broken, g.u, g.v,
                m->layout < 8 ? LAYOUTS[m->layout] : "?");
        }
        fprintf(data.log, "]");
    }
    fprintf(data.log, "}\n");
    fflush(data.log);
}

// what he ordered since the last frame shows in the group itself; an order that repeats the last one changes nothing and isn't seen
static void ordered_place(const formation *m, int *x, int *y)
{
    *x = m->standard_x;
    *y = m->standard_y;
    if (data.yours && !fork_attack_get_order(m->id, x, y)) {
        *x = *y = 0;
    }
}

static void log_step(const int camp[2]) // for drill.py: kind, men, fighting, broken, where it is, where it is told to go, formation
{
    fork_battlebench_group_info g;
    log_head();
    fprintf(data.log, "\"what\":\"step\",\"camp\":[%d,%d]", camp[0], camp[1]);
    for (int side = 0; side < 2; side++) {
        fprintf(data.log, ",\"%s\":[", side ? "blue" : "red");
        for (int i = 0; fork_battlebench_group(side, i, &g); i++) {
            const formation *m = formation_get(g.id);
            int x = m->standard_x, y = m->standard_y, u, v;
            if (side && !fork_attack_get_order(m->id, &x, &y)) {
                x = m->x_home;
                y = m->y_home;
            }
            fork_battlebench_to_field(x, y, &u, &v);
            fprintf(data.log, "%s[\"%s\",%d,%d,%d,%d,%d,%d,%d,%d]", i ? "," : "", kind_name(g.kind), g.men, g.fighting, g.broken, g.u, g.v, u, v, m->layout);
        }
        fprintf(data.log, "]");
    }
    fprintf(data.log, "}\n");
}

static int by_itself(void) // nobody plays
{
    return fork_battlemind_both() || fork_battlebench_drill();
}

static void log_orders(int first)
{
    fork_battlebench_group_info g;
    for (int i = 0; fork_battlebench_group(data.yours, i, &g); i++) {
        const formation *m = formation_get(g.id);
        int x, y;
        ordered_place(m, &x, &y);
        int moved = (x || y) && (x != data.orders[i].x || y != data.orders[i].y);
        int left = data.orders[i].home && !m->is_at_fort, home = !data.orders[i].home && m->is_at_fort;
        int formed = m->layout != data.orders[i].layout;
        if (!first && (moved || left || home || formed)) {
            int u, v;
            fork_battlebench_to_field(x, y, &u, &v);
            log_head();
            fprintf(data.log, "\"what\":\"order\",\"group\":%d,\"kind\":\"%s\",\"order\":\"%s\",\"to\":[%d,%d],\"from\":[%d,%d],\"formation\":\"%s\",\"men\":%d,"
                "\"fighting\":%d,\"paused\":%d}\n", i + 1, kind_name(g.kind), home ? "home" : moved || left ? "move" : "formation", u, v, g.u, g.v,
                m->layout < 8 ? LAYOUTS[m->layout] : "?", g.men, g.fighting, game_state_is_paused());
            fflush(data.log);
        }
        data.orders[i].x = x;
        data.orders[i].y = y;
        data.orders[i].layout = m->layout;
        data.orders[i].home = m->is_at_fort;
    }
    if (!first && (data.paused != game_state_is_paused() || data.speed != setting_game_speed())) {
        log_head();
        fprintf(data.log, "\"what\":\"clock\",\"paused\":%d,\"speed\":%d}\n", game_state_is_paused(), setting_game_speed());
        fflush(data.log);
    }
    data.paused = game_state_is_paused();
    data.speed = setting_game_speed();
}

static void log_broken(void)
{
    fork_battlebench_group_info g;
    for (int side = 0; side < 2; side++) {
        for (int i = 0; fork_battlebench_group(side, i, &g); i++) {
            if (g.broken && !data.broken[side][i]) {
                data.broken[side][i] = 1;
                log_head();
                fprintf(data.log, "\"what\":\"broken\",\"whose\":\"%s\",\"group\":%d,\"kind\":\"%s\",\"men\":%d,\"at\":[%d,%d]}\n",
                    side == data.yours ? "yours" : "his", i + 1, kind_name(g.kind), g.men, g.u, g.v);
                fflush(data.log);
            }
        }
    }
}

static void log_reaction(int id, const char *what)
{
    fork_battlebench_group_info g;
    for (int i = 0; fork_battlebench_group(!data.yours, i, &g); i++) {
        if (g.id == id) {
            log_head();
            fprintf(data.log, "\"what\":\"his reaction\",\"group\":%d,\"kind\":\"%s\",\"why\":\"%s\",\"men\":%d,\"fighting\":%d,\"morale\":%d,\"at\":[%d,%d]}\n",
                i + 1, kind_name(g.kind), what, g.men, g.fighting, formation_get(id)->morale, g.u, g.v);
            fflush(data.log);
        }
    }
}

static void show_field(void)
{
    int x, y, width, height;
    city_view_get_viewport(&x, &y, &width, &height);
    data.width = width;
    int wide = 135000 / (width > 0 ? width : 1), high = 80000 / (height > 0 ? height : 1); // the field is 1350 pixels wide at 100%
    int scale = calc_bound(((wide > high ? wide : high) + 9) / 10 * 10, 100, 200);
    city_view_set_scale(scale);
    city_view_go_to_grid_offset(fork_battlebench_tile(13, 0));
}

static void stop(const char *why)
{
    printf("The battle can't start: %s.\n", why);
    exit(1);
}

static void start(void)
{
    const char *save = getenv("FORK_PLAYBATTLE_SAVE"), *number = getenv("FORK_PLAYBATTLE_NUMBER"), *log = getenv("FORK_PLAYBATTLE_LOG");
    if (data.battle < 1 || data.battle > FORK_BATTLES_TO_PLAY) {
        stop("there is no such battle");
    }
    data.yours = fork_battlebench_your_side(data.battle);
    data.log = log && *log ? fopen(log, "w") : stdout;
    if (!data.log) {
        stop("the file for the log can't be written");
    }
    fork_background_setup(); // no autosaves
    config_set(CONFIG_UI_SHOW_MILITARY_SIDEBAR, 1); // the buttons for the formations
    if (!save || game_file_load_saved_game(dir_get_file_at_location(save, PATH_LOCATION_SAVEGAME)) != FILE_LOAD_SUCCESS) {
        stop("the save with the field can't be read");
    }
    scenario_invasion_clear();
    fork_defence_set_active(0);
    fork_attack_set_player_commands(data.yours); // blue: the controls he has in the opponent's city
    fork_attackcheck_fill_forts();
    city_god_spirit_of_mars_mark_used();
    fork_visit_group groups[10];
    int count = 0, ids[10];
    for (int kind = 1; kind < FORK_ATTACK_KINDS; kind++) {
        for (int i = 0; i < fork_battlebench_groups_abroad(data.battle, kind); i++) {
            groups[count++] = (fork_visit_group) { kind, 16, 1, 80 };
        }
    }
    fork_visit_send_groups(groups, count, ids);
    formation_calculate_figures();
    data.number = number ? atoi(number) : 0;
    if (!fork_battlebench_line_up(data.battle, data.number)) {
        stop("a group is missing");
    }
    fork_react_tell(log_reaction);
    fork_battlebench_lead_enemy(data.battle, 0);
    for (int i = 0; i < 2; i++) { // men who have just come are drawn, and the flags put up, only when time has passed
        fork_background_tick();
    }
    data.start = data.last_look = now();
    setting_set_game_speed(SPEED);
    window_city_show();
    if (!game_state_is_paused()) {
        game_state_toggle_paused();
    }
    city_warning_clear_all();
    show_field();
    log_orders(1);
    fprintf(data.log, "{\"battle\":%d,\"number\":%d,\"you\":\"%s\",\"reacts\":%d,\"places\":\"[tiles from red's start towards blue's, tiles to the side]; blue starts at 26\"}\n", data.battle, data.number,
        data.yours ? "blue, attacker" : "red, defender", fork_features.opponent_reacts);
    log_men("start");
}

static void looked_at(int accepted, int checked)
{
}

static void finish(void)
{
    static char title[60], text[300];
    int me = data.yours, yours = fork_battlebench_men(me, 1), his = fork_battlebench_men(!me, 1), all = fork_battlebench_men(me, 0), his_all = fork_battlebench_men(!me, 0);
    data.over = 1;
    log_men("end");
    log_head();
    fprintf(data.log, "\"what\":\"result\",\"won\":\"%s\",\"yours\":%d,\"his\":%d,\"standing\":[%d,%d]}\n",
        yours > his ? "you" : his > yours ? "he" : "nobody", all, his_all, yours, his);
    fflush(data.log);
    snprintf(title, sizeof(title), "%s", yours ? "You hold the field" : his ? "He holds the field" : "Nobody holds the field");
    snprintf(text, sizeof(text), "The battle took %d days. Of your men %d are alive, of his %d. Those who lost their nerve have left the field.",
        (now() - data.start + 25) / 50, all, his_all);
    if (!game_state_is_paused()) {
        game_state_toggle_paused();
    }
    if (by_itself()) {
        exit(0);
    }
    window_popup_dialog_show_confirmation(string_from_ascii(title), string_from_ascii(text), 0, looked_at);
}

// ---- FORK_PLAYBATTLE_TRY: what a player would do, through the same functions as his mouse ----

static void picture(const char *what)
{
    window_draw(1);
    graphics_save_screenshot(SCREENSHOT_DISPLAY);
    printf("{\"picture\":\"%s\"}\n", what);
    fflush(stdout);
    sleep(1); // the file's name is the time
}

static void say(const char *what, int ok)
{
    printf("{\"tried\":\"%s\",\"ok\":%d}\n", what, ok);
    fflush(stdout);
}

static int first_man(int side, int group)
{
    fork_battlebench_group_info g;
    fork_battlebench_group(side, group, &g);
    return figure_get(formation_get(g.id)->figures[0])->grid_offset;
}

static void press_formation_button(int x, int y)
{
    mouse m;
    memset(&m, 0, sizeof(m));
    m.x = sidebar_common_get_x_offset_expanded() + x;
    m.y = y;
    m.is_inside_window = m.window_has_focus = 1;
    m.left.went_up = 1;
    widget_sidebar_military_handle_input(&m);
}

static void order_by_clicks(int group, int tile, const char *what)
{
    fork_battlebench_group_info g;
    int x, y;
    fork_battlebench_group(data.yours, group, &g);
    window_city_show();
    fork_attackcheck_click(first_man(data.yours, group), 0);
    int selected = (int) formation_get_selected() == g.id;
    fork_attackcheck_click(tile, 0);
    ordered_place(formation_get(g.id), &x, &y);
    window_city_show();
    if (what) {
        say(what, selected && map_grid_offset(x, y) == tile);
    }
}

// FORK_PLAYBATTLE_TRY=2, battle 2: nothing is ordered for six days, then only the archers shoot, first at his archers, then at his legionaries
static void try_archers_alone(void)
{
    static int frame, ordered, at_start;
    fork_battlebench_group_info g, his;
    mouse_set_position(300, 300);
    fork_battlebench_group(1, 1, &g);
    if (++frame == 3) {
        at_start = g.u * 100 + g.v;
        setting_set_game_speed(getenv("FORK_PLAYBATTLE_TRY_SPEED") ? atoi(getenv("FORK_PLAYBATTLE_TRY_SPEED")) : 500);
        game_state_toggle_paused();
    } else if (!ordered && now() - data.start >= 300) {
        ordered = 1;
        say("blue stands still for six days without an order", abs(g.u * 100 + g.v - at_start) <= 101);
        printf("{\"archers_at\":[%d,%d]}\n", g.u, g.v);
        order_by_clicks(1, fork_battlebench_tile(14, -5), "the archers go to his archers");
    } else if (ordered == 1 && fork_battlebench_group(0, 1, &his) && his.broken && now() - data.start > 1900) {
        ordered = 2; // long after the first has broken
        fork_battlebench_group(0, 0, &his);
        order_by_clicks(1, fork_battlebench_tile(his.u + 9, his.v), "the archers go to his legionaries");
    } else if (data.over) {
        exit(0);
    }
}

static void try_right_clicks(void)
{
    fork_battlebench_group_info g;
    for (int his = 1; his >= 0; his--) {
        for (int i = 0; fork_battlebench_group(his ? !data.yours : data.yours, i, &g); i++) {
            int men = g.men, selected;
            window_city_show();
            fork_attackcheck_click(first_man(his ? !data.yours : data.yours, i), 0);
            selected = (int) formation_get_selected() == g.id;
            say(his ? "a click doesn't select an enemy group" : "a click selects his own", his ? !selected : selected);
            window_city_show();
            city_warning_clear_all(); // else the click only takes the warning away
            fork_attackcheck_click(first_man(his ? !data.yours : data.yours, i), 1);
            printf("{\"right_click\":\"%s\",\"kind\":\"%s\",\"men\":%d,\"window\":%d}\n", his ? "enemy" : "own", kind_name(g.kind), men, window_is(WINDOW_BUILDING_INFO));
            picture(his ? "right click on the enemy" : "right click on his own");
        }
    }
    exit(0);
}

static void try_it(void)
{
    static int frame, seen, onto, clicked, shot, free_ground, place_of_archers, red_men;
    fork_battlebench_group_info g, his;
    int me = data.yours, u = me ? 17 : 8, x, y;
    frame++;
    mouse_set_position(300, 300); // at the edge it would scroll the map
    fork_battlebench_group(me, 0, &g);
    formation *m = formation_get(g.id);
    if (frame == 3) {
        say("it starts paused", game_state_is_paused());
        red_men = fork_battlebench_men(0, 0);
        picture("1-start");
    } else if (frame == 5) {
        fork_attackcheck_click(first_man(me, 0), 0);
        say("a click on a group selects it", (int) formation_get_selected() == g.id);
    } else if (frame == 40) {
        city_view_go_to_grid_offset(fork_battlebench_tile(me ? 21 : 6, 0));
        int layout = m->layout;
        for (int by = 340; by < 440 && m->layout == layout; by += 10) { // the button is where the game drew it
            press_formation_button(90, by);
        }
        say("a formation button changes the formation", m->layout != layout);
        window_city_military_show(g.id);
        picture("2-selected");
        free_ground = fork_battlebench_tile(u, 2);
        order_by_clicks(0, free_ground, "a click on free ground is an order while paused");
        if (me) {
            place_of_archers = fork_battlebench_tile(14, -5);
            order_by_clicks(1, place_of_archers, "the archers too");
        }
    } else if (frame == 60) {
        fork_battlebench_group(me, 0, &g);
        say("nobody moves while paused", now() == data.start);
        setting_set_game_speed(getenv("FORK_PLAYBATTLE_TRY_SPEED") ? atoi(getenv("FORK_PLAYBATTLE_TRY_SPEED")) : 500);
        game_state_toggle_paused();
    } else if (frame > 60 && !seen && now() - data.start >= 600) {
        seen = 1;
        fork_battlebench_to_field(m->x_home, m->y_home, &x, &y);
        printf("{\"group_1_at\":[%d,%d],\"ordered_to\":[%d,2]}\n", x, y, u);
        say("the order given while paused was carried out within twelve days", calc_maximum_distance(x, y, u, 2) <= 1);
        show_field();
        picture("3-twelve-days");
        if (me) {
            printf("{\"archers_shot\":%d,\"red_men\":%d}\n", shot, fork_battlebench_men(0, 0));
            say("the archers shoot from their place", shot && fork_battlebench_men(0, 0) < red_men);
            game_state_toggle_paused();
            fork_battlebench_group(0, 0, &his);
            order_by_clicks(0, first_man(0, 0), "a click on the enemy while paused is an order onto him");
            game_state_toggle_paused();
            onto = now();
        }
    } else if (seen && !data.over && now() - onto > 400 && now() - clicked >= 100) { // everyone at the nearest, archers if he is out of reach
        clicked = now();
        for (int i = 0; fork_battlebench_group(me, i, &g); i++) {
            int best = 999, at = 0;
            for (int j = 0; fork_battlebench_group(!me, j, &his); j++) {
                int distance = calc_maximum_distance(g.u, g.v, his.u, his.v);
                if (his.men && !his.broken && distance < best) {
                    best = distance;
                    at = fork_battlebench_tile(his.u, his.v);
                }
            }
            if (g.men && !g.broken && !g.fighting && at && (g.kind != FIGURE_FORT_ARCHER || best > 12)) {
                window_city_military_show(g.id);
                fork_attackcheck_click(at, 0);
                window_city_show();
            }
        }
    } else if (data.over) {
        int left_side = fork_battlebench_men(me, 1) ? me : !me, group = 0;
        while (fork_battlebench_group(left_side, group, &g) && (!g.men || g.broken)) {
            group++;
        }
        city_view_go_to_grid_offset(fork_battlebench_tile(g.u, g.v));
        say("the end is told", window_is(WINDOW_POPUP_DIALOG));
        picture("4-end");
        exit(0);
    }
    if (me && fork_battlebench_group(1, 1, &g)) {
        shot |= formation_get(g.id)->missile_fired > 0;
    }
}

static void look(void)
{
    data.last_look = now();
    if (fork_battlemind_both()) {
        fork_battlemind_look_both(now() - data.start, !data.yours, data.log);
    } else if (fork_battlemind_on()) {
        fork_battlemind_look(now() - data.start, !data.yours, data.log);
    }
    fork_battlebench_lead_enemy(data.battle, now() - data.start);
    int day = (now() - data.start) / 50;
    if (day != data.last_day) {
        data.last_day = day;
        log_men("day");
    }
    int lost = 0, camp[2];
    if (fork_battlebench_drill()) {
        lost = fork_battlebench_camp(camp);
        log_step(camp);
        if (lost) {
            log_men("camp lost");
        }
    }
    if (lost || !fork_battlebench_men(0, 1) || !fork_battlebench_men(1, 1) || (by_itself() && day >= LAST_DAY)) {
        finish();
    }
}

static void keep_able(void) // red's legions: neither Mars nor the emperor wants them today
{
    fork_battlebench_group_info g;
    for (int i = 0; !data.yours && fork_battlebench_group(0, i, &g); i++) {
        formation_get(g.id)->cursed_by_mars = formation_get(g.id)->empire_service = 0;
    }
}

static void run_drill(void) // to the end, and only the days in FORK_DRILL_PICTURES are drawn
{
    const char *wanted = getenv("FORK_DRILL_PICTURES");
    int drawn = 0;
    while (!data.over) {
        keep_able();
        fork_background_tick();
        int day = (now() - data.start) / 50;
        if (wanted && day != drawn) {
            char number[20];
            snprintf(number, sizeof(number), ",%d,", day);
            drawn = day;
            if (strstr(wanted, number)) {
                show_field();
                picture(number);
            }
        }
        if (now() - data.last_look >= LOOK) {
            log_broken();
            look();
        }
    }
}

void fork_playbattle_on_frame(void)
{
    static int frame;
    const char *battle = getenv("FORK_PLAYBATTLE");
    if (!battle || !*battle) {
        return;
    }
    if (++frame < 5) {
        return;
    }
    if (frame == 5) {
        data.battle = atoi(battle);
        start();
    }
    if (window_is(WINDOW_MESSAGE_DIALOG) && (data.last_window == WINDOW_CITY || data.last_window == WINDOW_CITY_MILITARY)) {
        window_city_return(); // the city's letters have nothing to do with the battle
    }
    data.last_window = window_get_id();
    if (frame == 10 && fork_battlebench_drill()) {
        run_drill();
    }
    if (frame == 10 && by_itself()) {
        setting_set_game_speed(500);
        game_state_toggle_paused();
    }
    fork_battlebench_group_info g;
    keep_able();
    log_orders(0);
    log_broken();
    int x, y, width, height;
    city_view_get_viewport(&x, &y, &width, &height);
    if (now() == data.start && width != data.width && window_is(WINDOW_CITY)) {
        show_field(); // the window has got its size only now
    }
    if (!data.over && now() - data.last_look >= LOOK) {
        look();
    }
    const char *way = getenv("FORK_PLAYBATTLE_TRY");
    if (way && *way == '3' && frame > 8) { // the controls, once
        int ids[10], count = 0;
        while (fork_battlebench_group(1, count, &g)) {
            ids[count++] = g.id;
        }
        if (way[1] > '1' && way[1] - '1' < count) {
            int first = ids[way[1] - '1'];
            ids[way[1] - '1'] = ids[0];
            ids[0] = first;
        }
        fork_battlebench_group(0, 0, &g);
        game_state_toggle_paused();
        fork_controlcheck_field(ids, count, fork_battlebench_tile(20, 2), g.id);
        printf("{\"men_with_those_who_left\":%d}\n", fork_battlebench_men(1, 0));
        exit(0);
    } else if (way && *way == '3') {
    } else if (way && *way == '4' && frame > 8) {
        try_right_clicks();
    } else if (way && *way == '4') {
    } else if (way && *way == '5' && frame > 8) { // the city's controls, and then his groups'
        show_field();
        fork_foreigncheck(data.yours ? "a battle in which he attacks" : "a battle in which he defends");
        fork_battlebench_group(data.yours, 0, &g);
        order_by_clicks(0, fork_battlebench_tile(data.yours ? 17 : 8, 2), "his group is selected and ordered by clicks");
        show_field();
        window_city_military_show(g.id);
        picture("an own group selected");
        exit(0);
    } else if (way && *way == '5') {
        mouse_set_position(300, 300); // at the edge it would scroll the map
    } else if (way && *way == '2') {
        try_archers_alone();
    } else if (way) {
        try_it();
    }
}
