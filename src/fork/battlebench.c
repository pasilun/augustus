#include "fork/battlebench.h"

#include "building/building.h"
#include "city/view.h"
#include "core/calc.h"
#include "core/random.h"
#include "figure/figure.h"
#include "figure/formation.h"
#include "figure/formation_layout.h"
#include "figure/formation_legion.h"
#include "figure/combat.h"
#include "figure/properties.h"
#include "figure/route.h"
#include "fork/attack.h"
#include "fork/battlemind.h"
#include "fork/defence.h"
#include "fork/features.h"
#include "fork/react.h"
#include "fork/screencheck.h"
#include "fork/simulate.h"
#include "map/figure.h"
#include "map/grid.h"
#include "map/routing_terrain.h"
#include "map/terrain.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * The letters of a script. Without any: every heavy legion and the horsemen walk into the nearest enemy, each its own, and
 * the throwers walk with them.
 *   S  stand in a line and wait; go for the enemy only when the fight has begun and none is near
 *   B  throwers behind the line        F  throwers in front of it
 *   K  throwers step back before contact, and shoot again from there
 *   H  horsemen wait at the side until the enemy's heavy troops fight, ride round and hit from behind
 *   E  one end first: all heavy troops on one enemy group, then the next
 *   R  a legion goes home before its morale breaks (attackers: back to where they came from)
 *   T  the horsemen show themselves to the group at one end and ride away
 *   P  one group at a time (200 ticks between them) instead of together
 *   A  everybody at his own pace: without it the horsemen stay beside the line until it is near the enemy
 *   C  stand, and charge when the enemy is CHARGE_FROM tiles away
 *   N  this army comes without throwers     L  and without horsemen (to find out what makes equal armies uneven)
 *   M  this army never breaks (its morale is kept full)     G  this army never counts as standing in formation
 *   D  only the first heavy group of this army is there     W  it stands in the double line, wide side to the enemy
 *   1 to 5  with D: that group is of legionaries, infantry, javelin throwers, horsemen or archers (numbers of
 *      fork_attack_kind); throwers walk until the enemy is within their reach, stand there and shoot
 *   t  the archers stop where the enemy is within their reach and stay while he is (battle 4 to play)
 *   O  attackers without the rule that a group holds its place (11.6z p4)
 *   Q  two groups of 16 legionaries only (F3, breaking a standing line). With S they stand and answer nothing. Without:
 *      both walk in from the front;
 *      r  the second is horsemen: they ride round to 8 tiles behind the enemy, the legionaries set out when they are there,
 *         and they strike when the front fights
 *      b  the second is archers: they shoot from full reach, the legionaries stand beside them and walk in WALK_IN ticks
 *         after the first arrow
 *      p  with b: as Patrik did: the legionaries 8 tiles from the line, the archers behind them, and in after PATIENCE ticks
 *      n  with b: the archers alone, without the legionaries
 *      y  the second is javelin throwers, z horsemen: they come to 7 tiles, and ride or run away when somebody comes for them
 *         (z: after two days); the legionaries wait at 12 tiles and walk in when somebody has, or after PATIENCE ticks
 *   s  with S: he reacts to being shot at     x  and to a group about to break (react.h, 11.6z p9)
 *      g  and a free group goes to one that is threatened by more than it can handle
 * Tricks against a captain who stands (battles.py tricks); when the trick is over, or after PATIENCE ticks, the other letters lead on:
 *   I  bait: the archers go within reach of his line on the side of his horsemen, the heavy groups wait beside them and fall upon
 *      whoever comes for the archers
 *      d  the heavy groups wait 8 tiles behind the archers instead
 *   U  the archers go there alone, the others wait at their start
 *   V  the horsemen go along at the end away from his horsemen, and when the line is near they ride past and go for his throwers
 *   l  its throwers go and shoot when no heavy group is left; without it both sides' throwers may wait for ever
 *   Y  feint: the horsemen (with y the javelin throwers) show themselves at one end, all heavy groups strike the other end first
 * To make the two sides equal one rule at a time (test only):
 *   j  its legionaries throw no javelins
 *   h  attackers set off each by his own clock, as in play; without it D gives them one clock before contact
 * Orders are only a player's: move, home. All stand in columns.
 */

#define MAX_UNITS FORK_BATTLE_GROUPS
#define IN_BENCH 8
#define LOOK 13 // ticks; a day has 50, so about four looks a day
#define LIMIT 2400 // three months
#define APART 26 // tiles between the two armies at the start
#define LINE 4 // the standing line is this far in front of its start, so that the men face the enemy
#define HALF_WIDTH 20
#define LENGTH 46
#define BEHIND 6
#define CHARGE_FROM 13
#define WALK_IN 250 // five days
#define PATIENCE 600
#define REST_AT 36 // the death that costs most takes 16, and at 20 a legion breaks

typedef struct {
    int id;
    int legion;
    figure_type kind;
    int start;
    int u, v; // where it stands at first, seen from its own side
    int stage;
    int target;
    int behind; // a battle to play: its place, tiles behind the others
    int gone_home;
    int over_the_edge; // men who left the field; only a battle to play counts them
    int out; // it has broken once: out of the battle, though its morale rises again on the way home
    int orders, refused;
    int from_x, from_y, walked; // the trace: did it go where it was told?
    int asked_x, asked_y;
    int from_tick; // its first arrow
} unit;

static struct {
    int x, y, along_x, sign; // the middle of the legions' start, and the direction to the attackers
    unit units[2][MAX_UNITS];
    int count[2];
    int war; // in a city, not on the bench's field
    const char *script[2];
    int contact;
    int tick;
    int doubled[2], alone[2]; // men who fight two at once; men whose group fights while they don't
    int blows[2], standing[2]; // men in a fight, each tick, and those of them whose group counts as standing in formation
    int around[2], stepped_back[2], baited[2];
    int struck, behind, met; // Q: when the horsemen strike or the legionaries walk in, tiles behind the line, enemies left then
    int line, drawn; // the bait: where the line stood, and how far a group came out of it
    int shooting; // ticks in which the archers of Q have an arrow on the way
    int came, trick_over; // a trick: when somebody came for the bait or the horsemen met his throwers, and when it ended
    int lured_id, lured_left; // who came, and the men it had left when the trick ended
} field;

static int has(int side, char letter)
{
    return strchr(field.script[side], letter) != 0;
}

static int chosen_kind(int side)
{
    const char *digit = has(side, 'D') ? strpbrk(field.script[side], "12345") : 0;
    return digit ? *digit - '0' : 0;
}

static int left(int side, int standing);

static int alive(const unit *w)
{
    const formation *m = formation_get(w->id);
    int count = 0;
    for (int i = 0; m->in_use && i < MAX_FORMATION_FIGURES; i++) {
        const figure *f = figure_get(m->figures[i]);
        count += m->figures[i] && f->state == FIGURE_STATE_ALIVE && !figure_is_dead(f) && f->formation_id == w->id;
    }
    return count;
}

static int broken(const unit *w)
{
    return formation_has_low_morale(formation_get(w->id));
}

static int stands(const unit *w)
{
    return !w->gone_home && !w->out && !broken(w) && alive(w) > 0 && !fork_attack_leaves(formation_get(w->id));
}

static void mark_broken(void)
{
    for (int side = 0; side < 2; side++) {
        for (int i = 0; i < field.count[side]; i++) {
            unit *w = &field.units[side][i];
            w->out |= alive(w) && broken(w);
        }
    }
}

static int fighting(const unit *w)
{
    const formation *m = formation_get(w->id);
    int count = 0;
    for (int i = 0; i < MAX_FORMATION_FIGURES; i++) {
        count += m->figures[i] && figure_get(m->figures[i])->action_state == FIGURE_ACTION_150_ATTACK;
    }
    return count;
}

static int throws(const unit *w)
{
    return w->kind == FIGURE_FORT_JAVELIN || w->kind == FIGURE_FORT_ARCHER;
}

static int rides(const unit *w)
{
    return w->kind == FIGURE_FORT_MOUNTED;
}

static void middle(const unit *w, int *x, int *y) // of its men, as a player sees it
{
    const formation *m = formation_get(w->id);
    int count = 0;
    *x = *y = 0;
    for (int i = 0; i < MAX_FORMATION_FIGURES; i++) {
        const figure *f = figure_get(m->figures[i]);
        if (m->figures[i] && !figure_is_dead(f)) {
            *x += f->x;
            *y += f->y;
            count++;
        }
    }
    if (count) {
        *x = (*x + count / 2) / count;
        *y = (*y + count / 2) / count;
    }
}

// field to map: u from the legions' start towards the attackers, v to the side
static void to_map(int u, int v, int *x, int *y)
{
    *x = field.x + (field.along_x ? u * field.sign : v);
    *y = field.y + (field.along_x ? v : u * field.sign);
}

static void to_field(int x, int y, int *u, int *v)
{
    *u = (field.along_x ? x - field.x : y - field.y) * field.sign;
    *v = field.along_x ? y - field.y : x - field.x;
}

static int apart(const unit *a, const unit *b)
{
    int ax, ay, bx, by;
    middle(a, &ax, &ay);
    middle(b, &bx, &by);
    return calc_maximum_distance(ax, ay, bx, by);
}

static void go(unit *w, int x, int y)
{
    const formation *m = formation_get(w->id);
    if (w->orders && calc_maximum_distance(w->asked_x, w->asked_y, x, y) <= 1) {
        return; // it has this order
    }
    int here_x, here_y;
    middle(w, &here_x, &here_y);
    int done = 0;
    if (w->legion) {
        map_tile tile = { x, y, map_grid_offset(x, y) };
        fork_attack_set_his_orders(1);
        formation_legion_move_to(formation_get(w->id), &tile);
        fork_attack_set_his_orders(0);
        done = m->standard_x == x && m->standard_y == y && !m->is_at_fort;
        for (int n = 0; field.war && !done && n < 4 * 81; n++) { // a house stands there: the nearest tile beside it
            map_tile near = { x + n % 81 % 9 - 4, y + n % 81 / 9 - 4, 0 };
            if (calc_maximum_distance(x, y, near.x, near.y) == n / 81 + 1 && map_grid_is_inside(near.x, near.y, 1)) {
                near.grid_offset = map_grid_offset(near.x, near.y);
                fork_attack_set_his_orders(1);
                formation_legion_move_to(formation_get(w->id), &near);
                fork_attack_set_his_orders(0);
                done = m->standard_x == near.x && m->standard_y == near.y && !m->is_at_fort;
            }
        }
    } else {
        for (int back = 0; back <= 9 && !done; back += 3) { // others stand there: a little nearer
            int far = calc_maximum_distance(here_x, here_y, x, y);
            int part = far > back ? far - back : 0;
            done = far && fork_attack_order(w->id, here_x + (x - here_x) * part / far, here_y + (y - here_y) * part / far);
        }
    }
    w->refused += !done;
    if (done) {
        w->orders++;
        w->asked_x = x;
        w->asked_y = y;
        w->from_x = here_x;
        w->from_y = here_y;
    }
}

static void go_on_field(unit *w, int u, int v)
{
    int x, y;
    to_map(u, v, &x, &y);
    go(w, x, y);
}

// the nearest enemy group; one that a friend goes for already counts as 8 tiles farther
static unit *nearest(int side, const unit *w, int shared)
{
    unit *best = 0;
    int best_distance = 0;
    for (int i = 0; i < field.count[!side]; i++) {
        unit *e = &field.units[!side][i];
        if (!stands(e)) {
            continue;
        }
        int distance = apart(w, e);
        for (int j = 0; !shared && j < field.count[side]; j++) {
            const unit *friend = &field.units[side][j];
            distance += friend != w && stands(friend) && !throws(friend) && friend->target == e->id ? 8 : 0;
        }
        if (!best || distance < best_distance) {
            best = e;
            best_distance = distance;
        }
    }
    return best;
}

static unit *at_the_end(int side) // the enemy group farthest to one side, heavy ones first
{
    unit *best = 0;
    int best_v = 0;
    for (int heavy = 1; heavy >= 0 && !best; heavy--) {
        for (int i = 0; i < field.count[!side]; i++) {
            unit *e = &field.units[!side][i];
            int x, y, u, v;
            if (!stands(e) || (heavy && (throws(e) || rides(e)))) {
                continue;
            }
            middle(e, &x, &y);
            to_field(x, y, &u, &v);
            if (!best || v > best_v) {
                best = e;
                best_v = v;
            }
        }
    }
    return best;
}

static void attack(unit *w, unit *e)
{
    int x, y;
    if (e) {
        w->target = e->id;
        middle(e, &x, &y);
        go(w, x, y);
    }
}

static int towards(int side) // the way to the enemy along u
{
    return side ? -1 : 1;
}

static int start_u(int side)
{
    return side ? APART : 0;
}

static int line_u(int side)
{
    int sum = 0, count = 0;
    for (int i = 0; i < field.count[side]; i++) {
        const unit *w = &field.units[side][i];
        int x, y, u, v;
        if (!throws(w) && !rides(w) && stands(w)) {
            middle(w, &x, &y);
            to_field(x, y, &u, &v);
            sum += u;
            count++;
        }
    }
    return count ? sum / count : start_u(side);
}

static int heavy_stand(int side)
{
    int count = 0;
    for (int i = 0; i < field.count[side]; i++) {
        const unit *w = &field.units[side][i];
        count += !throws(w) && !rides(w) && stands(w);
    }
    return count;
}

static int line_is_near(int side) // or in the fight
{
    for (int i = 0; i < field.count[side]; i++) {
        const unit *w = &field.units[side][i];
        const unit *e = nearest(side, w, 1);
        if (!throws(w) && !rides(w) && stands(w) && (fighting(w) || (e && apart(w, e) <= 7))) {
            return 1;
        }
    }
    return 0;
}

static void lead_throwers(int side, unit *w)
{
    const unit *e = nearest(side, w, 1);
    if (chosen_kind(side) || has(side, 'Q') || has(side, 't') || (has(side, 'l') && !heavy_stand(side))) {
        const formation *m = formation_get(w->id);
        int reach = w->kind == FIGURE_FORT_ARCHER ? 11 : 9; // their missiles reach less than 12 and 10 tiles
        if (!e || fighting(w)) {
            return;
        }
        if (has(side, 't') && w->stage && apart(w, e) <= reach + 1) {
            return; // half a tile more or less is no reason to walk
        }
        if (apart(w, e) > reach) {
            attack(w, nearest(side, w, 0));
            w->stage = 0;
        } else if (!w->stage) { // here, where the first man is
            map_tile tile = { m->x_home, m->y_home, map_grid_offset(m->x_home, m->y_home) };
            w->stage = 1;
            w->orders = 0; // the next walk is a new order
            if (w->legion) {
                fork_attack_set_his_orders(1);
                formation_legion_move_to(formation_get(w->id), &tile);
                fork_attack_set_his_orders(0);
            } else {
                w->refused += !fork_attack_order(w->id, tile.x, tile.y);
            }
        }
        return;
    }
    int x, y, u, v;
    middle(w, &x, &y);
    to_field(x, y, &u, &v);
    if (!e || fighting(w)) {
        return;
    }
    if (has(side, 'K') && apart(w, e) <= 5) {
        int back = u - towards(side) * 9, limit = side ? APART + 12 : -12;
        back = side ? (back > limit ? limit : back) : (back < limit ? limit : back);
        int aside = back == limit && abs(u - limit) < 4 ? (v > 0 ? -14 : 14) : v; // no room left: along the edge
        go_on_field(w, back, aside);
        field.stepped_back[side]++;
    } else if (has(side, 'B')) {
        int want = line_u(side) - towards(side) * BEHIND;
        if (apart(w, e) > 9 && (abs(u - want) > 3 || abs(v - w->v) > 4)) {
            go_on_field(w, want, w->v);
        }
    } else if (has(side, 'F') || has(side, 'S')) {
        go_on_field(w, start_u(side) + towards(side) * (LINE + (has(side, 'F') ? BEHIND : 0)), w->v);
    } else {
        attack(w, nearest(side, w, 0));
    }
}

static int enemy_line_fights(int side)
{
    int count = 0;
    for (int i = 0; i < field.count[!side]; i++) {
        const unit *e = &field.units[!side][i];
        count += stands(e) && !throws(e) && fighting(e) >= 4;
    }
    return count;
}

// @return 1 if the horsemen are led here
static int lead_horsemen(int side, unit *w)
{
    int x, y, u, v;
    middle(w, &x, &y);
    to_field(x, y, &u, &v);
    if (has(side, 'T')) {
        unit *e = at_the_end(side);
        if (w->stage == 0 && e) {
            attack(w, e);
            if (apart(w, e) <= 7) {
                w->stage = 1;
                field.baited[side]++;
            }
            return 1;
        }
        if (w->stage == 1) { // away to the far side, for 200 ticks
            w->stage = field.tick;
        }
        if (field.tick - w->stage < 200) {
            go_on_field(w, start_u(side) - towards(side) * 6, HALF_WIDTH - 3);
            return 1;
        }
        return 0;
    }
    if (!has(side, 'H') || w->stage == 3) {
        return 0;
    }
    if (w->stage == 0) {
        go_on_field(w, start_u(side), HALF_WIDTH - 3);
        w->stage = enemy_line_fights(side) ? 1 : 0;
    }
    int beyond = line_u(!side) + towards(side) * 8;
    if (w->stage == 1) { // past them at the side
        go_on_field(w, beyond, HALF_WIDTH - 3);
        w->stage = (beyond - u) * towards(side) <= 3 ? 2 : 1;
    }
    if (w->stage == 2) {
        go_on_field(w, beyond, 6);
        if (v <= 9) {
            w->stage = 3;
            field.around[side]++;
        }
    }
    return w->stage != 3;
}

static unit *with_id(int side, int id)
{
    for (int i = 0; i < field.count[side]; i++) {
        if (field.units[side][i].id == id) {
            return &field.units[side][i];
        }
    }
    return 0;
}

static void react(int side)
{
    int own[MAX_UNITS], enemies[MAX_UNITS], count = 0, enemy_count = 0;
    int what = (has(side, 's') ? FORK_REACT_SHOT : 0) | (has(side, 'x') ? FORK_REACT_BREAKING : 0) |
        (has(side, 'g') ? FORK_REACT_HELP : 0);
    for (int i = 0; i < field.count[side]; i++) {
        const unit *w = &field.units[side][i];
        if (w->start && !w->out && w->orders) {
            own[count++] = w->id;
        }
    }
    for (int i = 0; i < field.count[!side]; i++) {
        const unit *w = &field.units[!side][i];
        if (w->start && stands(w)) {
            enemies[enemy_count++] = w->id;
        }
    }
    if (what && field.tick > 100) { // the line stands now
        fork_attack_set_his_orders(1);
        fork_react_look(own, count, enemies, enemy_count, what, field.tick);
        fork_attack_set_his_orders(0);
    }
}

// they show themselves and draw away; is somebody drawn out of the line?
static void lead_bait(int side, unit *front, unit *second)
{
    int line = field.line ? field.line : (field.line = start_u(!side) + towards(!side) * LINE);
    int x, y, u, v;
    unit *e = nearest(side, second, 1);
    if (stands(second) && e) {
        middle(e, &x, &y);
        to_field(x, y, &u, &v);
        int out = (line - u) * towards(side);
        if (out > field.drawn) {
            field.drawn = out; // tiles before the line
        }
        if (second->stage == 0) {
            go_on_field(second, line - towards(side) * 7, second->v);
            if (apart(second, e) <= 8) {
                second->stage = 1;
                second->from_tick = field.tick;
            }
        } else if (second->stage == 1 && (out >= 3 || field.tick > second->from_tick + (has(side, 'z') ? 100 : PATIENCE))) {
            second->stage = 2;
            field.baited[side]++;
        } else if (second->stage == 2) {
            go_on_field(second, line - towards(side) * 24, second->v);
        }
    }
    if (field.drawn >= 5 || !stands(second) || (second->from_tick && field.tick > second->from_tick + PATIENCE)) {
        field.struck = field.struck ? field.struck : field.tick;
    }
    if (!field.struck) {
        go_on_field(front, line - towards(side) * 12, front->v);
    } else if (stands(front) && fighting(front) <= alive(front) / 2) {
        unit *target = with_id(!side, front->target);
        attack(front, target && stands(target) ? target : nearest(side, front, 1));
    }
}

// two groups: script Q
static void lead_pair(int side)
{
    unit *front = 0, *second = 0;
    for (int i = 0; i < field.count[side]; i++) {
        unit *w = &field.units[side][i];
        if (w->start) {
            *(front ? &second : &front) = w;
        }
    }
    if (has(side, 'S')) {
        go_on_field(front, start_u(side) + towards(side) * LINE, front->v);
        go_on_field(second, start_u(side) + towards(side) * LINE, second->v);
        react(side);
        return;
    }
    if (has(side, 'n')) { // the archers are the only group left
        unit *e = nearest(side, front, 1);
        if (e && stands(front) && !fighting(front) && (!front->stage || apart(front, e) > 12)) {
            int ex, ey, eu, ev;
            middle(e, &ex, &ey);
            to_field(ex, ey, &eu, &ev);
            go_on_field(front, eu - towards(side) * 10, ev);
            front->stage = 1;
        }
        return;
    }
    if (has(side, 'y') || has(side, 'z')) {
        lead_bait(side, front, second);
        return;
    }
    int x, y, u, v;
    middle(second, &x, &y);
    to_field(x, y, &u, &v);
    int wait = 0;
    if (has(side, 'r') && stands(second)) {
        int beyond = line_u(!side) + towards(side) * 8;
        int edge = second->v > 0 ? HALF_WIDTH - 3 : 3 - HALF_WIDTH;
        if (second->stage == 0) {
            go_on_field(second, start_u(side), edge);
            second->stage = abs(v - edge) <= 2;
        } else if (second->stage == 1) {
            go_on_field(second, beyond, edge);
            second->stage += (beyond - u) * towards(side) <= 2;
        } else if (second->stage == 2) {
            go_on_field(second, beyond, 0);
            second->stage += abs(v) <= 2;
        } else if (second->stage == 3 && enemy_line_fights(side)) {
            second->stage = 4;
            field.struck = field.tick;
            field.behind = (u - line_u(!side)) * towards(side);
            field.met = left(!side, 1);
        }
        wait = second->stage < 3;
        if (second->stage == 4 && fighting(second) <= alive(second) / 2) {
            unit *e = with_id(!side, front->target);
            attack(second, e && stands(e) && stands(front) ? e : nearest(side, second, 1));
        }
    } else if (has(side, 'b') && stands(second)) {
        const unit *e = nearest(side, second, 1);
        if (!second->stage) { // both to their places, the legionaries a little farther back
            int behind = has(side, 'p');
            go_on_field(second, line_u(!side) + towards(side) * -10, behind ? front->v : second->v);
            go_on_field(front, line_u(!side) + towards(side) * (behind ? -8 : -12), front->v);
            second->stage = (line_u(!side) - u) * towards(side) <= 11;
        } else if (e && !fighting(second) && field.struck && apart(second, e) > 12) { // that group is beaten, on to the next
            int ex, ey, eu, ev;
            middle(e, &ex, &ey);
            to_field(ex, ey, &eu, &ev);
            go_on_field(second, eu - towards(side) * 10, ev);
        }
        if (!second->from_tick && formation_get(second->id)->missile_fired) {
            second->from_tick = field.tick;
        }
        wait = !second->from_tick || field.tick < second->from_tick + (has(side, 'p') ? PATIENCE : WALK_IN);
        if (!wait && !field.struck) {
            field.struck = field.tick;
            field.met = left(!side, 1);
        }
    } else if (stands(second) && fighting(second) <= alive(second) / 2 && !throws(second)) {
        unit *e = with_id(!side, second->target);
        attack(second, e && stands(e) ? e : nearest(side, second, 0));
    }
    if (!wait && stands(front) && fighting(front) <= alive(front) / 2) {
        unit *e = with_id(!side, front->target);
        attack(front, e && stands(e) ? e : nearest(side, front, 1)); // one group until it is beaten
    }
}

static unit *of_kind(int side, figure_type kind)
{
    for (int i = 0; i < field.count[side]; i++) {
        if (field.units[side][i].kind == kind && stands(&field.units[side][i])) {
            return &field.units[side][i];
        }
    }
    return 0;
}

static int end_with_horsemen(int side) // 1 or -1: the end of the enemy's line where his horsemen are
{
    const unit *e = of_kind(!side, FIGURE_FORT_MOUNTED);
    int x, y, u, v = 1;
    if (e) {
        middle(e, &x, &y);
        to_field(x, y, &u, &v);
    }
    return v < 0 ? -1 : 1;
}

static void end_trick(const unit *lured)
{
    field.trick_over = field.tick;
    field.lured_left = lured ? alive(lured) : 0;
}

// I and U. @return 1 if the trick leads this group
static int lead_shown_archers(int side, unit *w)
{
    unit *bait = of_kind(side, FIGURE_FORT_ARCHER), *lured = with_id(!side, field.lured_id);
    if (bait && !bait->from_tick && formation_get(bait->id)->missile_fired) {
        bait->from_tick = field.tick;
    }
    for (int i = 0; bait && !lured && i < field.count[!side]; i++) {
        unit *e = &field.units[!side][i];
        if (stands(e) && !throws(e) && apart(e, bait) <= 6) {
            lured = e;
            field.lured_id = e->id;
            field.came = field.tick;
        }
    }
    int alone = has(side, 'U');
    if (!bait || (lured && (alone || !stands(lured) || apart(lured, bait) > CHARGE_FROM)) || field.tick > PATIENCE + (bait->from_tick ? bait->from_tick : PATIENCE)) {
        end_trick(lured);
        return 0;
    }
    if (!field.line) {
        field.line = start_u(!side) + towards(!side) * LINE;
        field.drawn = end_with_horsemen(side); // the side on which they show themselves
    }
    int u = field.line - towards(side) * 10, v = field.drawn * 8;
    if (w == bait) {
        go_on_field(w, u - (lured ? towards(side) * 9 : 0), v);
    } else if (alone) {
        go_on_field(w, start_u(side), w->v);
    } else if (throws(w) || rides(w)) {
        go_on_field(w, u - towards(side) * 9, v + (rides(w) ? 5 : -5));
    } else if (lured) {
        if (fighting(w) <= alive(w) / 2) {
            attack(w, lured);
        }
    } else { // at both sides of the archers, the third behind them
        go_on_field(w, u - towards(side) * (has(side, 'd') ? 8 : w->v ? 2 : 6), v + w->v);
    }
    return 1;
}

static int lead_trick(int side, unit *w)
{
    if (field.trick_over) {
        return 0;
    }
    if (has(side, 'I') || has(side, 'U')) {
        return lead_shown_archers(side, w);
    }
    int x, y, u, v;
    middle(w, &x, &y);
    to_field(x, y, &u, &v);
    if (has(side, 'V') && rides(w)) {
        unit *e = 0;
        for (int i = 0; i < field.count[!side]; i++) {
            unit *o = &field.units[!side][i];
            e = stands(o) && throws(o) && (!e || apart(w, o) < apart(w, e)) ? o : e;
        }
        if (!e) {
            end_trick(0);
            return 0;
        }
        field.drawn = field.drawn ? field.drawn : -end_with_horsemen(side);
        int ex, ey, eu, ev, edge = field.drawn * (HALF_WIDTH - 3);
        middle(e, &ex, &ey);
        to_field(ex, ey, &eu, &ev);
        if (!w->stage && abs(v - edge) <= 2 && line_is_near(side)) {
            w->stage = 1;
        } else if (w->stage == 1 && abs(u - eu) <= 2) {
            w->stage = 2;
        }
        if (w->stage < 2) { // beside the line, past the end of his, then in
            go_on_field(w, w->stage ? eu : line_u(side), edge);
        } else if (fighting(w) <= alive(w) / 2) {
            attack(w, e);
        }
        field.came = !field.came && w->stage == 2 && fighting(w) && apart(w, e) <= 4 ? field.tick : field.came;
        return 1;
    }
    if (has(side, 'Y')) {
        field.drawn = field.drawn ? field.drawn : end_with_horsemen(side);
        if (!field.line) {
            field.line = start_u(!side) + towards(!side) * LINE;
        }
        if (field.contact && field.tick > field.contact + 100) {
            end_trick(0);
            return 0;
        }
        if (w->kind == (has(side, 'y') ? FIGURE_FORT_JAVELIN : FIGURE_FORT_MOUNTED)) {
            const unit *e = nearest(side, w, 1);
            int close = e && !throws(e) && apart(w, e) <= 5;
            field.came = close && !field.came ? field.tick : field.came;
            go_on_field(w, field.line - towards(side) * (close || field.came ? 20 : 8), field.drawn * 10);
            return 1;
        }
        if (!throws(w) && !rides(w) && fighting(w) <= alive(w) / 2) {
            unit *end = 0;
            int best = 0;
            for (int i = 0; i < field.count[!side]; i++) {
                unit *e = &field.units[!side][i];
                if (stands(e) && !throws(e) && !rides(e)) {
                    middle(e, &x, &y);
                    to_field(x, y, &u, &v);
                    if (!end || -v * field.drawn > best) {
                        end = e;
                        best = -v * field.drawn;
                    }
                }
            }
            attack(w, end);
            return end != 0;
        }
    }
    return 0;
}

static int plays_trick(int side)
{
    return strpbrk(field.script[side], "IUVY") != 0;
}

static void lead(int side)
{
    if (has(side, 'Q')) {
        lead_pair(side);
        return;
    }
    unit *one = has(side, 'E') ? at_the_end(side) : 0;
    for (int i = 0; i < field.count[side]; i++) {
        unit *w = &field.units[side][i];
        const formation *m = formation_get(w->id);
        if (!stands(w) || ((has(side, 's') || has(side, 'g')) && fork_react_leads(w->id))) {
            continue;
        }
        if (has(side, 'R') && m->morale <= REST_AT) {
            if (w->legion) {
                fork_attack_set_his_orders(1);
                formation_legion_return_home(formation_get(w->id));
                fork_attack_set_his_orders(0);
            } else {
                go_on_field(w, APART + 12, w->v);
            }
            w->gone_home = field.tick;
            continue;
        }
        if (has(side, 'P') && field.tick < i * 200) {
            continue;
        }
        if (plays_trick(side) && lead_trick(side, w)) {
            continue;
        }
        if (throws(w)) {
            lead_throwers(side, w);
            continue;
        }
        if (rides(w) && lead_horsemen(side, w)) {
            continue;
        }
        unit *e = one ? one : nearest(side, w, rides(w) && has(side, 'H'));
        if (!e || fighting(w) > alive(w) / 2) {
            continue; // they are busy
        }
        int distance = apart(w, e);
        if (rides(w) && !has(side, 'A') && !has(side, 'S') && !has(side, 'C') && !fighting(w) && heavy_stand(side)) {
            int x, y, u, v, line = line_u(side);
            middle(w, &x, &y);
            to_field(x, y, &u, &v);
            int ahead = (u - line) * towards(side);
            if (!line_is_near(side)) { // no order while it is ahead: it stops where it was last told to go
                go_on_field(w, line + towards(side) * (ahead > 2 ? 0 : 2), w->v);
                continue;
            }
        }
        if (has(side, 'S') || has(side, 'C')) {
            int charge = has(side, 'C') && distance <= CHARGE_FROM;
            int idle = field.contact && field.tick > field.contact + 100 && !fighting(w) && distance > 5;
            if (!charge && !idle && !w->target && !(rides(w) && has(side, 'H'))) {
                go_on_field(w, start_u(side) + towards(side) * LINE, w->v);
                continue;
            }
            if (has(side, 'S') && fighting(w)) {
                continue; // it holds
            }
        }
        attack(w, e);
    }
    react(side);
}

// ---- the ground and the armies ----

static int trouble(int x, int y) // for a tile of the ground: how much must go
{
    int offset = map_grid_offset(x, y);
    return map_terrain_is(offset, TERRAIN_WATER | TERRAIN_BUILDING | TERRAIN_WALL_OR_GATEHOUSE | TERRAIN_AQUEDUCT |
        TERRAIN_ELEVATION | TERRAIN_ACCESS_RAMP) ? 20 : map_terrain_is(offset, TERRAIN_NOT_CLEAR) != 0;
}

static int choose_ground(void)
{
    int best = -1;
    for (int along_x = 0; along_x < 2; along_x++) {
        int width = along_x ? LENGTH : 2 * HALF_WIDTH, height = along_x ? 2 * HALF_WIDTH : LENGTH;
        for (int y = 2; y < 160; y += 3) {
            for (int x = 2; x < 160; x += 3) {
                if (!map_grid_is_inside(x, y, 1) || !map_grid_is_inside(x + width, y + height, 1)) {
                    continue;
                }
                int score = 0;
                for (int yy = y; yy < y + height && (best < 0 || score < best); yy++) {
                    for (int xx = x; xx < x + width; xx++) {
                        score += trouble(xx, yy);
                    }
                }
                if (best < 0 || score < best) {
                    best = score;
                    field.along_x = along_x;
                    field.x = x + (along_x ? 10 : HALF_WIDTH);
                    field.y = y + (along_x ? HALF_WIDTH : 10);
                }
            }
        }
    }
    return best;
}

static void clear_ground(void) // trees and rocks only: the same ground for both, and room for every column
{
    for (int u = -10; u < LENGTH - 10; u++) {
        for (int v = -HALF_WIDTH; v < HALF_WIDTH; v++) {
            int x, y;
            to_map(u, v, &x, &y);
            if (trouble(x, y) < 20) {
                map_terrain_remove(map_grid_offset(x, y), TERRAIN_TREE | TERRAIN_ROCK | TERRAIN_SHRUB | TERRAIN_GARDEN | TERRAIN_RUBBLE);
            }
        }
    }
    map_routing_update_all();
}

// the group becomes one of another kind, with all that goes by the kind: figures, bonuses, pace, missiles
static void change_kind(unit *w, int kind)
{
    static const figure_type TYPES[] = { 0, FIGURE_FORT_LEGIONARY, FIGURE_FORT_INFANTRY, FIGURE_FORT_JAVELIN, FIGURE_FORT_MOUNTED, FIGURE_FORT_ARCHER };
    formation *m = formation_get(w->id);
    w->kind = TYPES[kind];
    if (!w->legion) {
        fork_attack_set_kind(w->id, kind);
        return;
    }
    m->figure_type = w->kind;
    for (int i = 0; i < MAX_FORMATION_FIGURES; i++) {
        if (m->figures[i]) {
            figure_get(m->figures[i])->type = w->kind;
        }
    }
}

static void put(unit *w, int u, int v)
{
    formation *m = formation_get(w->id);
    int layout = has(!w->legion, 'W') || fork_battlemind_both() ? (field.along_x ? FORMATION_DOUBLE_LINE_2 : FORMATION_DOUBLE_LINE_1) : FORMATION_COLUMN;
    int x, y;
    to_map(u, v, &x, &y);
    m->layout = layout;
    m->standard_x = m->x_home = m->prev.x_home = x;
    m->standard_y = m->y_home = m->prev.y_home = y;
    m->destination_x = x; // else the first steps are towards wherever they were going before
    m->destination_y = y;
    fork_attack_clear_order(w->id);
    m->is_at_fort = 0;
    m->months_from_home = 0;
    m->months_low_morale = m->months_very_low_morale = 0;
    m->has_military_training = 1; // the same food and training for both
    m->mess_hall_max_morale_modifier = 10;
    formation_change_morale(m, 200);
    if ((chosen_kind(!w->legion) || has(!w->legion, 'Q')) && m->morale > 80) {
        m->morale = 80; // the most that all kinds can have
    }
    int number = 0;
    for (int i = 0; i < MAX_FORMATION_FIGURES; i++) {
        if (!m->figures[i]) {
            continue;
        }
        figure *f = figure_get(m->figures[i]);
        map_figure_delete(f);
        figure_route_remove(f);
        f->x = f->previous_tile_x = f->destination_x = x + (layout ? formation_layout_position_x(layout, i) : number % 4 - 1);
        f->y = f->previous_tile_y = f->destination_y = y + (layout ? formation_layout_position_y(layout, i) : number / 4 - 1);
        number++;
        f->grid_offset = map_grid_offset(f->x, f->y);
        f->cross_country_x = 15 * f->x;
        f->cross_country_y = 15 * f->y;
        f->progress_on_tile = 15;
        f->is_ghost = 0;
        f->wait_ticks = 0;
        f->damage = 0;
        f->formation_at_rest = 0;
        f->alternative_location_index = 0;
        f->direction = DIR_8_NONE;
        f->action_state = w->legion ? FIGURE_ACTION_84_SOLDIER_AT_STANDARD : FIGURE_ACTION_151_ENEMY_INITIAL;
        map_figure_add(f);
    }
}

static void no_recruits_and_no_beasts(int beasts)
{
    for (int i = 1; i < building_count(); i++) {
        building *b = building_get(i);
        if (b->state == BUILDING_STATE_IN_USE && b->type == BUILDING_BARRACKS) {
            b->num_workers = 0;
            b->figure_spawn_delay = 0;
        }
    }
    for (unsigned int i = 1; beasts && i < figure_count(); i++) {
        figure *f = figure_get(i);
        if (f->state == FIGURE_STATE_ALIVE && figure_is_herd(f)) {
            f->state = FIGURE_STATE_DEAD;
        }
    }
}

static void line_up(int side, int shift, int farther)
{
    static const int HEAVY[] = { 0, -5, 5, -10, 15 };
    int heavy = 0, thrower = 0, pair = has(side, 'Q');
    for (int i = 0; i < field.count[side]; i++) {
        unit *w = &field.units[side][i];
        int back = 0;
        if (throws(w)) {
            back = has(side, 'B') || has(side, 'K') ? BEHIND : 0;
            w->v = back || has(side, 'F') ? (thrower ? 3 : -3) : (thrower ? 15 : -10);
            back = has(side, 'F') ? -BEHIND : back;
            thrower++;
        } else {
            w->v = rides(w) ? 10 : HEAVY[heavy++ % 5];
        }
        if (pair) {
            w->v = heavy == 2 ? (has(side, 'W') || has(!side, 'W') ? -5 : -3) : (has(side, 'W') || has(!side, 'W') ? 4 : 2);
        }
        w->v += shift;
        if ((pair && (throws(w) || rides(w) || heavy > 2 || (has(side, 'n') && heavy == 1))) ||
            (has(side, 'D') && (throws(w) || rides(w) || heavy > 1)) || (throws(w) && has(side, 'N')) || (rides(w) && has(side, 'L'))) {
            const formation *m = formation_get(w->id);
            for (int n = 0; n < MAX_FORMATION_FIGURES; n++) {
                if (m->figures[n]) {
                    figure_delete(figure_get(m->figures[n]));
                }
            }
            continue;
        }
        w->start = alive(w);
        if (chosen_kind(side)) {
            change_kind(w, chosen_kind(side));
        } else if (pair && heavy == 2 && strpbrk(field.script[side], "rbyz")) {
            change_kind(w, has(side, 'r') || has(side, 'z') ? FORK_ATTACK_MOUNTED : has(side, 'y') ? FORK_ATTACK_JAVELIN : FORK_ATTACK_ARCHER);
        }
        put(w, start_u(side) + towards(side) * -(back + farther), w->v);
    }
}

static int left(int side, int standing)
{
    int men = 0;
    for (int i = 0; i < field.count[side]; i++) {
        men += standing && !stands(&field.units[side][i]) ? 0 : alive(&field.units[side][i]);
    }
    return men;
}

static void follow(void)
{
    mark_broken();
    for (int side = 0; side < 2; side++) {
        for (int i = 0; i < field.count[side]; i++) {
            unit *w = &field.units[side][i];
            int x, y;
            if (!alive(w)) {
                continue;
            }
            middle(w, &x, &y);
            if (w->orders && calc_maximum_distance(x, y, w->from_x, w->from_y) >= 2) {
                w->walked += calc_maximum_distance(x, y, w->from_x, w->from_y);
                w->from_x = x;
                w->from_y = y;
            }
            formation *m = formation_get(w->id);
            if (has(side, 'G')) {
                m->is_halted = 0;
            }
            if (has(side, 'M')) {
                m->months_low_morale = m->months_very_low_morale = 0;
                formation_change_morale(m, 200);
            }
            field.shooting += has(side, 'Q') && w->kind == FIGURE_FORT_ARCHER && m->missile_fired > 0;
            field.blows[side] += fighting(w);
            field.alone[side] += fighting(w) ? alive(w) - fighting(w) : 0;
            for (int n = 0; n < MAX_FORMATION_FIGURES; n++) {
                const figure *f = figure_get(m->figures[n]);
                field.doubled[side] += m->figures[n] && f->action_state == FIGURE_ACTION_150_ATTACK && f->num_attackers >= 2;
            }
            field.standing[side] += m->is_halted ? fighting(w) : 0;
            if (!field.contact && fighting(w)) {
                field.contact = field.tick;
            }
        }
    }
}

// ---- blow by blow, for one group against one (letter D) ----

static struct man {
    int id, side, slot;
    int state, offset, opponent, damage, x, y;
} men[2 * MAX_FORMATION_FIGURES];

static struct {
    int men;
    int first[2]; // fights this side began: who begins strikes 12 ticks earlier
    int blows[2], dealt[2], nothing[2], late[2]; // blows, their damage, those of no effect, blows that shared a victim
    int thrown[2], by_javelin[2]; // javelins that hit, and their damage
    int bonus[2], guard[2]; // blows with the bonus for standing in formation; blows against a man with the line's defence
    int chasing[2]; // men's ticks in a chase
} blow;

static void find_men(void)
{
    for (int side = 0; side < 2; side++) {
        for (int i = 0; i < field.count[side]; i++) {
            const formation *m = formation_get(field.units[side][i].id);
            for (int n = 0; n < MAX_FORMATION_FIGURES && blow.men < 2 * MAX_FORMATION_FIGURES; n++) {
                if (m->figures[n]) {
                    men[blow.men].id = m->figures[n];
                    men[blow.men].slot = n;
                    men[blow.men++].side = side;
                }
            }
        }
    }
}

static void remember_men(void)
{
    for (int i = 0; i < blow.men; i++) {
        const figure *f = figure_get(men[i].id);
        men[i].state = f->action_state;
        men[i].offset = f->attack_image_offset;
        men[i].opponent = f->opponent_id;
        men[i].damage = f->damage;
    }
}

static int same_way(int a, int b)
{
    int d = (a - b + 8) % 8;
    return d <= 1 || d == 7;
}

// the same sum as hit_opponent() in combat.c for legionaries; what the blows don't explain is put down to javelins
static void count_blows(int trace)
{
    int expected[2 * MAX_FORMATION_FIGURES] = { 0 };
    for (int i = 0; i < blow.men; i++) {
        const struct man *a = &men[i];
        const figure *f = figure_get(a->id);
        blow.chasing[a->side] += f->action_state == FIGURE_ACTION_154_ENEMY_FIGHTING;
        if (f->action_state == FIGURE_ACTION_150_ATTACK && a->state != FIGURE_ACTION_150_ATTACK && f->attack_image_offset >= 12) {
            blow.first[a->side]++;
            if (trace) {
                printf("{\"tick\":%d,\"begins\":\"%c%d\",\"with\":%d,\"was\":%d,\"at\":[%d,%d]}\n", field.tick, a->side ? 'A' : 'L', a->slot, f->opponent_id,
                    a->state, f->x, f->y);
            }
        }
        if (a->state != FIGURE_ACTION_150_ATTACK || a->offset != 23 || f->attack_image_offset != 12) {
            continue;
        }
        int victim = -1;
        for (int j = 0; j < blow.men; j++) {
            victim = men[j].id == (int) f->opponent_id ? j : victim;
        }
        if (victim < 0) {
            continue;
        }
        const figure *o = figure_get(men[victim].id);
        const formation *m = formation_get(f->formation_id), *om = formation_get(o->formation_id);
        int attack = fork_attack_properties(f)->attack_value, defence = fork_attack_properties(o)->defense_value;
        int bonus = m->is_halted && same_way(f->attack_direction, m->direction) ? 4 : 0;
        int guard = !om->is_halted ? 0 : !same_way(o->attack_direction, om->direction) ? -4 : om->layout == FORMATION_COLUMN ? 5 : 2;
        int net = attack + bonus - defence - guard;
        net = net < 0 ? 0 : net;
        expected[victim] += net;
        blow.blows[a->side]++;
        blow.dealt[a->side] += net;
        blow.nothing[a->side] += !net;
        blow.bonus[a->side] += bonus > 0;
        blow.guard[a->side] += guard;
        if (trace) {
            printf("{\"tick\":%d,\"blow\":\"%c%d>%c%d\",\"attack\":%d,\"formation\":%d,\"defence\":%d,\"line\":%d,\"net\":%d,\"damage\":%d,\"morale\":[%d,%d],\"halted\":[%d,%d]}\n",
                field.tick, a->side ? 'A' : 'L', a->slot, men[victim].side ? 'A' : 'L', men[victim].slot, attack, bonus, defence, guard, net, o->damage,
                m->morale, om->morale, m->is_halted, om->is_halted);
        }
    }
    for (int i = 0; i < blow.men; i++) {
        const figure *f = figure_get(men[i].id);
        int more = f->damage - men[i].damage - expected[i];
        if (more > 0 && men[i].state != FIGURE_ACTION_149_CORPSE) {
            blow.thrown[!men[i].side]++;
            blow.by_javelin[!men[i].side] += more;
            if (trace) {
                printf("{\"tick\":%d,\"other_damage\":%d,\"to\":\"%c%d\"}\n", field.tick, more, men[i].side ? 'A' : 'L', men[i].slot);
            }
        } else if (more < 0 && men[i].state != FIGURE_ACTION_149_CORPSE) { // one who lay dead is cleared away
            blow.late[men[i].side]++; // the sum above is wrong for this one
            if (trace) {
                printf("{\"tick\":%d,\"wrong\":%d,\"to\":\"%c%d\",\"was\":[%d,%d],\"now\":[%d,%d]}\n", field.tick, more, men[i].side ? 'A' : 'L', men[i].slot,
                    men[i].state, men[i].damage, f->action_state, f->damage);
            }
        }
    }
}

static void print_places(int side, const char *when)
{
    printf("{\"places\":\"%s\",\"tick\":%d,\"side\":\"%c\",\"men\":[", when, field.tick, side ? 'A' : 'L');
    for (int i = 0, n = 0; i < blow.men; i++) {
        const figure *f = figure_get(men[i].id);
        int u, v;
        to_field(f->x, f->y, &u, &v);
        if (men[i].side == side) {
            printf("%s[%d,%d,%d,%d]", n++ ? "," : "", u, v, f->action_state, f->direction);
        }
    }
    printf("]}\n");
}

// for D: how both groups stood on the last tick before the first blow or missile
static struct {
    int deep[2], wide[2], halted[2], moved[2], morale[2];
    int x[2][50], y[2][50]; // where the middle was on the last 50 ticks
    int over;
} posture;

static void look_at_postures(void)
{
    for (int side = 0; side < 2; side++) {
        const unit *w = 0;
        for (int i = 0; i < field.count[side]; i++) {
            w = field.units[side][i].start ? &field.units[side][i] : w;
        }
        const formation *m = w ? formation_get(w->id) : 0;
        posture.over |= !w || fighting(w) || m->missile_fired;
        if (posture.over) {
            return;
        }
        int low_u = 999, high_u = -999, low_v = 999, high_v = -999, x, y, now = field.tick % 50;
        for (int i = 0; i < MAX_FORMATION_FIGURES; i++) {
            int u, v;
            if (m->figures[i]) {
                to_field(figure_get(m->figures[i])->x, figure_get(m->figures[i])->y, &u, &v);
                low_u = u < low_u ? u : low_u;
                high_u = u > high_u ? u : high_u;
                low_v = v < low_v ? v : low_v;
                high_v = v > high_v ? v : high_v;
            }
        }
        middle(w, &x, &y);
        posture.deep[side] = high_u - low_u + 1;
        posture.wide[side] = high_v - low_v + 1;
        posture.halted[side] = m->is_halted;
        posture.morale[side] = m->morale;
        posture.moved[side] = field.tick < 50 ? -1 : calc_maximum_distance(x, y, posture.x[side][now], posture.y[side][now]);
        posture.x[side][now] = x;
        posture.y[side][now] = y;
    }
}

// the letters in small, before every tick
static void make_equal(int side)
{
    if (side && !has(1, 'h') && !field.contact && blow.men) {
        const formation *m = formation_get(field.units[1][0].id);
        for (int i = 0; i < MAX_FORMATION_FIGURES; i++) {
            if (m->figures[i]) {
                figure *f = figure_get(m->figures[i]); // who finds no way tries again at once, not 50 ticks later
                f->wait_ticks = f->action_state == FIGURE_ACTION_151_ENEMY_INITIAL ? 0 : figure_get(m->figures[0])->wait_ticks;
            }
        }
    }
    for (int i = 0; i < blow.men; i++) {
        figure *f = figure_get(men[i].id);
        if (men[i].side != side || figure_is_dead(f)) {
            continue;
        }
        if (has(side, 'j')) {
            f->wait_ticks_missile = 0;
            if (f->action_state != FIGURE_ACTION_150_ATTACK) {
                f->attack_image_offset = 0; // what is left of a blow otherwise goes on into a throw
            }
        }
    }
}

static int buildings_standing(void)
{
    int count = 0;
    for (int i = 1; i < building_count(); i++) {
        const building *b = building_get(i);
        count += b->state == BUILDING_STATE_IN_USE && b->type != BUILDING_BURNING_RUIN;
    }
    return count;
}

// FORK_ATTACKCHECK_PICTURES=<tick>,<tick>,...: a picture after each of these ticks, both armies around its middle
static void take_picture(int tick)
{
    const char *wanted = getenv("FORK_ATTACKCHECK_PICTURES");
    int found = 0;
    for (const char *at = wanted; at && *at && !found; at = strchr(at, ',') ? strchr(at, ',') + 1 : 0) {
        found = atoi(at) == tick;
    }
    if (!found) {
        return;
    }
    int sum_x = 0, sum_y = 0, sides = 0;
    for (int side = 0; side < 2; side++) {
        int x = 0, y = 0, men = 0;
        for (int i = 0; i < field.count[side]; i++) {
            int unit_x, unit_y, count = stands(&field.units[side][i]) ? alive(&field.units[side][i]) : 0;
            middle(&field.units[side][i], &unit_x, &unit_y);
            x += unit_x * count;
            y += unit_y * count;
            men += count;
        }
        if (men) {
            sum_x += x / men;
            sum_y += y / men;
            sides++;
        }
    }
    if (sides) {
        int scale = city_view_get_scale();
        city_view_set_scale(blow.men ? 50 : has(0, 'Q') || has(1, 'Q') ? 100 : scale); // few men: as near as the game goes
        fork_attackcheck_picture(map_grid_offset(sum_x / sides, sum_y / sides));
        city_view_set_scale(scale);
        printf("{\"picture\":%d,\"day\":%.1f,\"legions\":%d,\"attackers\":%d,\"standing\":[%d,%d]}\n", tick, tick / 50.0, left(0, 0), left(1, 0),
            left(0, 1), left(1, 1));
    }
}

static int fighters(void)
{
    int count = 0;
    for (int side = 0; side < 2; side++) {
        for (int i = 0; i < field.count[side]; i++) {
            count += fighting(&field.units[side][i]);
        }
    }
    return count;
}

static void print_units(int side)
{
    printf("[");
    for (int i = 0; i < field.count[side]; i++) {
        const unit *w = &field.units[side][i];
        printf("%s{\"kind\":%d,\"men\":%d,\"left\":%d,\"morale\":%d,\"broken\":%d,\"home\":%d,\"orders\":%d,\"refused\":%d,\"walked\":%d}",
            i ? "," : "", w->kind, w->start, alive(w), formation_get(w->id)->morale, w->out && alive(w) > 0, w->gone_home,
            w->orders, w->refused, w->walked);
    }
    printf("]");
}

void fork_battlebench_run(const char *text)
{
    static char legions[20], attackers[20];
    int number = 0;
    if (sscanf(text, "%d %19s %19s", &number, legions, attackers) != 3) {
        printf("{\"error\":\"field\"}\n");
        return;
    }
    memset(&field, 0, sizeof(field));
    field.script[0] = legions;
    field.script[1] = attackers;
    for (int i = 1; i < formation_count(); i++) {
        const formation *m = formation_get(i);
        int legion = m->in_use && m->is_legion, side = !legion;
        if (m->num_figures > 0 && (legion || (m->in_use && fork_attack_get_kind(i))) && field.count[side] < IN_BENCH) {
            unit *w = &field.units[side][field.count[side]++];
            w->id = i;
            w->legion = legion;
            w->kind = fork_attack_fights_as(m);
        }
    }
    int buildings = buildings_standing(), score = choose_ground();
    // the starts differ in: which army stands at which end, how far they are apart, a shift to the side, the random numbers
    field.sign = 1;
    if (number & 1) {
        field.sign = -1;
        field.x += field.along_x ? LENGTH - 20 : 0;
        field.y += field.along_x ? 0 : LENGTH - 20;
    }
    clear_ground();
    random_fix_stdlib_seed((unsigned int) number + 1);
    for (int i = 0; i < number * 37; i++) {
        random_generate_next();
    }
    line_up(0, 0, 0);
    line_up(1, (number / 2) % 5 - 2, (number / 2) % 4);
    no_recruits_and_no_beasts(1);
    formation_calculate_figures();
    if (has(0, 'D') && has(1, 'D')) {
        find_men();
    }
    if (has(1, 'O')) {
        fork_attack_bench_without_line_rule(); // every battle is a process of its own
    }
    int only_legionaries = chosen_kind(0) <= 1 && chosen_kind(1) <= 1; // the sums of the blows are for them
    int trace = getenv("FORK_ATTACKCHECK_TRACE") != 0, ended = 0, most = 0, thickest = 0;
    for (field.tick = 0; field.tick < LIMIT && !ended; field.tick++) {
        if (field.tick % LOOK == 0) {
            no_recruits_and_no_beasts(0);
            lead(0);
            lead(1);
        }
        if (blow.men) {
            look_at_postures();
        }
        make_equal(0);
        make_equal(1);
        remember_men();
        fork_background_tick();
        count_blows(trace);
        if (trace && blow.men && (field.tick == 0 || field.tick == 100 || (!field.contact && (fighting(&field.units[0][0]) || field.tick % 10 == 0)))) {
            print_places(0, field.tick ? "before" : "start");
            print_places(1, field.tick ? "before" : "start");
        }
        follow();
        ended = !left(0, 1) || !left(1, 1);
        if (fighters() > most) {
            most = fighters();
            thickest = field.tick;
        }
        take_picture(field.tick);
        if (trace && field.tick % 52 == 0) {
            printf("{\"tick\":%d", field.tick);
            for (int side = 0; side < 2; side++) {
                printf(",\"%s\":\"", side ? "attackers" : "legions");
                for (int i = 0; i < field.count[side]; i++) {
                    const unit *w = &field.units[side][i];
                    int x, y, u, v;
                    middle(w, &x, &y);
                    to_field(x, y, &u, &v);
                    if (side) { // where he was told to go, where the order was put, and whether he holds
                        int ask_u, ask_v, ox = 0, oy = 0, order_u, order_v;
                        to_field(w->asked_x, w->asked_y, &ask_u, &ask_v);
                        fork_attack_get_order(w->id, &ox, &oy);
                        to_field(ox, oy, &order_u, &order_v);
                        printf("(told %d,%d order %d,%d%s) ", ask_u, ask_v, order_u, order_v, fork_attack_holds(formation_get(w->id)) ? " holds" : "");
                    }
                    printf("%d:%dm@%d,%d f%d mor%d%s%s ", w->kind, alive(w), u, v, fighting(w), formation_get(w->id)->morale,
                        formation_get(w->id)->is_halted ? " halted" : "", stands(w) ? "" : " out");
                }
                printf("\"");
            }
            printf("}\n");
        }
    }
    int ours = left(0, 1), theirs = left(1, 1);
    fflush(stdout); // the result goes out in one piece, though other battles write to the same pipe
    printf("{\"field\":\"%s\",\"won\":%d,\"ticks\":%d,\"contact\":%d,\"thickest\":%d,\"legions_left\":%d,\"attackers_left\":%d,\"around\":[%d,%d],"
        "\"stepped_back\":[%d,%d],\"baited\":[%d,%d],\"buildings_lost\":%d,\"standing\":[%d,%d],\"doubled\":[%d,%d],\"idle\":[%d,%d],\"ground\":[%d,%d,%d,%d],\"legions\":", text,
        ours && !theirs ? 1 : theirs && !ours ? -1 : 0, field.tick, field.contact, thickest, left(0, 0), left(1, 0), field.around[0], field.around[1],
        field.stepped_back[0], field.stepped_back[1], field.baited[0], field.baited[1], buildings - buildings_standing(),
        field.blows[0] ? field.standing[0] * 100 / field.blows[0] : 0, field.blows[1] ? field.standing[1] * 100 / field.blows[1] : 0,
        field.blows[0] ? field.doubled[0] * 100 / field.blows[0] : 0, field.blows[1] ? field.doubled[1] * 100 / field.blows[1] : 0,
        field.blows[0] ? field.alone[0] * 100 / field.blows[0] : 0, field.blows[1] ? field.alone[1] * 100 / field.blows[1] : 0, field.x, field.y, field.along_x, score);
    print_units(0);
    printf(",\"attackers\":");
    print_units(1);
    if (blow.men) {
        printf(",\"posture\":[[%d,%d,%d,%d,%d],[%d,%d,%d,%d,%d]]", posture.deep[0], posture.wide[0], posture.halted[0], posture.moved[0], posture.morale[0],
            posture.deep[1], posture.wide[1], posture.halted[1], posture.moved[1], posture.morale[1]); // tiles deep and wide, halted, tiles walked in a day, morale
    }
    if (plays_trick(1)) {
        const unit *lured = with_id(0, field.lured_id);
        printf(",\"came\":%d,\"trick_over\":%d,\"lured\":%d,\"lured_left\":%d", field.came, field.trick_over, lured ? lured->kind : 0, field.lured_left);
    }
    if (has(0, 'Q') || has(0, 's') || has(0, 'x')) {
        const fork_react_counts *c = &fork_react_count;
        printf(",\"shields\":%d,\"charges\":%d,\"reached\":%d,\"returned\":%d,\"rests\":%d,\"away\":%d,\"broke\":%d,\"relieved\":%d,\"drawn\":%d", c->shields,
            c->charges, c->reached, c->returned, c->rests, c->away, c->broke, c->relieved, field.drawn);
        if (has(0, 'g')) {
            printf(",\"helps\":%d", c->helps);
        }
        printf(",\"struck\":%d,\"behind\":%d,\"met\":%d,\"shooting\":%d", field.struck, field.behind, field.met, field.shooting);
    }
    if (blow.men && only_legionaries) {
        printf(",\"duel\":{\"began\":[%d,%d],\"blows\":[%d,%d],\"dealt\":[%d,%d],\"no_effect\":[%d,%d],\"formation_blows\":[%d,%d],\"line_against\":[%d,%d],"
            "\"javelins\":[%d,%d],\"javelin_damage\":[%d,%d],\"chasing\":[%d,%d],\"wrong_sum\":[%d,%d]}", blow.first[0], blow.first[1], blow.blows[0], blow.blows[1],
            blow.dealt[0], blow.dealt[1], blow.nothing[0], blow.nothing[1], blow.bonus[0], blow.bonus[1], blow.guard[0], blow.guard[1], blow.thrown[0], blow.thrown[1],
            blow.by_javelin[0], blow.by_javelin[1], blow.chasing[0], blow.chasing[1], blow.late[0], blow.late[1]);
    }
    printf("}\n");
}

// ---- the battles to play (playbattle.c): the player leads one side with the game's controls, a script the other ----

#define MAX_ROSTER 5
#define CAMP_U -6 // of the drills: what red defends, behind its start
#define ONE_OF_EACH { { FIGURE_FORT_LEGIONARY, 4 }, { FIGURE_FORT_ARCHER, -5, BEHIND }, { FIGURE_FORT_INFANTRY, -5 }, \
    { FIGURE_FORT_JAVELIN, 4, BEHIND }, { FIGURE_FORT_MOUNTED, 14 } }

static const struct {
    int yours; // the player's side: 0 the city's legions, 1 the attackers
    const char *script[2]; // the player's own is empty
    struct {
        figure_type kind;
        int v;
        int behind; // tiles behind the others
    } roster[2][MAX_ROSTER];
} BATTLES[FORK_BATTLES_TO_PLAY] = {
    { 0, { "-", "Ht" }, { ONE_OF_EACH, ONE_OF_EACH } },
    { 1, { "SWBH", "-" }, { ONE_OF_EACH, ONE_OF_EACH } },
    { 0, { "-", "QSW" }, { { { FIGURE_FORT_LEGIONARY, 3 }, { FIGURE_FORT_ARCHER, -4 } }, { { FIGURE_FORT_LEGIONARY, 4 }, { FIGURE_FORT_LEGIONARY, -5 } } } },
    { 0, { "-", "QS" }, { { { FIGURE_FORT_LEGIONARY, 0 }, { FIGURE_FORT_ARCHER, -6 }, { FIGURE_FORT_MOUNTED, 6 } },
        { { FIGURE_FORT_LEGIONARY, 2 }, { FIGURE_FORT_LEGIONARY, -3 } } } },
    { 0, { "-", "Ht" }, { { { FIGURE_FORT_LEGIONARY, 0 }, { FIGURE_FORT_ARCHER, -6 }, { FIGURE_FORT_MOUNTED, 6 } },
        { { FIGURE_FORT_LEGIONARY, 0 }, { FIGURE_FORT_ARCHER, -6 }, { FIGURE_FORT_MOUNTED, 6 } } } },
};

static int kind_number(figure_type kind) // of fork_attack_kind
{
    return kind == FIGURE_FORT_LEGIONARY ? FORK_ATTACK_LEGIONARY : kind == FIGURE_FORT_INFANTRY ? FORK_ATTACK_INFANTRY :
        kind == FIGURE_FORT_JAVELIN ? FORK_ATTACK_JAVELIN : kind == FIGURE_FORT_MOUNTED ? FORK_ATTACK_MOUNTED : FORK_ATTACK_ARCHER;
}

// the groups of the save; a kind the city has no legion of is taken by a legion with nothing to do
static void choose_groups(int battle, int ids[2][MAX_ROSTER])
{
    char used[1000] = { 0 };
    memset(ids, 0, sizeof(int) * 2 * MAX_ROSTER);
    for (int spare = 0; spare < 2; spare++) {
        for (int n = 0; n < 2 * MAX_ROSTER; n++) {
            int side = n / MAX_ROSTER, *id = &ids[side][n % MAX_ROSTER];
            figure_type kind = BATTLES[battle - 1].roster[side][n % MAX_ROSTER].kind;
            for (int i = 1; kind && !*id && i < formation_count() && i < 1000; i++) {
                const formation *m = formation_get(i);
                if (m->in_use && m->num_figures > 0 && !used[i] && (side ? fork_attack_get_kind(i) != 0 : m->is_legion) &&
                    (fork_attack_fights_as(m) == kind || (spare && !side))) {
                    *id = i;
                    used[i] = 1;
                }
            }
        }
    }
}

int fork_battlebench_groups_abroad(int battle, int kind)
{
    static const figure_type TYPES[] = { 0, FIGURE_FORT_LEGIONARY, FIGURE_FORT_INFANTRY, FIGURE_FORT_JAVELIN, FIGURE_FORT_MOUNTED, FIGURE_FORT_ARCHER };
    int groups = 0;
    for (int i = 0; i < MAX_ROSTER; i++) {
        groups += BATTLES[battle - 1].roster[1][i].kind && BATTLES[battle - 1].roster[1][i].kind == TYPES[kind];
    }
    return groups;
}

int fork_battlebench_your_side(int battle)
{
    return BATTLES[battle - 1].yours;
}

static int drill_side(void);
static void fewer_men(const unit *w);

int fork_battlebench_line_up(int battle, int number)
{
    memset(&field, 0, sizeof(field));
    for (int side = 0; side < 2; side++) {
        static char script[2][20];
        snprintf(script[side], sizeof(script[side]), "%s%s%s", BATTLES[battle - 1].script[side],
            fork_features.opponent_reacts && strchr(BATTLES[battle - 1].script[side], 'S') ? "s" : "",
            fork_features.opponent_helps && strchr(BATTLES[battle - 1].script[side], 'S') ? "g" : ""); // "x" was measured not to help (11.6z p9)
        field.script[side] = script[side];
    }
    fork_react_reset();
    choose_ground();
    field.sign = 1;
    if (number & 1) {
        field.sign = -1;
        field.x += field.along_x ? LENGTH - 20 : 0;
        field.y += field.along_x ? 0 : LENGTH - 20;
    }
    clear_ground();
    int missing = 0, ids[2][MAX_ROSTER];
    choose_groups(battle, ids);
    for (int side = 0; side < 2; side++) {
        for (int n = 0; n < MAX_ROSTER; n++) {
            figure_type kind = BATTLES[battle - 1].roster[side][n].kind;
            int id = ids[side][n];
            missing += kind && !id;
            if (id) {
                unit *w = &field.units[side][field.count[side]++];
                w->id = id;
                w->legion = !side;
                w->kind = kind;
                if (fork_attack_fights_as(formation_get(id)) != kind) {
                    change_kind(w, kind_number(kind));
                }
                if (!side && fork_battlebench_drill()) {
                    fewer_men(w);
                }
                w->start = alive(w);
                w->v = BATTLES[battle - 1].roster[side][n].v * drill_side();
                w->behind = BATTLES[battle - 1].roster[side][n].behind;
                formation *m = formation_get(id);
                put(w, start_u(side) - towards(side) * w->behind, w->v);
                formation_change_morale(m, 80 - m->morale); // the most that all kinds can have
                if (side && BATTLES[battle - 1].yours) { // without an order it would go for the city, as attackers do
                    missing += !fork_attack_order(id, m->x_home, m->y_home);
                }
            }
        }
    }
    for (int i = 1; i < formation_count(); i++) { // the others have nothing to do here
        const formation *m = formation_get(i);
        for (int n = 0; m->in_use && m->is_legion && !with_id(0, i) && n < MAX_FORMATION_FIGURES; n++) {
            if (m->figures[n]) {
                figure_delete(figure_get(m->figures[n]));
            }
        }
    }
    formation_calculate_figures();
    if (fork_battlebench_drill()) {
        int x, y;
        to_map(CAMP_U, 0, &x, &y);
        fork_defence_set_camp(x, y);
        fork_defence_set_active(1);
    }
    return !missing;
}

// ---- orders from a mind ----

static struct {
    int what, kind, side;
    int x, y; // to go to
    int dx, dy; // from there towards the enemy, along one axis
} minded[2][MAX_UNITS]; // of each side

int fork_battlebench_mind_order(int side, int index, int what, int kind)
{
    if (index < 0 || index >= field.count[side] || !stands(&field.units[side][index])) {
        return 0;
    }
    unit *w = &field.units[side][index];
    int before = minded[side][index].what, x, y, u, v;
    middle(w, &x, &y);
    if (what == FORK_BATTLE_LINE || what == FORK_BATTLE_COLUMN) {
        fork_attack_set_his_orders(1);
        formation_legion_change_layout(formation_get(w->id), what == FORK_BATTLE_COLUMN ? FORMATION_COLUMN :
            field.along_x ? FORMATION_DOUBLE_LINE_2 : FORMATION_DOUBLE_LINE_1);
        fork_attack_set_his_orders(0);
        if (before == FORK_BATTLE_ATTACK) { // it stops where it is
            w->asked_x = w->asked_y = -99;
            go(w, x, y);
        }
    } else if (what == FORK_BATTLE_BACK) {
        to_field(x, y, &u, &v);
        u -= towards(side) * 8;
        u = field.war ? u : side ? calc_bound(u, 0, APART + BEHIND) : calc_bound(u, -BEHIND, APART);
        w->asked_x = w->asked_y = -99;
        go_on_field(w, u, v);
    } else {
        w->target = 0;
        w->asked_x = w->asked_y = -99; // behind: lead_as_minded moves it
    }
    w->stage = 0;
    minded[side][index].what = what;
    minded[side][index].kind = kind;
    minded[side][index].side = side;
    return 1;
}

static unit *nearest_of_kind(int side, const unit *w, int kind)
{
    unit *best = 0;
    for (int i = 0; i < field.count[!side]; i++) {
        unit *e = &field.units[!side][i];
        if (stands(e) && (int) e->kind == kind && (!best || apart(w, e) < apart(w, best))) {
            best = e;
        }
    }
    return best ? best : nearest(side, w, 1);
}

// into reach of the enemy, and there they stop and shoot
static void shoot_at(int side, unit *w, const unit *e)
{
    int x, y, u, v, reach = w->kind == FIGURE_FORT_ARCHER ? 11 : 9; // as in lead_throwers
    if (e && apart(w, e) > (w->stage ? reach + 1 : reach)) {
        w->stage = 0;
        w->target = e->id;
        middle(e, &x, &y);
        to_field(x, y, &u, &v);
        go_on_field(w, u - towards(side) * (reach - 1), v);
    } else if (e && !w->stage) {
        w->stage = 1;
        w->asked_x = w->asked_y = -99;
        middle(w, &x, &y);
        go(w, x, y);
    }
}

// four tiles behind the nearest of its own groups that fights hand to hand, and after it when that one has walked on
static void keep_behind(int side, unit *w)
{
    unit *front = 0;
    for (int i = 0; i < field.count[side]; i++) {
        unit *o = &field.units[side][i];
        if (o != w && stands(o) && !throws(o) && !rides(o) && (!front || apart(w, o) < apart(w, front))) {
            front = o;
        }
    }
    if (!front) {
        return;
    }
    int x, y, u, v;
    middle(front, &x, &y);
    to_field(x, y, &u, &v);
    to_map(u - towards(side) * 4, v, &x, &y);
    if (w->asked_x == -99 || calc_maximum_distance(w->asked_x, w->asked_y, x, y) > 2) {
        go(w, x, y);
    }
}

// side by side across the enemy's way, throwers behind; the last steps are towards him, so that the men face him
static void form_up(int side, int index)
{
    unit *w = &field.units[side][index];
    int abreast = 0, back = throws(w) ? 5 : 0;
    if (fighting(w) || w->stage > 1) {
        return;
    }
    for (int i = 0; i < index; i++) {
        abreast += minded[side][i].what == FORK_BATTLE_GO && minded[side][i].x == minded[side][index].x && minded[side][i].y == minded[side][index].y &&
            stands(&field.units[side][i]) && !throws(&field.units[side][i]) == !throws(w);
    }
    int aside = (abreast % 2 ? (abreast + 1) / 2 : -abreast / 2) * 5;
    int x = minded[side][index].x - minded[side][index].dx * back + minded[side][index].dy * aside;
    int y = minded[side][index].y - minded[side][index].dy * back + minded[side][index].dx * aside;
    int x_now, y_now, refused = w->refused;
    middle(w, &x_now, &y_now);
    if (!w->stage && calc_maximum_distance(x_now, y_now, x - minded[side][index].dx * 4, y - minded[side][index].dy * 4) <= 2) {
        w->stage = 1;
    }
    go(w, x - (w->stage ? 0 : minded[side][index].dx * 4), y - (w->stage ? 0 : minded[side][index].dy * 4));
    if (w->refused > refused) {
        w->stage = w->stage ? 2 : 1; // no way to there: the place itself, and then no more until a new order
    }
}

static void lead_as_minded(int side)
{
    for (int i = 0; i < field.count[side]; i++) {
        unit *w = &field.units[side][i];
        if (!stands(w)) {
            continue;
        }
        if (minded[side][i].what == FORK_BATTLE_ATTACK) {
            if (fighting(w) <= alive(w) / 2) {
                unit *e = with_id(!side, w->target);
                e = e && stands(e) ? e : nearest_of_kind(side, w, minded[side][i].kind);
                if (throws(w)) {
                    shoot_at(side, w, e);
                } else {
                    attack(w, e);
                }
            }
        } else if (minded[side][i].what == FORK_BATTLE_GO) {
            form_up(side, i);
        } else if (minded[side][i].what == FORK_BATTLE_BEHIND) {
            if (!fighting(w)) {
                keep_behind(side, w);
            }
        } else if (!w->orders && !field.war) { // until its first order it stands in the line
            go_on_field(w, start_u(side) + towards(side) * (LINE - w->behind), w->v);
        }
    }
}

// ---- the war between the cities ----

#define SEES 20 // tiles from a group to an enemy: both are in a picture of the middle between them

static int out_of_sight(const unit *w, const unit *e)
{
    return !stands(w) || !stands(e) || apart(w, e) > SEES;
}

void fork_battlebench_war_begin(int side)
{
    int sum[2][3] = { { 0 } };
    memset(&field, 0, sizeof(field));
    memset(minded, 0, sizeof(minded));
    field.war = 1;
    field.script[0] = field.script[1] = "-";
    for (int i = 1; i < formation_count(); i++) {
        const formation *m = formation_get(i);
        int of = !m->is_legion;
        if (!m->in_use || m->num_figures <= 0 || m->in_distant_battle || field.count[of] >= MAX_UNITS ||
            (of ? !fork_attack_get_kind(i) : side == 0 && !fork_defence_is_fit(m))) {
            continue;
        }
        unit *w = &field.units[of][field.count[of]++];
        w->id = i;
        w->legion = !of;
        w->kind = fork_attack_fights_as(m);
        w->start = alive(w);
        int x, y;
        middle(w, &x, &y);
        sum[of][0] += x;
        sum[of][1] += y;
        sum[of][2]++;
    }
    if (sum[0][2] && sum[1][2]) {
        field.x = sum[0][0] / sum[0][2];
        field.y = sum[0][1] / sum[0][2];
    }
}

int fork_battlebench_war_middle(int side, int *u, int *v)
{
    const unit *own = 0, *enemy = 0;
    mark_broken();
    for (int i = 0; i < field.count[side]; i++) {
        for (int j = 0; j < field.count[!side]; j++) {
            const unit *w = &field.units[side][i], *e = &field.units[!side][j];
            if (stands(w) && stands(e) && (!own || apart(w, e) < apart(own, enemy))) {
                own = w;
                enemy = e;
            }
        }
    }
    if (!own) {
        return 0;
    }
    int own_x, own_y, x, y;
    middle(own, &own_x, &own_y);
    middle(enemy, &x, &y);
    int dx = (x - own_x) * towards(side), dy = (y - own_y) * towards(side);
    field.along_x = abs(dx) >= abs(dy);
    field.sign = (field.along_x ? dx : dy) < 0 ? -1 : 1;
    to_field((x + own_x) / 2, (y + own_y) / 2, u, v);
    return 1;
}

void fork_battlebench_war_lead(int side)
{
    lead_as_minded(side);
}

int fork_battlebench_war_near(int side)
{
    for (int i = 0; i < field.count[side]; i++) {
        for (int j = 0; j < field.count[!side]; j++) {
            if (!out_of_sight(&field.units[side][i], &field.units[!side][j])) {
                return 1;
            }
        }
    }
    return 0;
}

int fork_battlebench_mind_go(int side, int index, int x, int y)
{
    if (index >= 0 && index < field.count[side] && minded[side][index].what == FORK_BATTLE_GO && minded[side][index].side == side &&
        minded[side][index].x == x && minded[side][index].y == y && stands(&field.units[side][index])) {
        return 1; // it stands there or is on its way
    }
    if (!map_grid_is_inside(x, y, 1) || !fork_battlebench_mind_order(side, index, FORK_BATTLE_GO, 0)) {
        return 0;
    }
    int near = 999, dx = 0, dy = 0;
    for (int i = 0; i < field.count[!side]; i++) {
        int to_x, to_y;
        if (stands(&field.units[!side][i])) {
            middle(&field.units[!side][i], &to_x, &to_y);
            int distance = calc_maximum_distance(x, y, to_x, to_y);
            if (distance < near) {
                near = distance;
                dx = to_x - x;
                dy = to_y - y;
            }
        }
    }
    int along_x = abs(dx) >= abs(dy);
    minded[side][index].x = x;
    minded[side][index].y = y;
    minded[side][index].dx = along_x ? dx < 0 ? -1 : 1 : 0;
    minded[side][index].dy = along_x ? 0 : dy < 0 ? -1 : 1;
    unit *w = &field.units[side][index];
    if (side == 0 && !throws(w)) {
        fork_attack_set_his_orders(1);
        formation_legion_change_layout(formation_get(w->id), FORMATION_COLUMN);
        fork_attack_set_his_orders(0);
    }
    return 1;
}

int fork_battlebench_war_chase(int side)
{
    int count = 0, enemies = 0;
    for (int i = 0; i < field.count[!side]; i++) {
        enemies += stands(&field.units[!side][i]);
    }
    for (int i = 0; i < field.count[side]; i++) {
        if (enemies && minded[side][i].what == FORK_BATTLE_ATTACK && minded[side][i].side == side && stands(&field.units[side][i])) {
            count++;
        } else {
            memset(&minded[side][i], 0, sizeof(minded[side][i]));
        }
    }
    if (count) {
        lead_as_minded(side);
    }
    return count;
}

void fork_battlebench_war_release(void)
{
    memset(minded, 0, sizeof(minded));
}

int fork_battlebench_war_leads(int formation_id)
{
    for (int i = 0; field.war && i < 2 * MAX_UNITS; i++) {
        const unit *w = &field.units[i / MAX_UNITS][i % MAX_UNITS];
        if (w->id == formation_id && minded[i / MAX_UNITS][i % MAX_UNITS].what && minded[i / MAX_UNITS][i % MAX_UNITS].side == i / MAX_UNITS) {
            return i % MAX_UNITS < field.count[i / MAX_UNITS] && stands(w);
        }
    }
    return 0;
}

// ---- drills: a fixed attack on a camp, to see how red answers ----

#define DRILL_BEGINS 300 // day 6: red has taken its place by then
#define DRILL_ASSAULT 1000 // day 20: everybody goes for the camp
#define CAMP_REACH 5
#define CAMP_TICKS 250

enum { DRILL_NONE, DRILL_HORSEMEN, DRILL_AROUND, DRILL_SPLIT, DRILL_SHOOT, DRILL_FEINT, DRILLS };
enum { LEGIONARIES, ARCHERS, INFANTRY, JAVELINS, HORSEMEN }; // the places in ONE_OF_EACH

static int held_since; // blue holds the camp

int fork_battlebench_drill(void)
{
    const char *text = getenv("FORK_DRILL");
    int drill = text ? atoi(text) : 0;
    return drill > 0 && drill < DRILLS ? drill : 0;
}

static int drill_side(void)
{
    const char *text = getenv("FORK_DRILL_MIRROR");
    return fork_battlebench_drill() && text && atoi(text) ? -1 : 1;
}

static void fewer_men(const unit *w)
{
    const char *text = getenv("FORK_DRILL_MEN");
    int most = text && atoi(text) > 0 ? atoi(text) : MAX_FORMATION_FIGURES, count = 0;
    formation *m = formation_get(w->id);
    for (int i = 0; i < MAX_FORMATION_FIGURES; i++) {
        if (m->figures[i] && ++count > most) {
            figure_delete(figure_get(m->figures[i]));
            m->figures[i] = 0; // else put() sets him on the map again
        }
    }
}

static void to_the_camp(unit *w) // and whoever stands in the way is fought
{
    unit *e = nearest(1, w, 1);
    if (throws(w)) {
        shoot_at(1, w, e);
    } else if (e && apart(w, e) <= 7) {
        attack(w, e);
    } else {
        go_on_field(w, CAMP_U, 0);
    }
}

static void ride_round(unit *w, int u, int v) // past the end of his line, and then at his archers
{
    unit *archers = nearest_of_kind(1, w, FIGURE_FORT_ARCHER);
    archers = archers && archers->kind != FIGURE_FORT_ARCHER ? nearest_of_kind(1, w, FIGURE_FORT_JAVELIN) : archers;
    if (!w->stage) {
        int low = 99, high = -99, x, y, to_u, to_v;
        for (int i = 0; i < field.count[0]; i++) {
            if (stands(&field.units[0][i])) {
                middle(&field.units[0][i], &x, &y);
                to_field(x, y, &to_u, &to_v);
                low = to_v < low ? to_v : low;
                high = to_v > high ? to_v : high;
            }
        }
        w->v = drill_side() > 0 ? high + 9 : low - 9;
        if (w->v > HALF_WIDTH || w->v < -HALF_WIDTH) { // no room there: the other end
            w->v = drill_side() > 0 ? low - 9 : high + 9;
        }
        w->v = calc_bound(w->v, -HALF_WIDTH, HALF_WIDTH);
        w->stage = 1;
    }
    if (w->stage == 1 && abs(v - w->v) <= 2 && u <= 21) {
        w->stage = 2;
    }
    if (w->stage == 2 && archers) {
        int x, y, to_u, to_v;
        middle(archers, &x, &y);
        to_field(x, y, &to_u, &to_v);
        w->stage += u <= to_u + 1;
        if (w->stage == 2) {
            go_on_field(w, to_u, w->v);
            return;
        }
    }
    if (w->stage == 1) {
        go_on_field(w, 20, w->v);
    } else {
        attack(w, archers);
    }
}

static void lead_drill(int drill)
{
    int s = drill_side();
    for (int i = 0; i < field.count[1]; i++) {
        unit *w = &field.units[1][i];
        if (!stands(w) || field.tick < DRILL_BEGINS || (!throws(w) && fighting(w) > alive(w) / 2)) {
            continue;
        }
        int x, y, u, v;
        middle(w, &x, &y);
        to_field(x, y, &u, &v);
        if (field.tick >= DRILL_ASSAULT) {
            to_the_camp(w);
        } else if (drill == DRILL_HORSEMEN && i == HORSEMEN) {
            ride_round(w, u, v);
        } else if (drill == DRILL_AROUND && (i == INFANTRY || i == HORSEMEN)) { // wide round one side, and into the camp from there
            w->stage += !w->stage && v * s <= -14;
            w->stage += w->stage == 1 && u <= 2;
            if (w->stage == 2) {
                to_the_camp(w);
            } else {
                go_on_field(w, w->stage ? 0 : 22, s * (i == INFANTRY ? -17 : -15));
            }
        } else if (drill == DRILL_AROUND) {
            go_on_field(w, 20 + w->behind, w->v);
        } else if (drill == DRILL_SPLIT) { // infantry and javelins far from the others
            int small = i == INFANTRY || i == JAVELINS;
            go_on_field(w, 15 + w->behind, s * (small ? -15 : i == HORSEMEN ? 17 : i == LEGIONARIES ? 12 : 13));
        } else if (drill == DRILL_SHOOT) {
            if (throws(w)) {
                shoot_at(1, w, nearest(1, w, 1));
            } else {
                go_on_field(w, 20, w->v);
            }
        } else if (drill == DRILL_FEINT && !throws(w) && !rides(w)) { // close up to him, and away again before it comes to blows
            unit *e = nearest(1, w, 1);
            w->stage |= e && apart(w, e) <= 7;
            if (w->stage) {
                go_on_field(w, 33, w->v);
            } else {
                attack(w, e);
            }
        }
    }
}

int fork_battlebench_camp(int men[2])
{
    int x, y;
    to_map(CAMP_U, 0, &x, &y);
    men[0] = men[1] = 0;
    for (int side = 0; side < 2; side++) {
        for (int i = 0; i < field.count[side]; i++) {
            const unit *w = &field.units[side][i];
            const formation *m = formation_get(w->id);
            for (int n = 0; stands(w) && n < MAX_FORMATION_FIGURES; n++) {
                const figure *f = figure_get(m->figures[n]);
                men[side] += m->figures[n] && !figure_is_dead(f) && calc_maximum_distance(f->x, f->y, x, y) <= CAMP_REACH;
            }
        }
    }
    if (men[1] < 8 || men[1] <= men[0]) {
        held_since = 0;
    } else if (!held_since) {
        held_since = field.tick;
    }
    return held_since && field.tick - held_since >= CAMP_TICKS;
}

void fork_battlebench_lead_enemy(int battle, int tick)
{
    field.tick = tick;
    no_recruits_and_no_beasts(1);
    for (int i = 1; i < building_count(); i++) { // no fires, no houses falling down
        building_get(i)->fire_risk = building_get(i)->damage_risk = 0;
    }
    for (int i = 0; !field.contact && i < MAX_UNITS * 2; i++) {
        field.contact = i % MAX_UNITS < field.count[i / MAX_UNITS] && fighting(&field.units[i / MAX_UNITS][i % MAX_UNITS]) ? tick : 0;
    }
    if (left(0, 1) && left(1, 1)) {
        if (fork_battlebench_drill()) {
            lead_drill(fork_battlebench_drill());
        } else if (fork_battlemind_on()) {
            lead_as_minded(!BATTLES[battle - 1].yours);
            if (fork_battlemind_both()) {
                lead_as_minded(BATTLES[battle - 1].yours);
            }
        } else {
            lead(!BATTLES[battle - 1].yours);
        }
    }
}

int fork_battlebench_men(int side, int standing)
{
    int gone = 0;
    for (int i = 0; !standing && i < field.count[side]; i++) {
        gone += field.units[side][i].over_the_edge;
    }
    mark_broken();
    return left(side, standing) + gone;
}

void fork_battlebench_on_fled(const figure *f)
{
    for (int i = 0; f->type == FIGURE_ENEMY_CAESAR_LEGIONARY && i < field.count[1]; i++) {
        field.units[1][i].over_the_edge += field.units[1][i].id == (int) f->formation_id;
    }
}

int fork_battlebench_group(int side, int index, fork_battlebench_group_info *info)
{
    if (index >= field.count[side]) {
        return 0;
    }
    const unit *w = &field.units[side][index];
    int x, y;
    mark_broken();
    middle(w, &x, &y);
    info->id = w->id;
    info->kind = w->kind;
    info->men = alive(w);
    info->fighting = fighting(w);
    info->broken = w->out;
    to_field(x, y, &info->u, &info->v);
    return 1;
}

void fork_battlebench_to_field(int x, int y, int *u, int *v)
{
    to_field(x, y, u, v);
}

int fork_battlebench_tile(int u, int v)
{
    int x, y;
    to_map(u, v, &x, &y);
    return map_grid_offset(x, y);
}
