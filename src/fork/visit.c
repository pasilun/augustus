#include "fork/visit.h"

#include "city/gods.h"
#include "city/finance.h"
#include "city/labor.h"
#include "city/view.h"
#include "core/dir.h"
#include "core/file.h"
#include "core/calc.h"
#include "core/log.h"
#include "figure/figure.h"
#include "figure/formation.h"
#include "fork/absence.h"
#include "fork/attack.h"
#include "fork/conquest.h"
#include "fork/conquest_state.h"
#include "fork/expedition.h"
#include "fork/features.h"
#include "fork/opponent.h"
#include "fork/opponent_city.h"
#include "fork/opponent_kept.h"
#include "fork/opponent_ledger.h"
#include "fork/opponent_lock.h"
#include "fork/opponent_mind.h"
#include "fork/opponent_state.h"
#include "fork/raid.h"
#include "fork/defence.h"
#include "fork/duel.h"
#include "fork/spy.h"
#include "game/file.h"
#include "game/file_io.h"
#include "game/settings.h"
#include "game/state.h"
#include "game/time.h"
#include "graphics/window.h"
#include "platform/file_manager.h"
#include "scenario/invasion.h"
#include "widget/sidebar/military.h"
#include "window/city.h"

#include <stdio.h>
#include <string.h>

#define FOLDER "visit"
#define OWN_CITY "own-city.svx"
#define HIS_CITY "his-city.svx"
#define MAX_GROUPS 16
#define QUIET_WAIT_MS 3000
#define VISIT_WAIT_MS 50 // a frame: the player's legions ask again in the next one

#define BORDER_ROOM 16 // tiles
#define GROUP_WIDTH 5 // 16 men in column, and a tile between
#define MARS_SPARES 50 // from here on a god may bless a city (city/gods.c)

static struct {
    int his_treasury; // when his city was opened
    int his_month; // as the clock then
    int active;
    int own_io; // the visit itself reads or writes a city
    int sending; // groups are arriving in the city on the screen
    int stuck; // the player's city could not be loaded: don't try again every frame
    int game_speed;
    int mars; // how Mars thinks of the player, in his own city
    struct { // how he looked at his city: every load sets the zoom to 100 and takes the overlay off
        int scale;
        int x;
        int y;
        int overlay;
    } look;
    int came; // the moment in his city when the soldiers came, in ticks
    int came_month;
    int came_men;
    int his_men;
    char his_city[FORK_OPPONENT_CITY_FILE]; // his file, as his own save knows of no opponent
    // the player's, not part of a save: kept here while the other city uses the same variables
    int water_start;
    int tourism_counts[CITY_FINANCE_TOURISM_TYPES];
    // one for each legion (11.6z d); none when the visit was started with numbers only
    int group_count;
    struct {
        int formation_id;
        int fled;
        int morale; // of a group the player called home, as it left
    } groups[MAX_GROUPS];
} data;

static int busy; // the last one who wanted to open his city found it locked
static int busy_month; // the month (from 1) in which nobody asks for it quietly any more, 0 for none

static const char *path_of(const char *name, char *path)
{
    snprintf(path, FILE_NAME_MAX, "%s" FOLDER "/%s",
        platform_file_manager_get_directory_for_location(PATH_LOCATION_SAVEGAME, 0), name);
    return path;
}

const char *fork_visit_path(const char *name, char *path)
{
    return path_of(name, path);
}

void fork_visit_new_city_file(char *name, size_t size)
{
    char path[FILE_NAME_MAX];
    snprintf(name, size, "%s", HIS_CITY);
    for (int i = 2; file_exists(path_of(name, path), NOT_LOCALIZED); i++) {
        snprintf(name, size, "his-city-%d.svx", i); // the first is another game's
    }
}

void fork_visit_write_clock(void)
{
    static int month = -1, ended;
    static char file[FORK_OPPONENT_CITY_FILE], turn[FORK_OPPONENT_TURN];
    int now = fork_opponent_city.months - fork_opponent_city.lived; // the program has to play only the others
    if (!fork_features.opponent || !*fork_opponent_city.file || data.active || fork_duel_rests() ||
        (now == month && ended == fork_conquest_over() && !strcmp(file, fork_opponent_city.file) && !strcmp(turn, fork_opponent_turn()))) {
        return;
    }
    char folder[FILE_NAME_MAX];
    ended = fork_conquest_over();
    fork_opponent_clock_end(ended);
    fork_opponent_mind_write_view(); // he reads it when the clock has changed
    if (!fork_opponent_clock_write(path_of("", folder), fork_opponent_city.file, now, fork_opponent_turn(),
        fork_opponent_turn_back())) {
        log_error("Visit: unable to write the clock in", folder, 0);
    }
    month = now;
    snprintf(turn, sizeof(turn), "%s", fork_opponent_turn());
    snprintf(file, sizeof(file), "%s", fork_opponent_city.file);
}

int fork_visit_was_busy(void)
{
    return busy;
}

static void create_folder(void)
{
    char base[FILE_NAME_MAX];
    snprintf(base, sizeof(base), "%s", platform_file_manager_get_directory_for_location(PATH_LOCATION_SAVEGAME, 0));
    platform_file_manager_create_directory(FOLDER, *base ? base : 0, 0);
}

static int write_city(const char *name)
{
    char temporary[FILE_NAME_MAX], path[FILE_NAME_MAX];
    create_folder();
    path_of("writing.svx", temporary);
    data.own_io = 1;
    int ok = game_file_write_saved_game(temporary);
    data.own_io = 0;
    return ok && rename(temporary, path_of(name, path)) == 0; // a failed write leaves the old file whole
}

// with what he can send of it, for his decisions
static int write_his_city(void)
{
    char path[FILE_NAME_MAX];
    unsigned int from = fork_features.opponent ? fork_opponent_ledger_checksum(path_of(data.his_city, path)) : 0;
    int ok = write_city(data.his_city);
    if (ok && fork_features.opponent) {
        fork_opponent_mind_write_means(path_of(data.his_city, path));
        fork_opponent_ledger_add(path, data.his_month, data.his_treasury, city_finance_treasury(), from);
    }
    return ok;
}

static int count_his_men(void)
{
    fork_spy_facts facts;
    fork_spy_look(&facts);
    return facts.men_home;
}

static int load_city(const char *path)
{
    data.own_io = 1;
    int ok = game_file_load_saved_game(path) == FILE_LOAD_SUCCESS;
    data.own_io = 0;
    return ok;
}

static int is_soldier(const figure *f)
{
    return f->state == FIGURE_STATE_ALIVE && f->type == FIGURE_ENEMY_CAESAR_LEGIONARY &&
        fork_attack_get_kind(f->formation_id);
}

int fork_visit_soldiers(void)
{
    int soldiers = 0;
    for (unsigned int i = 1; data.active && i < figure_count(); i++) {
        figure *f = figure_get(i);
        soldiers += is_soldier(f) && !figure_is_dead(f);
    }
    return soldiers;
}

void fork_visit_let_go(const figure *soldier)
{
    for (unsigned int i = 1; i < figure_count(); i++) {
        figure *f = figure_get(i);
        if (f->state == FIGURE_STATE_ALIVE && f->opponent_id && (unsigned int) f->opponent_id == soldier->id) {
            f->num_attackers = 0;
            f->opponent_id = f->attacker_id1 = f->attacker_id2 = 0;
        }
    }
}

void fork_visit_remove_soldier(figure *soldier)
{
    fork_visit_let_go(soldier); // his id is used again for others
    figure_delete(soldier);
}

static void remove_soldiers(void)
{
    for (unsigned int i = 1; i < figure_count(); i++) {
        if (is_soldier(figure_get(i))) {
            fork_visit_remove_soldier(figure_get(i));
        }
    }
    for (int i = 1; i < formation_count(); i++) {
        const formation *m = formation_get(i);
        if (m->in_use && fork_attack_get_kind(i)) {
            formation_clear(i);
        }
    }
}

static int load_own_city(void)
{
    fork_opponent_lock_release(); // his city has been written, if it was to be
    char path[FILE_NAME_MAX];
    if (!load_city(path_of(OWN_CITY, path))) {
        log_error("Visit: unable to load the player's city", path, 0);
        data.stuck = 1;
        return 0;
    }
    fork_attack_clear_all();
    data.active = 0;
    fork_opponent_on_loaded();
    city_labor_set_water_start(data.water_start);
    city_finance_tourism_counts(data.tourism_counts, 1);
    setting_reset_speeds(data.game_speed, setting_scroll_speed());
    city_view_set_scale(data.look.scale);
    city_view_set_camera(data.look.x, data.look.y); // after the zoom, which decides how near the edge he may look
    if (data.look.overlay != OVERLAY_NONE) {
        game_state_set_overlay(data.look.overlay);
    }
    window_city_show();
    return 1;
}

// INVASION_TYPE_CAESAR without the Emperor's own books: this attack isn't his. Returns the last formation that came
static int attack_with(int soldiers, fork_attack_kind kind)
{
    char before[1000] = { 0 };
    int last = 0;
    for (int i = 1; i < formation_count() && i < 1000; i++) {
        before[i] = formation_get(i)->in_use != 0;
    }
    int came = soldiers > 0 && scenario_invasion_start_from_caesar(soldiers);
    for (int i = 1; came && i < formation_count() && i < 1000; i++) {
        const formation *m = formation_get(i);
        if (m->in_use && !before[i] && m->figure_type == FIGURE_ENEMY_CAESAR_LEGIONARY) {
            fork_attack_set_kind(i, kind);
            last = i;
        }
    }
    return last;
}

void fork_visit_send_groups(const fork_visit_group *groups, int count, int *ids)
{
    data.sending = 1;
    for (int i = 0, order = 0; i < count; i++) {
        int id = attack_with(groups[i].soldiers, groups[i].kind);
        ids[i] = id;
        if (!id) {
            continue;
        }
        formation *m = formation_get(id);
        m->has_military_training = groups[i].trained;
        int legion = groups[i].legion_id ? groups[i].legion_id : i + 1;
        m->legion_flag_id = widget_sidebar_military_get_standard_image(legion);
        m->legion_name_group = widget_sidebar_military_get_legion_name_group(legion);
        m->legion_name_id = widget_sidebar_military_get_legion_name_id(legion);
        formation_change_morale(m, groups[i].morale - m->morale);
        for (unsigned int n = 1; n < figure_count(); n++) { // one group after the other, as in the game's attacks
            figure *f = figure_get(n);
            if (f->state == FIGURE_STATE_ALIVE && f->formation_id == id && f->type == FIGURE_ENEMY_CAESAR_LEGIONARY) {
                f->wait_ticks += 200 * order;
            }
        }
        order++;
    }
    data.sending = 0;
}

int fork_visit_sends_soldiers(void)
{
    return data.active || data.sending;
}

static int near_an_earlier_group(const int *ids, int index)
{
    int x, y, to_x, to_y;
    fork_attack_get_order(ids[index], &x, &y);
    for (int i = 0; i < index; i++) {
        if (ids[i] && fork_attack_get_order(ids[i], &to_x, &to_y) && calc_maximum_distance(x, y, to_x, to_y) < GROUP_WIDTH) {
            return 1;
        }
    }
    return 0;
}

// without an order the game's attackers go for the city by themselves: the player's wait where they came in
static void wait_at_the_border(const int *ids, int count)
{
    formation_calculate_figures(); // else the new groups count as empty until the first tick, and take no order
    for (int i = 0; i < count; i++) {
        formation *m = ids[i] ? formation_get(ids[i]) : 0;
        int done = !m;
        if (m) {
            formation_set_home(m, m->x, m->y); // a new group has none before its first tick, and the order needs it
        }
        for (int side = 0; !done && side <= BORDER_ROOM; side++) { // the nearest place with room for the group
            for (int dy = -side; !done && dy <= side; dy++) {
                for (int dx = -side; !done && dx <= side; dx += side && dy != -side && dy != side ? 2 * side : 1) {
                    done = fork_attack_order(ids[i], m->x_home + dx, m->y_home + dy) && !near_an_earlier_group(ids, i);
                }
            }
        }
        if (!done) {
            log_error("Visit: no place to wait for group", 0, ids[i]);
        }
    }
}

// the player's city goes to its file and the opponent's is loaded. @return 0 if the player is still in his own
static int open_his_city(const char *his_save, int wait_ms)
{
    char path[FILE_NAME_MAX], his_city[FORK_OPPONENT_CITY_FILE];
    snprintf(his_city, sizeof(his_city), "%s", *fork_opponent_city.file ? fork_opponent_city.file : HIS_CITY);
    create_folder(); // the lock is a file in it
    busy = fork_features.opponent && !fork_opponent_lock_take(path_of(his_city, path), wait_ms);
    if (busy) {
        return 0;
    }
    int away = fork_opponent_away();
    if (his_save && !away) {
        snprintf(path, sizeof(path), "%s", his_save);
    } else { // while his legions are away, only this file knows it
        path_of(his_city, path);
    }
    memset(&data, 0, sizeof(data));
    memcpy(data.his_city, his_city, sizeof(his_city));
    data.his_month = fork_opponent_city.months - fork_opponent_city.lived;
    data.game_speed = setting_game_speed();
    data.mars = city_god_happiness(GOD_MARS);
    data.look.scale = city_view_get_scale();
    city_view_get_camera(&data.look.x, &data.look.y);
    data.look.overlay = game_state_overlay();
    data.water_start = city_labor_water_start();
    city_finance_tourism_counts(data.tourism_counts, 0);
    data.active = 1; // from here nothing goes to the player's files or log
    if (!write_city(OWN_CITY)) {
        data.active = 0;
        fork_opponent_lock_release();
        return 0;
    }
    if (!load_city(path)) {
        load_own_city();
        return 0;
    }
    data.his_treasury = city_finance_treasury();
    if (!away) {
        fork_expedition_take_back_rest(); // the player loaded an earlier game: this one knows of no attack
    }
    return 1;
}

int fork_visit_quietly(const char *his_save, int (*action)(void))
{
    int month = game_time_total_months() + 1;
    if (data.active) {
        return -1;
    }
    if (busy_month == month) {
        busy = 1;
        return FORK_VISIT_BUSY;
    }
    if (!open_his_city(his_save, QUIET_WAIT_MS)) {
        if (busy) {
            busy_month = month;
            log_info("Visit: the opponent's city is in use, again next month", 0, 0);
        }
        return busy ? FORK_VISIT_BUSY : -1;
    }
    busy_month = 0;
    int result = action();
    if (result > 0 && !write_his_city()) {
        log_error("Visit: unable to save the opponent's city", 0, 0);
        result = -1;
    }
    return load_own_city() ? result : -1;
}

static int start(const char *his_save, const int *soldiers, const fork_visit_group *groups, int count)
{
    int asked = 0;
    for (int kind = 1; soldiers && kind < FORK_ATTACK_KINDS; kind++) {
        asked += soldiers[kind];
    }
    for (int i = 0; i < count; i++) {
        asked += groups[i].soldiers;
    }
    int raiding = fork_raid_leaving_home();
    if (data.active || asked <= 0 || !open_his_city(his_save, VISIT_WAIT_MS)) {
        return 0;
    }
    for (int kind = 1; soldiers && kind < FORK_ATTACK_KINDS; kind++) {
        attack_with(soldiers[kind], kind);
    }
    int ids[MAX_GROUPS] = { 0 };
    fork_visit_send_groups(groups, count, ids);
    data.group_count = count;
    for (int i = 0; i < count; i++) {
        data.groups[i].formation_id = ids[i];
    }
    int came = fork_visit_soldiers();
    if (!came) {
        load_own_city();
        return 0;
    }
    fork_conquest_state_let_go();
    fork_raid_begin_visit(raiding);
    data.came = fork_absence_now();
    data.came_men = came;
    data.his_men = count_his_men();
    data.came_month = game_time_total_months();
    fork_attack_set_player_commands(1);
    if (!fork_duel_on()) { // there code leads them
        wait_at_the_border(ids, count);
    }
    if (count > 0 && !raiding) {
        fork_defence_await();
    }
    setting_reset_speeds(data.game_speed, setting_scroll_speed());
    window_city_show();
    for (unsigned int i = 1; i < figure_count(); i++) {
        if (is_soldier(figure_get(i))) {
            city_view_go_to_grid_offset(figure_get(i)->grid_offset);
            break;
        }
    }
    return came;
}

int fork_visit_go(const char *his_save, const int soldiers[FORK_ATTACK_KINDS])
{
    return start(his_save, soldiers, 0, 0);
}

int fork_visit_go_groups(const char *his_save, const fork_visit_group *groups, int count)
{
    return count > 0 && count <= MAX_GROUPS ? start(his_save, 0, groups, count) : 0;
}

static int group_of(const figure *f)
{
    for (int i = 0; i < data.group_count; i++) {
        if (data.groups[i].formation_id && data.groups[i].formation_id == f->formation_id) {
            return i;
        }
    }
    return -1;
}

void fork_visit_on_fled(const figure *f)
{
    if (data.active && f->type == FIGURE_ENEMY_CAESAR_LEGIONARY && fork_attack_get_kind(f->formation_id) &&
        group_of(f) >= 0) {
        data.groups[group_of(f)].fled++;
        if (fork_attack_leaves(formation_get(f->formation_id))) {
            data.groups[group_of(f)].morale = formation_get(f->formation_id)->morale;
        }
    }
}

static int count_survivors(fork_visit_group *groups)
{
    int fled = 0;
    for (int i = 0; i < data.group_count; i++) {
        groups[i].soldiers = data.groups[i].fled;
        fled += data.groups[i].fled;
        // the number of a group that is gone may have been given to another
        groups[i].morale = fork_attack_get_kind(data.groups[i].formation_id) ?
            formation_get(data.groups[i].formation_id)->morale : data.groups[i].morale ? data.groups[i].morale : 10;
    }
    for (unsigned int i = 1; i < figure_count(); i++) {
        const figure *f = figure_get(i);
        if (is_soldier(f) && !figure_is_dead(f) && group_of(f) >= 0) {
            groups[group_of(f)].soldiers++;
        }
    }
    return fled;
}

int fork_visit_home(void)
{
    if (!data.active) {
        return -1;
    }
    fork_visit_group groups[MAX_GROUPS] = { 0 };
    int group_count = data.group_count;
    int survivors = fork_visit_soldiers() + count_survivors(groups);
    int ticks_away = fork_absence_now() - data.came, lived = game_time_total_months() - data.came_month;
    int won = fork_conquest_end_visit();
    fork_raid_end_visit();
    remove_soldiers();
    fork_attack_clear_all();
    fork_opponent_ledger_cause("battle"); // and the months it took
    int came_men = data.came_men, his_men = data.his_men, his_left = count_his_men();
    if (!write_his_city()) {
        log_error("Visit: unable to keep the damage in the opponent's city", 0, 0);
    }
    if (!load_own_city()) {
        return -1;
    }
    fork_raid_after_visit(survivors);
    fork_opponent_event_add(FORK_OPPONENT_EVENT_BATTLE_HOME, survivors * 3 <= came_men,
        his_men > his_left ? his_men - his_left : 0, his_left, came_men - survivors);
    fork_opponent_city.lived += lived; // the clock counts on while the months are caught up
    if (won) {
        fork_conquest_set_taken();
    }
    fork_absence_catch_up(ticks_away); // before the men set out for home, so that they march from the day it is then
    if (won) {
        fork_conquest_tell_taken();
    }
    fork_expedition_on_battle_over(groups, group_count);
    return survivors;
}

int fork_visit_spared_by_mars(void)
{
    return fork_visit_active() && data.mars >= MARS_SPARES;
}

int fork_visit_active(void)
{
    return data.active;
}

int fork_visit_blocks_saving(void)
{
    return (data.active && !data.own_io) || fork_absence_running();
}

void fork_visit_on_other_game(void)
{
    if (!data.own_io) {
        if (data.active) {
            fork_opponent_lock_release();
        }
        data.active = 0;
        busy_month = 0;
        fork_opponent_city_on_loaded();
    }
}

void fork_visit_on_frame(void)
{
    if (data.active && !data.stuck && (window_is(WINDOW_CITY) || window_is(WINDOW_CITY_MILITARY)) &&
        (!fork_visit_soldiers() || fork_conquest_won())) {
        fork_visit_home();
    }
}
