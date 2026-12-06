#include "fork/holding_vanilla.h"

#include "fork/holding_play.h"
#include "fork/holding_sim.h"

#include "building/building.h"
#include "building/construction.h"
#include "building/construction_building.h"
#include "building/properties.h"
#include "building/type.h"
#include "city/finance.h"
#include "city/labor.h"
#include "map/building.h"
#include "map/grid.h"
#include "map/terrain.h"
#include "map/tiles.h"
#include "scenario/allowed_building.h"

#include "cJSON/cJSON.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define MAP_MAX 72
#define MAX_ORDERS 12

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

// ---- The overlay map: what the player reads off the screen and the water overlay ----

static int is_dry(const building *b)
{
    int reason = b->data.house.evolve_text_id;
    return reason == 1 || reason == 2; // lacks a well / lacks a fountain (house_evolution.c)
}

static char building_char(const building *b)
{
    building_type t = b->type;
    if (b->house_size) {
        return is_dry(b) ? 'H' : 'h';
    }
    switch (t) {
        case BUILDING_WELL: return 'W';
        case BUILDING_FOUNTAIN: return 'F';
        case BUILDING_RESERVOIR: return 'R';
        case BUILDING_PREFECTURE: return 'P';
        case BUILDING_ENGINEERS_POST: return 'E';
        case BUILDING_MARKET: return 'M';
        case BUILDING_GRANARY: return 'G';
        case BUILDING_WAREHOUSE: case BUILDING_WAREHOUSE_SPACE: return 'S';
        case BUILDING_DOCTOR: case BUILDING_BARBER: case BUILDING_BATHHOUSE: case BUILDING_HOSPITAL: return 'D';
        case BUILDING_FORUM: case BUILDING_SENATE: return 'X';
        default: break;
    }
    if (building_is_small_temple(t) || building_is_large_temple(t)) {
        return 'T';
    }
    if (t >= BUILDING_WHEAT_FARM && t <= BUILDING_PIG_FARM) {
        return 'f';
    }
    if ((t >= BUILDING_MARBLE_QUARRY && t <= BUILDING_CLAY_PIT) ||
        (t >= BUILDING_WINE_WORKSHOP && t <= BUILDING_POTTERY_WORKSHOP)) {
        return 'I';
    }
    return 'b';
}

static char tile_char(int x, int y)
{
    int offset = map_grid_offset(x, y);
    int id = map_building_at(offset);
    if (id) {
        building *b = building_get(id);
        if (b->state == BUILDING_STATE_RUBBLE) {
            return 'x';
        }
        if (b->state == BUILDING_STATE_IN_USE) {
            return building_char(b);
        }
    }
    if (map_terrain_is(offset, TERRAIN_AQUEDUCT)) {
        return 'a';
    }
    if (map_terrain_is(offset, TERRAIN_ROAD)) {
        return '=';
    }
    if (map_terrain_is(offset, TERRAIN_WATER)) {
        return '~';
    }
    if (map_terrain_is(offset, TERRAIN_ROCK)) {
        return '^';
    }
    if (map_terrain_is(offset, TERRAIN_TREE | TERRAIN_SHRUB)) {
        return 't';
    }
    if (map_terrain_is(offset, TERRAIN_RUBBLE)) {
        return 'x';
    }
    if (map_terrain_is(offset, TERRAIN_BUILDING | TERRAIN_GARDEN | TERRAIN_WALL | TERRAIN_ELEVATION |
        TERRAIN_ACCESS_RAMP)) {
        return 'b';
    }
    if (map_terrain_is(offset, TERRAIN_RESERVOIR_RANGE)) {
        return ',';
    }
    if (map_terrain_is(offset, TERRAIN_MEADOW)) {
        return 'm';
    }
    return '.';
}

static void map_window(int *x0, int *y0, int *x1, int *y1)
{
    int min_x = map_grid_width(), min_y = map_grid_height(), max_x = 0, max_y = 0;
    long sum_x = 0, sum_y = 0, n = 0;
    for (int i = 1; i < building_count(); i++) {
        building *b = building_get(i);
        if (b->state != BUILDING_STATE_IN_USE || !b->grid_offset) {
            continue;
        }
        if (b->x < min_x) min_x = b->x;
        if (b->y < min_y) min_y = b->y;
        if (b->x > max_x) max_x = b->x;
        if (b->y > max_y) max_y = b->y;
        if (b->house_size) {
            sum_x += b->x;
            sum_y += b->y;
            n++;
        }
    }
    min_x -= 4; min_y -= 4; max_x += 6; max_y += 6;
    if (max_x - min_x + 1 > MAP_MAX || max_y - min_y + 1 > MAP_MAX) {
        // Too large: a window around the houses
        int cx = n ? (int) (sum_x / n) : (min_x + max_x) / 2;
        int cy = n ? (int) (sum_y / n) : (min_y + max_y) / 2;
        if (max_x - min_x + 1 > MAP_MAX) {
            min_x = cx - MAP_MAX / 2;
            max_x = min_x + MAP_MAX - 1;
        }
        if (max_y - min_y + 1 > MAP_MAX) {
            min_y = cy - MAP_MAX / 2;
            max_y = min_y + MAP_MAX - 1;
        }
    }
    if (min_x < 0) min_x = 0;
    if (min_y < 0) min_y = 0;
    if (max_x >= map_grid_width()) max_x = map_grid_width() - 1;
    if (max_y >= map_grid_height()) max_y = map_grid_height() - 1;
    *x0 = min_x; *y0 = min_y; *x1 = max_x; *y1 = max_y;
}

static void overlay_map(char *buf, size_t size)
{
    int x0, y0, x1, y1;
    map_window(&x0, &y0, &x1, &y1);
    append(buf, size, "Map of the city, x %d-%d (columns), y %d-%d (rows). Each row starts with its y; the two header "
        "lines give each column's x (tens, then units).\nLegend: . clear land, , clear land a fountain would water "
        "(reservoir range), m meadow, = road, a aqueduct, ~ water, ^ rock, t trees, x ruin, h house with water, "
        "H house lacking water, W well, F fountain, R reservoir, P prefecture, E engineer, M market, G granary, "
        "S warehouse, D health, T temple, X forum/senate, f farm, I industry, b other building.\n", x0, x1, y0, y1);
    append(buf, size, "     ");
    for (int x = x0; x <= x1; x++) {
        append(buf, size, "%d", (x / 10) % 10);
    }
    append(buf, size, "\n     ");
    for (int x = x0; x <= x1; x++) {
        append(buf, size, "%d", x % 10);
    }
    append(buf, size, "\n");
    for (int y = y0; y <= y1; y++) {
        append(buf, size, "y%3d ", y);
        for (int x = x0; x <= x1; x++) {
            append(buf, size, "%c", tile_char(x, y));
        }
        append(buf, size, "\n");
    }
}

static void problem_lists(char *buf, size_t size)
{
    // Dry houses, biggest first, with where they stand
    int shown = 0;
    int used[4096] = { 0 };
    append(buf, size, "Houses lacking water (x,y people):");
    for (int k = 0; k < 30; k++) {
        int best = 0, best_pop = 0;
        for (int i = 1; i < building_count() && i < 4096; i++) {
            building *b = building_get(i);
            if (!used[i] && b->state == BUILDING_STATE_IN_USE && b->house_size && b->house_population > best_pop &&
                is_dry(b)) {
                best = i;
                best_pop = b->house_population;
            }
        }
        if (!best) {
            break;
        }
        used[best] = 1;
        building *b = building_get(best);
        append(buf, size, " (%d,%d %d)", b->x, b->y, b->house_population);
        shown++;
    }
    append(buf, size, shown ? "\n" : " none\n");
    append(buf, size, "Buildings at high fire risk (x,y):");
    shown = 0;
    for (int i = 1; i < building_count() && shown < 12; i++) {
        building *b = building_get(i);
        if (b->state == BUILDING_STATE_IN_USE && b->fire_risk >= 50) {
            append(buf, size, " (%d,%d)", b->x, b->y);
            shown++;
        }
    }
    append(buf, size, shown ? "\n" : " none\n");
    append(buf, size, "Buildings near collapse (x,y):");
    shown = 0;
    for (int i = 1; i < building_count() && shown < 12; i++) {
        building *b = building_get(i);
        if (b->state == BUILDING_STATE_IN_USE && b->damage_risk >= 100) {
            append(buf, size, " (%d,%d)", b->x, b->y);
            shown++;
        }
    }
    append(buf, size, shown ? "\n" : " none\n");
}

void holding_vanilla_briefing(char *buf, size_t size)
{
    holding_play_briefing(buf, size, 0, 0); // the advisors' figures, what houses lack, buildings, stores
    problem_lists(buf, size);
    overlay_map(buf, size);
}

// ---- Rules and orders ----

const char *holding_vanilla_rules(void)
{
    return
        "You govern a Roman city in the game Caesar III for its owner, who left you in charge. Each quarter (three "
        "months) you read the advisors' report and the map, and give orders with the player's own tools at exact "
        "map tiles. The game carries them out by its own rules and charges the treasury; it refuses what a player "
        "could not do and tells you why.\n"
        "How the city works:\n"
        "- People live in houses that start as vacant lots and grow by themselves while their needs are met: "
        "water (a well waters houses within 2 tiles of it, enough for tents and shacks; casae and better need a "
        "fountain, which waters houses within about 4 tiles but only works on land in a reservoir's range, shown "
        "as , on the map), food (farms -> granary -> market -> houses), then temples, entertainment, education, "
        "health (doctor, barber, bathhouse), and goods from the market. The house lines say what holds houses back.\n"
        "- Houses need a road within 2 tiles, and every service reaches houses only by walkers on the roads: "
        "markets, prefects, engineers, doctors and temples serve the houses along the roads near them.\n"
        "- New houses fill only while the city is attractive and has work and food. Industry, wells and farms make "
        "nearby land less desirable for good houses; temples and statues make it more.\n"
        "- Every working building needs workers from the houses. Idle workers mean build workplaces; too few "
        "workers mean build houses, or the city decays.\n"
        "- Raw materials need the right land: farms on meadow (m), clay pits by water, mines and quarries next to "
        "rock, timber yards by trees. Workshops need their raw material through a warehouse.\n"
        "- Taxes come only from houses a forum's or senate's tax collector reaches.\n"
        "Orders: answer with JSON only, at most 12 orders, within the treasury:\n"
        "{\"orders\":[{\"do\":\"build\",\"what\":\"well\",\"x\":40,\"y\":31},{\"do\":\"road\",\"x1\":30,\"y1\":20,"
        "\"x2\":30,\"y2\":34},{\"do\":\"housing\",\"x1\":31,\"y1\":20,\"x2\":33,\"y2\":26},{\"do\":\"clear\",\"x1\":"
        "10,\"y1\":5,\"x2\":12,\"y2\":7},{\"do\":\"aqueduct\",\"x1\":..,\"y1\":..,\"x2\":..,\"y2\":..},{\"do\":"
        "\"repair\"},{\"do\":\"festival\"},{\"do\":\"tax\",\"value\":8},{\"do\":\"wages\",\"value\":30},{\"do\":"
        "\"priority\",\"what\":\"fire|collapse|health\"}],\"why\":\"one sentence\"}\n"
        "build: x,y is the building's north (top-left) tile; it covers its size in tiles towards larger x and y and "
        "needs that land clear (. , or m). road, aqueduct: the game routes them between the two tiles as a player "
        "drags them. housing: vacant lots on every clear tile of the rectangle (10 Dn each). clear: removes trees, "
        "rock rubble or buildings in the rectangle (demolishing costs). Building names: well, fountain, reservoir "
        "(3x3, needs an aqueduct from water or to sit by water), wheat_farm, vegetable_farm, fruit_farm, "
        "olive_farm, vines_farm, pig_farm, clay_pit, timber_yard, iron_mine, marble_quarry, pottery_workshop, "
        "furniture_workshop, oil_workshop, wine_workshop, weapons_workshop, market, granary, warehouse, prefecture, "
        "engineers_post, doctor, barber, bathhouse, hospital, school, library, theater, actor_colony, amphitheater, "
        "gladiator_school, temple_ceres, temple_neptune, temple_mercury, temple_mars, temple_venus, forum, "
        "small_statue. An empty list is a valid answer.";
}

static int json_int(const cJSON *o, const char *key, int fallback)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, key);
    return cJSON_IsNumber(v) ? v->valueint : fallback;
}

static const char *json_string(const cJSON *o, const char *key)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, key);
    return cJSON_IsString(v) ? v->valuestring : "";
}

static const char *why_not_clear(int x, int y, int size)
{
    for (int dy = 0; dy < size; dy++) {
        for (int dx = 0; dx < size; dx++) {
            if (!map_grid_is_inside(x + dx, y + dy, 1)) {
                return "off the map";
            }
            int offset = map_grid_offset(x + dx, y + dy);
            if (map_terrain_is(offset, TERRAIN_BUILDING)) return "a building stands there";
            if (map_terrain_is(offset, TERRAIN_ROAD)) return "a road runs there";
            if (map_terrain_is(offset, TERRAIN_WATER)) return "water";
            if (map_terrain_is(offset, TERRAIN_ROCK)) return "rock";
            if (map_terrain_is(offset, TERRAIN_TREE | TERRAIN_SHRUB)) return "trees (clear them first)";
            if (map_terrain_is(offset, TERRAIN_NOT_CLEAR)) return "the land is not clear";
        }
    }
    return 0;
}

static int houses_near(int x, int y, int radius, int dry_only)
{
    int n = 0;
    for (int i = 1; i < building_count(); i++) {
        building *b = building_get(i);
        if (b->state == BUILDING_STATE_IN_USE && b->house_size && b->x >= x - radius && b->x <= x + radius &&
            b->y >= y - radius && b->y <= y + radius && (!dry_only || is_dry(b))) {
            n++;
        }
    }
    return n;
}

static void build_one(const char *name, int x, int y, char *report, size_t size)
{
    building_type type = holding_play_buildable_type(name);
    if (type == BUILDING_NONE) {
        append(report, size, "- build %s: not a building you can order.\n", name);
        return;
    }
    if (!scenario_allowed_building(type)) {
        append(report, size, "- %s: not allowed in this province.\n", name);
        return;
    }
    int cost = model_get_building(type)->cost;
    if (city_finance_treasury() < cost) {
        append(report, size, "- %s at (%d,%d): not enough money.\n", name, x, y);
        return;
    }
    int bsize = building_properties_for_type(type)->size;
    const char *blocked = why_not_clear(x, y, bsize);
    if (blocked) {
        append(report, size, "- %s at (%d,%d) refused: %s.\n", name, x, y, blocked);
        return;
    }
    int warning = 0;
    building_construction_set_type(type, 0);
    int ok = building_construction_can_place_on_terrain(x, y, &warning);
    if (ok) {
        ok = building_construction_place_building(type, x, y, 1);
    }
    building_construction_clear_type();
    if (!ok) {
        append(report, size, "- %s at (%d,%d) refused by the game (the land it needs is not there).\n", name, x, y);
        return;
    }
    city_finance_process_construction(cost);
    append(report, size, "- built a %s at (%d,%d) for %d Dn", name, x, y, cost);
    if (type == BUILDING_WELL) {
        append(report, size, "; houses within 2 tiles: %d, of them lacking water before: %d",
            houses_near(x, y, 2, 0), houses_near(x, y, 2, 1));
    } else if (type == BUILDING_FOUNTAIN) {
        if (map_terrain_is(map_grid_offset(x, y), TERRAIN_RESERVOIR_RANGE)) {
            append(report, size, "; it has water; houses within 4 tiles: %d", houses_near(x, y, 4, 0));
        } else {
            append(report, size, "; it is DRY (outside any reservoir's range) and waters nothing");
        }
    }
    if (!map_terrain_exists_tile_in_radius_with_type(x, y, bsize, 2, TERRAIN_ROAD)) {
        append(report, size, "; no road within 2 tiles, so no walker serves or staffs it");
    }
    append(report, size, ".\n");
}

static void drag(building_type type, const char *label, const cJSON *order, char *report, size_t size)
{
    int x1 = json_int(order, "x1", -1), y1 = json_int(order, "y1", -1);
    int x2 = json_int(order, "x2", x1), y2 = json_int(order, "y2", y1);
    if (!map_grid_is_inside(x1, y1, 1) || !map_grid_is_inside(x2, y2, 1)) {
        append(report, size, "- %s: the tiles are off the map.\n", label);
        return;
    }
    int before = city_finance_treasury();
    building_construction_set_type(type, 0);
    building_construction_start(x1, y1, map_grid_offset(x1, y1));
    building_construction_update(x2, y2, map_grid_offset(x2, y2));
    building_construction_place();
    building_construction_clear_type();
    int spent = before - city_finance_treasury();
    if (spent > 0) {
        append(report, size, "- %s from (%d,%d) to (%d,%d): done for %d Dn.\n", label, x1, y1, x2, y2, spent);
    } else {
        append(report, size, "- %s from (%d,%d) to (%d,%d): nothing was placed (the game found no way or no "
            "clear land).\n", label, x1, y1, x2, y2);
    }
}

int holding_vanilla_execute(const char *answer, char *report, size_t size)
{
    report[0] = 0;
    const char *start = answer ? strchr(answer, '{') : 0;
    const char *end = answer ? strrchr(answer, '}') : 0;
    cJSON *root = start && end > start ? cJSON_ParseWithLength(start, (size_t) (end - start + 1)) : 0;
    const cJSON *orders = root ? cJSON_GetObjectItemCaseSensitive(root, "orders") : 0;
    if (!cJSON_IsArray(orders)) {
        append(report, size, "- your answer was not the JSON asked for; nothing was done.\n");
        cJSON_Delete(root);
        return 0;
    }
    int k = 0;
    const cJSON *order;
    cJSON_ArrayForEach(order, orders) {
        if (k++ >= MAX_ORDERS) {
            append(report, size, "- orders past the twelfth were ignored.\n");
            break;
        }
        const char *what = json_string(order, "do");
        if (strcmp(what, "build") == 0) {
            build_one(json_string(order, "what"), json_int(order, "x", -1), json_int(order, "y", -1), report, size);
        } else if (strcmp(what, "road") == 0) {
            drag(BUILDING_ROAD, "road", order, report, size);
        } else if (strcmp(what, "aqueduct") == 0) {
            drag(BUILDING_AQUEDUCT, "aqueduct", order, report, size);
        } else if (strcmp(what, "housing") == 0) {
            drag(BUILDING_HOUSE_VACANT_LOT, "housing", order, report, size);
        } else if (strcmp(what, "clear") == 0) {
            drag(BUILDING_CLEAR_LAND, "clearing", order, report, size);
        } else {
            // repair, festival, tax, wages, priority: the same as the site-based governor's
            cJSON *one = cJSON_CreateObject();
            cJSON *list = cJSON_AddArrayToObject(one, "orders");
            cJSON_AddItemToArray(list, cJSON_Duplicate(order, 1));
            char *text = cJSON_PrintUnformatted(one);
            char sub[512];
            holding_play_execute(text, 0, 0, sub, sizeof(sub));
            append(report, size, "%s", sub);
            cJSON_free(text);
            cJSON_Delete(one);
        }
    }
    const char *why = json_string(root, "why");
    if (why[0]) {
        append(report, size, "Your reason: %s\n", why);
    }
    cJSON_Delete(root);
    return k;
}
