#include "fork/duty.h"

#include "fork/controls.h"

#include "building/building.h"
#include "building/industry.h"
#include "building/properties.h"
#include "building/monument.h"
#include "core/lang.h"
#include "game/resource.h"
#include "map/building.h"
#include "map/grid.h"
#include "map/routing.h"
#include "map/routing_terrain.h"
#include "map/terrain.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TILES (GRID_SIZE * GRID_SIZE)
#define HOUSE_RADIUS 2 // a walker serves the houses within two tiles of the road it is on (figuretype/service.c)
#define MAX_NETS 1024

static const int STEP_X[] = { 0, 1, 0, -1 };
static const int STEP_Y[] = { -1, 0, 1, 0 };

static int queue[TILES];
static short from_house[TILES];    // duty_aim: steps + 1
static short from_building[TILES]; // the building being judged: steps + 1
static short net_of[TILES];        // the road networks, numbered here so that a look leaves the game's own alone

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

int duty_on(void)
{
    const char *v = getenv("FORK_DUTY");
    return v && strcmp(v, "1") == 0;
}

/** The screens answer; with "look" they do and the builds stay as they were. */
static int look_on(void)
{
    const char *v = getenv("FORK_DUTY");
    return duty_on() || (v && strcmp(v, "look") == 0);
}

duty_kind_of duty_kind(int type)
{
    switch (type) {
        case BUILDING_MARKET: case BUILDING_TAVERN:
        case BUILDING_THEATER: case BUILDING_AMPHITHEATER: case BUILDING_ARENA: case BUILDING_COLOSSEUM:
        case BUILDING_HIPPODROME:
        case BUILDING_SCHOOL: case BUILDING_LIBRARY: case BUILDING_ACADEMY:
        case BUILDING_BATHHOUSE: case BUILDING_BARBER: case BUILDING_DOCTOR: case BUILDING_HOSPITAL:
        case BUILDING_FORUM: case BUILDING_SENATE:
            return DUTY_SERVICE;
        case BUILDING_WHARF:
            return DUTY_PRODUCER;
        case BUILDING_CITY_MINT:
            return DUTY_NONE; // its coins go to the treasury
        default:
            break;
    }
    if (building_is_small_temple(type) || building_is_large_temple(type) || building_is_grand_temple(type)) {
        return DUTY_SERVICE;
    }
    if (building_is_farm(type) || building_is_raw_resource_producer(type)) {
        return DUTY_PRODUCER;
    }
    return building_is_workshop(type) ? DUTY_WORKSHOP : DUTY_NONE;
}

static int is_road(int x, int y)
{
    if (!map_grid_is_inside(x, y, 1)) {
        return 0;
    }
    int offset = map_grid_offset(x, y); // the routing knows the ways through granaries and gates
    return map_terrain_is(offset, TERRAIN_ROAD) || map_routing_citizen_is_road(offset);
}

static int seed(short *steps, int tail, int x, int y)
{
    if (is_road(x, y) && !steps[map_grid_offset(x, y)]) {
        steps[map_grid_offset(x, y)] = 1;
        queue[tail++] = y * GRID_SIZE + x;
    }
    return tail;
}

// The road tiles that touch the plot's sides, without the corners
static int seed_ring(short *steps, int tail, int x, int y, int size)
{
    for (int i = 0; i < size; i++) {
        tail = seed(steps, tail, x + i, y - 1);
        tail = seed(steps, tail, x + i, y + size);
        tail = seed(steps, tail, x - 1, y + i);
        tail = seed(steps, tail, x + size, y + i);
    }
    return tail;
}

static int seed_building(short *steps, int tail, building *b)
{
    b = building_main(b);
    for (int guard = 0; b->id && guard < 20; guard++) {
        tail = seed_ring(steps, tail, b->x, b->y, b->size ? b->size : 1);
        if (b->next_part_building_id <= 0) {
            break;
        }
        b = building_get(b->next_part_building_id);
    }
    return tail;
}

static int walk(short *steps, int tail) // from the seeds in the queue; returns the road tiles reached
{
    for (int head = 0; head < tail; head++) {
        int x = queue[head] % GRID_SIZE, y = queue[head] / GRID_SIZE;
        int n = steps[map_grid_offset(x, y)];
        if (n > DUTY_STEPS) {
            continue;
        }
        for (int d = 0; d < 4; d++) {
            int nx = x + STEP_X[d], ny = y + STEP_Y[d];
            if (is_road(nx, ny) && !steps[map_grid_offset(nx, ny)]) {
                steps[map_grid_offset(nx, ny)] = (short) (n + 1);
                queue[tail++] = ny * GRID_SIZE + nx;
            }
        }
    }
    return tail;
}

static building *house_at(int x, int y)
{
    if (!map_grid_is_inside(x, y, 1)) {
        return 0;
    }
    int id = map_building_at(map_grid_offset(x, y));
    building *b = id ? building_get(id) : 0;
    return b && b->state == BUILDING_STATE_IN_USE && building_is_house(b->type) ? b : 0;
}

static building *nearest_house(int x, int y)
{
    building *best = house_at(x, y);
    if (best) {
        return best;
    }
    int best_distance = 1 << 30;
    for (int i = 1; i < building_count(); i++) {
        building *b = building_get(i);
        if (b->state != BUILDING_STATE_IN_USE || !building_is_house(b->type)) {
            continue;
        }
        int distance = abs(b->x - x) + abs(b->y - y);
        if (distance < best_distance) {
            best_distance = distance;
            best = b;
        }
    }
    return best;
}

static int aim(int x, int y)
{
    building *h = nearest_house(x, y);
    if (!h) {
        return 0;
    }
    memset(from_house, 0, sizeof(from_house));
    int size = h->size ? h->size : 1, tail = 0;
    for (int ty = h->y - HOUSE_RADIUS; ty < h->y + size + HOUSE_RADIUS; ty++) {
        for (int tx = h->x - HOUSE_RADIUS; tx < h->x + size + HOUSE_RADIUS; tx++) {
            tail = seed(from_house, tail, tx, ty);
        }
    }
    walk(from_house, tail);
    return 1;
}

int duty_aim(int x, int y)
{
    return duty_on() && aim(x, y);
}

int duty_steps_to(int x, int y)
{
    return map_grid_is_inside(x, y, 1) ? from_house[map_grid_offset(x, y)] - 1 : -1;
}

int duty_plot_reaches(int x, int y, int size)
{
    for (int i = 0; i < size; i++) {
        if (duty_steps_to(x + i, y - 1) >= 0 || duty_steps_to(x + i, y + size) >= 0 ||
            duty_steps_to(x - 1, y + i) >= 0 || duty_steps_to(x + size, y + i) >= 0) {
            return 1;
        }
    }
    return 0;
}

static int building_reaches(building *b) // the house of duty_aim
{
    b = building_main(b);
    for (int guard = 0; b->id && guard < 20; guard++) {
        if (duty_plot_reaches(b->x, b->y, b->size ? b->size : 1)) {
            return 1;
        }
        if (b->next_part_building_id <= 0) {
            break;
        }
        b = building_get(b->next_part_building_id);
    }
    return 0;
}

static int houses_from(int tail) // whether a house is served from the roads walked from the seeds in the queue
{
    tail = walk(from_building, tail);
    for (int i = 0; i < tail; i++) {
        int x = queue[i] % GRID_SIZE, y = queue[i] / GRID_SIZE;
        for (int dy = -HOUSE_RADIUS; dy <= HOUSE_RADIUS; dy++) {
            for (int dx = -HOUSE_RADIUS; dx <= HOUSE_RADIUS; dx++) {
                if (house_at(x + dx, y + dy)) {
                    return 1;
                }
            }
        }
    }
    return 0;
}

static int carts_pass(int x, int y) // carts also use the highways
{
    return is_road(x, y) || (map_grid_is_inside(x, y, 1) &&
        map_terrain_is(map_grid_offset(x, y), TERRAIN_HIGHWAY | TERRAIN_ACCESS_RAMP));
}

static void number_networks(void)
{
    memset(net_of, 0, sizeof(net_of));
    int n = 0;
    for (int y = 0; y < map_grid_height(); y++) {
        for (int x = 0; x < map_grid_width(); x++) {
            if (!carts_pass(x, y) || net_of[map_grid_offset(x, y)] || n >= MAX_NETS - 1) {
                continue;
            }
            int tail = 0;
            net_of[map_grid_offset(x, y)] = (short) ++n;
            queue[tail++] = y * GRID_SIZE + x;
            for (int head = 0; head < tail; head++) {
                for (int d = 0; d < 4; d++) {
                    int nx = queue[head] % GRID_SIZE + STEP_X[d], ny = queue[head] / GRID_SIZE + STEP_Y[d];
                    if (carts_pass(nx, ny) && !net_of[map_grid_offset(nx, ny)]) {
                        net_of[map_grid_offset(nx, ny)] = (short) n;
                        queue[tail++] = ny * GRID_SIZE + nx;
                    }
                }
            }
        }
    }
}

static int ring_on(int x, int y, int size, int net) // net 0: the first network beside the plot
{
    for (int i = 0; i < size; i++) {
        const int xs[] = { x + i, x + i, x - 1, x + size }, ys[] = { y - 1, y + size, y + i, y + i };
        for (int k = 0; k < 4; k++) {
            int here = map_grid_is_inside(xs[k], ys[k], 1) ? net_of[map_grid_offset(xs[k], ys[k])] : 0;
            if (here && (!net || here == net)) {
                return here;
            }
        }
    }
    return 0;
}

static int building_on(building *b, int net)
{
    b = building_main(b);
    for (int guard = 0; b->id && guard < 20; guard++) {
        int here = ring_on(b->x, b->y, b->size ? b->size : 1, net);
        if (here) {
            return here;
        }
        if (b->next_part_building_id <= 0) {
            break;
        }
        b = building_get(b->next_part_building_id);
    }
    return 0;
}

static int main_net(void) // the network with the most buildings on it
{
    static int count[MAX_NETS];
    memset(count, 0, sizeof(count));
    int best = 0;
    for (int i = 1; i < building_count(); i++) {
        building *b = building_get(i);
        if (b->state == BUILDING_STATE_IN_USE && b == building_main(b)) {
            int net = building_on(b, 0);
            if (net && ++count[net] > count[best]) {
                best = net;
            }
        }
    }
    return best;
}

static int food_in(const building *b)
{
    int n = 0;
    for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        n += resource_is_food(r) ? b->resources[r] : 0;
    }
    return n;
}

static int storage_on(building_type storage, int net, int with_food)
{
    for (building *b = building_first_of_type(storage); net && b; b = b->next_of_type) {
        if (b->state == BUILDING_STATE_IN_USE && b == building_main(b) && building_on(b, net) &&
            (!with_food || food_in(b) > 0)) {
            return 1;
        }
    }
    return 0;
}

static building_type storage_for(int type)
{
    return type == BUILDING_WHARF || (duty_kind(type) == DUTY_PRODUCER &&
        resource_is_food(resource_get_from_industry(type))) ? BUILDING_GRANARY : BUILDING_WAREHOUSE;
}

void duty_note(int type, int x, int y, int size, char *report, size_t rsize)
{
    duty_kind_of kind = duty_on() ? duty_kind(type) : DUTY_NONE;
    if (kind == DUTY_SERVICE) {
        memset(from_building, 0, sizeof(from_building));
        int tail = seed_ring(from_building, 0, x, y, size);
        if (!houses_from(tail)) {
            append(report, rsize, "  note: no houses within reach of its walkers\n");
        }
    } else if (kind != DUTY_NONE) {
        building_type storage = storage_for(type);
        number_networks();
        if (!storage_on(storage, ring_on(x, y, size, 0), 0)) {
            append(report, rsize, storage == BUILDING_GRANARY ?
                "  note: no granary on its roads, so nothing it grows can be fetched\n" :
                "  note: no warehouse on its roads\n");
        }
    }
}

static int working_type(const building *b) // in use, and a monument only when it is finished
{
    return b->state == BUILDING_STATE_IN_USE &&
        (!building_monument_is_monument(b) || b->monument.phase == MONUMENT_FINISHED);
}

static int shown_net;

void duty_roads_begin(void)
{
    number_networks();
    shown_net = main_net();
}

char duty_road_char(int x, int y)
{
    if (!carts_pass(x, y)) {
        int offset = map_grid_offset(x, y);
        return !map_grid_is_inside(x, y, 1) ? '.' : map_routing_can_build_road(offset, 0) ? '+' :
            map_routing_can_build_road(offset, 1) ? 't' : '.';
    }
    if (net_of[map_grid_offset(x, y)] != shown_net) {
        return is_road(x, y) ? '-' : ':';
    }
    return is_road(x, y) ? '=' : '#';
}

void duty_why(const char *name, int x, int y, char *buf, size_t size)
{
    int type = controls_type_named(name);
    append(buf, size, "WHY %s (%d,%d): ", name, x, y);
    if (!look_on() || duty_kind(type) != DUTY_SERVICE) {
        append(buf, size, "BUILD - %s.\n", !look_on() ? "the check is switched off" : !type ? "no building has that name" :
            "its walkers do not serve houses, so its reach is not judged");
        return;
    }
    if (!aim(x, y)) {
        append(buf, size, "BUILD - the city has no house.\n");
        return;
    }
    building *h = nearest_house(x, y);
    int reaching = 0, staffed = 0, with_food = 0, granary = 0;
    building *shown = 0, *staffed_one = 0;
    number_networks();
    for (building *b = building_first_of_type(type); b; b = b->next_of_type) {
        if (!working_type(b) || b != building_main(b) || !building_reaches(b)) {
            continue;
        }
        reaching++;
        shown = shown ? shown : b;
        if (b->num_workers <= 0) {
            continue;
        }
        staffed_one = staffed++ ? staffed_one : b;
        if (type == BUILDING_MARKET) {
            if (food_in(b) > 0) {
                staffed_one = with_food++ ? staffed_one : b;
            } else if (!with_food && !granary && storage_on(BUILDING_GRANARY, building_on(b, 0), 1)) {
                granary = 1;
                staffed_one = b;
            }
        }
    }
    shown = staffed_one ? staffed_one : shown;
    duty_code code = duty_choose(type == BUILDING_MARKET, reaching, staffed, with_food, granary);
    append(buf, size, "%s - ", duty_code_name(code));
    if (code == DUTY_BUILD) {
        append(buf, size, "no %s reaches the house at (%d,%d) within %d steps by road.\n", name, h->x, h->y, DUTY_STEPS);
        return;
    }
    append(buf, size, "the %s at (%d,%d) reaches the house at (%d,%d) %s.\n", name, shown->x, shown->y, h->x, h->y,
        code == DUTY_WORKERS ? "but has no workers" :
        code == DUTY_STOCK ? "but holds no food, though a granary on its roads has some" :
        code == DUTY_GROW ? "but holds no food, and no granary on its roads has any" : "and works");
}

static int holds_nothing(const building *b)
{
    for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        if (b->resources[r] > 0) {
            return 0;
        }
    }
    return 1;
}

static const char *idle_reason(building *b, int city_net)
{
    duty_kind_of kind = duty_kind(b->type);
    int net = building_on(b, city_net);
    if (!net) {
        return "no road to the city";
    }
    if (kind == DUTY_SERVICE) {
        memset(from_building, 0, sizeof(from_building));
        int tail = seed_building(from_building, 0, b);
        if (!houses_from(tail)) {
            return "no houses in reach";
        }
    } else if (!storage_on(storage_for(b->type), net, 0)) {
        return "no storage on its roads";
    }
    if (b->num_workers <= 0 && model_get_building(b->type)->laborers > 0) {
        return "no workers";
    }
    return b->type == BUILDING_MARKET && holds_nothing(b) ? "no stock" : 0;
}

void duty_idle(char *buf, size_t size)
{
    static char lines[32768];
    lines[0] = 0;
    int n = 0, workers = 0, city_net = 0;
    if (look_on()) {
        number_networks();
        city_net = main_net();
    }
    for (int i = 1; look_on() && i < building_count(); i++) {
        building *b = building_get(i);
        int shut = b->state == BUILDING_STATE_MOTHBALLED;
        if (b != building_main(b) || (!shut && (!working_type(b) || duty_kind(b->type) == DUTY_NONE))) {
            continue;
        }
        const char *why = shut ? "shut" : idle_reason(b, city_net);
        if (why) {
            const char *name = controls_type_name(b->type);
            n++;
            workers += b->num_workers;
            append(lines, sizeof(lines), "- %s at (%d,%d): %s\n",
                *name == '?' ? (const char *) lang_get_building_type_string(b->type) : name, b->x, b->y, why);
        }
    }
    append(buf, size, "Idle: %d buildings, %d workers.\n%s", n, workers, lines);
}
