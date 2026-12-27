#include "fork/react.h"

#define NEAR 14 // an enemy group this close to a place can be there in two or three days
#define FEW 4 // a group goes back only while at most a fourth of it is hand to hand
#define FIT_AGAIN 50 // as in defence.c

static int distance(int ax, int ay, int bx, int by)
{
    int dx = ax > bx ? ax - bx : bx - ax, dy = ay > by ? ay - by : by - ay;
    return dx > dy ? dx : dy;
}

// what a death costs: formation_update_morale_after_death; at 20 the men's nerve goes
int fork_react_breaking_point(int men)
{
    int share = men > 0 ? 100 / men : 100;
    return 20 + (share < 8 ? 4 : share < 10 ? 6 : share < 14 ? 8 : share < 20 ? 10 : share < 30 ? 12 : 16);
}

static const fork_react_group *find(const fork_react_group *groups, int count, int id)
{
    for (int i = 0; i < count; i++) {
        if (groups[i].id == id && !groups[i].out && groups[i].men > 0) {
            return &groups[i];
        }
    }
    return 0;
}

static int in_line(const fork_react_group *g)
{
    return !g->out && g->men > 0 && !g->throws && g->mode != FORK_REACT_REST && g->mode != FORK_REACT_CHARGE;
}

static int is_free(const fork_react_group *g)
{
    return in_line(g) && !g->fighting && !g->waits && g->mode != FORK_REACT_RELIEVE && g->mode != FORK_REACT_HELPING;
}

// can the others hold the enemy's heavy groups near the line if this one goes?
static int can_go(const fork_react_group *own, int count, const fork_react_group *enemies, int enemy_count, int who)
{
    int ours = 0, theirs = 0;
    for (int i = 0; i < count; i++) {
        ours += i != who && in_line(&own[i]) ? own[i].strength : 0;
    }
    for (int j = 0; j < enemy_count; j++) {
        const fork_react_group *e = &enemies[j];
        int near = 0;
        for (int i = 0; i < count; i++) {
            near |= in_line(&own[i]) && distance(own[i].place_x, own[i].place_y, e->x, e->y) <= NEAR;
        }
        theirs += near && !e->throws && !e->out ? e->strength : 0;
    }
    return ours >= theirs;
}

// the strength of the enemies who are near this group and nearer to it than to any other
static int threat(const fork_react_group *own, int count, const fork_react_group *enemies, int enemy_count, int who)
{
    int sum = 0;
    for (int j = 0; j < enemy_count; j++) {
        const fork_react_group *e = &enemies[j];
        int way = distance(own[who].x, own[who].y, e->x, e->y), closest = way <= NEAR;
        for (int i = 0; i < count; i++) {
            closest &= i == who || own[i].out || own[i].men <= 0 || own[i].mode == FORK_REACT_HELPING ||
                distance(own[i].x, own[i].y, e->x, e->y) >= way;
        }
        sum += closest && !e->out && e->men > 0 && !e->throws ? e->strength : 0;
    }
    return sum;
}

static void choose_help(const fork_react_group *own, int count, const fork_react_group *enemies, int enemy_count, fork_react_answer *answers)
{
    int worst = 0, target = -1, best = -1, best_way = 0;
    for (int i = 0; i < count; i++) {
        const fork_react_group *g = &own[i];
        if (g->out || g->men <= 0 || g->mode == FORK_REACT_CHARGE || g->mode == FORK_REACT_REST) {
            continue;
        }
        int more = threat(own, count, enemies, enemy_count, i) - (g->throws ? 0 : g->strength); // throwers can't hold anybody
        if (more > worst) {
            worst = more;
            target = i;
        }
    }
    for (int i = 0; target >= 0 && i < count; i++) {
        const fork_react_group *g = &own[i];
        int way = distance(g->place_x, g->place_y, own[target].x, own[target].y);
        if (i != target && is_free(g) && answers[i].mode != FORK_REACT_CHARGE && way <= FORK_REACT_BOUND &&
            g->morale > fork_react_breaking_point(g->men) && !threat(own, count, enemies, enemy_count, i)) {
            way += g->rides ? 0 : 100;
            if (best < 0 || way < best_way) {
                best = i;
                best_way = way;
            }
        }
    }
    if (best >= 0) {
        answers[best].mode = FORK_REACT_HELPING;
        answers[best].target = own[target].id;
    }
}

void fork_react_choose(const fork_react_group *own, int count, const fork_react_group *enemies, int enemy_count, int what, fork_react_answer *answers)
{
    int charging = 0, shooter = 0, helping = 0;
    for (int i = 0; i < count; i++) {
        const fork_react_group *g = &own[i];
        answers[i].mode = g->mode;
        answers[i].target = g->target;
        if (g->out || g->men <= 0) {
            answers[i].mode = FORK_REACT_NONE;
            continue;
        }
        const fork_react_group *by = g->shot_by ? find(enemies, enemy_count, g->shot_by) : 0;
        if (g->mode == FORK_REACT_CHARGE) {
            const fork_react_group *e = find(enemies, enemy_count, g->target);
            if (!e || distance(g->place_x, g->place_y, e->x, e->y) > FORK_REACT_BOUND) {
                answers[i].mode = FORK_REACT_RETURN;
            } else {
                charging = 1;
            }
        } else if (g->mode == FORK_REACT_RETURN) {
            if (distance(g->x, g->y, g->place_x, g->place_y) <= 2) {
                answers[i].mode = FORK_REACT_NONE;
            }
        } else if (g->mode == FORK_REACT_REST) {
            if (g->morale >= FIT_AGAIN) {
                answers[i].mode = FORK_REACT_RETURN;
            }
        } else if (g->mode == FORK_REACT_HELPING) {
            const fork_react_group *other = find(own, count, g->target);
            if (!g->fighting && (!other || !threat(own, count, enemies, enemy_count, other - own))) {
                answers[i].mode = FORK_REACT_RETURN;
            } else {
                helping = 1;
            }
        } else if (!g->throws && what & FORK_REACT_SHOT) {
            if (by && g->shields && g->mode == FORK_REACT_NONE) {
                answers[i].mode = FORK_REACT_SHIELD;
            } else if (!by && !g->waits && g->mode == FORK_REACT_SHIELD) {
                answers[i].mode = FORK_REACT_NONE;
            }
        }
        if (by && by->throws && distance(g->x, g->y, by->x, by->y) > 2) {
            shooter = by->id;
        }
    }
    if (what & FORK_REACT_SHOT && shooter && !charging) {
        const fork_react_group *e = find(enemies, enemy_count, shooter);
        int best = -1, best_way = 0;
        for (int i = 0; i < count; i++) {
            const fork_react_group *g = &own[i];
            int way = distance(g->place_x, g->place_y, e->x, e->y);
            if (is_free(g) && way <= FORK_REACT_BOUND && g->morale > fork_react_breaking_point(g->men) && can_go(own, count, enemies, enemy_count, i)) {
                way += g->rides ? 0 : 100; // horsemen first
                if (best < 0 || way < best_way) {
                    best = i;
                    best_way = way;
                }
            }
        }
        if (best >= 0) {
            answers[best].mode = FORK_REACT_CHARGE;
            answers[best].target = shooter;
        }
    }
    if (what & FORK_REACT_HELP && !helping) {
        choose_help(own, count, enemies, enemy_count, answers);
    }
    for (int i = 0; what & FORK_REACT_BREAKING && i < count; i++) {
        const fork_react_group *g = &own[i];
        if (g->out || g->men <= 0 || g->throws || g->mode == FORK_REACT_REST || g->morale > fork_react_breaking_point(g->men) ||
            (!g->fighting && !g->shot_by) || g->fighting * FEW > g->men) { // most of them would not hear it: worse than staying (measured)
            continue;
        }
        answers[i].mode = FORK_REACT_REST;
        int best = -1;
        for (int j = 0; j < count; j++) {
            if (j != i && is_free(&own[j]) && answers[j].mode != FORK_REACT_CHARGE && answers[j].mode != FORK_REACT_REST &&
                own[j].morale > fork_react_breaking_point(own[j].men) && (best < 0 || own[j].strength > own[best].strength)) {
                best = j;
            }
        }
        if (best >= 0) {
            answers[best].mode = FORK_REACT_RELIEVE;
            answers[best].target = g->id;
        }
    }
}
