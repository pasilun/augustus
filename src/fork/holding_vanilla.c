#include "fork/holding_vanilla.h"

#include "fork/agent_parse.h"
#include "fork/holding_advisors.h"
#include "fork/holding_play.h"
#include "fork/holding_sim.h"

#include "building/building.h"
#include "building/construction.h"
#include "building/construction_building.h"
#include "building/dock.h"
#include "building/properties.h"
#include "building/type.h"
#include "city/buildings.h"
#include "city/finance.h"
#include "city/labor.h"
#include "figure/formation.h"
#include "map/building.h"
#include "map/grid.h"
#include "map/road_access.h"
#include "map/terrain.h"
#include "map/tiles.h"
#include "map/water.h"
#include "map/water_supply.h"
#include "scenario/allowed_building.h"

#include "cJSON/cJSON.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define MAP_MAX 72
#define MAX_ORDERS 12
#define FIRE_WATCH 30
#define COLLAPSE_WATCH 60
#define AIM_RADIUS 3
#define WATER_RADIUS 6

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

// Will decline for lack of water (house_evolution.c: 1 a well, 2 a fountain).
static int is_dry(building *b)
{
    int reason = holding_play_house_reason(b);
    return reason == 1 || reason == 2;
}

// Cannot grow for lack of water (31 a well, 32 a fountain).
static int wants_water(building *b)
{
    int reason = holding_play_house_reason(b);
    return reason == 31 || reason == 32;
}

static char building_char(building *b)
{
    building_type t = b->type;
    if (b->house_size) {
        return is_dry(b) ? 'H' : wants_water(b) ? 'g' : 'h';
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

char holding_vanilla_tile_char(int x, int y)
{
    int offset = map_grid_offset(x, y);
    if (map_terrain_is(offset, TERRAIN_AQUEDUCT) && map_terrain_is(offset, TERRAIN_ROAD | TERRAIN_HIGHWAY)) {
        return map_terrain_is(offset, TERRAIN_ROAD) ? '=' : '#'; // people walk below it
    }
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
    if (map_terrain_is(offset, TERRAIN_ELEVATION) && !map_terrain_is(offset, TERRAIN_ACCESS_RAMP)) {
        return 'b'; // a cliff, also where trees stand on it: they can't be cleared
    }
    if (map_terrain_is(offset, TERRAIN_TREE | TERRAIN_SHRUB)) {
        return 't';
    }
    if (map_terrain_is(offset, TERRAIN_RUBBLE)) {
        return 'x';
    }
    if (map_terrain_is(offset, TERRAIN_ACCESS_RAMP)) {
        return '/';
    }
    if (map_terrain_is(offset, TERRAIN_BUILDING | TERRAIN_GARDEN | TERRAIN_WALL)) {
        return 'b';
    }
    if (map_terrain_is(offset, TERRAIN_HIGHWAY)) {
        return '#';
    }
    if (map_terrain_is(offset, TERRAIN_MARSHLAND | TERRAIN_BEACH)) {
        return 'k';
    }
    if (map_terrain_is(offset, TERRAIN_RESERVOIR_RANGE)) {
        return ',';
    }
    if (map_terrain_is(offset, TERRAIN_MEADOW)) {
        return 'm';
    }
    return '.';
}

const char *holding_vanilla_why_not_clear(int x, int y, int size);
#define why_not_clear holding_vanilla_why_not_clear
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

void holding_vanilla_city_window(int *x0, int *y0, int *x1, int *y1)
{
    map_window(x0, y0, x1, y1);
}

static void overlay_map(char *buf, size_t size)
{
    int x0, y0, x1, y1;
    map_window(&x0, &y0, &x1, &y1);
    append(buf, size, "Map of the city, x %d-%d (columns), y %d-%d (rows). Each row starts with its y; the two header "
        "lines give each column's x (tens, then units).\nLegend: . clear land, , clear land a fountain would water "
        "(reservoir range), m meadow, = road, # highway (not clear land), k marsh or beach, a aqueduct, / stairs up a cliff, ~ water, ^ rock, t trees, x ruin, h house with water, "
        "H house that will decline for lack of water, g house that needs better water to grow, W well, F fountain, R reservoir, P prefecture, E engineer, M market, G granary, "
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
            append(buf, size, "%c", holding_vanilla_tile_char(x, y));
        }
        append(buf, size, "\n");
    }
}

// Houses matching a test, biggest first, with where they stand.
static void house_list(char *buf, size_t size, int (*test)(building *), const char *title)
{
    static unsigned char used[8192];
    memset(used, 0, sizeof(used));
    int shown = 0;
    append(buf, size, "%s:", title);
    for (int k = 0; k < 25; k++) {
        int best = 0, best_pop = 0;
        for (int i = 1; i < building_count() && i < 8192; i++) {
            building *b = building_get(i);
            if (!used[i] && b->state == BUILDING_STATE_IN_USE && b->house_size && b->house_population > best_pop &&
                test(b)) {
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
}

// Open land beside a road, where a workplace could stand: the biggest plots first, none overlapping, so the
// governor aims at land the game will accept.
static void open_plots(char *buf, size_t size)
{
    int x0, y0, x1, y1;
    map_window(&x0, &y0, &x1, &y1);
    int px[24], py[24], ps[24], n = 0;
    for (int plot = 3; plot >= 2; plot--) {
        for (int y = y0; y <= y1 && n < 24; y++) {
            for (int x = x0; x <= x1 && n < 24; x++) {
                int clash = 0;
                for (int i = 0; i < n && !clash; i++) {
                    clash = x < px[i] + ps[i] + 1 && px[i] < x + plot + 1 && y < py[i] + ps[i] + 1 &&
                        py[i] < y + plot + 1;
                }
                map_point road;
                if (clash || !map_grid_is_inside(x, y, plot) || why_not_clear(x, y, plot) ||
                    !map_has_road_access(x, y, plot, &road)) {
                    continue;
                }
                px[n] = x;
                py[n] = y;
                ps[n] = plot;
                n++;
            }
        }
    }
    append(buf, size, "Open land beside a road, where a workplace can stand (x,y size; 3 fits 3x3 and smaller):");
    for (int i = 0; i < n; i++) {
        append(buf, size, " (%d,%d %d%s)", px[i], py[i], ps[i],
            map_terrain_is(map_grid_offset(px[i], py[i]), TERRAIN_RESERVOIR_RANGE) ? " watered" : "");
    }
    append(buf, size, n ? "\n" : " none: clear trees or build a road to open land first\n");
}

// Risk building up, as the player's fire and damage overlays show it: a building catches fire at 100 and
// collapses at 200 unless a prefect or engineer passes. Listed early enough to act on.
int holding_vanilla_fire_watch(const building *b)
{
    return b->state == BUILDING_STATE_IN_USE && b->fire_risk >= FIRE_WATCH;
}

int holding_vanilla_collapse_watch(const building *b)
{
    return b->state == BUILDING_STATE_IN_USE && b->damage_risk >= COLLAPSE_WATCH;
}

static void risk_list(char *buf, size_t size, int collapse)
{
    building_type guard = collapse ? BUILDING_ENGINEERS_POST : BUILDING_PREFECTURE;
    int guards = 0;
    for (building *g = building_first_of_type(guard); g; g = g->next_of_type) {
        guards += g->state == BUILDING_STATE_IN_USE;
    }
    if (!guards) {
        append(buf, size, collapse ? "DANGER: the city has no engineers' post; every building's damage grows until it "
            "collapses.\n" : "DANGER: the city has no prefecture; every building's fire risk grows until it burns.\n");
    }
    static unsigned char used[8192];
    memset(used, 0, sizeof(used));
    int count = 0;
    for (int i = 1; i < building_count(); i++) {
        building *b = building_get(i);
        count += collapse ? holding_vanilla_collapse_watch(b) : holding_vanilla_fire_watch(b);
    }
    append(buf, size, collapse ? "Damage building up (an engineer must pass; collapse at 200): %d buildings" :
        "Fire risk building up (a prefect must pass; fire at 100): %d buildings", count);
    for (int k = 0; k < 12 && k < count; k++) {
        int best = 0, worst = -1;
        for (int i = 1; i < building_count() && i < 8192; i++) {
            building *b = building_get(i);
            int risk = collapse ? b->damage_risk : b->fire_risk;
            if (!used[i] && (collapse ? holding_vanilla_collapse_watch(b) : holding_vanilla_fire_watch(b)) &&
                risk > worst) {
                best = i;
                worst = risk;
            }
        }
        if (!best) {
            break;
        }
        used[best] = 1;
        building *b = building_get(best);
        append(buf, size, "%s (%d,%d %d)", k ? "" : ", the worst:", b->x, b->y, worst);
    }
    append(buf, size, ".\n");
}

static void problem_lists(char *buf, size_t size)
{
    int fountains = 0, unstaffed = 0;
    for (building *f = building_first_of_type(BUILDING_FOUNTAIN); f; f = f->next_of_type) {
        if (f->state == BUILDING_STATE_IN_USE) {
            fountains++;
            unstaffed += f->num_workers == 0;
        }
    }
    if (unstaffed) {
        append(buf, size, "WATER WARNING: %d of %d fountains have no workers and give no water; the casae they "
            "served fall back to tents. Build houses for workers, or set labour priority to water.\n", unstaffed,
            fountains);
    }
    house_list(buf, size, is_dry, "Houses that WILL DECLINE for lack of water (x,y people)");
    house_list(buf, size, wants_water, "Houses that are fine but cannot grow without better water (a fountain, "
        "or a well for tents) (x,y people)");
    open_plots(buf, size);
    risk_list(buf, size, 0);
    risk_list(buf, size, 1);
}

void holding_vanilla_briefing(char *buf, size_t size)
{
    holding_play_briefing(buf, size, 0, 0); // the advisors' figures, what houses lack, buildings, stores
    holding_advisors_report(buf, size);
    problem_lists(buf, size);
    overlay_map(buf, size);
}

// ---- Rules and orders ----

const char *holding_vanilla_rules(void)
{
    return
        "You govern a Roman city in the game Caesar III for its owner, who left you in charge. Every few months "
        "you read the advisors' report and the map, and give orders with the player's own tools aimed at "
        "map tiles. The game carries them out by its own rules and charges the treasury; it refuses what a player "
        "could not do and tells you why.\n"
        "How the city works:\n"
        "- People live in houses that start as vacant lots and grow by themselves while their needs are met: "
        "water (a well waters houses within 2 tiles of it, enough for tents and shacks; casae and better need a "
        "fountain, which waters houses within about 4 tiles but only on land in a reservoir's range, shown "
        "as , on the map, and only while it has its workers), food (farms -> granary -> market -> houses), then temples, entertainment, education, "
        "health (doctor, barber, bathhouse), and goods from the market. The house lines say what holds houses back.\n"
        "- Only houses marked as WILL DECLINE are losing people. A house that cannot grow is not in danger: it "
        "grows when you give it what it lacks, and stays as it is if you do nothing. Every new building takes workers "
        "and land from the houses, so build only what answers a need the advisors or the houses name; doing nothing "
        "is often the best order.\n"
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
        "{\"orders\":[{\"do\":\"build\",\"what\":\"market\",\"x\":40,\"y\":31},{\"do\":\"water\",\"x\":52,\"y\":44},{\"do\":\"road\",\"x1\":30,\"y1\":20,"
        "\"x2\":30,\"y2\":34},{\"do\":\"housing\",\"x1\":31,\"y1\":20,\"x2\":33,\"y2\":26},{\"do\":\"clear\",\"x1\":"
        "10,\"y1\":5,\"x2\":12,\"y2\":7},{\"do\":\"aqueduct\",\"x1\":..,\"y1\":..,\"x2\":..,\"y2\":..},{\"do\":"
        "\"repair\"},{\"do\":\"festival\"},{\"do\":\"tax\",\"value\":8},{\"do\":\"wages\",\"value\":30},{\"do\":"
        "\"priority\",\"what\":\"water|fire|collapse|health\"}],\"why\":\"one sentence\"}\n"
        "build: aim at a tile with x,y (the building's north, top-left, corner); the game builds on the best plot "
        "within 3 tiles that the land allows (wells and fountains where they reach the most houses that lack water) "
        "and reports where it built and what it reaches. water: the "
        "game waters the thirsty houses near x,y with a fountain where a reservoir's water reaches, otherwise a "
        "well, wherever within 6 tiles it reaches most of them. road, aqueduct: the game routes them between the "
        "two tiles as a player drags them. housing: vacant lots on every clear tile of the rectangle (10 Dn each). "
        "clear: removes trees, "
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

const char *holding_vanilla_why_not_clear(int x, int y, int size)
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

// Houses near a tile. need: 0 every house, 1 houses a well would help (they lack a well), 2 houses a fountain
// would help (they lack a well or a fountain).
static int houses_near(int x, int y, int radius, int need)
{
    int n = 0;
    for (int i = 1; i < building_count(); i++) {
        building *b = building_get(i);
        if (b->state != BUILDING_STATE_IN_USE || !b->house_size || b->x < x - radius || b->x > x + radius ||
            b->y < y - radius || b->y > y + radius) {
            continue;
        }
        int reason = holding_play_house_reason(b);
        int well_helps = reason == 1 || reason == 31;
        int fountain_helps = well_helps || reason == 2 || reason == 32;
        if (need == 0 || (need == 1 && well_helps) || (need == 2 && fountain_helps)) {
            n++;
        }
    }
    return n;
}

int holding_vanilla_fort_turn(int x, int y)
{
    for (int turn = 0; turn < AGENT_FORT_TURNS; turn++) {
        int dx, dy;
        agent_fort_ground(turn, &dx, &dy);
        if (!why_not_clear(x + dx, y + dy, AGENT_FORT_GROUND_SIZE) &&
            !map_tiles_exists_outskirts(x + dx, y + dy, AGENT_FORT_GROUND_SIZE)) {
            return turn;
        }
    }
    return -1;
}

// The land rules of a fort beyond its own nine tiles: the ground beside it, and nothing military on the outskirts
static const char *why_no_fort(int x, int y, int size)
{
    if (map_tiles_exists_outskirts(x, y, size)) {
        return "the game allows no military buildings on the outskirts of the map";
    }
    return holding_vanilla_fort_turn(x, y) < 0 ?
        "its 4x4 training ground must be clear on one side of the fort, and no side is" : 0;
}

const char *holding_vanilla_city_refuses(building_type type)
{
    if (!building_is_fort(type)) {
        return 0;
    }
    if (formation_get_num_legions_cached() >= formation_get_max_legions()) {
        return "the city has all the legions the game allows";
    }
    return city_buildings_has_mess_hall() ? 0 : "a fort needs a supply_post (mess hall) in the city first";
}

int holding_vanilla_on_shore(building_type type)
{
    return type == BUILDING_DOCK || type == BUILDING_WHARF || type == BUILDING_SHIPYARD;
}

const char *holding_vanilla_why_not(building_type type, int x, int y, int size)
{
    if (holding_vanilla_on_shore(type)) { // half of it stands in the water: the game's own shore check, not a dry plot
        int absolute, relative;
        return map_grid_is_inside(x, y, size) && !map_water_determine_orientation(x, y, size, 0, &absolute, &relative, 1, 0) &&
            (type != BUILDING_DOCK || building_dock_is_connected_to_open_water(x, y)) ? 0 : "it has to stand on the shore of open water";
    }
    const char *why = why_not_clear(x, y, size);
    if (why) {
        return why;
    }
    if (building_is_fort(type)) {
        return why_no_fort(x, y, size);
    }
    return holding_vanilla_land_suits(type, x, y) ? 0 : "the game does not allow it on this land";
}

int holding_vanilla_size(building_type type)
{
    const building_properties *p = building_properties_for_type(type);
    return type == BUILDING_WAREHOUSE ? 3 : p && p->size > 0 ? p->size : 1;
}

int holding_vanilla_fits(building_type type, int x, int y, int size)
{
    return !holding_vanilla_why_not(type, x, y, size);
}

// The game's own land rules (meadow for farms, water for clay pits, rock for quarries and mines, trees for timber
// yards...) without asking whether the plot is clear: for plots that will be cleared first
int holding_vanilla_land_suits(building_type type, int x, int y)
{
    if (building_is_fort(type)) { // only the fort's own plot is ever cleared for it, so its ground must be clear now
        return !why_no_fort(x, y, building_properties_for_type(type)->size);
    }
    int warning = 0;
    building_construction_set_type(type, 0);
    int ok = building_construction_can_place_on_terrain(x, y, &warning);
    building_construction_clear_type();
    return ok;
}

// What a plot is worth for this building: water buildings by the thirsty houses they reach, everything else
// only by being near the aim. -1: the plot would be useless (a fountain without a reservoir's water).
static int plot_value(building_type type, int x, int y)
{
    if (type == BUILDING_WELL) {
        return houses_near(x, y, 2, 1) * 10 + houses_near(x, y, 2, 0);
    }
    if (type == BUILDING_FOUNTAIN) {
        if (!map_terrain_is(map_grid_offset(x, y), TERRAIN_RESERVOIR_RANGE)) {
            return -1;
        }
        return houses_near(x, y, 4, 2) * 10 + houses_near(x, y, 4, 0);
    }
    return 0;
}

// The aimed tile first, then rings around it out to the radius: the plot that fits and is worth most, nearest
// first among equals. Returns its value, or -2 when nothing fits.
static int find_plot(building_type type, int ax, int ay, int radius, int *out_x, int *out_y)
{
    int size = holding_vanilla_size(type);
    int best = -2;
    for (int r = 0; r <= radius; r++) {
        for (int dy = -r; dy <= r; dy++) {
            for (int dx = -r; dx <= r; dx++) {
                if (dx != -r && dx != r && dy != -r && dy != r) {
                    continue; // ring only
                }
                int x = ax + dx, y = ay + dy;
                if (!map_grid_is_inside(x, y, size) || !holding_vanilla_fits(type, x, y, size)) {
                    continue;
                }
                map_point road;
                if (model_get_building(type)->laborers && !map_has_road_access(x, y, size, &road)) {
                    continue; // nobody would come to work there
                }
                int value = plot_value(type, x, y);
                if (value > best) {
                    best = value;
                    *out_x = x;
                    *out_y = y;
                }
            }
        }
    }
    return best;
}

// What stands in the way, without inviting a demolition: a cleared house loses its people.
static void report_in_the_way(int x, int y, int radius, char *report, size_t size)
{
    int houses = 0, people = 0;
    for (int i = 1; i < building_count(); i++) {
        building *b = building_get(i);
        if (b->state == BUILDING_STATE_IN_USE && b->house_size && b->x >= x - radius && b->x <= x + radius &&
            b->y >= y - radius && b->y <= y + radius) {
            houses++;
            people += b->house_population;
        }
    }
    if (houses) {
        append(report, size, " The land there is built up: %d houses with %d people. Clearing a house loses its "
            "people, so aim at open land instead.", houses, people);
    }
}

static void report_water(int x, int y, building_type type, char *report, size_t size)
{
    map_water_supply_update_reservoir_fountain();
    building *b = building_get(map_building_at(map_grid_offset(x, y)));
    if (type == BUILDING_RESERVOIR) {
        append(report, size, b->has_water_access ? "; it is full and waters the land around it (,)" :
            "; it is EMPTY: lead an aqueduct to it from water or from a full reservoir");
    } else if (type == BUILDING_FOUNTAIN) {
        append(report, size, "; it stands in a full reservoir's range, so it gives water once its %d workers "
            "arrive", model_get_building(BUILDING_FOUNTAIN)->laborers);
    }
}

static void place_at(building_type type, const char *name, int ax, int ay, int x, int y, char *report, size_t size)
{
    int cost = model_get_building(type)->cost;
    int bsize = holding_vanilla_size(type);
    building_construction_set_type(type, 0);
    int ok = building_construction_place_building(type, x, y, 1);
    building_construction_clear_type();
    if (!ok) {
        append(report, size, "- %s near (%d,%d) refused by the game.\n", name, ax, ay);
        return;
    }
    city_finance_process_construction(cost);
    append(report, size, "- built a %s at (%d,%d) for %d Dn", name, x, y, cost);
    if (x != ax || y != ay) {
        append(report, size, " (you aimed at (%d,%d))", ax, ay);
    }
    if (type == BUILDING_WELL) {
        append(report, size, "; houses within 2 tiles: %d, of them lacking a well before: %d",
            houses_near(x, y, 2, 0), houses_near(x, y, 2, 1));
    } else if (type == BUILDING_FOUNTAIN) {
        append(report, size, "; houses within 4 tiles: %d, of them short of water before: %d",
            houses_near(x, y, 4, 0), houses_near(x, y, 4, 2));
    }
    if (type == BUILDING_FOUNTAIN || type == BUILDING_RESERVOIR) {
        report_water(x, y, type, report, size);
    }
    if (type != BUILDING_WELL && type != BUILDING_RESERVOIR &&
        !map_terrain_exists_tile_in_radius_with_type(x, y, bsize, 2, TERRAIN_ROAD)) {
        append(report, size, "; no road within 2 tiles, so no walker serves or staffs it");
    }
    append(report, size, ".\n");
}

static int can_pay(building_type type, const char *name, int x, int y, char *report, size_t size)
{
    if (!scenario_allowed_building(type)) {
        append(report, size, "- %s: not allowed in this province.\n", name);
        return 0;
    }
    if (city_finance_treasury() < model_get_building(type)->cost) {
        append(report, size, "- %s near (%d,%d): not enough money.\n", name, x, y);
        return 0;
    }
    return 1;
}

// build: aim near a tile; the game takes the best plot within 3 tiles that the land allows.
static void build_one(const char *name, int ax, int ay, char *report, size_t size)
{
    building_type type = holding_play_buildable_type(name);
    if (type == BUILDING_NONE) {
        append(report, size, "- build %s: not a building you can order.\n", name);
        return;
    }
    if (!can_pay(type, name, ax, ay, report, size)) {
        return;
    }
    int x = 0, y = 0;
    int value = find_plot(type, ax, ay, AIM_RADIUS, &x, &y);
    if (value == -2) {
        const char *blocked = map_grid_is_inside(ax, ay, 1) ?
            why_not_clear(ax, ay, building_properties_for_type(type)->size) : "off the map";
        append(report, size, "- %s near (%d,%d): no plot within %d tiles fits it with a road beside it (at the aim: %s).", name, ax, ay,
            AIM_RADIUS, blocked ? blocked : "the game's placement rules");
        const char *land = type == BUILDING_CLAY_PIT ? "a clay pit needs open water next to it" :
            (type == BUILDING_IRON_MINE || type == BUILDING_MARBLE_QUARRY) ? "it needs rock (^) next to it" :
            type == BUILDING_TIMBER_YARD ? "it needs trees (t) next to it" :
            (type >= BUILDING_WHEAT_FARM && type <= BUILDING_PIG_FARM) ? "a farm needs meadow (m)" : 0;
        if (land) {
            append(report, size, " Note: %s; aim at such land on the map.", land);
        }
        report_in_the_way(ax, ay, AIM_RADIUS, report, size);
        append(report, size, "\n");
        return;
    }
    if (value == -1) {
        append(report, size, "- fountain near (%d,%d): no land within %d tiles is in a reservoir's range (,), so a "
            "fountain there would stay dry. Build a reservoir and an aqueduct first, or a well.\n", ax, ay,
            AIM_RADIUS);
        return;
    }
    place_at(type, name, ax, ay, x, y, report, size);
}

// water: the player's own answer to thirsty houses near a tile: a fountain where a reservoir's water reaches,
// otherwise a well, wherever within 6 tiles it reaches the most houses that lack water.
static void water_near(int ax, int ay, char *report, size_t size)
{
    int fx = 0, fy = 0, wx = 0, wy = 0;
    int fountain = scenario_allowed_building(BUILDING_FOUNTAIN) ?
        find_plot(BUILDING_FOUNTAIN, ax, ay, WATER_RADIUS, &fx, &fy) : -2;
    int well = scenario_allowed_building(BUILDING_WELL) ? find_plot(BUILDING_WELL, ax, ay, WATER_RADIUS, &wx, &wy) : -2;
    if (fountain < 10 && well < 10) {
        append(report, size, "- water near (%d,%d): no free plot within %d tiles would reach a house that lacks "
            "water.", ax, ay, WATER_RADIUS);
        report_in_the_way(ax, ay, 2, report, size);
        append(report, size, "\n");
        return;
    }
    if (fountain >= well) {
        if (can_pay(BUILDING_FOUNTAIN, "fountain", ax, ay, report, size)) {
            place_at(BUILDING_FOUNTAIN, "fountain", ax, ay, fx, fy, report, size);
        }
    } else if (can_pay(BUILDING_WELL, "well", ax, ay, report, size)) {
        place_at(BUILDING_WELL, "well", ax, ay, wx, wy, report, size);
    }
}

// Every tile of a straight line is road already
static int road_all_along(int x1, int y1, int x2, int y2)
{
    if (x1 != x2 && y1 != y2) {
        return 0;
    }
    for (int y = y1 < y2 ? y1 : y2; y <= (y1 < y2 ? y2 : y1); y++) {
        for (int x = x1 < x2 ? x1 : x2; x <= (x1 < x2 ? x2 : x1); x++) {
            if (!map_terrain_is(map_grid_offset(x, y), TERRAIN_ROAD)) {
                return 0;
            }
        }
    }
    return 1;
}

void holding_vanilla_drag(building_type type, const char *label, const cJSON *order, char *report, size_t size)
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
    } else if (type == BUILDING_ROAD && road_all_along(x1, y1, x2, y2)) {
        append(report, size, "- %s from (%d,%d) to (%d,%d): already there, 0 Dn.\n", label, x1, y1, x2, y2);
    } else {
        append(report, size, "- %s from (%d,%d) to (%d,%d): nothing was placed", label, x1, y1, x2, y2);
        if (type == BUILDING_AQUEDUCT) {
            const char *start = why_not_clear(x1, y1, 1), *end = why_not_clear(x2, y2, 1);
            append(report, size, " (start: %s; end: %s). An aqueduct is dragged like a road: it runs over clear "
                "land and crosses roads, but not buildings, water or rock, and ends on a reservoir's edge or "
                "the tile beside it; lay it in short legs along open land", start ? start : "clear",
                end ? end : "clear");
        } else {
            append(report, size, " (the game found no way or no clear land)");
        }
        append(report, size, ".\n");
    }
}

static void report_reservoirs(char *report, size_t size)
{
    map_water_supply_update_reservoir_fountain();
    int full = 0, empty = 0;
    for (building *b = building_first_of_type(BUILDING_RESERVOIR); b; b = b->next_of_type) {
        if (b->state == BUILDING_STATE_IN_USE) {
            if (b->has_water_access) {
                full++;
            } else {
                empty++;
            }
        }
    }
    append(report, size, "  Reservoirs now: %d full, %d empty.\n", full, empty);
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
        } else if (strcmp(what, "water") == 0) {
            water_near(json_int(order, "x", -1), json_int(order, "y", -1), report, size);
        } else if (strcmp(what, "road") == 0) {
            holding_vanilla_drag(BUILDING_ROAD, "road", order, report, size);
        } else if (strcmp(what, "aqueduct") == 0) {
            holding_vanilla_drag(BUILDING_AQUEDUCT, "aqueduct", order, report, size);
            report_reservoirs(report, size);
        } else if (strcmp(what, "housing") == 0) {
            holding_vanilla_drag(BUILDING_HOUSE_VACANT_LOT, "housing", order, report, size);
        } else if (strcmp(what, "clear") == 0) {
            holding_vanilla_drag(BUILDING_CLEAR_LAND, "clearing", order, report, size);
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
