#include "fork/defence.h"

#include "building/building.h"
#include "core/calc.h"
#include "figure/figure.h"
#include "figure/formation.h"
#include "figure/formation_legion.h"
#include "figure/properties.h"
#include "fork/attack.h"
#include "fork/visit.h"
#include "game/time.h"
#include "map/grid.h"

#define NEAR 15 // attackers this close to each other fight together
#define MISSILE_DISTANCE 7 // javelins reach 10 tiles, arrows 12
#define MORALE_REST 30 // below this a legion goes home
#define MORALE_FIT 50 // and stays there until it has this much

static int active; // off until the rules have shown that they help (FORK.md "11.6z e")
static int last_day = -1;

void fork_defence_set_active(int on)
{
    active = on;
}

static int is_attacker(const formation *m)
{
    return m->in_use && !m->is_legion && !m->is_herd && m->num_figures > 0 &&
        m->figure_type == FIGURE_ENEMY_CAESAR_LEGIONARY;
}

static int throws(const formation *m)
{
    return m->figure_type == FIGURE_FORT_JAVELIN || m->figure_type == FIGURE_FORT_ARCHER;
}

static int strength(const formation *m)
{
    const figure_properties *p = figure_properties_for_type(m->figure_type);
    return m->num_figures * (p->attack_value + p->missile_attack_value) * p->max_damage / 100;
}

// may it fight today? A tired legion stays at its fort until it has recovered
static int is_fit(const formation *m)
{
    return m->in_use && m->is_legion && m->num_figures > 0 && !m->in_distant_battle && !m->cursed_by_mars &&
        !formation_has_low_morale(m) && m->morale >= (m->is_at_fort ? MORALE_FIT : MORALE_REST);
}

static int middle_of_city(int *x, int *y)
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

// a tile the given number of steps from one place towards another
static void towards(int from_x, int from_y, int to_x, int to_y, int steps, int *x, int *y)
{
    int distance = calc_maximum_distance(from_x, from_y, to_x, to_y);
    steps = steps > distance ? distance : steps;
    *x = distance ? from_x + (to_x - from_x) * steps / distance : from_x;
    *y = distance ? from_y + (to_y - from_y) * steps / distance : from_y;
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

static void give_orders(void)
{
    const formation *target = 0;
    int x = 0, y = 0, nearest = 0;
    if (!middle_of_city(&x, &y)) {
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
    // the legions meet in the middle of the city and go at them only when all are together: standing in formation
    // they fight much better than on the march, so the meeting place must not move with the attackers
    int theirs = 0, ours = 0, together = 1, legions = 0, sum_x = 0, sum_y = 0;
    for (int i = 1; i < formation_count(); i++) {
        const formation *m = formation_get(i);
        if (is_fit(m)) {
            sum_x += m->x_home;
            sum_y += m->y_home;
            legions++;
        }
    }
    for (int i = 1; i < formation_count(); i++) {
        const formation *m = formation_get(i);
        if (target && is_attacker(m) &&
            calc_maximum_distance(m->x_home, m->y_home, target->x_home, target->y_home) <= NEAR) {
            theirs += strength(m);
        } else if (is_fit(m)) {
            ours += strength(m);
            if (calc_maximum_distance(m->x_home, m->y_home, sum_x / legions, sum_y / legions) > NEAR) {
                together = 0;
            }
        }
    }
    for (int i = 1; i < formation_count(); i++) {
        formation *m = formation_get(i);
        if (!m->in_use || !m->is_legion || m->num_figures <= 0 || m->in_distant_battle) {
            continue;
        }
        if (!target || !is_fit(m)) {
            if (!m->is_at_fort) {
                formation_legion_return_home(m);
            }
            continue;
        }
        // stronger: at them, together. Weaker: they hold where they met, and the throwers stand behind
        int to_x = x, to_y = y;
        if (ours >= theirs && together) {
            towards(target->x_home, target->y_home, x, y, throws(m) ? MISSILE_DISTANCE : 0, &to_x, &to_y);
        } else if (throws(m) && nearest) {
            to_x += (x - target->x_home) * MISSILE_DISTANCE / nearest;
            to_y += (y - target->y_home) * MISSILE_DISTANCE / nearest;
        }
        if (m->figure_type == FIGURE_FORT_LEGIONARY && m->layout != FORMATION_COLUMN) {
            formation_legion_change_layout(m, FORMATION_COLUMN); // shields up: the best defence in close combat
        }
        send(m, to_x, to_y);
    }
}

void fork_defence_update(void)
{
    if (!active || !fork_visit_active() || !fork_attack_player_commands() || game_time_day() == last_day) {
        return;
    }
    last_day = game_time_day();
    fork_attack_set_his_orders(1);
    give_orders();
    fork_attack_set_his_orders(0);
}
