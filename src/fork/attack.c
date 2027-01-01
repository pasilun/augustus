#include "fork/attack.h"

#include "city/warning.h"
#include "core/calc.h"
#include "core/config.h"
#include "core/image.h"
#include "figure/combat.h"
#include "figure/formation.h"
#include "figure/formation_enemy.h"
#include "figure/formation_layout.h"
#include "figure/formation_legion.h"
#include "figure/image.h"
#include "figure/movement.h"
#include "figure/route.h"
#include "figuretype/missile.h"
#include "figuretype/soldier.h"
#include "fork/features.h"
#include "game/time.h"
#include "map/figure.h"
#include "map/grid.h"
#include "map/point.h"
#include "map/routing.h"
#include "map/terrain.h"
#include "sound/effect.h"
#include "sound/speech.h"
#include "graphics/window.h"
#include "window/city.h"

#include <string.h>

#define MAX_ORDERS 1000 // formation ids above this can't be ordered; the game uses a few dozen
#define MAX_TILES_ASIDE 4 // how far from the ordered tile a formation may end up for want of room

static struct {
    int active;
    int x;
    int y;
    int held; // the group has come to this place
    int go; // it held another place, and is to leave it
    int home; // called home by the player: it leaves over the edge where it came in
} orders[MAX_ORDERS];

static fork_attack_kind kinds[MAX_ORDERS];
static int player_commands;
static int his_orders;
static int own_hidden;
static int no_line_rule; // set by the battle bench only

// A legion's order stays where it was given though men stand there (formation_legion_move_to), and they walk on into the enemy
static int onto_a_legion(const formation *m, int x, int y)
{
    if (!fork_features.opponent || no_line_rule || !kinds[m->id] || map_terrain_is(map_grid_offset(x, y), TERRAIN_IMPASSABLE_ENEMY)) {
        return 0;
    }
    for (int i = 0; i < m->num_figures; i++) {
        int xx = x + formation_layout_position_x(m->layout, i), yy = y + formation_layout_position_y(m->layout, i);
        int id = map_grid_is_inside(xx, yy, 1) ? map_figure_at(map_grid_offset(xx, yy)) : 0;
        for (; id; id = figure_get(id)->next_figure_id_on_same_tile) {
            if (figure_is_legion(figure_get(id)) && !figure_is_dead(figure_get(id))) {
                return 1;
            }
        }
    }
    return 0;
}

// called home, but not yet over the edge
static void turn_back(formation *m)
{
    orders[m->id].home = 0;
    m->is_at_fort = 0;
    for (int i = 0; i < MAX_FORMATION_FIGURES; i++) {
        figure *f = figure_get(m->figures[i]);
        if (m->figures[i]) {
            f->formation_at_rest = 0;
            if (f->action_state == FIGURE_ACTION_148_FLEEING) {
                f->action_state = FIGURE_ACTION_153_ENEMY_MARCHING;
                f->wait_ticks = 0;
                figure_route_remove(f);
            }
        }
    }
}

// a legion's order stays on the tile whoever stands around it: so does the player's own (11.6z p8), not one that a script gives
static int is_open_ground(const formation *m, int x, int y)
{
    for (int i = 0; i < m->num_figures; i++) {
        int xx = x + formation_layout_position_x(m->layout, i), yy = y + formation_layout_position_y(m->layout, i);
        if (!map_grid_is_inside(xx, yy, 1) || map_terrain_is(map_grid_offset(xx, yy), TERRAIN_IMPASSABLE_ENEMY)) {
            return 0;
        }
    }
    return 1;
}

static int by_hand;

int fork_attack_order_by_hand(formation *m, int x, int y)
{
    by_hand = 1;
    int accepted = fork_attack_order(m->id, x, y);
    by_hand = 0;
    if (accepted) { // at once, as a legion's: the way back from the way home leads there
        fork_attack_get_order(m->id, &m->standard_x, &m->standard_y);
    }
    return accepted;
}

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
    int x_tile = x, y_tile = y;
    if ((!onto_a_legion(m, x, y) && !(by_hand && is_open_ground(m, x, y)) && (!formation_enemy_move_formation_to(m, x, y, &x_tile, &y_tile) ||
        calc_maximum_distance(x, y, x_tile, y_tile) > MAX_TILES_ASIDE)) ||
        !map_routing_noncitizen_can_travel_over_land(m->x_home, m->y_home, x_tile, y_tile, 8, 0, 0)) {
        return 0;
    }
    if (!orders[formation_id].active || orders[formation_id].x != x_tile || orders[formation_id].y != y_tile) {
        orders[formation_id].go |= orders[formation_id].held;
        orders[formation_id].held = 0;
    }
    orders[formation_id].active = 1;
    orders[formation_id].x = x_tile;
    orders[formation_id].y = y_tile;
    if (orders[formation_id].home) {
        turn_back(formation_get(formation_id));
    }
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

static int commanded(const formation *m)
{
    return fork_attack_blocks_legions() && is_group(m->id);
}

int fork_attack_commanded(const formation *m)
{
    return commanded(m);
}

int fork_attack_listed(const formation *m)
{
    return fork_attack_blocks_legions() ? is_group(m->id) : m->is_legion;
}

int fork_attack_formations_of(const formation *m)
{
    figure_type type = fork_attack_fights_as(m);
    return type != FIGURE_FORT_LEGIONARY && type != FIGURE_FORT_INFANTRY ? 5 : m->has_military_training ? 4 : 3;
}

int fork_attack_leaves(const formation *m)
{
    return m->id > 0 && m->id < MAX_ORDERS && orders[m->id].home;
}

int fork_attack_can_turn_back(const formation *m)
{
    return commanded(m) && fork_attack_leaves(m) && m->standard_x > 0 && !formation_has_low_morale(m);
}

// whoever fights follows when his fight is over
static void lead_home(formation *m)
{
    m->is_at_fort = 1;
    for (int i = 0; i < MAX_FORMATION_FIGURES; i++) {
        figure *f = figure_get(m->figures[i]);
        if (m->figures[i] && f->action_state != FIGURE_ACTION_150_ATTACK && f->action_state != FIGURE_ACTION_149_CORPSE &&
            f->action_state != FIGURE_ACTION_148_FLEEING) {
            f->action_state = FIGURE_ACTION_148_FLEEING;
            f->formation_at_rest = 1;
            f->direction = f->previous_tile_direction; // one who stood on a beach would lose his first tick and pass for arrived
            figure_route_remove(f);
        }
    }
}

void fork_attack_send_home(formation *m)
{
    if (!commanded(m) || m->id >= MAX_ORDERS || formation_has_low_morale(m)) {
        return;
    }
    memset(&orders[m->id], 0, sizeof(orders[m->id]));
    orders[m->id].home = 1;
    formation_legion_restore_layout(m);
    lead_home(m);
}

int fork_attack_mops_up(const formation *m)
{
    return m->layout == FORMATION_MOP_UP && commanded(m) && !fork_attack_leaves(m);
}

int fork_attack_leads_itself(formation *m)
{
    if (fork_attack_leaves(m)) {
        lead_home(m);
        return 1;
    }
    if (!fork_attack_mops_up(m)) {
        return 0;
    }
    if (!figure_combat_get_target_for_enemy(m->x_home, m->y_home)) {
        formation_legion_restore_layout(m); // as formation_legion_update(): nobody is left
        return 0;
    }
    for (int i = 0; i < MAX_FORMATION_FIGURES; i++) {
        figure *f = figure_get(m->figures[i]);
        if (m->figures[i] && !f->is_ghost && f->action_state != FIGURE_ACTION_150_ATTACK && f->action_state != FIGURE_ACTION_149_CORPSE) {
            f->action_state = FIGURE_ACTION_154_ENEMY_FIGHTING;
        }
    }
    return 1;
}

static int standard_place(const formation *m)
{
    int x, y;
    if (!commanded(m) || !kinds[m->id] || figure_get(m->figures[0])->is_ghost) {
        return 0;
    }
    return fork_attack_get_order(m->id, &x, &y) ? map_grid_offset(x, y) : map_grid_offset(m->x_home, m->y_home);
}

const figure *fork_attack_standard(int grid_offset, int index)
{
    static figure standard;
    if (!grid_offset || own_hidden || !fork_attack_blocks_legions()) {
        return 0;
    }
    for (int i = 1; i < formation_count() && i < MAX_ORDERS; i++) {
        const formation *m = formation_get(i);
        if (kinds[i] && standard_place(m) == grid_offset && index-- == 0) {
            memset(&standard, 0, sizeof(standard));
            standard.type = FIGURE_FORT_STANDARD;
            standard.state = FIGURE_STATE_ALIVE;
            standard.formation_id = i;
            standard.progress_on_tile = 15;
            standard.image_offset = (game_time_day() * 50 + game_time_tick()) % 16;
            figure_military_standard_images(&standard, m, fork_attack_fights_as(m));
            return &standard;
        }
    }
    return 0;
}

int fork_attack_standing_direction(const figure *f, const formation *m, int dir)
{
    return f->action_state == FIGURE_ACTION_151_ENEMY_INITIAL && !m->missile_fired && commanded(m) && fork_attack_holds(m) ?
        figure_image_normalize_direction(m->direction) : dir;
}

static int attacker(figure *f)
{
    return f->type == FIGURE_ENEMY_CAESAR_LEGIONARY && !figure_is_dead(f) && is_group(f->formation_id) ?
        f->formation_id : 0;
}

void fork_attack_hide_own(int hide)
{
    own_hidden = hide;
}

// The man who carries the legion's standard: the same one as long as he is alive and near the middle of the men in the field
static const figure *bearer(const formation *m)
{
    static struct {
        unsigned int man;
        int tick;
    } carried[MAX_ORDERS];
    if (!m->in_use || !m->is_legion || m->is_at_fort || m->id >= MAX_ORDERS) {
        return 0;
    }
    int tick = (game_time_total_months() * 16 + game_time_day()) * 50 + game_time_tick() + 1; // 0: never looked
    if (carried[m->id].tick != tick) {
        int x = 0, y = 0, count = 0, best_distance = 0;
        const figure *best = 0;
        for (int pass = 0; pass < 2; pass++) {
            for (int i = 0; i < MAX_FORMATION_FIGURES; i++) {
                const figure *f = figure_get(m->figures[i]);
                if (!m->figures[i] || f->state != FIGURE_STATE_ALIVE || figure_is_dead(f) || f->is_ghost || f->formation_id != m->id) {
                    continue;
                }
                if (!pass) {
                    x += f->x;
                    y += f->y;
                    count++;
                    continue;
                }
                int distance = calc_maximum_distance(f->x, f->y, (x + count / 2) / count, (y + count / 2) / count);
                if (f->id == carried[m->id].man && distance <= 2) {
                    distance = -1;
                }
                if (!best || distance < best_distance) {
                    best = f;
                    best_distance = distance;
                }
            }
        }
        carried[m->id].man = best ? best->id : 0;
        carried[m->id].tick = tick;
    }
    return carried[m->id].man ? figure_get(carried[m->id].man) : 0;
}

int fork_attack_hides_standard(const figure *f)
{
    return player_commands && f->type == FIGURE_FORT_STANDARD && bearer(formation_get(f->formation_id)) != 0;
}

const figure *fork_attack_enemy_standard(int grid_offset, int index)
{
    static figure standard;
    if (!grid_offset || !player_commands) {
        return 0;
    }
    for (int i = 1; i < formation_count() && i < MAX_ORDERS; i++) {
        const formation *m = formation_get(i);
        const figure *man = bearer(m);
        if (man && man->grid_offset == grid_offset && index-- == 0) {
            standard = *man; // it moves as smoothly as he does
            standard.id = 0;
            standard.type = FIGURE_FORT_STANDARD;
            standard.image_offset = (game_time_day() * 50 + game_time_tick()) % 16;
            figure_military_standard_images(&standard, m, m->figure_type);
            standard.image_id = image_group(GROUP_FIGURE_FORT_STANDARD_POLE); // the pole tells the morale: always the highest
            return &standard;
        }
    }
    return 0;
}

int fork_attack_group_at(int grid_offset)
{
    if (own_hidden) {
        return 0;
    }
    int id = grid_offset ? map_figure_foreach_until(grid_offset, attacker) : 0;
    const figure *standard = id ? 0 : fork_attack_standard(grid_offset, 0);
    return standard ? standard->formation_id : id;
}

int fork_attack_commanded_man(const figure *f)
{
    return f->type == FIGURE_ENEMY_CAESAR_LEGIONARY && commanded(formation_get(f->formation_id));
}

int fork_attack_group_to_show(int grid_offset)
{
    return fork_attack_blocks_legions() ? fork_attack_group_at(grid_offset) : 0;
}

int fork_attack_map_click(int formation_id, int x, int y)
{
    if (!player_commands) {
        return 0;
    }
    if (!is_group(formation_id)) { // it fell while it was selected
        window_city_show();
    } else if (fork_attack_order_by_hand(formation_get(formation_id), x, y)) {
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

fork_attack_kind fork_attack_kind_of_fort(figure_type type)
{
    switch (type) {
        case FIGURE_FORT_LEGIONARY:
            return FORK_ATTACK_LEGIONARY;
        case FIGURE_FORT_JAVELIN:
            return FORK_ATTACK_JAVELIN;
        case FIGURE_FORT_MOUNTED:
            return FORK_ATTACK_MOUNTED;
        case FIGURE_FORT_ARCHER:
            return FORK_ATTACK_ARCHER;
        default:
            return FORK_ATTACK_INFANTRY;
    }
}

figure_type fork_attack_fights_as(const formation *m)
{
    switch (m->is_legion ? FORK_ATTACK_NONE : fork_attack_get_kind(m->id)) {
        case FORK_ATTACK_LEGIONARY:
            return FIGURE_FORT_LEGIONARY;
        case FORK_ATTACK_INFANTRY:
            return FIGURE_FORT_INFANTRY;
        case FORK_ATTACK_JAVELIN:
            return FIGURE_FORT_JAVELIN;
        case FORK_ATTACK_MOUNTED:
            return FIGURE_FORT_MOUNTED;
        case FORK_ATTACK_ARCHER:
            return FIGURE_FORT_ARCHER;
        default:
            return m->figure_type;
    }
}

const figure_properties *fork_attack_properties(const figure *f)
{
    return figure_properties_for_type(f->type == FIGURE_ENEMY_CAESAR_LEGIONARY && fork_attack_get_kind(f->formation_id) ?
        fork_attack_fights_as(formation_get(f->formation_id)) : f->type);
}

static fork_attack_kind kind_of(const figure *f)
{
    return f->type == FIGURE_ENEMY_CAESAR_LEGIONARY ? fork_attack_get_kind(f->formation_id) : FORK_ATTACK_NONE;
}

// spear and arrow are the missiles that hit the city's people; range as in soldier.c
figure_type fork_attack_missile(const figure *f, int *delay, int *range)
{
    fork_attack_kind kind = kind_of(f);
    if (kind != FORK_ATTACK_JAVELIN && kind != FORK_ATTACK_ARCHER) {
        return FIGURE_NONE;
    }
    *delay = fork_attack_properties(f)->missile_delay;
    *range = kind == FORK_ATTACK_ARCHER ? 12 : 10;
    return kind == FORK_ATTACK_ARCHER ? FIGURE_ARROW : FIGURE_SPEAR;
}

int fork_attack_missile_strength(const figure *missile)
{
    figure_type type = missile->type;
    if ((type == FIGURE_SPEAR || type == FIGURE_ARROW) && kind_of(figure_get(missile->building_id))) {
        type = type == FIGURE_SPEAR ? FIGURE_JAVELIN : FIGURE_FRIENDLY_ARROW;
    }
    return figure_properties_for_type(type)->missile_attack_value;
}

void fork_attack_move(figure *f, int factor)
{
    int speed = f->speed_multiplier * factor;
    switch (kind_of(f)) { // as in soldier.c
        case FORK_ATTACK_JAVELIN:
            figure_movement_move_ticks(f, 2 * speed);
            break;
        case FORK_ATTACK_MOUNTED:
            figure_movement_move_ticks(f, 3 * speed);
            break;
        case FORK_ATTACK_ARCHER:
            figure_movement_move_ticks_with_percentage(f, speed, 25 * factor);
            break;
        default:
            figure_movement_move_ticks(f, speed);
            break;
    }
}

void fork_attack_bench_without_line_rule(void)
{
    no_line_rule = 1;
}

int fork_attack_holds(const formation *m)
{
    return fork_features.opponent && !no_line_rule && fork_attack_get_kind(m->id) && orders[m->id].active && orders[m->id].held;
}

void fork_attack_place(formation *m, int *x, int *y)
{
    if (fork_attack_holds(m)) {
        return;
    }
    if (fork_features.opponent && !no_line_rule && fork_attack_get_kind(m->id) && orders[m->id].go) { // as formation_legion_move_to()
        orders[m->id].go = 0;
        for (int i = 0; i < MAX_FORMATION_FIGURES; i++) {
            figure *f = figure_get(m->figures[i]);
            if (m->figures[i] && !f->is_ghost &&
                (f->action_state == FIGURE_ACTION_151_ENEMY_INITIAL || f->action_state == FIGURE_ACTION_154_ENEMY_FIGHTING)) {
                f->action_state = FIGURE_ACTION_153_ENEMY_MARCHING;
                f->wait_ticks = 0;
                f->attack_image_offset = 0;
            }
        }
        m->missile_fired = 0;
    }
    if (m->missile_fired) {
        *x = m->x_home;
        *y = m->y_home;
    }
}

int fork_attack_stand(figure *f, const formation *m)
{
    if (f->is_ghost || !fork_attack_holds(m)) {
        return 0;
    }
    f->destination_x = m->destination_x + f->formation_position_x.enemy;
    f->destination_y = m->destination_y + f->formation_position_y.enemy;
    if ((f->x != f->destination_x || f->y != f->destination_y) && m->missile_fired <= 0 && m->recent_fight <= 0 &&
        m->missile_attack_timeout <= 0 && (f->direction != DIR_FIGURE_LOST || f->wait_ticks <= 0)) {
        f->action_state = FIGURE_ACTION_153_ENEMY_MARCHING;
        f->wait_ticks = 0;
        f->attack_image_offset = 0;
    }
    return 1;
}

int fork_attack_in_a_step(const figure *f)
{
    return fork_features.opponent && !no_line_rule && kind_of(f) && f->progress_on_tile < 15;
}

void fork_attack_arrive(figure *f)
{
    if (fork_features.opponent && !no_line_rule && kind_of(f)) {
        f->direction = DIR_FIGURE_AT_DESTINATION;
    }
}

// as soldier_launch_missile() in soldier.c does for a legionary
static void throw_javelin(figure *f, formation *m)
{
    map_point tile = { -1, -1 };
    f->wait_ticks_missile++;
    if (f->wait_ticks_missile > fork_attack_properties(f)->missile_delay) {
        f->wait_ticks_missile = 0;
        f->attack_image_offset = 0;
        if (figure_combat_get_missile_target_for_enemy(f, 6, 0, &tile)) {
            f->attack_image_offset = 1;
            f->direction = calc_missile_shooter_direction(f->x, f->y, tile.x, tile.y);
        }
    }
    if (!f->attack_image_offset) {
        return;
    }
    if (f->attack_image_offset == 19) {
        if (figure_combat_get_missile_target_for_enemy(f, 6, 0, &tile)) {
            f->direction = calc_missile_shooter_direction(f->x, f->y, tile.x, tile.y);
        } else {
            map_point_get_last_result(&tile);
        }
        figure_create_missile(f->id, f->x, f->y, tile.x, tile.y, FIGURE_SPEAR);
        formation_record_missile_fired(m);
    }
    f->attack_image_offset++;
    if (f->attack_image_offset > 100) {
        f->attack_image_offset = 0;
    }
}

void fork_attack_strike_neighbours(figure *f, const formation *m)
{
    fork_attack_kind kind = kind_of(f);
    if (!fork_features.opponent || f->is_ghost || f->action_state != FIGURE_ACTION_151_ENEMY_INITIAL ||
        (kind != FORK_ATTACK_LEGIONARY && kind != FORK_ATTACK_INFANTRY && kind != FORK_ATTACK_MOUNTED) ||
        (!fork_attack_holds(m) &&
        (f->x != m->destination_x + f->formation_position_x.enemy || f->y != m->destination_y + f->formation_position_y.enemy))) {
        return; // on the march, or not in his place
    }
    for (int i = 0; i < 8 && f->action_state != FIGURE_ACTION_150_ATTACK; i++) { // as in soldier.c
        figure_combat_attack_figure_at(f, f->grid_offset + map_grid_direction_delta(i));
    }
    if (kind == FORK_ATTACK_LEGIONARY && !no_line_rule && f->action_state != FIGURE_ACTION_150_ATTACK &&
        (m->layout == FORMATION_DOUBLE_LINE_1 || m->layout == FORMATION_DOUBLE_LINE_2)) {
        throw_javelin(f, formation_get(m->id));
    }
}

int fork_attack_draw(figure *f, int dir)
{
    fork_attack_kind kind = kind_of(f);
    const formation *m = formation_get(f->formation_id);
    if (kind == FORK_ATTACK_LEGIONARY && f->action_state == FIGURE_ACTION_151_ENEMY_INITIAL && commanded(m) && m->is_halted &&
        m->layout == FORMATION_COLUMN && m->missile_attack_timeout) {
        f->image_id = image_group(GROUP_BUILDING_FORT_LEGIONARY) + dir + 144; // the shields up, as in soldier.c
        return 1;
    }
    if (kind != FORK_ATTACK_JAVELIN && kind != FORK_ATTACK_MOUNTED && kind != FORK_ATTACK_ARCHER) {
        return 0;
    }
    figure_soldier_update_image_as(f, fork_attack_fights_as(formation_get(f->formation_id)), dir);
    return 1;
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
    int was_halted = m->is_halted, was_charging = m->is_charging;
    formation_update_movement_all_states(m);
    // only a group that has come to its place stands in formation, not one that waits at the edge of the map
    int there = fork_attack_get_order(m->id, &x, &y) && calc_maximum_distance(m->x_home, m->y_home, x, y) <= 2;
    if (there && m->x_home == x && m->y_home == y && !figure_get(m->figures[0])->is_ghost) {
        orders[m->id].held = 1;
    }
    if (!there && !fork_attack_holds(m)) {
        m->is_halted = 0;
    }
    if (fork_attack_leaves(m)) {
        m->is_at_fort = 1; // for the buttons
    } else if (commanded(m)) { // as formation_calculate_figures() for legions
        fork_attack_kind kind = kinds[m->id];
        if (!was_charging && m->is_charging && kind == FORK_ATTACK_MOUNTED) {
            sound_effect_play(SOUND_EFFECT_HORSE_MOVING);
        } else if (!was_charging && m->is_charging && kind == FORK_ATTACK_INFANTRY) {
            sound_speech_play_file("wavs/horn3.wav");
        }
        if (!was_halted && m->is_halted && kind == FORK_ATTACK_LEGIONARY) {
            sound_effect_play(SOUND_EFFECT_FORMATION_SHIELD);
        }
    }
}

void fork_attack_forget(int formation_id)
{
    fork_attack_clear_order(formation_id);
    if (formation_id > 0 && formation_id < MAX_ORDERS) {
        orders[formation_id].home = 0;
        if (player_commands && (int) formation_get_selected() == formation_id && window_is(WINDOW_CITY_MILITARY)) {
            window_city_show(); // its last man has fallen or left
        }
        kinds[formation_id] = FORK_ATTACK_NONE;
    }
}
