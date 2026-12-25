#include "fork/attack.h"

#include "core/calc.h"
#include "figure/formation.h"
#include "figure/formation_enemy.h"
#include "map/grid.h"
#include "map/routing.h"

#include <string.h>

#define MAX_ORDERS 1000 // formation ids above this can't be ordered; the game uses a few dozen
#define MAX_TILES_ASIDE 4 // how far from the ordered tile a formation may end up for want of room

static struct {
    int active;
    int x;
    int y;
} orders[MAX_ORDERS];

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
}
