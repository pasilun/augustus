#include "fork/visit.h"

#include "city/finance.h"
#include "city/labor.h"
#include "city/view.h"
#include "core/dir.h"
#include "core/file.h"
#include "core/log.h"
#include "figure/figure.h"
#include "figure/formation.h"
#include "fork/attack.h"
#include "game/file.h"
#include "game/file_io.h"
#include "game/settings.h"
#include "graphics/window.h"
#include "platform/file_manager.h"
#include "scenario/invasion.h"
#include "window/city.h"

#include <stdio.h>
#include <string.h>

#define FOLDER "visit"
#define OWN_CITY "own-city.svx"
#define HIS_CITY "his-city.svx"

static struct {
    int active;
    int own_io; // the visit itself reads or writes a city
    int stuck; // the player's city could not be loaded: don't try again every frame
    int game_speed;
    // the player's, not part of a save: kept here while the other city uses the same variables
    int water_start;
    int tourism_counts[CITY_FINANCE_TOURISM_TYPES];
} data;

static const char *path_of(const char *name, char *path)
{
    snprintf(path, FILE_NAME_MAX, "%s" FOLDER "/%s",
        platform_file_manager_get_directory_for_location(PATH_LOCATION_SAVEGAME, 0), name);
    return path;
}

static int write_city(const char *name)
{
    char base[FILE_NAME_MAX], temporary[FILE_NAME_MAX], path[FILE_NAME_MAX];
    snprintf(base, sizeof(base), "%s", platform_file_manager_get_directory_for_location(PATH_LOCATION_SAVEGAME, 0));
    platform_file_manager_create_directory(FOLDER, *base ? base : 0, 0);
    path_of("writing.svx", temporary);
    data.own_io = 1;
    int ok = game_file_write_saved_game(temporary);
    data.own_io = 0;
    return ok && rename(temporary, path_of(name, path)) == 0; // a failed write leaves the old file whole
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

static void remove_soldiers(void)
{
    // whoever fights them is let go first: their ids are used again for others
    for (unsigned int i = 1; i < figure_count(); i++) {
        figure *f = figure_get(i);
        if (f->state == FIGURE_STATE_ALIVE && f->opponent_id && is_soldier(figure_get(f->opponent_id))) {
            f->num_attackers = 0;
            f->opponent_id = f->attacker_id1 = f->attacker_id2 = 0;
        }
    }
    for (unsigned int i = 1; i < figure_count(); i++) {
        figure *f = figure_get(i);
        if (is_soldier(f)) {
            figure_delete(f);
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
    char path[FILE_NAME_MAX];
    if (!load_city(path_of(OWN_CITY, path))) {
        log_error("Visit: unable to load the player's city", path, 0);
        data.stuck = 1;
        return 0;
    }
    fork_attack_clear_all();
    city_labor_set_water_start(data.water_start);
    city_finance_tourism_counts(data.tourism_counts, 1);
    setting_reset_speeds(data.game_speed, setting_scroll_speed());
    data.active = 0;
    window_city_show();
    return 1;
}

int fork_visit_go(const char *his_save, const int soldiers[FORK_ATTACK_KINDS])
{
    int asked = 0;
    for (int kind = 1; kind < FORK_ATTACK_KINDS; kind++) {
        asked += soldiers[kind];
    }
    char path[FILE_NAME_MAX];
    if (data.active || asked <= 0) {
        return 0;
    }
    snprintf(path, sizeof(path), "%s", his_save ? his_save : "");
    if (!his_save) {
        path_of(HIS_CITY, path);
    }
    memset(&data, 0, sizeof(data));
    data.game_speed = setting_game_speed();
    data.water_start = city_labor_water_start();
    city_finance_tourism_counts(data.tourism_counts, 0);
    data.active = 1; // from here nothing goes to the player's files or log
    if (!write_city(OWN_CITY)) {
        data.active = 0;
        return 0;
    }
    if (!load_city(path)) {
        load_own_city();
        return 0;
    }
    // INVASION_TYPE_CAESAR without the Emperor's own books: this attack isn't his
    for (int kind = 1; kind < FORK_ATTACK_KINDS; kind++) {
        char before[1000] = { 0 };
        for (int i = 1; i < formation_count() && i < 1000; i++) {
            before[i] = formation_get(i)->in_use != 0;
        }
        int came = soldiers[kind] > 0 && scenario_invasion_start_from_caesar(soldiers[kind]);
        for (int i = 1; came && i < formation_count() && i < 1000; i++) {
            const formation *m = formation_get(i);
            if (m->in_use && !before[i] && m->figure_type == FIGURE_ENEMY_CAESAR_LEGIONARY) {
                fork_attack_set_kind(i, kind);
            }
        }
    }
    int came = fork_visit_soldiers();
    if (!came) {
        load_own_city();
        return 0;
    }
    fork_attack_set_player_commands(1);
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

int fork_visit_home(void)
{
    if (!data.active) {
        return -1;
    }
    int survivors = fork_visit_soldiers();
    remove_soldiers();
    fork_attack_clear_all();
    if (!write_city(HIS_CITY)) {
        log_error("Visit: unable to keep the damage in the opponent's city", 0, 0);
    }
    return load_own_city() ? survivors : -1;
}

int fork_visit_active(void)
{
    return data.active;
}

int fork_visit_blocks_saving(void)
{
    return data.active && !data.own_io;
}

void fork_visit_on_other_game(void)
{
    if (!data.own_io) {
        data.active = 0;
    }
}

void fork_visit_on_frame(void)
{
    if (data.active && !data.stuck && (window_is(WINDOW_CITY) || window_is(WINDOW_CITY_MILITARY)) &&
        !fork_visit_soldiers()) {
        fork_visit_home();
    }
}
