#include <strings.h>
#include <ctype.h>
#include "fork/plays.h"

#include "fork/controls.h"
#include "fork/duty.h"
#include "fork/holding_play.h"
#include "fork/holding_sim.h"
#include "fork/holding_vanilla.h"
#include "fork/screens.h"
#include "fork/screens_parse.h"

#include "building/building.h"
#include "building/construction.h"
#include "building/properties.h"
#include "building/storage.h"
#include "building/type.h"
#include "city/constants.h"
#include "city/culture.h"
#include "city/finance.h"
#include "city/gods.h"
#include "city/resource.h"
#include "scenario/allowed_building.h"
#include "city/sentiment.h"
#include "city/population.h"
#include "city/emperor.h"
#include "empire/trade_prices.h"
#include "city/data_private.h"
#include "building/menu.h"
#include "map/building.h"
#include "scenario/request.h"
#include "map/water.h"
#include "map/water_supply.h"
#include "building/dock.h"
#include "building/construction_building.h"
#include "city/labor.h"
#include "core/lang.h"
#include "empire/city.h"
#include "game/file.h"
#include "game/resource.h"
#include "figure/figure.h"
#include "figure/type.h"
#include "map/figure.h"
#include "map/grid.h"
#include "map/road_network.h"
#include "map/terrain.h"
#include "map/property.h"

#include "cJSON/cJSON.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define MAX_CANDIDATES 16
#define FIRE_WATCH 30
#define DAMAGE_WATCH 60
#define FIRE_URGENT 70
#define DAMAGE_URGENT 140
#define RESERVE 500 // money a play leaves in the treasury

static void append(char *buf, size_t size, const char *format, ...)
{
    size_t used = strlen(buf);
    if (used + 1 >= size) {
        return;
    }
    va_list args;
    va_start(args, format);
    vsnprintf(buf + used, size - used, format, args);
    va_end(args);
}

static const char *good_name(resource_type r)
{
    const resource_data *d = resource_get_data(r);
    return d && d->text ? (const char *) d->text : "?";
}

static int size_of(building_type t)
{
    return holding_vanilla_size(t);
}

static int needs_workers(building_type t)
{
    return model_get_building(t)->laborers > 0;
}

// ---- Roads: which network a plot's road belongs to, and joining it to the city's ----

static int plot_network(int x, int y, int size)
{
    for (int dy = -1; dy <= size; dy++) {
        for (int dx = -1; dx <= size; dx++) {
            if ((dx >= 0 && dx < size && dy >= 0 && dy < size) ||
                ((dx < 0 || dx >= size) && (dy < 0 || dy >= size))) {
                continue; // the plot itself, and the four corners (a road there touches only diagonally)
            }
            int px = x + dx, py = y + dy;
            if (map_grid_is_inside(px, py, 1) && map_terrain_is(map_grid_offset(px, py), TERRAIN_ROAD)) {
                int net = map_road_network_get(map_grid_offset(px, py));
                if (net) {
                    return net;
                }
            }
        }
    }
    return 0;
}

// The city's network: the one most buildings stand on
static int main_network(void)
{
    map_road_network_update();
    static int count[256];
    memset(count, 0, sizeof(count));
    for (int i = 1; i < building_count(); i++) {
        building *b = building_get(i);
        if (b->state == BUILDING_STATE_IN_USE && b->grid_offset && b == building_main(b)) {
            int net = plot_network(b->x, b->y, b->size ? b->size : 1);
            if (net > 0 && net < 256) {
                count[net]++;
            }
        }
    }
    int best = 0;
    for (int n = 1; n < 256; n++) {
        if (count[n] > count[best]) {
            best = n;
        }
    }
    return best;
}

static int drag_road(int x1, int y1, int x2, int y2)
{
    int before = city_finance_treasury();
    building_construction_set_type(BUILDING_ROAD, 0);
    building_construction_start(x1, y1, map_grid_offset(x1, y1));
    building_construction_update(x2, y2, map_grid_offset(x2, y2));
    building_construction_place();
    building_construction_clear_type();
    map_road_network_update();
    return before - city_finance_treasury();
}

static int ring_used(int x, int y, const int *xs, const int *ys, int n)
{
    for (int i = 0; i < n; i++) {
        if (xs[i] == x && ys[i] == y) {
            return 1;
        }
    }
    return 0;
}

// Joins a plot's road to the city's network: a road from the plot's edge to the nearest tile of that network
static int connect(int x, int y, int size, int main_net, char *report, size_t rsize)
{
    if (!main_net || plot_network(x, y, size) == main_net) {
        return 1;
    }
    int failed = 0;
    for (int r = 1; r <= 25; r++) {
        for (int dy = -r; dy < size + r; dy++) {
            for (int dx = -r; dx < size + r; dx++) {
                if (dx > -r && dx < size + r - 1 && dy > -r && dy < size + r - 1) {
                    continue; // the ring only
                }
                int tx = x + dx, ty = y + dy;
                if (!map_grid_is_inside(tx, ty, 1) || !map_terrain_is(map_grid_offset(tx, ty), TERRAIN_ROAD) ||
                    map_road_network_get(map_grid_offset(tx, ty)) != main_net) {
                    continue;
                }
                int pass_xs[6], pass_ys[6];
                // start tiles: the plot's own ring, nearest to the target first (the first may be blocked)
                int spent = 0, ok = 0, tries = 0, sx = 0, sy = 0;
                for (int pass = 0; pass < 6 && !ok && tries < 6; pass++) {
                    int best = 1 << 20, bx = 0, by = 0;
                    for (int ry = y - 1; ry <= y + size; ry++) {
                        for (int rx = x - 1; rx <= x + size; rx++) {
                            if (rx >= x && rx < x + size && ry >= y && ry < y + size) {
                                continue;
                            }
                            int d = abs(rx - tx) + abs(ry - ty);
                            if (d < best && map_grid_is_inside(rx, ry, 1) &&
                                !ring_used(rx, ry, pass_xs, pass_ys, pass)) {
                                best = d;
                                bx = rx;
                                by = ry;
                            }
                        }
                    }
                    if (best == 1 << 20) {
                        break;
                    }
                    pass_xs[pass] = bx;
                    pass_ys[pass] = by;
                    sx = bx;
                    sy = by;
                    tries++;
                    if (map_terrain_is(map_grid_offset(sx, sy), TERRAIN_ROAD)) {
                        ok = plot_network(x, y, size) == main_net;
                        continue; // already a road here: the drag below would cost nothing
                    }
                    int cost = drag_road(sx, sy, tx, ty);
                    spent += cost;
                    ok = plot_network(x, y, size) == main_net;
                }
                append(report, rsize, "- road from (%d,%d) to the city's roads at (%d,%d): %s (%d Dn).\n", sx, sy, tx, ty,
                    ok ? "joined" : "did not join", spent);
                if (ok || ++failed >= 3) {
                    return ok;
                }
            }
        }
    }
    append(report, rsize, "- no road of the city within 25 tiles of (%d,%d).\n", x, y);
    return 0;
}

// For the build order: a plot whose only fault is a missing road gets one, if a city road is within `reach` tiles
int plays_join_road(int x, int y, int size, int reach, char *report, size_t rsize)
{
    int net = main_network();
    if (!net) {
        return 0;
    }
    int near = 0;
    for (int ty = y - reach; ty < y + size + reach && !near; ty++) {
        for (int tx = x - reach; tx < x + size + reach && !near; tx++) {
            near = map_grid_is_inside(tx, ty, 1) && map_terrain_is(map_grid_offset(tx, ty), TERRAIN_ROAD) &&
                map_road_network_get(map_grid_offset(tx, ty)) == net;
        }
    }
    return near && connect(x, y, size, net, report, rsize);
}

// ---- Sites: the nearest plot the game accepts, on the city's roads if possible ----

// ---- Plots a building cannot be joined to the city's roads from: remembered for the run ----
#define BAD_PLOTS 64
#define JOIN_REACH 8
static struct { int x, y, s; } bad_plots[BAD_PLOTS];
static int bad_count;

static int plot_is_bad(int x, int y, int s)
{
    for (int i = 0; i < bad_count; i++) {
        if (x < bad_plots[i].x + bad_plots[i].s && bad_plots[i].x < x + s &&
            y < bad_plots[i].y + bad_plots[i].s && bad_plots[i].y < y + s) {
            return 1;
        }
    }
    return 0;
}

static void mark_bad(int x, int y, int s)
{
    if (bad_count < BAD_PLOTS && !plot_is_bad(x, y, s)) {
        bad_plots[bad_count].x = x;
        bad_plots[bad_count].y = y;
        bad_plots[bad_count].s = s;
        bad_count++;
    }
}

// A road of the city's network within a short road's length of the plot's edge
static int near_main_road(int x, int y, int s, int main_net)
{
    for (int ty = y - JOIN_REACH; ty < y + s + JOIN_REACH; ty++) {
        for (int tx = x - JOIN_REACH; tx < x + s + JOIN_REACH; tx++) {
            if (map_grid_is_inside(tx, ty, 1) && map_terrain_is(map_grid_offset(tx, ty), TERRAIN_ROAD) &&
                map_road_network_get(map_grid_offset(tx, ty)) == main_net) {
                return 1;
            }
        }
    }
    return 0;
}

// Up to three plots near the target that fit and already have a road of the city beside them
static void list_road_plots(building_type t, int cx, int cy, int radius, int main_net, char *report, size_t rsize)
{
    int s = size_of(t), n = 0;
    for (int r = 0; r <= radius && n < 3; r++) {
        for (int dy = -r; dy <= r && n < 3; dy++) {
            for (int dx = -r; dx <= r && n < 3; dx++) {
                int x = cx + dx, y = cy + dy;
                if ((abs(dx) != r && abs(dy) != r) || !map_grid_is_inside(x, y, s) || plot_is_bad(x, y, s) ||
                    holding_vanilla_why_not_clear(x, y, s) || !holding_vanilla_fits(t, x, y, s) ||
                    plot_network(x, y, s) != main_net) {
                    continue;
                }
                append(report, rsize, n ? ", (%d,%d)" : "  plots that qualify: (%d,%d)", x, y);
                n++;
            }
        }
    }
    if (n) {
        append(report, rsize, ".\n");
    }
}

// For a build step with "reach": the walkers of a service must reach this house by road (duty.c)
static struct { int on, x, y, refused; } must_reach;

// A plot whose road is still to be laid is judged from the road it will be joined to: the nearest, as connect() has it
static int joined_plot_reaches(int x, int y, int s, int main_net)
{
    for (int r = 1; r <= JOIN_REACH; r++) {
        for (int ty = y - r; ty < y + s + r; ty++) {
            for (int tx = x - r; tx < x + s + r; tx++) {
                if (map_grid_is_inside(tx, ty, 1) && map_terrain_is(map_grid_offset(tx, ty), TERRAIN_ROAD) &&
                    map_road_network_get(map_grid_offset(tx, ty)) == main_net) {
                    int steps = duty_steps_to(tx, ty);
                    return steps >= 0 && steps + r <= DUTY_STEPS;
                }
            }
        }
    }
    return 0;
}

static int find_site(building_type t, int cx, int cy, int radius, int main_net, int *ox, int *oy)
{
    int size = size_of(t), fallback = 0, fx = 0, fy = 0;
    for (int r = 0; r <= radius; r++) {
        for (int dy = -r; dy <= r; dy++) {
            for (int dx = -r; dx <= r; dx++) {
                if (abs(dx) != r && abs(dy) != r) {
                    continue;
                }
                int x = cx + dx, y = cy + dy;
                if (!map_grid_is_inside(x, y, size) || holding_vanilla_why_not_clear(x, y, size) ||
                    !holding_vanilla_fits(t, x, y, size)) {
                    continue;
                }
                if (needs_workers(t) && main_net &&
                    (plot_is_bad(x, y, size) || (plot_network(x, y, size) != main_net && !near_main_road(x, y, size, main_net)))) {
                    continue;
                }
                if (must_reach.on && !duty_plot_reaches(x, y, size) && (plot_network(x, y, size) == main_net ||
                    !joined_plot_reaches(x, y, size, main_net))) {
                    must_reach.refused++;
                    continue;
                }
                if (!needs_workers(t) || plot_network(x, y, size) == main_net) {
                    *ox = x;
                    *oy = y;
                    return 1;
                }
                if (!fallback) {
                    fallback = 1;
                    fx = x;
                    fy = y;
                }
            }
        }
    }
    if (fallback) {
        *ox = fx;
        *oy = fy;
        return 2; // fits, but its road must be joined to the city's
    }
    return 0;
}

// Walkers wander along the city's roads from their building: a plot within this many tiles of the target is in reach
#define REACH 20

// Why no plot: the commonest cause among the plots within the radius, in the player's words
static void explain_no_plot(building_type t, int cx, int cy, int radius, char *report, size_t size)
{
    int s = size_of(t), counts[9] = {0};
    static const char *names[9] = {"houses and other buildings stand there", "roads run there", "water", "rock",
        "trees (clear them first)", "the land is not clear (gardens, rubble)", "the game does not allow it on this land",
        "the plots that fit have no road of the city beside them",
        "no clear land for the fort's 4x4 training ground beside it"};
    for (int dy = -radius; dy <= radius; dy++) {
        for (int dx = -radius; dx <= radius; dx++) {
            int x = cx + dx, y = cy + dy;
            if (!map_grid_is_inside(x, y, s)) {
                continue;
            }
            const char *why = holding_vanilla_why_not_clear(x, y, s);
            int k = !why ? (holding_vanilla_fits(t, x, y, s) ? 7 : building_is_fort(t) ? 8 : 6) : strstr(why, "building") ? 0 :
                strstr(why, "road") ? 1 : strstr(why, "water") ? 2 : strstr(why, "rock") ? 3 :
                strstr(why, "trees") ? 4 : 5;
            counts[k]++;
        }
    }
    int best = 0;
    for (int k = 1; k < 9; k++) {
        best = counts[k] > counts[best] ? k : best;
    }
    append(report, size, "  why: mostly %s (%d of the plots tried)", names[best], counts[best]);
    controls_suggest(t, cx, cy, report, size);
    append(report, size, ".\n");
}

// Land a player may clear for a building: trees, shrubs, rubble, gardens and plazas; never houses or buildings
static int clearable_tile(int x, int y, int *cost)
{
    if (!map_grid_is_inside(x, y, 1)) {
        return 0;
    }
    int o = map_grid_offset(x, y);
    if (map_terrain_is(o, TERRAIN_BUILDING | TERRAIN_WATER | TERRAIN_ROCK | TERRAIN_AQUEDUCT)) {
        return 0;
    }
    if (map_terrain_is(o, TERRAIN_ROAD)) {
        if (!map_property_is_plaza_earthquake_or_overgrown_garden(o) || map_building_at(o)) {
            return 0; // a plain road stays
        }
        *cost += 2;
        return 1;
    }
    if (map_terrain_is(o, TERRAIN_TREE | TERRAIN_SHRUB | TERRAIN_RUBBLE | TERRAIN_GARDEN)) {
        *cost += 2;
        return 1;
    }
    return map_terrain_is(o, TERRAIN_NOT_CLEAR) ? 0 : 1;
}

static void clear_rect(int x, int y, int s)
{
    building_construction_set_type(BUILDING_CLEAR_LAND, 0);
    building_construction_start(x, y, map_grid_offset(x, y));
    building_construction_update(x + s - 1, y + s - 1, map_grid_offset(x + s - 1, y + s - 1));
    building_construction_place();
    building_construction_clear_type();
}

// The cheapest plot near the target that fits after clearing only trees, rubble, gardens or plazas; clears it, builds
static int clear_for(building_type t, int cx, int cy, int radius, int max_cost, int main_net, char *report, size_t size)
{
    int s = size_of(t), best = 1 << 30, bx = 0, by = 0, bcost = 0, no_road = 0;
    for (int dy = -radius; dy <= radius; dy++) {
        for (int dx = -radius; dx <= radius; dx++) {
            int x = cx + dx, y = cy + dy, cost = 0, ok = map_grid_is_inside(x, y, s);
            for (int j = 0; ok && j < s; j++) {
                for (int i = 0; ok && i < s; i++) {
                    ok = clearable_tile(x + i, y + j, &cost);
                }
            }
            if (!ok || cost > max_cost || (building_is_fort(t) && !holding_vanilla_land_suits(t, x, y))) {
                continue;
            }
            if (needs_workers(t) && main_net &&
                (plot_is_bad(x, y, s) || (plot_network(x, y, s) != main_net && !near_main_road(x, y, s, main_net)))) {
                no_road++; // no road of the city beside it or a short road away: nobody could work there
                continue;
            }
            int score = cost * 4 + abs(dx) + abs(dy) + (needs_workers(t) && plot_network(x, y, s) != main_net ? 30 : 0);
            if (score < best) {
                best = score;
                bx = x;
                by = y;
                bcost = cost;
            }
        }
    }
    const char *name = (const char *) lang_get_building_type_string(t);
    if (best == 1 << 30) {
        append(report, size, "- clear_for %s: refused: no plot within %d tiles of (%d,%d) is free or holds only trees, "
            "rubble, gardens or plazas for under %d Dn (houses and buildings are never cleared).\n", name, radius, cx, cy,
            max_cost);
        if (no_road) {
            append(report, size, "  Nothing cleared: no plot with a road to the city within %d tiles (%d clearable plots "
                "have none); lay a road first, or use replace_houses/another site.\n", radius, no_road);
            list_road_plots(t, cx, cy, radius, main_net, report, size);
        }
        explain_no_plot(t, cx, cy, radius, report, size);
        return 0;
    }
    if (needs_workers(t) && main_net && plot_network(bx, by, s) != main_net && !connect(bx, by, s, main_net, report, size)) {
        mark_bad(bx, by, s);
        append(report, size, "- clear_for %s at (%d,%d): no road joins it to the city; nothing cleared, plot skipped from now on.\n",
            name, bx, by);
        list_road_plots(t, cx, cy, radius, main_net, report, size);
        return 0;
    }
    int gardens = 0, plazas = 0;
    for (int j = 0; j < s; j++) {
        for (int i = 0; i < s; i++) {
            int o = map_grid_offset(bx + i, by + j);
            if (map_terrain_is(o, TERRAIN_GARDEN)) {
                gardens++;
            } else if (map_terrain_is(o, TERRAIN_ROAD)) {
                plazas++;
            }
        }
    }
    if (bcost) {
        clear_rect(bx, by, s);
    }
    int ok = 0;
    if (holding_vanilla_why_not_clear(bx, by, s)) {
        mark_bad(bx, by, s);
        append(report, size, "- clear_for %s at (%d,%d): clearing left '%s'; not built.\n", name, bx, by,
            holding_vanilla_why_not_clear(bx, by, s));
    } else {
        append(report, size, "- cleared the plot (about %d Dn) for %s at (%d,%d), %d tiles from (%d,%d)", bcost, name, bx, by,
            abs(bx - cx) + abs(by - cy), cx, cy);
        if (gardens || plazas) {
            append(report, size, "; removed %d garden and %d plaza tiles (the houses around lose their desirability)",
                gardens, plazas);
        }
        append(report, size, ".\n");
        ok = 1;
        if (needs_workers(t) && plot_network(bx, by, s) != main_net) {
            ok = connect(bx, by, s, main_net, report, size);
            if (!ok) {
                mark_bad(bx, by, s);
            }
        }
        ok = ok && controls_build_type(t, bx, by, report, size);
        if (ok && needs_workers(t)) {
            connect(bx, by, s, main_net, report, size);
        }
    }
    return ok;
}

// An aqueduct from the nearest reservoir towards the target; says whether it ends up joined to a reservoir
static void aqueduct_line(int tx, int ty, char *report, size_t size)
{
    building *res = 0;
    int best = 1 << 30;
    for (building *b = building_first_of_type(BUILDING_RESERVOIR); b; b = b->next_of_type) {
        int d = abs(b->x - tx) + abs(b->y - ty);
        if (b->state == BUILDING_STATE_IN_USE && d < best) {
            best = d;
            res = b;
        }
    }
    if (!res) {
        append(report, size, "- aqueduct: refused: the city has no reservoir to start from.\n");
        return;
    }
    // start beside the reservoir, on the side nearest the target
    int sx = res->x, sy = res->y, bd = 1 << 30;
    for (int dy = -1; dy <= 3; dy++) {
        for (int dx = -1; dx <= 3; dx++) {
            int x = res->x + dx, y = res->y + dy;
            if ((dx >= 0 && dx <= 2 && dy >= 0 && dy <= 2) || !map_grid_is_inside(x, y, 1) ||
                map_terrain_is(map_grid_offset(x, y), TERRAIN_BUILDING | TERRAIN_WATER | TERRAIN_ROCK)) {
                continue;
            }
            int d = abs(x - tx) + abs(y - ty);
            if (d < bd) {
                bd = d;
                sx = x;
                sy = y;
            }
        }
    }
    int before = city_finance_treasury();
    building_construction_set_type(BUILDING_AQUEDUCT, 0);
    building_construction_start(sx, sy, map_grid_offset(sx, sy));
    building_construction_update(tx, ty, map_grid_offset(tx, ty));
    building_construction_place();
    building_construction_clear_type();
    int cost = before - city_finance_treasury();
    int start = map_terrain_is(map_grid_offset(sx, sy), TERRAIN_AQUEDUCT);
    int end = map_terrain_is(map_grid_offset(tx, ty), TERRAIN_AQUEDUCT);
    if (!cost && !end) {
        append(report, size, "- aqueduct from the reservoir at (%d,%d) to (%d,%d): refused: the game laid nothing "
            "(water, rock, buildings or houses in the way, or not enough money).\n", res->x, res->y, tx, ty);
        return;
    }
    append(report, size, "- aqueduct from the reservoir at (%d,%d) to (%d,%d): %s, %d Dn; %s.\n", res->x, res->y, tx, ty,
        start && end ? "joined, laid end to end" : start ? "laid from the reservoir but stops short of the target" :
        "laid, but does not touch the reservoir", cost, end ? "the target tile has water" : "the target tile has no aqueduct");
}

// Drags the draggable reservoir tool from one tile to another and returns its price, leaving the city as it was
static int reservoir_drag_cost(int sx, int sy, int ex, int ey)
{
    int cost = 0;
    building_construction_set_type(BUILDING_DRAGGABLE_RESERVOIR, 0);
    building_construction_start(sx, sy, map_grid_offset(sx, sy));
    if (building_construction_in_progress()) {
        building_construction_update(ex, ey, map_grid_offset(ex, ey));
        cost = building_construction_cost();
        building_construction_cancel();
    }
    building_construction_clear_type();
    return cost;
}

#define MAX_SOURCES 64

// Water for the 3x3 reservoir whose corner is (x,y), built if it is not there: the game's own draggable reservoir tool
// lays it and its aqueduct in one go, from the reservoir with water that makes it cheapest (dearer ones if that fails)
static void reservoir_line(int x, int y, char *report, size_t size)
{
    if (!map_grid_is_inside(x, y, 3)) {
        append(report, size, "- aqueduct to the reservoir at (%d,%d): refused: off the map.\n", x, y);
        return;
    }
    map_water_supply_update_reservoir_fountain();
    int standing = map_building_is_reservoir(x, y);
    if (standing && building_get(map_building_at(map_grid_offset(x, y)))->has_water_access) {
        append(report, size, "- aqueduct to the reservoir at (%d,%d): it has water already, 0 Dn.\n", x, y);
        return;
    }
    building *source[MAX_SOURCES];
    int cost[MAX_SOURCES], n = 0, wet = 0;
    for (building *b = building_first_of_type(BUILDING_RESERVOIR); b && n < MAX_SOURCES; b = b->next_of_type) {
        if (b->state != BUILDING_STATE_IN_USE || !b->has_water_access) {
            continue;
        }
        wet++;
        int c = reservoir_drag_cost(b->x + 1, b->y + 1, x + 1, y + 1); // the tool works in reservoir centres
        if (c <= 0) {
            continue;
        }
        int i = n++;
        for (; i > 0 && cost[i - 1] > c; i--) {
            cost[i] = cost[i - 1];
            source[i] = source[i - 1];
        }
        cost[i] = c;
        source[i] = b;
    }
    for (int i = 0; i < n; i++) {
        int before = city_finance_treasury();
        if (cost[i] > before) {
            append(report, size, "- aqueduct to the reservoir at (%d,%d): refused: not enough money (%d Dn, %d in the "
                "treasury).\n", x, y, cost[i], before);
            return;
        }
        int sx = source[i]->x, sy = source[i]->y;
        building_construction_set_type(BUILDING_DRAGGABLE_RESERVOIR, 0);
        building_construction_start(sx + 1, sy + 1, map_grid_offset(sx + 1, sy + 1));
        building_construction_update(x + 1, y + 1, map_grid_offset(x + 1, y + 1));
        building_construction_place();
        building_construction_clear_type();
        int spent = before - city_finance_treasury();
        if (!spent) {
            continue; // the game laid nothing from here
        }
        map_water_supply_update_reservoir_fountain();
        int joined = map_building_is_reservoir(x, y) &&
            building_get(map_building_at(map_grid_offset(x, y)))->has_water_access;
        append(report, size, "- aqueduct to the reservoir at (%d,%d) from the one at (%d,%d): %s, %d Dn.\n", x, y, sx, sy,
            joined ? "joined, it has water" : "laid, but it did not join", spent);
        return;
    }
    append(report, size, wet ? "- aqueduct to the reservoir at (%d,%d): refused: the game finds no way from any of the "
        "%d reservoirs with water.\n" : "- aqueduct to the reservoir at (%d,%d): refused: the city has no reservoir with "
        "water to start from.\n", x, y, wet);
}

static int place(building_type t, int cx, int cy, int radius, int main_net, char *report, size_t size)
{
    int x, y;
    must_reach.refused = 0;
    must_reach.on = must_reach.on && duty_aim(must_reach.x, must_reach.y); // again: the last one may have laid a road
    int found = find_site(t, cx, cy, radius, main_net, &x, &y);
    if (!found && must_reach.refused) {
        return 0; // the build step says why
    }
    must_reach.refused = 0;
    if (!found) {
        append(report, size, "- no plot for %s within %d tiles of (%d,%d).\n",
            (const char *) lang_get_building_type_string(t), radius, cx, cy);
        explain_no_plot(t, cx, cy, radius, report, size);
        if (needs_workers(t) && main_net) {
            append(report, size, "  no plot with a road to the city within %d tiles of (%d,%d).\n", radius, cx, cy);
            list_road_plots(t, cx, cy, radius, main_net, report, size);
        }
        return 0;
    }
    if (found == 2 && needs_workers(t) && !connect(x, y, size_of(t), main_net, report, size)) {
        mark_bad(x, y, size_of(t));
        return 0; // a road first, so someone can work there
    }
    if (!controls_build_type(t, x, y, report, size)) {
        return 0;
    }
    if (needs_workers(t)) {
        connect(x, y, size_of(t), main_net, report, size);
    }
    return 1;
}

// ---- The plays ----

static building *first_in_use(building_type t)
{
    for (building *b = building_first_of_type(t); b; b = b->next_of_type) {
        if (b->state == BUILDING_STATE_IN_USE || b->state == BUILDING_STATE_CREATED) {
            return b;
        }
    }
    return 0;
}

static void set_accepts(building *w, resource_type r)
{
    building_storage data = *building_storage_get(w->storage_id);
    if (data.resource_state[r].state == BUILDING_STORAGE_STATE_NOT_ACCEPTING) {
        data.resource_state[r].state = BUILDING_STORAGE_STATE_ACCEPTING;
        building_storage_set_data(w->storage_id, data);
    }
}

static int market_has(resource_type r)
{
    for (building *m = building_first_of_type(BUILDING_MARKET); m; m = m->next_of_type) {
        if (m->state == BUILDING_STATE_IN_USE && m->resources[r] > 0) {
            return 1;
        }
    }
    return 0;
}

// Industry for a good, end to end: workshop by a warehouse on the city's roads, the raw material (made here or
// imported), every part joined to the city's roads, warehouses on that network taking both, no export of what the
// houses need. Idempotent: each quarter it adds only what is missing.
static int count_built(building_type type)
{
    int n = 0;
    for (building *b = building_first_of_type(type); b; b = b->next_of_type) {
        n += b->state == BUILDING_STATE_IN_USE || b->state == BUILDING_STATE_CREATED;
    }
    return n;
}

// Industry: the whole chain for a good the houses wait for; once the markets stock it and many still wait, a
// further workshop and raw-material producer (up to three of each)
static int exporting_play;

static void industry(resource_type good, int waiting, char *report, size_t size)
{
    resource_supply_chain chain[2];
    if (!resource_get_supply_chain_for_good(chain, good)) {
        append(report, size, "- %s has no supply chain.\n", good_name(good));
        return;
    }
    resource_type raw = chain[0].raw_material;
    building_type workshop = resource_get_data(good)->industry;
    building_type producer = resource_get_data(raw)->industry;
    int main_net = main_network();
    building *anchor = 0;
    for (building *w = building_first_of_type(BUILDING_WAREHOUSE); w; w = w->next_of_type) {
        if (w->state == BUILDING_STATE_IN_USE && (!anchor || plot_network(w->x, w->y, 3) == main_net)) {
            anchor = w;
        }
    }
    if (!anchor) {
        building *h = first_in_use(BUILDING_MARKET);
        if (h && place(BUILDING_WAREHOUSE, h->x, h->y, 12, main_net, report, size)) {
            anchor = first_in_use(BUILDING_WAREHOUSE);
        }
    }
    int ax = anchor ? anchor->x : 0, ay = anchor ? anchor->y : 0;
    int want = 1;
    if (first_in_use(workshop) && market_has(good)) {
        want = waiting >= 1200 ? 3 : waiting >= 500 ? 2 : 1;
    }
    if (count_built(workshop) < want && city_finance_treasury() > RESERVE) {
        place(workshop, ax, ay, 15, main_net, report, size);
    }
    if (count_built(producer) < want && empire_can_produce_resource(raw) && city_finance_treasury() > RESERVE) {
        place(producer, ax, ay, 45, main_net, report, size);
    } else if (!first_in_use(producer) && empire_can_import_resource(raw) &&
        !(city_resource_trade_status(raw) & TRADE_STATUS_IMPORT)) {
        city_resource_cycle_trade_status(raw, TRADE_STATUS_IMPORT);
        append(report, size, "- %s set to import (the land has none).\n", good_name(raw));
    }
    building_type parts[2] = { workshop, producer };
    for (int k = 0; k < 2; k++) {
        for (building *b = building_first_of_type(parts[k]); b; b = b->next_of_type) {
            if (b->state == BUILDING_STATE_IN_USE && plot_network(b->x, b->y, b->size ? b->size : 1) != main_net) {
                connect(b->x, b->y, b->size ? b->size : 1, main_net, report, size);
            }
        }
    }
    for (building *w = building_first_of_type(BUILDING_WAREHOUSE); w; w = w->next_of_type) {
        if (w->state == BUILDING_STATE_IN_USE && plot_network(w->x, w->y, 3) == main_net) {
            set_accepts(w, raw);
            set_accepts(w, good);
        }
    }
    if (!exporting_play && (city_resource_trade_status(good) & TRADE_STATUS_EXPORT) &&
        city_resource_export_over(good) < 16) {
        city_resource_cycle_trade_status(good, TRADE_STATUS_EXPORT);
        append(report, size, "- %s no longer exported: the houses need it.\n", good_name(good));
    }
    append(report, size, "- %s chain: workshop %s, %s %s, markets %s.\n", good_name(good),
        first_in_use(workshop) ? "stands" : "missing", good_name(raw), first_in_use(producer) ? "made here" :
        city_resource_trade_status(raw) & TRADE_STATUS_IMPORT ? "imported" : "missing",
        market_has(good) ? "stock it" : "do not have it yet");
}

static int lowest_god(void)
{
    int best = 0;
    for (int g = 1; g < 5; g++) {
        if (city_culture_coverage_religion(g) < city_culture_coverage_religion(best)) {
            best = g;
        }
    }
    return best;
}

// Lift a group of houses: the building their info panel asks for, on the city's roads as close to them as it fits
static void lift(int reason, char *report, size_t size)
{
    screens_house_need needs[40];
    int n = screens_house_needs(needs, 40);
    const screens_house_need *g = 0;
    for (int i = 0; i < n && !g; i++) {
        g = needs[i].reason == reason ? &needs[i] : 0;
    }
    if (!g || !g->fix_type) {
        append(report, size, "- no group of houses with that need, or no building fixes it.\n");
        return;
    }
    int main_net = main_network();
    building_type t = (building_type) g->fix_type;
    if (t == BUILDING_GARDENS) { // gardens on clear tiles among the houses
        int placed = 0;
        for (int r = 1; r <= 4 && placed < 6; r++) {
            for (int dy = -r; dy <= r && placed < 6; dy++) {
                for (int dx = -r; dx <= r && placed < 6; dx++) {
                    int x = g->cx + dx, y = g->cy + dy;
                    if ((abs(dx) == r || abs(dy) == r) && map_grid_is_inside(x, y, 1) &&
                        !holding_vanilla_why_not_clear(x, y, 1) && city_finance_treasury() > RESERVE) {
                        building_construction_set_type(BUILDING_GARDENS, 0);
                        building_construction_start(x, y, map_grid_offset(x, y));
                        building_construction_update(x, y, map_grid_offset(x, y));
                        building_construction_place();
                        building_construction_clear_type();
                        placed++;
                    }
                }
            }
        }
        append(report, size, "- gardens on %d tiles around (%d,%d).\n", placed, g->cx, g->cy);
        return;
    }
    if (t == BUILDING_SMALL_TEMPLE_CERES) {
        t = (building_type) (BUILDING_SMALL_TEMPLE_CERES + lowest_god());
    }
    if (t == BUILDING_FOUNTAIN && !map_terrain_is(map_grid_offset(g->cx, g->cy), TERRAIN_RESERVOIR_RANGE)) {
        t = BUILDING_WELL;
    }
    if (!place(t, g->cx, g->cy, 8, main_net, report, size) && t != BUILDING_WELL && t != BUILDING_FOUNTAIN) {
        place(t, g->cx, g->cy, REACH, main_net, report, size); // the walkers' reach, not a fixed 8 tiles
    }
    if (t == BUILDING_THEATER && !first_in_use(BUILDING_ACTOR_COLONY)) {
        place(BUILDING_ACTOR_COLONY, g->cx, g->cy, 15, main_net, report, size);
    }
}

// Safety sweep: a prefecture or an engineers' post on the city's roads beside the worst risks, unless one is near
static void safety(char *report, size_t size)
{
    int main_net = main_network();
    for (int kind = 0; kind < 2; kind++) {
        building_type guard = kind ? BUILDING_ENGINEERS_POST : BUILDING_PREFECTURE;
        int placed = 0;
        for (int round = 0; round < 3 && placed < 2; round++) {
            building *worst = 0;
            int worst_risk = kind ? DAMAGE_WATCH - 1 : FIRE_WATCH - 1;
            for (int i = 1; i < building_count(); i++) {
                building *b = building_get(i);
                int risk = kind ? b->damage_risk : b->fire_risk;
                if (b->state != BUILDING_STATE_IN_USE || risk <= worst_risk) {
                    continue;
                }
                int guarded = 0;
                for (building *p = building_first_of_type(guard); p && !guarded; p = p->next_of_type) {
                    guarded = (p->state == BUILDING_STATE_IN_USE || p->state == BUILDING_STATE_CREATED) &&
                        abs(p->x - b->x) + abs(p->y - b->y) <= 6;
                }
                if (!guarded) {
                    worst = b;
                    worst_risk = risk;
                }
            }
            if (!worst || city_finance_treasury() < RESERVE) {
                break;
            }
            placed += place(guard, worst->x, worst->y, 6, main_net, report, size);
        }
    }
}

// Food: farms of a food the land allows (the kind with the fewest farms, for variety) near a granary on the city's
// roads, the granary taking it; or, if the land has no meadow for it, an import
static void food(char *report, size_t size)
{
    int main_net = main_network();
    building *granary = 0;
    for (building *g = building_first_of_type(BUILDING_GRANARY); g; g = g->next_of_type) {
        if (g->state == BUILDING_STATE_IN_USE && (!granary || plot_network(g->x, g->y, 3) == main_net)) {
            granary = g;
        }
    }
    if (!granary) {
        building *m = first_in_use(BUILDING_MARKET);
        if (m) {
            place(BUILDING_GRANARY, m->x, m->y, 12, main_net, report, size);
            granary = first_in_use(BUILDING_GRANARY);
        }
    }
    int gx = granary ? granary->x : 0, gy = granary ? granary->y : 0;
    // the kinds the land may allow, fewest farms first; the first that finds a meadow gets two farms
    resource_type kinds[RESOURCE_MAX_FOOD];
    int counts[RESOURCE_MAX_FOOD], nk = 0;
    for (resource_type r = RESOURCE_MIN_FOOD; r < RESOURCE_MAX_FOOD; r++) {
        building_type farm = resource_get_data(r)->industry;
        if (!farm || !empire_can_produce_resource(r) || !scenario_allowed_building(farm)) {
            continue;
        }
        int n = 0;
        for (building *b = building_first_of_type(farm); b; b = b->next_of_type) {
            n += b->state == BUILDING_STATE_IN_USE || b->state == BUILDING_STATE_CREATED;
        }
        int at = nk++;
        while (at > 0 && counts[at - 1] > n) {
            kinds[at] = kinds[at - 1];
            counts[at] = counts[at - 1];
            at--;
        }
        kinds[at] = r;
        counts[at] = n;
    }
    resource_type best = RESOURCE_NONE;
    int built = 0;
    for (int i = 0; i < nk && !built; i++) {
        for (int k = 0; k < 2 && city_finance_treasury() > RESERVE; k++) {
            int ok = place(resource_get_data(kinds[i])->industry, gx, gy, 60, main_net, report, size);
            built += ok;
            if (!ok) {
                break;
            }
        }
        if (built) {
            best = kinds[i];
        }
    }
    if (!built) {
        for (resource_type r = RESOURCE_MIN_FOOD; r < RESOURCE_MAX_FOOD; r++) {
            if (empire_can_import_resource(r) && !(city_resource_trade_status(r) & TRADE_STATUS_IMPORT)) {
                city_resource_cycle_trade_status(r, TRADE_STATUS_IMPORT);
                append(report, size, "- %s set to import (no farm land near the granary).\n", good_name(r));
                break;
            }
        }
    }
    for (building *g = building_first_of_type(BUILDING_GRANARY); g; g = g->next_of_type) {
        if (g->state == BUILDING_STATE_IN_USE && best != RESOURCE_NONE) {
            set_accepts(g, best);
        }
    }
}

// Money: the player's own levers, cheapest first: the governor's salary (it leaves the treasury), wages above Rome's,
// then a point of tax while the people can bear it (not above 10%)
static void money(char *report, size_t size)
{
    int did = 0;
    if (city_emperor_salary_rank() > 0) {
        int before = city_emperor_salary_amount();
        city_emperor_set_salary_rank(0);
        city_finance_update_salary();
        append(report, size, "- salary cut from %d to %d Dn a year: it is paid out of the treasury.\n", before,
            city_emperor_salary_amount());
        did = 1;
    }
    if (city_labor_wages() > city_labor_wages_rome()) {
        int w = city_labor_wages();
        city_labor_change_wages(city_labor_wages_rome() - w);
        append(report, size, "- wages lowered from %d to Rome's %d.\n", w, city_labor_wages());
        did = 1;
    }
    for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        if (!resource_is_food(r) && (city_resource_trade_status(r) & TRADE_STATUS_IMPORT)) {
            city_resource_cycle_trade_status(r, TRADE_STATUS_IMPORT);
            if (!(city_resource_trade_status(r) & TRADE_STATUS_IMPORT)) {
                append(report, size, "- %s no longer imported: the treasury cannot pay for it.\n", good_name(r));
                did = 1;
            }
        }
    }
    int tax = city_finance_tax_percentage();
    if (tax < 10 && city_sentiment() >= 40) {
        city_finance_set_tax_percentage(tax + 1);
        append(report, size, "- tax raised to %d%% (mood %d, %d%% of people taxed).\n", tax + 1, city_sentiment(),
            city_finance_percentage_taxed_people());
        did = 1;
    }
    if (tax > 5 && city_sentiment() < 40) { // people are unhappy: taxes are being stolen, not paid (theft guardrail)
        city_finance_set_tax_percentage(tax - 1);
        append(report, size, "- mood is %d: tax lowered to %d%%.\n", city_sentiment(), tax - 1);
        did = 1;
    }
    if (!did) {
        append(report, size, "- money is short: tax stays at %d%% (mood %d), %d%% of people taxed, wages %d (Rome %d).\n",
            tax, city_sentiment(), city_finance_percentage_taxed_people(), city_labor_wages(), city_labor_wages_rome());
    }
}

// Trade: export what piles up in the warehouses and a route buys; import what the houses lack and a route sells
static void trade(char *report, size_t size)
{
    for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        int stock = city_resource_count_warehouses_amount(r);
        int status = city_resource_trade_status(r);
        int houses_use = r == RESOURCE_POTTERY || r == RESOURCE_FURNITURE || r == RESOURCE_OIL || r == RESOURCE_WINE;
        if (empire_can_export_resource(r) && !(status & TRADE_STATUS_EXPORT) && stock >= 12 && !houses_use &&
            !resource_is_food(r)) {
            city_resource_cycle_trade_status(r, TRADE_STATUS_EXPORT);
            city_resource_change_export_over(r, 8 - city_resource_export_over(r));
            append(report, size, "- %s exported above 8 (%d in the warehouses).\n", good_name(r), stock);
        }
    }
}

// Import: house goods a route sells that the city does not make (they cost money every time a trader brings them)
static int import_wanted(resource_type r)
{
    int houses_use = r == RESOURCE_POTTERY || r == RESOURCE_FURNITURE || r == RESOURCE_OIL || r == RESOURCE_WINE;
    return houses_use && empire_can_import_resource(r) && !(city_resource_trade_status(r) & TRADE_STATUS_IMPORT) &&
        !first_in_use(resource_get_data(r)->industry);
}

static void import_goods(char *report, size_t size)
{
    for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        if (import_wanted(r) && city_finance_treasury() > 2 * city_finance_estimated_wages() + 1000) {
            city_resource_cycle_trade_status(r, TRADE_STATUS_IMPORT);
            append(report, size, "- %s set to import (about %d Dn a load): the houses use it and the city does not "
                "make it.\n", good_name(r), trade_price_buy(r, 0));
        }
    }
}

// Income, part 1: a forum where most untaxed people live (the tax collector only takes from houses he passes)
static int untaxed_spot(int *ox, int *oy)
{
    int best = 0;
    for (int i = 1; i < building_count(); i++) {
        building *b = building_get(i);
        if (b->state != BUILDING_STATE_IN_USE || !b->house_size || !b->house_population || b->house_tax_coverage) {
            continue;
        }
        int people = 0;
        for (int j = 1; j < building_count(); j++) {
            building *o = building_get(j);
            if (o->state == BUILDING_STATE_IN_USE && o->house_size && !o->house_tax_coverage &&
                abs(o->x - b->x) <= 10 && abs(o->y - b->y) <= 10) {
                people += o->house_population;
            }
        }
        if (people > best) {
            best = people;
            *ox = b->x;
            *oy = b->y;
        }
    }
    return best;
}

static void tax_forum(char *report, size_t size)
{
    int x, y, people = untaxed_spot(&x, &y);
    if (people < 60) {
        append(report, size, "- no large untaxed quarter.\n");
        return;
    }
    if (place(BUILDING_FORUM, x, y, 14, main_network(), report, size)) {
        append(report, size, "- forum for %d untaxed people near (%d,%d).\n", people, x, y);
    }
}

static int houses_use(resource_type r)
{
    return r == RESOURCE_POTTERY || r == RESOURCE_FURNITURE || r == RESOURCE_OIL || r == RESOURCE_WINE;
}

// Income, part 2: an export industry: the best-paying good a route buys that the land allows and the houses do not
// need, its whole chain, exported above 4
static resource_type export_good(void)
{
    resource_type best = RESOURCE_NONE;
    int price = 0;
    static int shown;
    for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX && !shown && getenv("FORK_PLAYS_DEBUG"); r++) {
        fprintf(stderr, "export? %s exp=%d prod=%d imp=%d allowed=%d price=%d built=%d\n", good_name(r),
            empire_can_export_resource(r), empire_can_produce_resource(r), empire_can_import_resource(r),
            resource_get_data(r)->industry ? scenario_allowed_building(resource_get_data(r)->industry) : -1,
            trade_price_sell(r, 0), resource_get_data(r)->industry ? count_built(resource_get_data(r)->industry) : -1);
    }
    shown = 1;
    for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        building_type t = resource_get_data(r)->industry;
        if (!t || resource_is_food(r) || !empire_can_export_resource(r) || !scenario_allowed_building(t)) {
            continue;
        }
        resource_supply_chain chain[2];
        int made = resource_get_supply_chain_for_good(chain, r);
        resource_type raw = made ? chain[0].raw_material : r;
        building_type rawt = resource_get_data(raw)->industry;
        // room to grow: fewer than two workshops, or fewer raw-material producers than workshops
        if (count_built(t) >= 2 && !(made && rawt && count_built(rawt) < count_built(t))) {
            continue;
        }
        if (!empire_can_produce_resource(raw) && !empire_can_import_resource(raw)) {
            continue;
        }
        if (made && !empire_can_produce_resource(raw)) {
            continue; // buying the raw material to sell the good rarely pays
        }
        if (!made && !empire_can_produce_resource(r)) {
            continue;
        }
        if (trade_price_sell(r, 0) > price) {
            price = trade_price_sell(r, 0);
            best = r;
        }
    }
    return best;
}

static int nearest_house(int x, int y)
{
    int best = 1 << 30;
    for (int i = 1; i < building_count(); i++) {
        building *h = building_get(i);
        if (h->state == BUILDING_STATE_IN_USE && h->house_size && h->house_population > 0) {
            int d = abs(h->x - x) + abs(h->y - y);
            best = d < best ? d : best;
        }
    }
    return best;
}

// A dock where workers can reach it: of the shore plots that pass the game's shore and open-water checks, the one
// nearest the houses (a dock far from houses gets no workers). The build order checks a dry plot, which a dock (half
// on water) never has, so the game's own placement is used; then a road to the city.
static int place_dock(char *report, size_t size)
{
    int shore = 0, open_water = 0, bx = -1, by = -1, bd = 1 << 30;
    for (int y = 0; y < map_grid_height(); y++) {
        for (int x = 0; x < map_grid_width(); x++) {
            int a, rel;
            if (!map_grid_is_inside(x, y, 3) || map_water_determine_orientation(x, y, 3, 0, &a, &rel, 1, 0)) {
                continue;
            }
            shore++;
            if (!building_dock_is_connected_to_open_water(x, y)) {
                continue;
            }
            open_water++;
            int d = nearest_house(x, y);
            if (d < bd) {
                bd = d;
                bx = x;
                by = y;
            }
        }
    }
    if (bx < 0) {
        append(report, size, "- no dock fits: %d shore plots, none on open water.\n", shore);
        return 0;
    }
    int before = city_finance_treasury();
    building_construction_set_type(BUILDING_DOCK, 0);
    int ok = building_construction_place_building(BUILDING_DOCK, bx, by, 1);
    building_construction_clear_type();
    if (!ok) {
        append(report, size, "- dock at (%d,%d): the game refused it (%d open-water plots).\n", bx, by, open_water);
        return 0;
    }
    if (city_finance_treasury() == before) { // placing does not always charge; the player pays
        city_finance_process_construction(model_get_building(BUILDING_DOCK)->cost);
    }
    append(report, size, "- built a dock at (%d,%d) for %d Dn, %d tiles from the nearest house.\n", bx, by,
        before - city_finance_treasury(), bd);
    connect(bx, by, 3, main_network(), report, size);
    return 1;
}

// Income, part 3: a trade route that buys something the land can make, when the treasury can pay for it and keep
// a year's wages
static int route_city(int *cost)
{
    int best = -1, best_cost = 0;
    for (int i = 0; i < empire_city_get_array_size(); i++) {
        empire_city *c = empire_city_get(i);
        if (!c || !c->in_use || c->type != EMPIRE_CITY_TRADE || c->is_open) {
            continue;
        }
        int useful = 0;
        for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
            building_type t = resource_get_data(r)->industry;
            useful |= empire_city_buys_resource(i, r) && !resource_is_food(r) && t &&
                scenario_allowed_building(t) && empire_can_produce_resource(r);
        }
        if (useful && (best < 0 || (int) c->cost_to_open < best_cost)) {
            best = i;
            best_cost = c->cost_to_open;
        }
    }
    *cost = best_cost;
    return best;
}

static void open_route(char *report, size_t size)
{
    int cost, id = route_city(&cost);
    if (id < 0 || cost + city_finance_estimated_wages() > city_finance_treasury()) {
        append(report, size, "- no trade route the treasury can open.\n");
        return;
    }
    empire_city *ec = empire_city_get(id);
    if (ec->is_sea_trade && !first_in_use(BUILDING_DOCK)) { // ships need a dock: build it first, or keep the money
        if (!place_dock(report, size)) {
            append(report, size, "- the route to %s is by sea and no dock fits: not opened.\n",
                (const char *) empire_city_get_name(ec));
            return;
        }
    }
    empire_city_open_trade(id, 1);
    building_menu_update();
    append(report, size, "- opened the trade route to %s for %d Dn: it buys what the land can make (a %s route).\n",
        (const char *) empire_city_get_name(ec), cost, ec->is_sea_trade ? "sea" : "land");
}

static void export_industry(resource_type good, char *report, size_t size)
{
    resource_supply_chain chain[2];
    if (resource_get_supply_chain_for_good(chain, good)) {
        exporting_play = 1;
        industry(good, 500, report, size); // two workshops once it runs
        exporting_play = 0;
    } else {
        building *w = first_in_use(BUILDING_WAREHOUSE);
        int main_net = main_network();
        for (int k = 0; k < 2 && city_finance_treasury() > RESERVE; k++) {
            if (!place(resource_get_data(good)->industry, w ? w->x : 0, w ? w->y : 0, 45, main_net, report, size)) {
                break;
            }
        }
        for (building *b = building_first_of_type(BUILDING_WAREHOUSE); b; b = b->next_of_type) {
            if (b->state == BUILDING_STATE_IN_USE) {
                set_accepts(b, good);
            }
        }
    }
    if (!(city_resource_trade_status(good) & TRADE_STATUS_EXPORT)) {
        city_resource_cycle_trade_status(good, TRADE_STATUS_EXPORT);
    }
    int keep = houses_use(good) ? 16 : 4; // the houses' share stays in the warehouses
    city_resource_change_export_over(good, keep - city_resource_export_over(good));
    append(report, size, "- %s made for export (sells for %d Dn a load), exported above %d.\n", good_name(good),
        trade_price_sell(good, 0), keep);
}

// Housing: new lots where water, roads and services reach (the able governor's lot search)
static void housing_expansion(char *report, size_t size)
{
    int lots = holding_sim_place_housing(16, 1);
    append(report, size, "- %d housing lots laid out.\n", lots);
}


// ---- Recipes: plays written as data (FORK_PLAYS_RECIPES=<file.json>), from the building blocks above ----
//
// {"recipes":[{"name":..., "when":{"house_reason":"desirab", "min_people":100, "treasury_above":800},
//   "steps":[{"do":"clear","types":["clay_pit"],"near":"target","radius":5,"max":2},
//            {"do":"build","type":"gardens","near":"target","radius":4,"count":6,"on":"clear|road"}],
//   "check":{"house_reason_gone":true}}]}
// "near" is "target" (the largest group of houses with that reason), "granary" or "warehouse" (the nearest in use).

static cJSON *recipe_book;
static int recipe_loaded;

static const cJSON *recipe_list(void)
{
    if (!recipe_loaded) {
        recipe_loaded = 1;
        const char *path = getenv("FORK_PLAYS_RECIPES");
        FILE *f = path ? fopen(path, "rb") : 0;
        if (f) {
            static char text[65536];
            size_t n = fread(text, 1, sizeof(text) - 1, f);
            text[n] = 0;
            fclose(f);
            recipe_book = cJSON_Parse(text);
            if (!recipe_book) {
                fprintf(stderr, "plays: %s is not JSON\n", path);
            }
        }
    }
    return recipe_book ? cJSON_GetObjectItem(recipe_book, "recipes") : 0;
}

static int contains_nocase(const char *text, const char *part)
{
    for (const char *t = text; *t; t++) {
        size_t i = 0;
        while (part[i] && t[i] && tolower((unsigned char) t[i]) == tolower((unsigned char) part[i])) {
            i++;
        }
        if (!part[i]) {
            return 1;
        }
    }
    return 0;
}

static int jint(const cJSON *o, const char *key, int fallback)
{
    const cJSON *v = o ? cJSON_GetObjectItem(o, key) : 0;
    return cJSON_IsNumber(v) ? v->valueint : fallback;
}

static const char *jstr(const cJSON *o, const char *key)
{
    const cJSON *v = o ? cJSON_GetObjectItem(o, key) : 0;
    return cJSON_IsString(v) ? v->valuestring : "";
}

// The recipe's target: the largest group of houses whose reason contains the text; 0 if the recipe has no
// house_reason (then the target is the city's middle: the first market)
static int recipe_target(const cJSON *when, int *cx, int *cy, int *people)
{
    const char *reason = jstr(when, "house_reason");
    *people = 0;
    if (!reason[0]) {
        building *m = first_in_use(BUILDING_MARKET);
        *cx = m ? m->x : 0;
        *cy = m ? m->y : 0;
        return 1;
    }
    screens_house_need needs[40];
    int n = screens_house_needs(needs, 40), found = -1;
    for (int i = 0; i < n; i++) {
        if (contains_nocase(needs[i].text, reason) && needs[i].people > *people) {
            *people = needs[i].people;
            found = i;
        }
    }
    if (found < 0) {
        return 0;
    }
    // the group's densest cluster: the house with the most of the group's people within 6 tiles
    int id = needs[found].reason, best = -1;
    *cx = needs[found].cx;
    *cy = needs[found].cy;
    for (int i = 1; i < building_count(); i++) {
        building *b = building_get(i);
        if (b->state != BUILDING_STATE_IN_USE || !b->house_size || holding_play_house_reason(b) != id) {
            continue;
        }
        int near = 0;
        for (int j = 1; j < building_count(); j++) {
            building *o = building_get(j);
            if (o->state == BUILDING_STATE_IN_USE && o->house_size && abs(o->x - b->x) <= 6 &&
                abs(o->y - b->y) <= 6 && holding_play_house_reason(o) == id) {
                near += o->house_population;
            }
        }
        if (near > best) {
            best = near;
            *cx = b->x;
            *cy = b->y;
            *people = near;
        }
    }
    return *people >= jint(when, "min_people", 1);
}

static int recipe_ready(const cJSON *r, int *cx, int *cy, int *people)
{
    const cJSON *when = cJSON_GetObjectItem(r, "when");
    if (city_finance_treasury() < jint(when, "treasury_above", RESERVE)) {
        return 0;
    }
    return recipe_target(when, cx, cy, people);
}

static void near_point(const char *near, int tx, int ty, int *x, int *y)
{
    building_type t = strcmp(near, "granary") == 0 ? BUILDING_GRANARY :
        strcmp(near, "warehouse") == 0 ? BUILDING_WAREHOUSE : BUILDING_NONE;
    *x = tx;
    *y = ty;
    if (t == BUILDING_NONE) {
        return;
    }
    int best = 1 << 30;
    for (building *b = building_first_of_type(t); b; b = b->next_of_type) {
        int d = abs(b->x - tx) + abs(b->y - ty);
        if (b->state == BUILDING_STATE_IN_USE && d < best) {
            best = d;
            *x = b->x;
            *y = b->y;
        }
    }
}

static int clear_building(building *b)
{
    int s = b->size ? b->size : 1;
    int before = city_finance_treasury();
    building_construction_set_type(BUILDING_CLEAR_LAND, 0);
    building_construction_start(b->x, b->y, map_grid_offset(b->x, b->y));
    building_construction_update(b->x + s - 1, b->y + s - 1, map_grid_offset(b->x + s - 1, b->y + s - 1));
    building_construction_place();
    building_construction_clear_type();
    return b->state != BUILDING_STATE_IN_USE || city_finance_treasury() != before;
}


// An entertainment building in a dense core: the plot near the target whose houses are fewest and humblest (and whose
// other tiles are free or only trees, rubble, gardens), with a road beside it; demolishes those houses, builds there
static int replace_houses(building_type t, int cx, int cy, int radius, int max_houses, int main_net, char *report,
    size_t size)
{
    const char *name = (const char *) lang_get_building_type_string(t);
    int s = size_of(t), best = 1 << 30, bx = 0, by = 0, bhouses = 0, bpeople = 0, no_road = 0, too_many = 0, cost = 0;
    int cost_of = model_get_building(t)->cost;
    if (city_finance_treasury() < cost_of) {
        append(report, size, "- replace_houses %s: not enough money (%d Dn); nothing demolished.\n", name, cost_of);
        return 0;
    }
    for (int dy = -radius; dy <= radius; dy++) {
        for (int dx = -radius; dx <= radius; dx++) {
            int x = cx + dx, y = cy + dy;
            if (!map_grid_is_inside(x, y, s) || !holding_vanilla_land_suits(t, x, y)) {
                continue;
            }
            int ids[32], n = 0, people = 0, levels = 0, clear_cost = 0, ok = 1;
            for (int j = 0; ok && j < s; j++) {
                for (int i = 0; ok && i < s; i++) {
                    int id = map_building_at(map_grid_offset(x + i, y + j));
                    if (id) {
                        building *b = building_main(building_get(id));
                        ok = b->state == BUILDING_STATE_IN_USE && building_is_house(b->type) && n < 32;
                        for (int k = 0; ok && k < n; k++) {
                            if (ids[k] == b->id) {
                                id = 0;
                            }
                        }
                        if (ok && id) {
                            ids[n++] = b->id;
                            people += b->house_population;
                            levels += b->type - BUILDING_HOUSE_VACANT_LOT;
                        }
                    } else {
                        ok = clearable_tile(x + i, y + j, &clear_cost);
                    }
                }
            }
            if (!ok) {
                continue;
            }
            if (n > max_houses) {
                too_many++;
                continue;
            }
            if (needs_workers(t) && !plot_network(x, y, s)) {
                no_road++;
                continue;
            }
            int score = people * 10 + n * 40 + levels * 15 + clear_cost * 4 + (abs(dx) + abs(dy)) * 2 +
                (needs_workers(t) && plot_network(x, y, s) != main_net ? 60 : 0);
            if (score < best) {
                best = score;
                bx = x;
                by = y;
                bhouses = n;
                bpeople = people;
                cost = clear_cost;
            }
        }
    }
    if (best == 1 << 30) {
        append(report, size, "- replace_houses %s: refused, nothing demolished: no plot within %d tiles of (%d,%d) "
            "needs at most %d houses removed and has a road beside it", name, radius, cx, cy, max_houses);
        append(report, size, "%s%s.\n", too_many ? " (some plots need more houses removed)" : "",
            no_road ? " (some have no road beside them)" : "");
        return 0;
    }
    (void) cost;
    for (int k = 0; k < 2; k++) { // the houses first, then whatever trees or rubble remain
        for (int j = 0; j < s; j++) {
            for (int i = 0; i < s; i++) {
                int id = map_building_at(map_grid_offset(bx + i, by + j));
                if (id) {
                    clear_building(building_main(building_get(id)));
                }
            }
        }
        if (!holding_vanilla_why_not_clear(bx, by, s)) {
            break;
        }
        clear_rect(bx, by, s);
    }
    if (holding_vanilla_why_not_clear(bx, by, s)) {
        append(report, size, "- replace_houses %s at (%d,%d): demolished the houses but the plot is still '%s'; not built.\n",
            name, bx, by, holding_vanilla_why_not_clear(bx, by, s));
        return 0;
    }
    int sent_away = 0; // the people of a demolished house stand on its tiles as homeless figures and block building
    for (int j = 0; j < s; j++) {
        for (int i = 0; i < s; i++) {
            unsigned int id = map_figure_at(map_grid_offset(bx + i, by + j));
            while (id) {
                figure *f = figure_get(id);
                id = f->next_figure_id_on_same_tile;
                if (f->type == FIGURE_HOMELESS) {
                    figure_delete(f);
                    sent_away++;
                }
            }
        }
    }
    int ok = 1;
    if (needs_workers(t) && plot_network(bx, by, s) != main_net) {
        ok = connect(bx, by, s, main_net, report, size);
    }
    size_t before = strlen(report);
    ok = ok && controls_build_type(t, bx, by, report, size);
    if (ok) {
        append(report, size, "- replace_houses: %d houses (%d people) were demolished for %s at (%d,%d)%s.\n", bhouses,
            bpeople, name, bx, by, sent_away ? " (the homeless on the plot were sent away)" : "");
    } else {
        append(report, size, "- replace_houses: %d houses (%d people) were demolished at (%d,%d) but %s was not built: %s\n",
            bhouses, bpeople, bx, by, name, strlen(report) > before ? "see above." : "the road did not join.");
    }
    return ok;
}

static int last_build_placed = 1; // the last build step of the recipe in progress placed something

static void recipe_step(const cJSON *step, int tx, int ty, char *report, size_t size)
{
    const char *what = jstr(step, "do");
    const char *tname = *jstr(step, "type") ? jstr(step, "type") : jstr(step, "what"); // both spellings work
    int x, y;
    near_point(jstr(step, "near"), tx, ty, &x, &y);
    int radius = jint(step, "radius", 6);
    if (strcmp(what, "clear") == 0 || strcmp(what, "demolish") == 0) {
        int max = jint(step, "max", 1), done = 0, refused = 0;
        const cJSON *types = cJSON_GetObjectItem(step, "types");
        const cJSON *name;
        cJSON_ArrayForEach(name, types) {
            int t = cJSON_IsString(name) ? controls_type_named(name->valuestring) : 0;
            for (building *b = t ? building_first_of_type(t) : 0; b && done < max; b = b->next_of_type) {
                if (b->state == BUILDING_STATE_IN_USE && abs(b->x - x) <= radius && abs(b->y - y) <= radius) {
                    int bx = b->x, by = b->y;
                    if (clear_building(b)) {
                        done++;
                        append(report, size, "- cleared %s at (%d,%d).\n", name->valuestring, bx, by);
                    } else {
                        refused++;
                        append(report, size, "- refused: %s at (%d,%d) could not be cleared.\n", name->valuestring, bx, by);
                    }
                }
            }
        }
        if (!done && !refused) {
            append(report, size, "- clear: nothing of those kinds within %d tiles of (%d,%d).\n", radius, x, y);
        } else {
            append(report, size, "- clear: removed %d, refused %d (limit %d).\n", done, refused, max);
        }
    } else if (strcmp(what, "build") == 0) {
        int t = controls_type_named(tname);
        int count = jint(step, "count", 1), placed = 0;
        if (!t) {
            append(report, size, "- build: no building called '%s'.\n", tname);
            return;
        }
        int on_road = strcmp(jstr(step, "on"), "road") == 0;
        int s = size_of(t);
        const cJSON *reach = cJSON_GetObjectItem(step, "reach");
        if (cJSON_IsTrue(reach) && radius < REACH) {
            radius = REACH; // anywhere its walkers would reach the target, nearest plot first
        }
        must_reach.x = x;
        must_reach.y = y;
        must_reach.refused = 0;
        must_reach.on = cJSON_IsTrue(reach) && !on_road && duty_kind(t) == DUTY_SERVICE && duty_aim(x, y);
        int by_tile = on_road || (s == 1 && !needs_workers(t)); // what needs workers needs a road, whatever its size
        if (by_tile) { // tile by tile, nearest first, on clear land or on road tiles
            for (int r = 0; r <= radius && placed < count; r++) {
                for (int dy = -r; dy <= r && placed < count; dy++) {
                    for (int dx = -r; dx <= r && placed < count; dx++) {
                        int px = x + dx, py = y + dy;
                        if ((abs(dx) != r && abs(dy) != r) || !map_grid_is_inside(px, py, 1) ||
                            city_finance_treasury() < RESERVE) {
                            continue;
                        }
                        int offset = map_grid_offset(px, py);
                        if (on_road ? !map_terrain_is(offset, TERRAIN_ROAD) || map_building_at(offset) :
                            holding_vanilla_why_not_clear(px, py, 1) != 0) {
                            continue;
                        }
                        if (must_reach.on && !duty_plot_reaches(px, py, 1)) {
                            must_reach.refused++;
                            continue;
                        }
                        int before = city_finance_treasury();
                        building_construction_set_type(t, 0);
                        building_construction_start(px, py, offset);
                        building_construction_update(px, py, offset);
                        building_construction_place();
                        building_construction_clear_type();
                        if (city_finance_treasury() < before) {
                            placed++;
                            append(report, size, "- built %s at (%d,%d) for %d Dn.\n", tname, px, py, before - city_finance_treasury());
                        }
                    }
                }
            }
        } else {
            for (int k = 0; k < count && city_finance_treasury() > RESERVE; k++) {
                if (!place(t, x, y, radius, main_network(), report, size)) {
                    break;
                }
                placed++;
            }
        }
        last_build_placed = placed > 0;
        int refused = placed < count && must_reach.refused && city_finance_treasury() > RESERVE;
        must_reach.on = 0;
        if (refused) {
            append(report, size, "- %s refused: no free plot from which its walkers reach (%d,%d) by road.\n", tname, x, y);
        }
        if (!placed && !by_tile && city_finance_treasury() <= RESERVE) {
            append(report, size, "- %s: nothing built: this kind of build keeps a reserve of %d Dn in the treasury (only %d "
                "now); the plain {\"do\":\"build\",\"what\":NAME,\"x\":..,\"y\":..} has no reserve.\n", tname, RESERVE,
                city_finance_treasury());
        }
        append(report, size, "- %s: %d of %d placed near (%d,%d).\n", tname, placed, count, x, y);
        if (placed < count && !by_tile && !refused) {
            explain_no_plot((building_type) t, x, y, radius, report, size);
        }
    } else if (strcmp(what, "clear_for") == 0) {
        int t = controls_type_named(tname);
        if (cJSON_IsTrue(cJSON_GetObjectItem(step, "only_if_unplaced")) && last_build_placed) {
            return; // the build step before it already found a plot
        }
        if (!t) {
            append(report, size, "- clear_for: no building called '%s'.\n", tname);
        } else {
            clear_for((building_type) t, x, y, jint(step, "radius", REACH), jint(step, "max_cost", 200), main_network(),
                report, size);
        }
    } else if (strcmp(what, "replace_houses") == 0) {
        int t = controls_type_named(tname);
        if (!t) {
            append(report, size, "- replace_houses: no building called '%s'.\n", tname);
        } else {
            replace_houses((building_type) t, x, y, jint(step, "radius", 8) > 14 ? 14 : jint(step, "radius", 8),
                jint(step, "max_houses", 6), main_network(), report, size);
        }
    } else if (strcmp(what, "aqueduct") == 0) {
        if (strcmp(jstr(step, "to"), "reservoir") == 0) {
            reservoir_line(x, y, report, size);
        } else {
            aqueduct_line(x, y, report, size);
        }
    } else if (strcmp(what, "storage") == 0) {
        resource_type r = RESOURCE_NONE;
        for (resource_type k = RESOURCE_MIN; k < RESOURCE_MAX; k++) {
            if (contains_nocase(good_name(k), jstr(step, "good")) && strlen(jstr(step, "good")) > 2) {
                r = k;
            }
        }
        building_type bt = strcmp(jstr(step, "building"), "warehouse") == 0 ? BUILDING_WAREHOUSE : BUILDING_GRANARY;
        for (building *b = building_first_of_type(bt); b && r != RESOURCE_NONE; b = b->next_of_type) {
            if (b->state == BUILDING_STATE_IN_USE) {
                set_accepts(b, r);
            }
        }
        append(report, size, "- %ss take %s.\n", jstr(step, "building"), r != RESOURCE_NONE ? good_name(r) : "?");
    } else {
        append(report, size, "- recipe step '%s' is not a building block.\n", what);
    }
}

static void recipe_execute(int index, char *report, size_t size)
{
    const cJSON *r = cJSON_GetArrayItem(recipe_list(), index);
    int cx, cy, people;
    if (!r || !recipe_ready(r, &cx, &cy, &people)) {
        append(report, size, "- recipe no longer applies.\n");
        return;
    }
    append(report, size, "- recipe '%s' at (%d,%d), %d people:\n", jstr(r, "name"), cx, cy, people);
    const cJSON *step;
    cJSON_ArrayForEach(step, cJSON_GetObjectItem(r, "steps")) {
        recipe_step(step, cx, cy, report, size);
    }
}

int plays_order(const cJSON *order, char *report, size_t size)
{
    const char *what = jstr(order, "do");
    if (strcmp(what, "send_request") == 0) {
        int sent = 0, open = 0;
        for (unsigned id = 0; id < scenario_request_count_total(); id++) {
            if (!scenario_request_is_ongoing(id)) {
                continue;
            }
            open++;
            if (scenario_request_can_comply(id)) {
                scenario_request_dispatch(id);
                sent++;
                append(report, size, "- sent Caesar's request %u.\n", id);
            }
        }
        if (!sent) {
            append(report, size, open ? "- send_request: %d open request(s), the warehouses cannot fill any yet.\n" :
                "- send_request: Caesar has no open request.\n", open);
        }
        return 1;
    }
    const char *near = jstr(order, "near");
    int has_xy = cJSON_IsNumber(cJSON_GetObjectItem(order, "x")) && cJSON_IsNumber(cJSON_GetObjectItem(order, "y"));
    if (!has_xy && strcmp(near, "granary") && strcmp(near, "warehouse")) {
        append(report, size, "- %s: give the target tile as \"x\" and \"y\" (or \"near\":\"granary\"/\"warehouse\").\n", what);
        return 1;
    }
    recipe_step(order, jint(order, "x", 0), jint(order, "y", 0), report, size);
    return 1;
}

int plays_recipe_run(const char *name, char *report, size_t size)
{
    const cJSON *list = recipe_list();
    int i = 0;
    const cJSON *r;
    cJSON_ArrayForEach(r, list) {
        if (strcmp(jstr(r, "name"), name) == 0) {
            int cx, cy, people;
            if (!recipe_ready(r, &cx, &cy, &people)) {
                append(report, size, "- recipe '%s' does not apply now (its 'when' is not met: treasury or target "
                    "group).\n", name);
                return 1;
            }
            recipe_execute(i, report, size);
            return 1;
        }
        i++;
    }
    return 0;
}

void plays_recipes_reload(void)
{
    // the book is read again from FORK_PLAYS_RECIPES on the next use
    cJSON_Delete(recipe_book);
    recipe_book = 0;
    recipe_loaded = 0;
}

static int recipe_candidates(play *out, int n, int max)
{
    const cJSON *list = recipe_list();
    int i = 0;
    const cJSON *r;
    cJSON_ArrayForEach(r, list) {
        int cx, cy, people;
        if (n < max && recipe_ready(r, &cx, &cy, &people)) {
            out[n].kind = PLAY_RECIPE;
            out[n].param = i;
            snprintf(out[n++].label, sizeof(out[0].label), "recipe %s (%d people near (%d,%d))", jstr(r, "name"),
                people, cx, cy);
        }
        i++;
    }
    return n;
}

int plays_execute(const play *p, char *report, size_t size)
{
    int before = city_finance_treasury();
    switch (p->kind) {
        case PLAY_INDUSTRY: industry((resource_type) (p->param & 0xff), p->param >> 8, report, size); break;
        case PLAY_LIFT: lift(p->param, report, size); break;
        case PLAY_SAFETY: safety(report, size); break;
        case PLAY_FOOD: food(report, size); break;
        case PLAY_MONEY: money(report, size); break;
        case PLAY_TRADE: trade(report, size); break;
        case PLAY_IMPORT: import_goods(report, size); break;
        case PLAY_HOUSING: housing_expansion(report, size); break;
        case PLAY_TAX: tax_forum(report, size); break;
        case PLAY_ROUTE: open_route(report, size); break;
        case PLAY_RECIPE: recipe_execute(p->param, report, size); break;
        case PLAY_EXPORT: export_industry((resource_type) p->param, report, size); break;
        default: break;
    }
    return before - city_finance_treasury();
}

// ---- Candidates, the score, and the chooser ----

static int risk_count(int urgent_only)
{
    int n = 0;
    for (int i = 1; i < building_count(); i++) {
        building *b = building_get(i);
        if (b->state == BUILDING_STATE_IN_USE) {
            n += urgent_only ? (b->fire_risk >= FIRE_URGENT || b->damage_risk >= DAMAGE_URGENT) :
                (b->fire_risk >= FIRE_WATCH || b->damage_risk >= DAMAGE_WATCH);
        }
    }
    return n;
}

int plays_candidates(play *out, int max)
{
    int n = 0;
    memset(out, 0, sizeof(play) * (size_t) max);
    snprintf(out[n++].label, sizeof(out[0].label), "nothing");
    if (risk_count(0) && n < max) {
        out[n].kind = PLAY_SAFETY;
        snprintf(out[n++].label, sizeof(out[0].label), "safety sweep (%d at risk)", risk_count(0));
    }
    int wages = city_finance_estimated_wages();
    if (city_finance_treasury() < (wages > 1000 ? wages : 1000) && n < max) {
        out[n].kind = PLAY_MONEY;
        snprintf(out[n++].label, sizeof(out[0].label), "money (treasury %d Dn)", city_finance_treasury());
    }
    if (city_resource_food_supply_months() < 4 && n < max) {
        out[n].kind = PLAY_FOOD;
        snprintf(out[n++].label, sizeof(out[0].label), "food (%d months)", city_resource_food_supply_months());
    }
    if (n < max) {
        out[n].kind = PLAY_TRADE;
        snprintf(out[n++].label, sizeof(out[0].label), "export what piles up in the warehouses");
    }
    for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX && n < max; r++) {
        if (import_wanted(r) && city_finance_treasury() > 2 * city_finance_estimated_wages() + 1000) {
            out[n].kind = PLAY_IMPORT;
            snprintf(out[n++].label, sizeof(out[0].label), "import house goods the city does not make");
            break;
        }
    }
    if ((city_labor_unemployment_percentage() < 5 || city_population_open_housing_capacity() < 50) && n < max) {
        out[n].kind = PLAY_HOUSING;
        snprintf(out[n++].label, sizeof(out[0].label), "housing (unemployed %d%%, room for %d)",
            city_labor_unemployment_percentage(), city_population_open_housing_capacity());
    }
    if (n < max && city_finance_percentage_taxed_people() < 85 && city_finance_treasury() > RESERVE + 150) {
        int ux, uy, people = untaxed_spot(&ux, &uy);
        if (people >= 60) {
            out[n].kind = PLAY_TAX;
            out[n].param = 0;
            snprintf(out[n++].label, sizeof(out[0].label), "tax forum (%d%% taxed, %d untaxed near (%d,%d))",
                city_finance_percentage_taxed_people(), people, ux, uy);
        }
    }
    int route_cost, route = route_city(&route_cost);
    if (n < max && route >= 0 && empire_city_get_trade_routes_count(0, 1) + empire_city_get_trade_routes_count(1, 1) < 3 &&
        route_cost + city_finance_estimated_wages() < city_finance_treasury()) {
        out[n].kind = PLAY_ROUTE;
        out[n].param = route;
        snprintf(out[n++].label, sizeof(out[0].label), "open route to %s (%d Dn)",
            (const char *) empire_city_get_name(empire_city_get(route)), route_cost);
    }
    resource_type xg = export_good();
    if (n < max && xg != RESOURCE_NONE && city_finance_treasury() > RESERVE + 200) {
        out[n].kind = PLAY_EXPORT;
        out[n].param = xg;
        snprintf(out[n++].label, sizeof(out[0].label), "export %s (%d Dn a load)", good_name(xg),
            trade_price_sell(xg, 0));
    }
    screens_house_need needs[40];
    int k = screens_house_needs(needs, 40), lifts = 0, goods = 0;
    for (int i = 0; i < k && n < max; i++) {
        const screens_house_need *g = &needs[i];
        if (g->good) {
            int dup = 0;
            for (int j = 0; j < n; j++) {
                dup |= out[j].kind == PLAY_INDUSTRY && (out[j].param & 0xff) == (int) g->good;
            }
            if (!dup && goods < 2) {
                out[n].kind = PLAY_INDUSTRY;
                out[n].param = g->good | (g->people << 8);
                snprintf(out[n++].label, sizeof(out[0].label), "industry %s (%d people wait)", good_name(g->good),
                    g->people);
                goods++;
            }
        } else if (g->fix_type && lifts < 3 && g->cost + RESERVE < city_finance_treasury()) {
            out[n].kind = PLAY_LIFT;
            out[n].param = g->reason;
            snprintf(out[n++].label, sizeof(out[0].label), "lift %d houses, %d people (%.50s)", g->houses, g->people,
                g->text);
            lifts++;
        }
    }
    return recipe_candidates(out, n, max);
}

double plays_house_level(void);

double plays_score(void)
{
    long level = 0;
    int people = 0, ruins = 0;
    for (int i = 1; i < building_count(); i++) {
        building *b = building_get(i);
        if (b->state == BUILDING_STATE_IN_USE && b->house_size && b->house_population > 0) {
            level += (long) b->subtype.house_level * b->house_population;
            people += b->house_population;
        }
        ruins += b->state == BUILDING_STATE_RUBBLE;
    }
    double score = people ? 100.0 * (double) level / people : 0;
    score += people / 100.0;
    score -= ruins * 0.5;
    if (city_finance_treasury() < 0) {
        score -= 50;
    }
    if (city_resource_food_supply_months() < 1) {
        score -= 10;
    }
    return score;
}

// The rule's order: urgent risk first, then the lifts (cheapest first, as the housing report sorts them), then the
// industries, then risk that is only building up
static int rule_rank(const play *p, int urgent)
{
    switch (p->kind) {
        case PLAY_SAFETY: return urgent ? 0 : 3;
        case PLAY_MONEY: return 0;
        case PLAY_FOOD: return 0;
        case PLAY_LIFT: return 1;
        case PLAY_INDUSTRY: return 2;
        case PLAY_TRADE: return 2;
        case PLAY_IMPORT: return 3;
        case PLAY_HOUSING: return 3;
        case PLAY_TAX: return 1;
        case PLAY_ROUTE: return 2;
        case PLAY_RECIPE: return 1;
        case PLAY_EXPORT: return 2;
        default: return 9;
    }
}

double plays_house_level(void)
{
    long level = 0;
    int people = 0;
    for (int i = 1; i < building_count(); i++) {
        building *b = building_get(i);
        if (b->state == BUILDING_STATE_IN_USE && b->house_size && b->house_population > 0) {
            level += (long) b->subtype.house_level * b->house_population;
            people += b->house_population;
        }
    }
    return people ? (double) level / people : 0;
}

// ---- The llm chooser: once a year a model reads the advisors and the candidate plays (with the tryout's numbers as
// advice) and answers with priorities, a budget and settings; the game carries the plays out each quarter ----
//
// FORK_PLAYS_LLM_DIR holds year-N.json answers. A year without an answer writes pending-year-N.txt there and stops the
// run (exit code 3); the run is deterministic, so rerunning with the answer added reaches the same point and goes on.

static const char *KIND_NAMES[] = { "nothing", "industry", "lift", "safety", "food", "money", "trade", "housing",
    "tax_forum", "export", "route", "recipe", "import" };

static struct {
    char priorities[16][16];
    int n_priorities;
    char skip[16][16];
    int n_skip;
    int budget, spent;
    char notes[2048];
    char done[4096];
    char last_done[4096];
    char applied[2048];
    double nothing12_level;
    int nothing12_treasury;
} llm_plan;

static const char *kind_name(play_kind k)
{
    return k < (int) (sizeof(KIND_NAMES) / sizeof(KIND_NAMES[0])) ? KIND_NAMES[k] : "?";
}

static resource_type good_by_name(const char *name)
{
    for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        if (strcasecmp(good_name(r), name) == 0) {
            return r;
        }
    }
    return RESOURCE_NONE;
}

static void llm_apply(const cJSON *a, char *report, size_t size)
{
    llm_plan.n_priorities = llm_plan.n_skip = 0;
    const cJSON *v;
    cJSON_ArrayForEach(v, cJSON_GetObjectItem(a, "priorities")) {
        if (cJSON_IsString(v) && llm_plan.n_priorities < 16) {
            snprintf(llm_plan.priorities[llm_plan.n_priorities++], 16, "%s", v->valuestring);
        }
    }
    cJSON_ArrayForEach(v, cJSON_GetObjectItem(a, "skip")) {
        if (cJSON_IsString(v) && llm_plan.n_skip < 16) {
            snprintf(llm_plan.skip[llm_plan.n_skip++], 16, "%s", v->valuestring);
        }
    }
    llm_plan.budget = jint(a, "budget", 0);
    llm_plan.spent = 0;
    snprintf(llm_plan.notes, sizeof(llm_plan.notes), "%s", jstr(a, "notes"));
    if (cJSON_IsTrue(cJSON_GetObjectItem(a, "send_requests"))) {
        for (unsigned id = 0; id < scenario_request_count_total(); id++) {
            if (scenario_request_is_ongoing(id) && scenario_request_can_comply(id)) {
                scenario_request_dispatch(id);
                append(report, size, "- sent Caesar's request %u.\n", id);
            }
        }
    }
    int tax = jint(a, "tax", -1);
    if (tax >= 0 && tax <= 25) {
        city_finance_set_tax_percentage(tax);
        append(report, size, "- tax set to %d%%.\n", tax);
    }
    int wages = jint(a, "wages", -1);
    if (wages > 0 && wages <= 100) {
        city_labor_change_wages(wages - city_labor_wages());
        append(report, size, "- wages set to %d.\n", city_labor_wages());
    }
    const char *lists[3] = { "export", "import", "neither" };
    for (int l = 0; l < 3; l++) {
        cJSON_ArrayForEach(v, cJSON_GetObjectItem(a, lists[l])) {
            resource_type r = cJSON_IsString(v) ? good_by_name(v->valuestring) : RESOURCE_NONE;
            if (r == RESOURCE_NONE) {
                continue;
            }
            int status = city_resource_trade_status(r);
            int want = l == 0 ? TRADE_STATUS_EXPORT : l == 1 ? TRADE_STATUS_IMPORT : 0;
            if (want == TRADE_STATUS_EXPORT && !empire_can_export_resource(r)) {
                append(report, size, "- export %s refused: no open trade route buys it.\n", good_name(r));
                continue;
            }
            if (want == TRADE_STATUS_IMPORT && !empire_can_import_resource(r)) {
                append(report, size, "- import %s refused: no open trade route sells it.\n", good_name(r));
                continue;
            }
            if (want && !(status & want) && (want == TRADE_STATUS_EXPORT ? empire_can_export_resource(r) :
                empire_can_import_resource(r))) {
                city_resource_cycle_trade_status(r, want);
            }
            if (!want) {
                if (status & TRADE_STATUS_EXPORT) {
                    city_resource_cycle_trade_status(r, TRADE_STATUS_EXPORT);
                }
                if (city_resource_trade_status(r) & TRADE_STATUS_IMPORT) {
                    city_resource_cycle_trade_status(r, TRADE_STATUS_IMPORT);
                }
            }
            append(report, size, "- %s: %s.\n", good_name(r), lists[l]);
        }
    }
}

static void add_screen(char *buf, size_t size, const char *look_text)
{
    screen_look look;
    char error[128];
    static char part[32768];
    if (screens_parse_look(look_text, &look, error, sizeof(error))) {
        part[0] = 0;
        screens_render(&look, part, sizeof(part));
        append(buf, size, "== %s\n%s\n", look_text, part);
    }
}

static void llm_year(int quarter, play *c, int n, int tryout_months)
{
    int year = quarter / 4 + 1;
    const char *dir = getenv("FORK_PLAYS_LLM_DIR") ? getenv("FORK_PLAYS_LLM_DIR") : ".";
    char path[512];
    snprintf(path, sizeof(path), "%s/year-%d.json", dir, year);
    FILE *f = fopen(path, "rb");
    if (f) {
        static char text[16384];
        size_t len = fread(text, 1, sizeof(text) - 1, f);
        text[len] = 0;
        fclose(f);
        const char *start = strchr(text, '{');
        cJSON *a = start ? cJSON_Parse(start) : 0;
        static char report[2048];
        report[0] = 0;
        if (a) {
            llm_apply(a, report, sizeof(report));
            cJSON_Delete(a);
        }
        snprintf(llm_plan.applied, sizeof(llm_plan.applied), "%s", report);
        snprintf(llm_plan.last_done, sizeof(llm_plan.last_done), "%s", llm_plan.done);
        llm_plan.done[0] = 0;
        printf("{\"llm_year\":%d,\"applied\":%s}\n", year, a ? "true" : "false");
        return;
    }
    static char brief[131072];
    brief[0] = 0;
    append(brief, sizeof(brief), "Year %d of your governorship (of 5). Treasury %d Dn, tax %d%%, wages %d (Rome %d), "
        "mood %d, house level %.2f.\n\n", year, city_finance_treasury(), city_finance_tax_percentage(),
        city_labor_wages(), city_labor_wages_rome(), city_sentiment(), plays_house_level());
    if (year > 1) {
        append(brief, sizeof(brief), "Your notes from last year: %s\nWhat was done last year:\n%s\n",
            llm_plan.notes[0] ? llm_plan.notes : "(none)", llm_plan.done[0] ? llm_plan.done : "(nothing)\n");
    }
    const char *looks[] = { "ratings", "advisor finance", "advisor trade", "advisor labour", "housing", "risks",
        "advisor religion", "advisor imperial", "advisor population" };
    for (unsigned k = 0; k < sizeof(looks) / sizeof(looks[0]); k++) {
        add_screen(brief, sizeof(brief), looks[k]);
    }
    const finance_overview *fo = city_finance_overview_last_year();
    append(brief, sizeof(brief), "== last year's books: taxes %d, exports %d; wages %d, construction %d, imports %d, "
        "salary %d, sundries %d (of which stolen %d), tribute %d, interest %d\n\n", fo->income.taxes,
        fo->income.exports, fo->expenses.wages, fo->expenses.construction, fo->expenses.imports, fo->expenses.salary,
        fo->expenses.sundries, city_data.finance.stolen_last_year, fo->expenses.tribute, fo->expenses.interest);
    append(brief, sizeof(brief), "== trade by good (loads exported / imported, and the money they made or cost; this "
        "year so far, then last year):\n");
    for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        int e0 = city_finance_trade_ledger_get_exported(r, 0), e1 = city_finance_trade_ledger_get_exported(r, 1);
        int i0 = city_finance_trade_ledger_get_imported(r, 0), i1 = city_finance_trade_ledger_get_imported(r, 1);
        if (e0 || e1 || i0 || i1) {
            append(brief, sizeof(brief), "- %s: exported %d, imported %d, %+d Dn; last year exported %d, imported %d, "
                "%+d Dn\n", good_name(r), e0, i0, city_finance_trade_ledger_get_balance(r, 0), e1, i1,
                city_finance_trade_ledger_get_balance(r, 1));
        }
    }
    append(brief, sizeof(brief), "\n");
    if (llm_plan.applied[0]) {
        append(brief, sizeof(brief), "== your settings last year, as the game applied them:\n%s\n", llm_plan.applied);
    }
    append(brief, sizeof(brief), "== the plays on offer now (kind: label). Tried %d months ahead on a copy of the city, "
        "each alone; doing nothing gives house level %.2f and treasury %d:\n", tryout_months, c[0].level,
        c[0].treasury);
    append(brief, sizeof(brief), "(slow plays are tried 12 months ahead against doing nothing for 12 months: house "
        "level %.2f, treasury %d; their money numbers are building costs now, income later)\n",
        llm_plan.nothing12_level, llm_plan.nothing12_treasury);
    for (int i = 1; i < n; i++) {
        int long_run = c[i].months == 12;
        double base_level = long_run ? llm_plan.nothing12_level : c[0].level;
        int base_treasury = long_run ? llm_plan.nothing12_treasury : c[0].treasury;
        append(brief, sizeof(brief), "- %s: %s -> %d months: house level %+.2f, treasury %+d\n",
            kind_name(c[i].kind), c[i].label, c[i].months, c[i].level - base_level, c[i].treasury - base_treasury);
    }
    snprintf(path, sizeof(path), "%s/pending-year-%d.txt", dir, year);
    f = fopen(path, "w");
    if (f) {
        fputs(brief, f);
        fclose(f);
    }
    printf("{\"llm_pending\":%d,\"file\":\"%s\"}\n", year, path);
    fflush(stdout);
    exit(3);
}

// This quarter's order: the money guardrail first, then the candidates in the plan's priority order (kinds not in
// it come last, kinds in skip never)
static int llm_order(const play *c, int n, int *order)
{
    int k = 0, used[MAX_CANDIDATES] = { 0 };
    for (int i = 1; i < n; i++) {
        if (c[i].kind == PLAY_MONEY) {
            order[k++] = i;
            used[i] = 1;
        }
    }
    for (int p = 0; p <= llm_plan.n_priorities; p++) {
        for (int i = 1; i < n; i++) {
            if (used[i]) {
                continue;
            }
            int skip = 0;
            for (int s2 = 0; s2 < llm_plan.n_skip; s2++) {
                skip |= strcmp(llm_plan.skip[s2], kind_name(c[i].kind)) == 0;
            }
            if (skip) {
                used[i] = 1;
                continue;
            }
            if (p == llm_plan.n_priorities || strcmp(llm_plan.priorities[p], kind_name(c[i].kind)) == 0) {
                if (p == llm_plan.n_priorities) {
                    continue; // only what the plan names
                }
                order[k++] = i;
                used[i] = 1;
            }
        }
    }
    return k;
}

void plays_quarter(int quarter, const char *chooser, int tryout_months, void (*run_month)(void))
{
    // FORK_PLAYS_LOOK="look;look;...": print those screens once, at the first quarter (for checking a city by hand)
    static int looked;
    if (getenv("FORK_PLAYS_LOOK") && !looked) {
        looked = 1;
        char list[512];
        snprintf(list, sizeof(list), "%s", getenv("FORK_PLAYS_LOOK"));
        for (char *t = strtok(list, ";"); t; t = strtok(0, ";")) {
            static char out[32768];
            out[0] = 0;
            add_screen(out, sizeof(out), t);
            fprintf(stderr, "%s", out);
        }
    }

    // FORK_PLAYS_GAP=<reason text>: once, write what a player would look at for the largest group of houses held back
    // by it (the housing screen, then the map and the desirability overlay around them) to FORK_PLAYS_GAP_OUT
    static int gap_shown;
    const char *gap = getenv("FORK_PLAYS_GAP");
    if (gap && !gap_shown) {
        gap_shown = 1;
        FILE *f = fopen(getenv("FORK_PLAYS_GAP_OUT") ? getenv("FORK_PLAYS_GAP_OUT") : "gap.txt", "w");
        cJSON *when = cJSON_CreateObject();
        cJSON_AddStringToObject(when, "house_reason", gap);
        int cx = 0, cy = 0, people = 0;
        recipe_target(when, &cx, &cy, &people);
        cJSON_Delete(when);
        static char buf[65536];
        const char *looks[3] = { "housing", "map", "overlay desirability" };
        for (int k = 0; f && k < 3; k++) {
            char text[96], error[128];
            screen_look look;
            if (k == 0) {
                snprintf(text, sizeof(text), "%s", looks[k]);
            } else {
                snprintf(text, sizeof(text), "%s %d %d %d %d", looks[k], cx - 12, cy - 12, cx + 12, cy + 12);
            }
            if (screens_parse_look(text, &look, error, sizeof(error))) {
                buf[0] = 0;
                screens_render(&look, buf, sizeof(buf));
                fprintf(f, "== %s\n%s\n", text, buf);
            }
        }
        if (f) {
            fprintf(f, "== target: the largest group, %d people around (%d,%d); treasury %d Dn\n", people, cx, cy,
                city_finance_treasury());
            fprintf(f, "== names\n%s\n", controls_menu());
            fclose(f);
        }
    }

    play c[MAX_CANDIDATES];
    int n = plays_candidates(c, MAX_CANDIDATES);
    int llm = chooser && strcmp(chooser, "llm") == 0 && run_month;
    int tryout = chooser && (strcmp(chooser, "tryout") == 0 || (llm && quarter % 4 == 0)) && run_month;
    int order[MAX_CANDIDATES], k = 0;
    static char scratch[8192];
    if (tryout) {
        // Each candidate alone on a copy of the city, months ahead; then every one that beats doing nothing, best first
        char copy[64];
        snprintf(copy, sizeof(copy), "fork_tryout_%d.svx", (int) getpid());
        if (game_file_write_saved_game(copy)) {
            for (int i = 0; i < n; i++) {
                scratch[0] = 0;
                plays_execute(&c[i], scratch, sizeof(scratch));
                int slow = c[i].kind == PLAY_INDUSTRY || c[i].kind == PLAY_EXPORT || c[i].kind == PLAY_ROUTE ||
                    c[i].kind == PLAY_TAX;
                int months_ahead = llm ? (slow ? 12 : tryout_months) : tryout_months;
                c[i].months = months_ahead;
                for (int m = 0; m < months_ahead; m++) {
                    run_month();
                }
                c[i].score = plays_score();
                c[i].level = plays_house_level();
                c[i].treasury = city_finance_treasury();
                game_file_load_saved_game(copy);
            }
            if (llm) { // doing nothing 12 months ahead too, the baseline for the slow plays
                for (int m = 0; m < 12; m++) {
                    run_month();
                }
                llm_plan.nothing12_level = plays_house_level();
                llm_plan.nothing12_treasury = city_finance_treasury();
                game_file_load_saved_game(copy);
            }
            remove(copy);
        }
        if (llm) {
            llm_year(quarter, c, n, tryout_months);
        }
    }
    if (llm) {
        k = llm_order(c, n, order);
    } else if (tryout) {
        for (int i = 1; i < n; i++) {
            if (c[i].kind == PLAY_MONEY) {
                order[k++] = i; // a guardrail: it runs whatever the tryout says, before anything is spent
            }
        }
        int first = k;
        for (int i = 1; i < n; i++) {
            if (c[i].kind != PLAY_MONEY && c[i].score > c[0].score + 0.05) {
                order[k++] = i;
            }
        }
        for (int a = first; a < k; a++) {
            for (int b = a + 1; b < k; b++) {
                if (c[order[b]].score > c[order[a]].score) {
                    int t = order[a];
                    order[a] = order[b];
                    order[b] = t;
                }
            }
        }
    } else {
        int urgent = risk_count(1) > 0;
        for (int rank = 0; rank < 4; rank++) {
            for (int i = 1; i < n; i++) {
                if (rule_rank(&c[i], urgent) == rank) {
                    order[k++] = i;
                }
            }
        }
    }
    static char report[12288];
    report[0] = 0;
    int spent = 0;
    cJSON *line = cJSON_CreateObject();
    cJSON_AddNumberToObject(line, "quarter", quarter + 1);
    cJSON *list = cJSON_AddArrayToObject(line, "candidates");
    for (int i = 0; i < n; i++) {
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "play", c[i].label);
        if (tryout) {
            cJSON_AddNumberToObject(o, "score", (double) ((int) (c[i].score * 10)) / 10.0);
        }
        cJSON_AddItemToArray(list, o);
    }
    cJSON *done = cJSON_AddArrayToObject(line, "done");
    for (int j = 0; j < k; j++) {
        int keep = (tryout || llm) ? city_finance_estimated_wages() / 2 : city_finance_estimated_wages(); // rule: a year's wages
        int reserve = keep > RESERVE ? keep : RESERVE;
        if (city_finance_treasury() < reserve && c[order[j]].kind != PLAY_MONEY && c[order[j]].kind != PLAY_TRADE) {
            append(report, sizeof(report), "- the rest waits: the treasury is at its reserve (%d Dn).\n", reserve);
            break;
        }
        if (llm && c[order[j]].kind != PLAY_MONEY && llm_plan.spent >= llm_plan.budget) {
            append(report, sizeof(report), "- the rest waits: this year's budget (%d Dn) is spent.\n", llm_plan.budget);
            break;
        }
        size_t mark = strlen(report);
        int cost = plays_execute(&c[order[j]], report, sizeof(report));
        spent += cost;
        if (llm) {
            llm_plan.spent += cost;
            char first[120] = "";
            sscanf(report + mark, "- %119[^\n]", first);
            append(llm_plan.done, sizeof(llm_plan.done), "- Q%d %s (%d Dn): %s\n", quarter % 4 + 1,
                c[order[j]].label, cost, first[0] ? first : "nothing to report");
        }
        cJSON_AddItemToArray(done, cJSON_CreateString(c[order[j]].label));
    }
    cJSON_AddNumberToObject(line, "spent", spent);
    if (quarter % 4 == 0) {
        const finance_overview *f = city_finance_overview_last_year();
        cJSON *bk = cJSON_AddObjectToObject(line, "books");
        cJSON_AddNumberToObject(bk, "taxes", f->income.taxes);
        cJSON_AddNumberToObject(bk, "exports", f->income.exports);
        cJSON_AddNumberToObject(bk, "wages", f->expenses.wages);
        cJSON_AddNumberToObject(bk, "construction", f->expenses.construction);
        cJSON_AddNumberToObject(bk, "imports", f->expenses.imports);
        cJSON_AddNumberToObject(bk, "salary", f->expenses.salary);
        cJSON_AddNumberToObject(bk, "sundries", f->expenses.sundries);
        cJSON_AddNumberToObject(bk, "tribute", f->expenses.tribute);
        cJSON_AddNumberToObject(bk, "interest", f->expenses.interest);
        cJSON_AddNumberToObject(bk, "stolen", city_data.finance.stolen_last_year);
        cJSON_AddNumberToObject(bk, "tax_rate", city_finance_tax_percentage());
        cJSON_AddNumberToObject(bk, "mood", city_sentiment());
    }
    cJSON_AddStringToObject(line, "report", report);
    char *text = cJSON_PrintUnformatted(line);
    printf("%s\n", text);
    fflush(stdout);
    cJSON_free(text);
    cJSON_Delete(line);
}
