#include "fork/attack.h"

#include "city/warning.h"
#include "core/calc.h"
#include "core/config.h"
#include "figure/formation.h"
#include "figure/formation_enemy.h"
#include "map/figure.h"
#include "map/grid.h"
#include "map/routing.h"
#include "sound/speech.h"
#include "window/city.h"

#include <string.h>

#define MAX_ORDERS 1000 // formation ids above this can't be ordered; the game uses a few dozen
#define MAX_TILES_ASIDE 4 // how far from the ordered tile a formation may end up for want of room

static struct {
    int active;
    int x;
    int y;
} orders[MAX_ORDERS];

static fork_attack_kind kinds[MAX_ORDERS];
static int player_commands;
static int his_orders;

int fork_attack_order(int formation_id, int x, int y)
{
    if (formation_id <= 0 || formation_id >= MAX_ORDERS || formation_id >= formation_count() ||
        !map_grid_is_inside(x, y, 1)) {
        return 0;
    }
    const formation *m = formation_get(formation_id);
    if (!m->in_use || m->is_legion || m->is_herd || m->num_figures <= 0) {
        return 0;
    }
    int x_tile, y_tile;
    if (!formation_enemy_move_formation_to(m, x, y, &x_tile, &y_tile) ||
        calc_maximum_distance(x, y, x_tile, y_tile) > MAX_TILES_ASIDE ||
        !map_routing_noncitizen_can_travel_over_land(m->x_home, m->y_home, x_tile, y_tile, 8, 0, 0)) {
        return 0;
    }
    orders[formation_id].active = 1;
    orders[formation_id].x = x_tile;
    orders[formation_id].y = y_tile;
    return 1;
}

int fork_attack_get_order(int formation_id, int *x, int *y)
{
    if (formation_id <= 0 || formation_id >= MAX_ORDERS || !orders[formation_id].active) {
        return 0;
    }
    *x = orders[formation_id].x;
    *y = orders[formation_id].y;
    return 1;
}

void fork_attack_clear_order(int formation_id)
{
    if (formation_id > 0 && formation_id < MAX_ORDERS) {
        orders[formation_id].active = 0;
    }
}

void fork_attack_clear_all(void)
{
    memset(orders, 0, sizeof(orders));
    memset(kinds, 0, sizeof(kinds));
    player_commands = 0;
    his_orders = 0;
}

void fork_attack_set_player_commands(int on)
{
    player_commands = on;
}

int fork_attack_player_commands(void)
{
    return player_commands;
}

void fork_attack_set_his_orders(int on)
{
    his_orders = on;
}

int fork_attack_blocks_legions(void)
{
    return player_commands && !his_orders;
}

static int is_group(int formation_id)
{
    if (formation_id <= 0 || formation_id >= formation_count()) {
        return 0;
    }
    const formation *m = formation_get(formation_id);
    return m->in_use && !m->is_legion && !m->is_herd && m->num_figures > 0 &&
        m->figure_type == FIGURE_ENEMY_CAESAR_LEGIONARY;
}

int fork_attack_may_select(int formation_id)
{
    return !player_commands || is_group(formation_id);
}

static int attacker(figure *f)
{
    return f->type == FIGURE_ENEMY_CAESAR_LEGIONARY && !figure_is_dead(f) && is_group(f->formation_id) ?
        f->formation_id : 0;
}

int fork_attack_group_at(int grid_offset)
{
    return grid_offset ? map_figure_foreach_until(grid_offset, attacker) : 0;
}

int fork_attack_highlighted(int grid_offset)
{
    int selected = formation_get_selected();
    return selected ? selected : fork_attack_group_at(grid_offset);
}

int fork_attack_map_click(int formation_id, int x, int y)
{
    if (!player_commands) {
        return 0;
    }
    if (!is_group(formation_id)) { // it fell while it was selected
        window_city_show();
    } else if (fork_attack_order(formation_id, x, y)) {
        sound_speech_play_file(config_get(CONFIG_UI_MOVE_LEGION_SOUND_SWAP) ? "wavs/marching.wav" : "wavs/cohort5.wav");
        window_city_show();
    } else {
        city_warning_show(WARNING_CLEAR_LAND_NEEDED, NEW_WARNING_SLOT);
    }
    return 1;
}

void fork_attack_set_kind(int formation_id, fork_attack_kind kind)
{
    if (formation_id <= 0 || formation_id >= MAX_ORDERS || formation_id >= formation_count()) {
        return;
    }
    kinds[formation_id] = kind;
    formation *m = formation_get(formation_id);
    m->has_military_training = 1;
    formation_change_morale(m, 100); // up to the most a trained legion of the kind can have
}

void fork_attack_restore_kind(int formation_id, fork_attack_kind kind)
{
    if (formation_id > 0 && formation_id < MAX_ORDERS) {
        kinds[formation_id] = kind;
    }
}

fork_attack_kind fork_attack_get_kind(int formation_id)
{
    return formation_id > 0 && formation_id < MAX_ORDERS ? kinds[formation_id] : FORK_ATTACK_NONE;
}

figure_type fork_attack_fights_as(const formation *m)
{
    switch (m->is_legion ? FORK_ATTACK_NONE : fork_attack_get_kind(m->id)) {
        case FORK_ATTACK_LEGIONARY:
            return FIGURE_FORT_LEGIONARY;
        case FORK_ATTACK_INFANTRY:
            return FIGURE_FORT_INFANTRY;
        default:
            return m->figure_type;
    }
}

const figure_properties *fork_attack_properties(const figure *f)
{
    return figure_properties_for_type(f->type == FIGURE_ENEMY_CAESAR_LEGIONARY && fork_attack_get_kind(f->formation_id) ?
        fork_attack_fights_as(formation_get(f->formation_id)) : f->type);
}

void fork_attack_update_movement(formation *m)
{
    int x, y;
    if (!fork_attack_get_kind(m->id)) {
        return;
    }
    if (fork_attack_get_order(m->id, &x, &y)) {
        m->standard_x = x;
        m->standard_y = y;
    }
    formation_update_movement_all_states(m);
    // only a group that has come to its place stands in formation, not one that waits at the edge of the map
    if (!fork_attack_get_order(m->id, &x, &y) || calc_maximum_distance(m->x_home, m->y_home, x, y) > 2) {
        m->is_halted = 0;
    }
}

void fork_attack_forget(int formation_id)
{
    fork_attack_clear_order(formation_id);
    if (formation_id > 0 && formation_id < MAX_ORDERS) {
        kinds[formation_id] = FORK_ATTACK_NONE;
    }
}
