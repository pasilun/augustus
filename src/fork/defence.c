#include "fork/defence.h"

#include "building/building.h"
#include "core/calc.h"
#include "figure/figure.h"
#include "figure/formation.h"
#include "figure/formation_legion.h"
#include "fork/attack.h"
#include "fork/battlebench.h"
#include "fork/duel.h"
#include "fork/features.h"
#include "fork/opponent_state.h"
#include "fork/raid.h"
#include "fork/react.h"
#include "fork/visit.h"
#include "game/time.h"
#include "map/grid.h"
#include "map/routing.h"
#include "map/terrain.h"

#define NEAR 15 // attackers this close to each other fight together
#define BEHIND 6 // the throwers' distance behind the line; javelins reach 10 tiles, arrows 12
#define ABREAST 5 // a column is four men wide
#define STEP 4 // the last steps are towards the attackers, so that the men face them
#define OPEN_GROUND 7 // how far around a place room for the line is counted
#define MAX_ROUTE 400
#define TOGETHER 15 // forts at most this much farther off than the nearest one are waited for
#define FOLLOW 8 // raiders on the move are followed with a new order when they are this much farther
#define TILES_A_DAY 5 // roughly, for men on foot
#define MORALE_REST 30 // below this a legion goes home
#define MORALE_FIT 50 // and stays there until it has this much

static int active = 1; // on for visits (planner, 25 December; FORK.md "11.6z e")
static int everywhere; // the player's city too, as in a duel
static int last_day = -1;
static struct {
    int chosen;
    int x;
    int y;
    int dx; // towards the attackers, along one axis: a column faces along the streets
    int dy;
} line;

void fork_defence_set_active(int on)
{
    active = on;
}

void fork_defence_set_everywhere(int on)
{
    everywhere = on;
}

static int is_attacker(const formation *m)
{
    return m->in_use && m->num_figures > 0 && fork_attack_get_kind(m->id);
}

static int throws(const formation *m)
{
    return m->figure_type == FIGURE_FORT_JAVELIN || m->figure_type == FIGURE_FORT_ARCHER;
}

static int strength(const formation *m)
{
    const figure_properties *p = figure_properties_for_type(fork_attack_fights_as(m));
    return m->num_figures * (p->attack_value + p->missile_attack_value) * p->max_damage / 100;
}

int fork_defence_strength(const formation *m)
{
    const figure_properties *p = figure_properties_for_type(fork_attack_fights_as(m));
    int health = m->num_figures * p->max_damage - m->total_damage; // training counts through morale, as in the game
    return health > 0 ? (p->attack_value + p->missile_attack_value + p->defense_value) * health / 100 * m->morale / 100 : 0;
}

// may it fight today? A tired legion stays at its fort until it has recovered
int fork_defence_is_fit(const formation *m)
{
    return m->in_use && m->is_legion && m->num_figures > 0 && !m->in_distant_battle && !m->cursed_by_mars &&
        !formation_has_low_morale(m) && m->morale >= (m->is_at_fort ? MORALE_FIT : MORALE_REST);
}

int fork_defence_middle_of_city(int *x, int *y)
{
    int count = 0, sum_x = 0, sum_y = 0;
    for (int i = 1; i < building_count(); i++) {
        const building *b = building_get(i);
        if (b->state == BUILDING_STATE_IN_USE && b->house_size && b->house_population) {
            sum_x += b->x;
            sum_y += b->y;
            count++;
        }
    }
    if (count) {
        *x = sum_x / count;
        *y = sum_y / count;
    }
    return count;
}

static void send(formation *m, int x, int y)
{
    if (!m->is_at_fort && calc_maximum_distance(m->standard_x, m->standard_y, x, y) <= 2) {
        return; // it is on its way or there
    }
    if (m->recent_fight && !m->is_at_fort && !throws(m)) {
        return; // don't pull it out of a fight
    }
    for (int radius = 0; radius <= 4; radius++) { // the nearest tile it can walk to
        for (int dy = -radius; dy <= radius; dy++) {
            for (int dx = -radius; dx <= radius; dx++) {
                if (calc_maximum_distance(0, 0, dx, dy) != radius || !map_grid_is_inside(x + dx, y + dy, 1)) {
                    continue;
                }
                map_tile tile = { x + dx, y + dy, map_grid_offset(x + dx, y + dy) };
                formation_legion_move_to(m, &tile);
                if (!m->is_at_fort && m->standard_x == tile.x && m->standard_y == tile.y) {
                    return;
                }
            }
        }
    }
}

static int open_ground(int x, int y)
{
    int count = 0;
    for (int dy = -OPEN_GROUND; dy <= OPEN_GROUND; dy++) {
        for (int dx = -OPEN_GROUND; dx <= OPEN_GROUND; dx++) {
            count += map_grid_is_inside(x + dx, y + dy, 1) &&
                !map_terrain_is(map_grid_offset(x + dx, y + dy), TERRAIN_NOT_CLEAR);
        }
    }
    return count;
}

// the roomiest place on the attackers' way to the middle that every legion reaches before them
static void choose_line(const formation *target, int middle_x, int middle_y)
{
    static map_point route[MAX_ROUTE];
    int length = 0, x = target->x_home, y = target->y_home;
    map_routing_noncitizen_can_travel_over_land(middle_x, middle_y, x, y, 8, 0, 0);
    for (int left = map_routing_distance(map_grid_offset(x, y)); left > 1 && length < MAX_ROUTE;) {
        int next_x = x, next_y = y;
        for (int i = 0; i < 9; i++) {
            int to_x = x + i % 3 - 1, to_y = y + i / 3 - 1;
            int distance = map_grid_is_inside(to_x, to_y, 1) ? map_routing_distance(map_grid_offset(to_x, to_y)) : 0;
            if (distance > 0 && distance < left) {
                left = distance;
                next_x = to_x;
                next_y = to_y;
            }
        }
        if (next_x == x && next_y == y) {
            break;
        }
        x = next_x;
        y = next_y;
        route[length].x = x;
        route[length++].y = y;
    }
    int best = 0;
    line.chosen = 0;
    for (int i = 0; i < length; i++) {
        int far = 0;
        for (int j = 1; j < formation_count(); j++) {
            const formation *m = formation_get(j);
            int distance = fork_defence_is_fit(m) ? calc_maximum_distance(m->x_home, m->y_home, route[i].x, route[i].y) : 0;
            far = distance > far ? distance : far;
        }
        int score = open_ground(route[i].x, route[i].y) + 1;
        if (i < far + far / 3 + 10 && i < length - 1) {
            continue; // they would be there first
        }
        if (score > best) {
            best = score;
            line.chosen = 1;
            line.x = route[i].x;
            line.y = route[i].y;
            const map_point *from = &route[i > 12 ? i - 12 : 0];
            int dx = from->x - line.x, dy = from->y - line.y;
            int along_x = (dx < 0 ? -dx : dx) > (dy < 0 ? -dy : dy);
            line.dx = along_x ? (dx > 0) - (dx < 0) : 0;
            line.dy = along_x ? 0 : (dy > 0) - (dy < 0);
        }
    }
}

static void give_orders(void)
{
    const formation *target = 0;
    int x = 0, y = 0, nearest = 0, theirs = 0, ours = 0, fighting = 0;
    if (!fork_defence_middle_of_city(&x, &y)) {
        return;
    }
    for (int i = 1; i < formation_count(); i++) { // the group deepest in the city first
        const formation *m = formation_get(i);
        int distance = is_attacker(m) ? calc_maximum_distance(m->x_home, m->y_home, x, y) : 0;
        if (is_attacker(m) && (!target || distance < nearest)) {
            target = m;
            nearest = distance;
        }
    }
    for (int i = 1; i < formation_count(); i++) {
        const formation *m = formation_get(i);
        if (target && is_attacker(m) &&
            calc_maximum_distance(m->x_home, m->y_home, target->x_home, target->y_home) <= NEAR) {
            theirs += strength(m);
        } else if (fork_defence_is_fit(m)) {
            ours += throws(m) ? 0 : strength(m);
            fighting |= !m->is_at_fort && m->recent_fight;
        }
    }
    if (!target) {
        line.chosen = 0;
    } else if (!line.chosen || (!fighting && nearest + NEAR < calc_maximum_distance(line.x, line.y, x, y))) {
        choose_line(target, x, y); // none yet, or they are past it
    }
    // only a group that stands alone and is clearly weaker is gone for
    int charge = target && target->is_halted && ours >= 2 * theirs;
    int place = 0, thrower = 0;
    for (int i = 1; i < formation_count(); i++) {
        formation *m = formation_get(i);
        if (!m->in_use || !m->is_legion || m->num_figures <= 0 || m->in_distant_battle) {
            continue;
        }
        if (fork_battlebench_war_leads(m->id)) { // the model does
            place++;
            continue;
        }
        if (!line.chosen || !fork_defence_is_fit(m)) {
            if (!m->is_at_fort) {
                formation_legion_return_home(m);
            }
            continue;
        }
        if (fork_react_leads(m->id)) { // 11.6z p9
            place++;
            continue;
        }
        int number = throws(m) ? thrower++ : place++;
        int aside = (number + 1) / 2 * (number % 2 ? ABREAST : -ABREAST); // 0, right, left, further right...
        int back = throws(m) ? BEHIND : 0;
        int to_x = line.x + line.dy * aside - line.dx * back;
        int to_y = line.y + line.dx * aside - line.dy * back;
        if (charge && !throws(m)) {
            to_x = target->x_home;
            to_y = target->y_home;
        } else if (m->is_at_fort || !m->is_halted) { // first a few steps behind the place, then forward to it
            int behind_x = to_x - line.dx * STEP, behind_y = to_y - line.dy * STEP;
            if (m->is_at_fort || calc_maximum_distance(m->standard_x, m->standard_y, to_x, to_y) > STEP + 4) {
                to_x = behind_x;
                to_y = behind_y;
            } else {
                continue; // on its way
            }
        }
        if (!throws(m) && m->layout != FORMATION_COLUMN) {
            formation_legion_change_layout(m, FORMATION_COLUMN); // shields up: the best defence in close combat
        }
        send(m, to_x, to_y);
    }
}

// against raiders nobody stands in the way to the middle of the city: they don't want to go there
static int wait_at_home(void)
{
    line.chosen = 0;
    for (int i = 1; i < formation_count(); i++) {
        formation *m = formation_get(i);
        if (m->in_use && m->is_legion && m->num_figures > 0 && !m->in_distant_battle && !m->is_at_fort) {
            formation_legion_return_home(m);
        }
    }
    return 1;
}

// Raiders are in the city (11.6z o): every legion fit to fight goes, however few they are (Patrik, 25
// December). Those in the nearest forts wait a few days for the ones a little farther off, so that they arrive together.
// @return 0 if the orders against an attack hold
static int answer_raid(void)
{
    static int days;
    int x = 0, y = 0, nearest = 0, farthest = 0, fit = 0;
    if (!fork_raid_seen_at(&x, &y)) {
        days = 0;
        return fork_raid_is_raid() && wait_at_home();
    }
    for (int i = 1; i < formation_count(); i++) {
        const formation *m = formation_get(i);
        int distance = fork_defence_is_fit(m) ? calc_maximum_distance(m->x_home, m->y_home, x, y) : 0;
        if (fork_defence_is_fit(m) && (!fit++ || distance < nearest)) {
            nearest = distance;
        }
    }
    for (int i = 1; i < formation_count(); i++) {
        const formation *m = formation_get(i);
        int distance = fork_defence_is_fit(m) ? calc_maximum_distance(m->x_home, m->y_home, x, y) : 0;
        if (distance > farthest && distance <= nearest + TOGETHER) {
            farthest = distance;
        }
    }
    line.chosen = 0;
    for (int i = 1; i < formation_count(); i++) {
        formation *m = formation_get(i);
        if (fork_defence_is_fit(m)) {
            if (!m->is_at_fort && calc_maximum_distance(m->standard_x, m->standard_y, x, y) <= FOLLOW &&
                calc_maximum_distance(m->x_home, m->y_home, x, y) > 2 * FOLLOW) {
                continue; // still a long way off, and going the right way
            }
            if (!m->is_at_fort || calc_maximum_distance(m->x_home, m->y_home, x, y) + days * TILES_A_DAY >= farthest) {
                send(m, x, y);
            }
        } else if (m->in_use && m->is_legion && m->num_figures > 0 && !m->in_distant_battle && !m->is_at_fort) {
            formation_legion_return_home(m);
        }
    }
    days++;
    return 1;
}

// between the day's orders he answers what he sees at the line (11.6z p9)
static void react(void)
{
    int own[FORK_REACT_MAX], enemies[FORK_REACT_MAX], count = 0, enemy_count = 0;
    if (!fork_features.opponent_reacts || fork_raid_is_raid() || !line.chosen) {
        fork_react_reset();
        return;
    }
    for (int i = 1; i < formation_count(); i++) {
        const formation *m = formation_get(i);
        if (is_attacker(m) && enemy_count < FORK_REACT_MAX) {
            enemies[enemy_count++] = i;
        } else if (fork_defence_is_fit(m) && !m->is_at_fort && !fork_battlebench_war_leads(i) && count < FORK_REACT_MAX) {
            own[count++] = i;
        }
    }
    int tick = (game_time_total_months() * 16 + game_time_day()) * 50 + game_time_tick();
    fork_react_look(own, count, enemies, enemy_count, FORK_REACT_SHOT | FORK_REACT_BREAKING |
        (fork_features.opponent_helps ? FORK_REACT_HELP : 0), tick);
}

void fork_defence_update(void)
{
    // in a duel nobody clicks: the player's soldiers defend his city by the same rules, and go back to their forts after it
    int visit = fork_visit_active() && fork_attack_player_commands();
    int duel = (fork_duel_on() || everywhere) && !fork_visit_active() && fork_opponent.phase >= FORK_OPPONENT_HERE;
    if (active && visit) {
        fork_attack_set_his_orders(1);
        react();
        fork_attack_set_his_orders(0);
    }
    if (!active || !(visit || duel) || game_time_day() == last_day) {
        return;
    }
    last_day = game_time_day();
    fork_attack_set_his_orders(1);
    if (!answer_raid()) {
        give_orders();
    }
    fork_attack_set_his_orders(0);
}
