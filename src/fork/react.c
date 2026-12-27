#include "fork/react.h"

#include "core/calc.h"
#include "figure/figure.h"
#include "figure/formation.h"
#include "figure/formation_legion.h"
#include "figure/properties.h"
#include "fork/attack.h"
#include "map/grid.h"

#include <string.h>

#define STANDS 50 // ticks an order stands, a day
#define BEHIND_LINE 10 // tiles, for one that rests

fork_react_counts fork_react_count;

static struct state {
    int id, mode, target;
    int since, last_order;
    int place_x, place_y, layout; // from before the reaction
    int to_x, to_y;
    int met, counted;
} states[2 * FORK_REACT_MAX];

static void (*tell)(int formation_id, const char *what);

void fork_react_reset(void)
{
    memset(states, 0, sizeof(states));
}

void fork_react_tell(void (*listener)(int formation_id, const char *what))
{
    tell = listener;
}

static struct state *state_of(int id)
{
    struct state *empty = 0;
    for (int i = 0; i < 2 * FORK_REACT_MAX; i++) {
        if (states[i].id == id) {
            return &states[i];
        }
        if (!empty && !states[i].id) {
            empty = &states[i];
        }
    }
    if (empty) {
        empty->id = id;
        empty->last_order = -STANDS;
    }
    return empty;
}

int fork_react_leads(int formation_id)
{
    for (int i = 0; i < 2 * FORK_REACT_MAX; i++) {
        if (states[i].id == formation_id) {
            return states[i].mode != FORK_REACT_NONE && states[i].mode != FORK_REACT_SHIELD;
        }
    }
    return 0;
}

static int see(const formation *m, fork_react_group *g)
{
    memset(g, 0, sizeof(*g));
    int x = 0, y = 0;
    for (int i = 0; i < MAX_FORMATION_FIGURES; i++) {
        const figure *f = figure_get(m->figures[i]);
        if (m->figures[i] && f->state == FIGURE_STATE_ALIVE && !figure_is_dead(f)) {
            x += f->x;
            y += f->y;
            g->men++;
            g->fighting += f->action_state == FIGURE_ACTION_150_ATTACK;
        }
    }
    int kind = fork_attack_fights_as(m);
    const figure_properties *p = figure_properties_for_type(kind);
    g->id = m->id;
    g->x = g->men ? x / g->men : m->x_home;
    g->y = g->men ? y / g->men : m->y_home;
    g->strength = g->men * (p->attack_value + p->missile_attack_value) * p->max_damage / 100;
    g->morale = m->morale;
    g->throws = kind == FIGURE_FORT_JAVELIN || kind == FIGURE_FORT_ARCHER;
    g->rides = kind == FIGURE_FORT_MOUNTED;
    g->shields = kind == FIGURE_FORT_LEGIONARY; // missile.c: infantry has no such protection
    g->out = !m->in_use || formation_has_low_morale(m) || (!m->is_legion && fork_attack_leaves(m));
    g->shot_by = m->missile_attack_timeout ? m->missile_attack_formation_id : 0;
    return g->men;
}

static void remember_place(formation *m, struct state *s)
{
    s->place_x = m->is_legion ? m->standard_x : m->x_home;
    s->place_y = m->is_legion ? m->standard_y : m->y_home;
    if (!m->is_legion) {
        fork_attack_get_order(m->id, &s->place_x, &s->place_y);
    }
    s->layout = m->layout;
}

// the nearest free tile, as a player finds one with his second click
static int send(formation *m, int x, int y)
{
    for (int radius = 0; radius <= 4; radius++) {
        for (int dy = -radius; dy <= radius; dy++) {
            for (int dx = -radius; dx <= radius; dx++) {
                if (calc_maximum_distance(0, 0, dx, dy) != radius || !map_grid_is_inside(x + dx, y + dy, 1)) {
                    continue;
                }
                map_tile tile = { x + dx, y + dy, map_grid_offset(x + dx, y + dy) };
                if (!m->is_legion) {
                    if (fork_attack_order(m->id, tile.x, tile.y)) {
                        return 1;
                    }
                    continue;
                }
                formation_legion_move_to(m, &tile);
                if (!m->is_at_fort && m->standard_x == tile.x && m->standard_y == tile.y) {
                    return 1;
                }
            }
        }
    }
    return 0;
}

static void give_order(formation *m, struct state *s, int x, int y, int tick)
{
    s->to_x = x;
    s->to_y = y;
    s->last_order = tick;
    send(m, x, y);
}

static void say(int id, const char *what)
{
    if (tell) {
        tell(id, what);
    }
}

static const fork_react_group *with_id(const fork_react_group *groups, int count, int id)
{
    for (int i = 0; i < count; i++) {
        if (groups[i].id == id) {
            return &groups[i];
        }
    }
    return 0;
}

static void begin(formation *m, struct state *s, const fork_react_group *g, fork_react_answer a, const fork_react_group *own, int count,
    const fork_react_group *enemies, int enemy_count, int tick)
{
    int before = s->mode;
    s->mode = a.mode;
    s->target = a.target;
    s->since = tick;
    s->met = s->counted = 0;
    if (a.mode == FORK_REACT_SHIELD) {
        fork_react_count.shields++;
        s->last_order = tick;
        formation_legion_change_layout(m, FORMATION_COLUMN);
        say(m->id, "shot at: column");
    } else if (a.mode == FORK_REACT_NONE) {
        if (m->layout != s->layout && !g->out) {
            s->last_order = tick;
            formation_legion_change_layout(m, s->layout);
            say(m->id, before == FORK_REACT_SHIELD ? "nobody shoots: the formation from before" : "in its place: the formation from before");
        }
        fork_react_count.returned += before == FORK_REACT_RETURN;
    } else if (a.mode == FORK_REACT_CHARGE) {
        const fork_react_group *e = with_id(enemies, enemy_count, a.target);
        fork_react_count.charges++;
        give_order(m, s, e->x, e->y, tick);
        say(m->id, "shot at: charges the throwers");
    } else if (a.mode == FORK_REACT_RETURN) {
        give_order(m, s, s->place_x, s->place_y, tick);
        say(m->id, before == FORK_REACT_REST ? "has its nerve back: to its place" : "the throwers are gone, broken or too far: back to its place");
    } else if (a.mode == FORK_REACT_REST) {
        // away from the middle of the enemy's groups: his city and his forts are on that side
        int x = 0, y = 0, n = 0;
        for (int i = 0; i < enemy_count; i++) {
            if (!enemies[i].out && enemies[i].men) {
                x += enemies[i].start_x;
                y += enemies[i].start_y;
                n++;
            }
        }
        int dx = n ? s->place_x - x / n : 0, dy = n ? s->place_y - y / n : 0, far = calc_maximum_distance(0, 0, dx, dy);
        fork_react_count.rests++;
        give_order(m, s, s->place_x + (far ? dx * BEHIND_LINE / far : 0), s->place_y + (far ? dy * BEHIND_LINE / far : 0), tick);
        say(m->id, "about to break: behind the line");
    } else if (a.mode == FORK_REACT_RELIEVE) {
        const fork_react_group *other = with_id(own, count, a.target);
        fork_react_count.relieved++;
        give_order(m, s, other->place_x, other->place_y, tick);
        say(m->id, "takes the place of the one that goes back");
    } else if (a.mode == FORK_REACT_HELPING) {
        const fork_react_group *other = with_id(own, count, a.target);
        fork_react_count.helps++;
        give_order(m, s, other->x, other->y, tick);
        say(m->id, "goes to one that is threatened by too many");
    }
}

static void follow(formation *m, struct state *s, const fork_react_group *g, const fork_react_group *enemies, int enemy_count, int tick)
{
    if (s->mode == FORK_REACT_CHARGE) {
        const fork_react_group *e = with_id(enemies, enemy_count, s->target);
        if (!s->met && g->fighting && e && calc_maximum_distance(g->x, g->y, e->x, e->y) <= 4) {
            s->met = 1;
            fork_react_count.reached++;
        }
        if (e && tick - s->last_order >= STANDS && !g->fighting && calc_maximum_distance(e->x, e->y, s->to_x, s->to_y) >= 2) {
            give_order(m, s, e->x, e->y, tick);
        }
    } else if (s->mode == FORK_REACT_REST && !s->counted) {
        if (g->out) {
            s->counted = 1;
            fork_react_count.broke++;
        } else if (calc_maximum_distance(g->x, g->y, s->to_x, s->to_y) <= 3 && !g->fighting) {
            s->counted = 1;
            fork_react_count.away++;
        }
    }
    int going = s->mode == FORK_REACT_REST || s->mode == FORK_REACT_RETURN;
    if (going && tick - s->last_order >= STANDS && !g->fighting && calc_maximum_distance(g->x, g->y, s->to_x, s->to_y) > 3) {
        give_order(m, s, s->to_x, s->to_y, tick); // men who were in a fight didn't hear it the first time
    }
}

void fork_react_look(const int *own_ids, int count, const int *enemy_ids, int enemy_count, int what, int tick)
{
    static fork_react_group own[FORK_REACT_MAX], enemies[FORK_REACT_MAX];
    fork_react_answer answers[FORK_REACT_MAX];
    struct state *of[FORK_REACT_MAX];
    int seen = 0, enemies_seen = 0;
    for (int i = 0; i < enemy_count && enemies_seen < FORK_REACT_MAX; i++) {
        fork_react_group *e = &enemies[enemies_seen];
        struct state *s = state_of(enemy_ids[i]);
        if (see(formation_get(enemy_ids[i]), e) && s) {
            if (!s->place_x && !s->place_y) { // where he first saw it: the side it came from
                s->place_x = e->x;
                s->place_y = e->y;
            }
            e->start_x = s->place_x;
            e->start_y = s->place_y;
            enemies_seen++;
        }
    }
    for (int i = 0; i < count && seen < FORK_REACT_MAX; i++) {
        formation *m = formation_get(own_ids[i]);
        struct state *s = state_of(own_ids[i]);
        if (!s) {
            continue;
        }
        fork_react_group *g = &own[seen];
        see(m, g);
        if (s->mode == FORK_REACT_NONE) {
            remember_place(m, s);
        } else {
            follow(m, s, g, enemies, enemies_seen, tick);
        }
        g->mode = s->mode;
        g->target = s->target;
        g->place_x = s->place_x;
        g->place_y = s->place_y;
        g->waits = tick - s->last_order < STANDS;
        of[seen++] = s;
    }
    fork_react_choose(own, seen, enemies, enemies_seen, what, answers);
    for (int i = 0; i < seen; i++) {
        if (answers[i].mode != of[i]->mode) {
            begin(formation_get(own[i].id), of[i], &own[i], answers[i], own, seen, enemies, enemies_seen, tick);
        }
    }
}
