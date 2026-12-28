#include "fork/controls.h"
#include "fork/duty.h"
#include "fork/plays.h"

#include "fork/holding_play.h"
#include "fork/holding_vanilla.h"

#include "building/building.h"
#include "building/construction.h"
#include "building/construction_building.h"
#include "building/menu.h"
#include "building/properties.h"
#include "building/rotation.h"
#include "building/storage.h"
#include "building/type.h"
#include "city/constants.h"
#include "city/emperor.h"
#include "city/gods.h"
#include "city/ratings.h"
#include "city/sentiment.h"
#include "city/health.h"
#include "building/destruction.h"
#include "building/granary.h"
#include "city/map.h"
#include "map/routing.h"
#include "scenario/invasion.h"
#include "city/festival.h"
#include "city/finance.h"
#include "city/labor.h"
#include "city/resource.h"
#include "core/lang.h"
#include "game/file.h"
#include "empire/city.h"
#include "empire/type.h"
#include "game/resource.h"
#include "map/building.h"
#include "map/grid.h"
#include "map/road_access.h"
#include "map/terrain.h"
#include "scenario/allowed_building.h"

#include "cJSON/cJSON.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#ifndef _WIN32
#include <errno.h>
#include <sys/wait.h>
#endif

#define MAX_ORDERS 12
#define NAME_LENGTH 40
#define SUGGEST_RADIUS 8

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

// A game name as one lower-case word: "Small temple (Ceres)" -> "small_temple_ceres"
static void slug(const char *text, char *out, size_t size)
{
    size_t k = 0;
    int gap = 0;
    for (const char *p = text ? text : ""; *p && k + 1 < size; p++) {
        unsigned char c = (unsigned char) *p;
        if (isalnum(c)) {
            if (gap && k) {
                out[k++] = '_';
            }
            if (k + 1 < size) {
                out[k++] = (char) tolower(c);
            }
            gap = 0;
        } else {
            gap = 1;
        }
    }
    out[k] = 0;
}

// ---- The names the game allows here, from its own tables ----

typedef struct {
    building_type type;
    char name[NAME_LENGTH];
    int drag;
} named_type;

static struct {
    int ready;
    named_type types[BUILDING_TYPE_MAX];
    int n_types;
} names;

static int is_drag(building_type type)
{
    building_construction_set_type(type, 0);
    int drag = building_construction_is_updatable();
    building_construction_clear_type();
    return drag;
}

static void add_name(building_type type, int menu)
{
    if (names.n_types >= BUILDING_TYPE_MAX || type <= BUILDING_NONE ||
        (building_is_house(type) && type != BUILDING_HOUSE_VACANT_LOT) || !building_menu_is_enabled(type)) {
        return;
    }
    for (int i = 0; i < names.n_types; i++) {
        if (names.types[i].type == type) {
            return;
        }
    }
    const building_properties *props = building_properties_for_type(type);
    int drag = is_drag(type) || type == BUILDING_HOUSE_VACANT_LOT || type == BUILDING_WALL ||
        type == BUILDING_PLAZA || type == BUILDING_GARDENS;
    if (!props || (props->size <= 0 && !drag)) {
        return; // a menu heading, not a building
    }
    named_type *n = &names.types[names.n_types];
    char base[28];
    slug((const char *) lang_get_building_type_string(type), base, sizeof(base));
    if (type == BUILDING_HOUSE_VACANT_LOT) {
        snprintf(n->name, sizeof(n->name), "housing");
    } else if (menu == BUILD_MENU_FARMS) {
        snprintf(n->name, sizeof(n->name), "%s_farm", base);
    } else if (menu == BUILD_MENU_WORKSHOPS) {
        snprintf(n->name, sizeof(n->name), "%s_workshop", base);
    } else if (menu == BUILD_MENU_SMALL_TEMPLES) {
        snprintf(n->name, sizeof(n->name), "temple_%s", base);
    } else if (menu == BUILD_MENU_LARGE_TEMPLES) {
        snprintf(n->name, sizeof(n->name), "large_temple_%s", base);
    } else if (building_is_fort(type)) { // fort_legionaries, fort_javelin... as the game's own events call them
        snprintf(n->name, sizeof(n->name), "%s", props->event_data.attr);
    } else {
        snprintf(n->name, sizeof(n->name), "%s", base);
    }
    if (!base[0] && type != BUILDING_HOUSE_VACANT_LOT) {
        return;
    }
    for (int i = 0; i < names.n_types; i++) { // the same name twice: the second gets its number
        if (strcmp(names.types[i].name, n->name) == 0) {
            size_t len = strlen(n->name);
            snprintf(n->name + len, sizeof(n->name) - len, "_%d", (int) type);
            break;
        }
    }
    n->type = type;
    n->drag = drag;
    names.n_types++;
}

// What the player's build menu offers in this province, in the menu's order.
static void make_names(void)
{
    if (names.ready) {
        return;
    }
    names.ready = 1;
    building_menu_update();
    for (int menu = 0; menu < BUILD_MENU_MAX; menu++) {
        for (int item = 0; item < building_menu_count_all_items(menu); item++) {
            add_name(building_menu_type(menu, item), menu);
        }
    }
}

static const named_type *type_named(const char *name)
{
    make_names();
    char wanted[NAME_LENGTH];
    slug(name, wanted, sizeof(wanted));
    for (int i = 0; i < names.n_types; i++) {
        if (strcmp(names.types[i].name, wanted) == 0) {
            return &names.types[i];
        }
    }
    // The old orders' names (temple_ceres, engineers_post...) still work
    building_type old = holding_play_buildable_type(name);
    for (int i = 0; old != BUILDING_NONE && i < names.n_types; i++) {
        if (names.types[i].type == old) {
            return &names.types[i];
        }
    }
    // The game's own word in its event files, where the menu shows another (mess_hall: "Supply Post")
    for (int i = 0; wanted[0] && i < names.n_types; i++) {
        const char *attr = building_properties_for_type(names.types[i].type)->event_data.attr;
        if (!names.types[i].drag && attr && strcmp(attr, wanted) == 0) {
            return &names.types[i];
        }
    }
    return 0;
}

int controls_type_named(const char *name)
{
    const named_type *n = name ? type_named(name) : 0;
    if (!n && name && strlen(name) > 1 && name[strlen(name) - 1] == 's') { // "gardens" for "garden"
        char one[NAME_LENGTH];
        snprintf(one, sizeof(one), "%.*s", (int) strlen(name) - 1, name);
        n = type_named(one);
    }
    if (!n && name && strncmp(name, "garden", 6) == 0) {
        return BUILDING_GARDENS;
    }
    return n ? n->type : 0;
}

const char *controls_type_name(int type)
{
    make_names();
    for (int i = 0; i < names.n_types; i++) {
        if (names.types[i].type == type) {
            return names.types[i].name;
        }
    }
    return "?";
}

static const char *GODS[] = { "ceres", "neptune", "mercury", "mars", "venus" };

static int god_named(const char *name)
{
    for (int i = 0; i < 5; i++) {
        if (name && strstr(name, GODS[i])) {
            return i;
        }
    }
    return -1;
}

static resource_type good_named(const char *name)
{
    char wanted[NAME_LENGTH];
    slug(name, wanted, sizeof(wanted));
    for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        char good[NAME_LENGTH];
        slug((const char *) resource_get_data(r)->text, good, sizeof(good));
        if (wanted[0] && strcmp(good, wanted) == 0) {
            return r;
        }
    }
    return RESOURCE_NONE;
}

static int sector_named(const char *name)
{
    char wanted[NAME_LENGTH];
    slug(name, wanted, sizeof(wanted));
    if (!wanted[0]) {
        return -1;
    }
    static const struct { const char *alias; int sector; } ALIASES[] = {
        { "fire", 4 }, { "collapse", 2 }, { "engineers", 2 }, { "health", 7 }, { "education", 7 },
        { "religion", 8 }, { "temples", 8 }, { "governance", 8 }, { "food", 1 }, { "farms", 1 }, { "industry", 0 },
    };
    for (size_t i = 0; i < sizeof(ALIASES) / sizeof(ALIASES[0]); i++) {
        if (strcmp(wanted, ALIASES[i].alias) == 0) {
            return ALIASES[i].sector;
        }
    }
    for (int i = 0; i < 9; i++) {
        char sector[NAME_LENGTH];
        slug((const char *) lang_get_string(50, i + 1), sector, sizeof(sector));
        if (strstr(sector, wanted)) {
            return i;
        }
    }
    return -1;
}

static int trade_city_named(const char *name)
{
    char wanted[NAME_LENGTH];
    slug(name, wanted, sizeof(wanted));
    for (int i = 0; i < empire_city_get_array_size(); i++) {
        empire_city *c = empire_city_get(i);
        if (!c || !c->in_use || (c->type != EMPIRE_CITY_TRADE && c->type != EMPIRE_CITY_FUTURE_TRADE)) {
            continue;
        }
        char city[NAME_LENGTH];
        slug((const char *) empire_city_get_name(c), city, sizeof(city));
        if (wanted[0] && strcmp(city, wanted) == 0) {
            return i;
        }
    }
    return -1;
}

// ---- The orders sheet ----

const char *controls_menu(void)
{
    static char menu[12288];
    make_names();
    menu[0] = 0;
    append(menu, sizeof(menu), "ORDERS: answer {\"orders\":[...],\"notes\":\"...\",\"why\":\"one sentence\"} with at most %d "
        "orders, within the treasury. Each order is what a player does with the mouse; the game checks and charges "
        "it, and refuses what a player could not do, with its reason.\n", MAX_ORDERS);
    append(menu, sizeof(menu),
        "- {\"do\":\"build\",\"what\":NAME,\"x\":..,\"y\":..}: places the building with its north (top-left) corner exactly "
        "on that tile. If it does not fit, nothing is built and the game names the reason and the nearest plots "
        "where it fits with a road beside it.\n"
        "- {\"do\":\"drag\",\"what\":DRAG,\"x1\":..,\"y1\":..,\"x2\":..,\"y2\":..}: drags between the two tiles as a player "
        "does (roads and aqueducts find their way; housing, clearing, gardens and plazas fill the rectangle).\n"
        "- {\"do\":\"build\",\"type\":NAME,\"x\":..,\"y\":..,\"reach\":true}: finds the nearest plot anywhere its walkers would "
        "reach the target tile (about 20 tiles), not just beside it. The orders below also take the target as x, y.\n"
        "- {\"do\":\"clear_for\",\"type\":NAME,\"x\":..,\"y\":..,\"max_cost\":Dn}: clears the cheapest plot near the target that "
        "holds only trees, rubble, gardens or plazas (never houses or buildings), then builds there.\n"
        "- {\"do\":\"replace_houses\",\"type\":NAME,\"x\":..,\"y\":..,\"max_houses\":N}: for a building that fits nowhere in a "
        "dense core: demolishes at most N of the lowest-level houses covering the smallest plot near the target that has "
        "a road beside it, builds NAME there, and reports the houses and people removed. Judge it with try first.\n"
        "- {\"do\":\"demolish\",\"types\":[NAMES],\"x\":..,\"y\":..,\"radius\":R,\"max\":N}: clears those buildings near the "
        "target and reports what it removed and what it refused.\n"
        "- {\"do\":\"aqueduct\",\"from\":\"reservoir\",\"to\":\"target\",\"x\":..,\"y\":..}: lays an aqueduct from the nearest reservoir "
        "to the target and says whether it joined.\n"
        "- {\"do\":\"aqueduct\",\"from\":\"reservoir\",\"to\":\"reservoir\",\"x\":..,\"y\":..}: the reservoir whose corner is x,y, "
        "built if missing, and its aqueduct from the cheapest reservoir with water, in one go.\n"
        "- {\"do\":\"send_request\"}: sends every open request of Caesar's that the warehouses can fill now.\n"
        "- {\"do\":\"labour\",\"sector\":SECTOR,\"priority\":1-9 or 0 to remove}\n"
        "- {\"do\":\"festival\",\"god\":GOD,\"size\":\"small|large|grand\"}\n"
        "- {\"do\":\"open_route\",\"city\":CITY}: opens a trade route, paying its cost.\n"
        "- {\"do\":\"trade\",\"good\":GOOD,\"set\":\"import|export|none\",\"amount\":..}: export what is above the amount, "
        "or import up to it.\n"
        "- {\"do\":\"storage\",\"x\":..,\"y\":..,\"good\":GOOD or \"all\",\"set\":\"accept|refuse|get|keep\"}: a warehouse's or "
        "granary's order for a good.\n"
        "- {\"do\":\"switch\",\"x\":..,\"y\":..,\"on\":true|false}: a workplace on or off (off frees its workers).\n"
        "- {\"do\":\"tax\",\"value\":0-25}, {\"do\":\"wages\",\"value\":..}, {\"do\":\"salary\",\"rank\":0-10}, "
        "{\"do\":\"donate\",\"amount\":..} (from your savings), {\"do\":\"gift\",\"size\":\"modest|generous|lavish\"} (to "
        "Caesar, from your savings).\n"
        "- {\"do\":\"check\",\"plan\":[orders...]}: a dry run: the game tries the orders in turn on a copy of the city "
        "and reports each one, the total cost and the workers it needs, then puts the city back. Nothing is built.\n"
        "Orders that clear or tear down (clear_land, clear_for, replace_houses, demolish) are first played one month ahead "
        "on a copy of the city; if they cost many people, nothing of the answer is done and the reply says what it would "
        "cost. \"force\":true beside \"orders\" carries them out anyway.\n"
        "\"notes\" is your own ledger: your plan in a few lines; the game shows it back to you next turn. Add "
        "\"escalate\":\"reason\" to ask the strategist for new goals.\n");
    append(menu, sizeof(menu), "NAME (size, cost in Dn):");
    for (int i = 0; i < names.n_types; i++) {
        const named_type *n = &names.types[i];
        if (!n->drag) {
            append(menu, sizeof(menu), " %s (%d, %d);", n->name, holding_vanilla_size(n->type),
                model_get_building(n->type)->cost);
        }
    }
    append(menu, sizeof(menu), "\n(fort_*: a fort and its 4x4 training ground beside it, on whichever side is clear. It needs "
        "a supply_post (mess hall) in the city; its soldiers come from a barracks with workers, and each legionary "
        "takes a load of weapons, which an armory with workers fetches from the warehouses.)");
    append(menu, sizeof(menu), "\nDRAG:");
    for (int i = 0; i < names.n_types; i++) {
        if (names.types[i].drag) {
            append(menu, sizeof(menu), " %s;", names.types[i].name);
        }
    }
    append(menu, sizeof(menu), " road; clear_land\nSECTOR:");
    for (int i = 0; i < 9; i++) {
        char sector[NAME_LENGTH];
        slug((const char *) lang_get_string(50, i + 1), sector, sizeof(sector));
        append(menu, sizeof(menu), " %s;", sector);
    }
    append(menu, sizeof(menu), "\nGOD: ceres; neptune; mercury; mars; venus.\nGOOD:");
    for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        if (empire_can_produce_resource(r) || empire_can_import_resource_potentially(r) ||
            empire_can_export_resource_potentially(r)) {
            char good[NAME_LENGTH];
            slug((const char *) resource_get_data(r)->text, good, sizeof(good));
            append(menu, sizeof(menu), " %s;", good);
        }
    }
    append(menu, sizeof(menu), "\nCITY (trade routes on the empire map):");
    for (int i = 0; i < empire_city_get_array_size(); i++) {
        empire_city *c = empire_city_get(i);
        if (c && c->in_use && (c->type == EMPIRE_CITY_TRADE || c->type == EMPIRE_CITY_FUTURE_TRADE)) {
            char city[NAME_LENGTH];
            slug((const char *) empire_city_get_name(c), city, sizeof(city));
            append(menu, sizeof(menu), " %s;", city);
        }
    }
    append(menu, sizeof(menu), "\n");
    return menu;
}

// ---- Orders ----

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

static int needs_road(building_type type)
{
    return model_get_building(type)->laborers > 0 || building_is_house(type);
}

static int has_road(building_type type, int x, int y, int size)
{
    map_point road;
    return !needs_road(type) || map_has_road_access(x, y, size, &road);
}

// Where it would fit instead: the nearest plots the game accepts, with a road beside them when it needs workers.
static void suggest(building_type type, int x, int y, int size, char *report, size_t rsize)
{
    int found = 0;
    for (int r = 1; r <= SUGGEST_RADIUS && found < 3; r++) {
        for (int dy = -r; dy <= r && found < 3; dy++) {
            for (int dx = -r; dx <= r && found < 3; dx++) {
                if (abs(dx) != r && abs(dy) != r) {
                    continue; // the ring at distance r only
                }
                int px = x + dx, py = y + dy;
                if (map_grid_is_inside(px, py, size) && holding_vanilla_fits(type, px, py, size) &&
                    has_road(type, px, py, size)) {
                    append(report, rsize, "%s (%d,%d)", found ? "," : "; it fits at", px, py);
                    found++;
                }
            }
        }
    }
    if (!found) {
        append(report, rsize, "; no plot within %d tiles fits it%s", SUGGEST_RADIUS,
            building_is_fort(type) ? "" : " with a road beside it");
    }
}

void controls_suggest(int type, int x, int y, char *report, size_t size)
{
    suggest((building_type) type, x, y, holding_vanilla_size((building_type) type), report, size);
}

#define JOIN_ROAD_REACH 4 // a missing road this short is laid by the build order itself

// ---- The way in: the game removes every house that can no longer be reached from the map's entry point ----

static int in_copy; // running on a throwaway city (a dry run, or the try of one order)
static unsigned char *had_way; // by building id: a house with its way in before the plan
static int had_way_size, houses_cut;

static int has_way(const building *b) // the game's own test (building_maintenance_check_rome_access)
{
    int x = 0, y = 0;
    if (map_closest_road_within_radius(b->x, b->y, b->size, 2, &x, &y) &&
        map_routing_distance(map_grid_offset(x, y))) {
        return 1;
    }
    return map_closest_reachable_road_within_radius(b->x, b->y, b->size, 2, &x, &y);
}

// Counts the houses that had their way in at the last way_in_note and have lost it; only reads the city.
static int way_in_lost(void)
{
    const map_tile *entry = city_map_entry_point();
    map_routing_calculate_distances(entry->x, entry->y);
    int lost = 0;
    for (int i = 1; i < building_count() && i < had_way_size; i++) {
        building *b = building_get(i);
        lost += had_way[i] && b->state == BUILDING_STATE_IN_USE && b->house_size && !has_way(b);
    }
    return lost;
}

static void way_in_note(void)
{
    const map_tile *entry = city_map_entry_point();
    map_routing_calculate_distances(entry->x, entry->y);
    free(had_way);
    had_way_size = building_count();
    had_way = calloc(had_way_size, 1);
    houses_cut = 0;
    if (!had_way) {
        had_way_size = 0;
    }
    for (int i = 1; i < had_way_size; i++) {
        building *b = building_get(i);
        had_way[i] = b->state == BUILDING_STATE_IN_USE && b->house_size && has_way(b);
    }
}

static void refuse_way_in(int houses, char *report, size_t size)
{
    append(report, size, "- not built (way in): %d houses would lose their way to the road into the city.\n", houses);
}

static int places(const char *what) // orders that can put something in the way
{
    static const char *list[] = { "build", "drag", "road", "aqueduct", "housing", "wall", "clear", "clear_for",
        "demolish", "replace_houses" };
    for (size_t i = 0; i < sizeof(list) / sizeof(list[0]); i++) {
        if (strcmp(what, list[i]) == 0) {
            return 1;
        }
    }
    return 0;
}

static int placed_workers; // the workers the buildings placed since the last reset need (for the dry run)

static void build(const named_type *n, int x, int y, char *report, size_t size)
{
    int bsize = holding_vanilla_size(n->type);
    int cost = model_get_building(n->type)->cost;
    if (city_finance_treasury() < cost) {
        append(report, size, "- %s at (%d,%d): not enough money (%d Dn).\n", n->name, x, y, cost);
        return;
    }
    if (!map_grid_is_inside(x, y, bsize)) {
        append(report, size, "- %s at (%d,%d): off the map.\n", n->name, x, y);
        return;
    }
    const char *why = holding_vanilla_city_refuses(n->type);
    if (why) {
        append(report, size, "- %s at (%d,%d): not built: %s.\n", n->name, x, y, why);
        return;
    }
    why = holding_vanilla_why_not(n->type, x, y, bsize);
    if (why) {
        append(report, size, "- %s at (%d,%d), %dx%d: not built: %s", n->name, x, y, bsize, bsize, why);
        suggest(n->type, x, y, bsize, report, size);
        append(report, size, ".\n");
        return;
    }
    if (!has_road(n->type, x, y, bsize) && plays_join_road(x, y, bsize, JOIN_ROAD_REACH, report, size) &&
        has_road(n->type, x, y, bsize)) {
        append(report, size, "- (the road above was laid so that %s can be worked)\n", n->name);
    }
    if (!has_road(n->type, x, y, bsize)) {
        append(report, size, "- %s at (%d,%d): not built: no road beside the plot within %d tiles of the city's roads, so no one could work there",
            n->name, x, y, JOIN_ROAD_REACH);
        suggest(n->type, x, y, bsize, report, size);
        append(report, size, ".\n");
        return;
    }
    int before = city_finance_treasury();
    building_construction_set_type(n->type, 0);
    if (building_is_fort(n->type)) {
        building_rotation_setup_rotation(holding_vanilla_fort_turn(x, y)); // the player turns it so the ground fits
    }
    int ok = building_construction_place_building(n->type, x, y, 1);
    building_construction_clear_type();
    if (building_is_fort(n->type)) {
        building_rotation_reset_rotation();
    }
    if (!ok) {
        append(report, size, "- %s at (%d,%d): the game refused it.\n", n->name, x, y);
        return;
    }
    if (city_finance_treasury() == before) { // placing does not always charge; the player always pays
        city_finance_process_construction(cost);
    }
    placed_workers += model_get_building(n->type)->laborers;
    append(report, size, "- built %s at (%d,%d)", n->name, x, y);
    if (building_is_fort(n->type)) {
        building *ground = building_get(building_get(map_building_at(map_grid_offset(x, y)))->next_part_building_id);
        append(report, size, ", its ground at (%d,%d),", ground->x, ground->y);
    }
    append(report, size, " for %d Dn.\n", before - city_finance_treasury());
    duty_note(n->type, x, y, bsize, report, size);
}

static building *building_at(const cJSON *order)
{
    int x = json_int(order, "x", -1), y = json_int(order, "y", -1);
    if (!map_grid_is_inside(x, y, 1)) {
        return 0;
    }
    int id = map_building_at(map_grid_offset(x, y));
    building *b = id ? building_main(building_get(id)) : 0;
    return b && (b->state == BUILDING_STATE_IN_USE || b->state == BUILDING_STATE_MOTHBALLED) ? b : 0;
}

static void trade(const cJSON *order, char *report, size_t size)
{
    resource_type r = good_named(json_string(order, "good"));
    const char *set = json_string(order, "set");
    if (r == RESOURCE_NONE) {
        append(report, size, "- trade: no good called '%s'.\n", json_string(order, "good"));
        return;
    }
    int want = strcmp(set, "import") == 0 ? TRADE_STATUS_IMPORT : strcmp(set, "export") == 0 ?
        TRADE_STATUS_EXPORT : TRADE_STATUS_NONE;
    int now = city_resource_trade_status(r);
    for (int s = TRADE_STATUS_IMPORT; s <= TRADE_STATUS_EXPORT; s <<= 1) {
        if ((now & s) != (want & s)) {
            city_resource_cycle_trade_status(r, (resource_trade_status) s);
        }
    }
    int amount = json_int(order, "amount", -1);
    if (amount >= 0 && want == TRADE_STATUS_EXPORT) {
        city_resource_change_export_over(r, amount - city_resource_export_over(r));
    } else if (amount >= 0 && want == TRADE_STATUS_IMPORT) {
        city_resource_change_import_over(r, amount - city_resource_import_over(r));
    }
    int got = city_resource_trade_status(r);
    append(report, size, "- %s: %s", json_string(order, "good"), got & TRADE_STATUS_EXPORT ? "export" :
        got & TRADE_STATUS_IMPORT ? "import" : "no trade");
    if (got & TRADE_STATUS_EXPORT) {
        append(report, size, " above %d", city_resource_export_over(r));
    } else if (got & TRADE_STATUS_IMPORT) {
        append(report, size, " up to %d", city_resource_import_over(r));
    }
    append(report, size, got == want ? ".\n" : " (no open route %s it).\n", want == TRADE_STATUS_IMPORT ?
        "sells" : "buys");
}

static void storage(const cJSON *order, char *report, size_t size)
{
    building *b = building_at(order);
    if (!b || (b->type != BUILDING_WAREHOUSE && b->type != BUILDING_GRANARY)) {
        append(report, size, "- storage: no warehouse or granary at (%d,%d).\n", json_int(order, "x", -1),
            json_int(order, "y", -1));
        return;
    }
    const char *set = json_string(order, "set");
    building_storage_state state = strcmp(set, "refuse") == 0 ? BUILDING_STORAGE_STATE_NOT_ACCEPTING :
        strcmp(set, "get") == 0 ? BUILDING_STORAGE_STATE_GETTING : strcmp(set, "keep") == 0 ?
        BUILDING_STORAGE_STATE_MAINTAINING : BUILDING_STORAGE_STATE_ACCEPTING;
    const char *good = json_string(order, "good");
    resource_type only = strcmp(good, "all") == 0 ? RESOURCE_NONE : good_named(good);
    if (strcmp(good, "all") != 0 && only == RESOURCE_NONE) {
        append(report, size, "- storage: no good called '%s'.\n", good);
        return;
    }
    building_storage data = *building_storage_get(b->storage_id);
    for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        if ((only == RESOURCE_NONE || r == only) && (b->type != BUILDING_GRANARY || resource_is_food(r))) {
            data.resource_state[r].state = state;
        }
    }
    building_storage_set_data(b->storage_id, data);
    append(report, size, "- %s at (%d,%d) now %ss %s.\n", b->type == BUILDING_GRANARY ? "granary" : "warehouse",
        b->x, b->y, set[0] ? set : "accept", good);
}

static void labour(const cJSON *order, char *report, size_t size)
{
    int sector = sector_named(json_string(order, "sector"));
    int priority = json_int(order, "priority", 1);
    if (sector < 0) {
        append(report, size, "- labour: no sector called '%s'.\n", json_string(order, "sector"));
        return;
    }
    if (priority < 0 || priority > 9) {
        priority = 1;
    }
    city_labor_set_priority(sector, priority);
    append(report, size, "- labour: %s %s.\n", (const char *) lang_get_string(50, sector + 1),
        priority ? "has priority" : "has no priority");
}

static void festival(const cJSON *order, char *report, size_t size)
{
    int god = god_named(json_string(order, "god"));
    const char *s = json_string(order, "size");
    int fsize = strcmp(s, "grand") == 0 ? FESTIVAL_GRAND : strcmp(s, "large") == 0 ? FESTIVAL_LARGE : FESTIVAL_SMALL;
    if (city_festival_is_planned()) {
        append(report, size, "- festival: one is already planned.\n");
        return;
    }
    if (god < 0) {
        append(report, size, "- festival: name a god (ceres, neptune, mercury, mars, venus).\n");
        return;
    }
    city_festival_calculate_costs();
    int cost = fsize == FESTIVAL_GRAND ? city_festival_grand_cost() : fsize == FESTIVAL_LARGE ?
        city_festival_large_cost() : city_festival_small_cost();
    if (cost > city_finance_treasury()) {
        append(report, size, "- festival: it costs %d Dn, more than the treasury.\n", cost);
        return;
    }
    city_festival_select_god(god);
    if (!city_festival_select_size(fsize)) {
        append(report, size, "- festival: a grand festival needs wine in the warehouses.\n");
        return;
    }
    city_festival_schedule();
    append(report, size, "- a %s festival for %s planned for %d Dn.\n", fsize == FESTIVAL_GRAND ? "grand" :
        fsize == FESTIVAL_LARGE ? "large" : "small", GODS[god], cost);
}

static void open_route(const cJSON *order, char *report, size_t size)
{
    int id = trade_city_named(json_string(order, "city"));
    empire_city *c = id >= 0 ? empire_city_get(id) : 0;
    if (!c) {
        append(report, size, "- open_route: no trade city called '%s'.\n", json_string(order, "city"));
    } else if (c->type != EMPIRE_CITY_TRADE) {
        append(report, size, "- open_route: %s does not trade with us yet.\n", json_string(order, "city"));
    } else if (c->is_open) {
        append(report, size, "- open_route: the route to %s is already open.\n", json_string(order, "city"));
    } else if ((int) c->cost_to_open > city_finance_treasury()) {
        append(report, size, "- open_route: it costs %u Dn, more than the treasury.\n", c->cost_to_open);
    } else {
        empire_city_open_trade(id, 1);
        building_menu_update();
        append(report, size, "- opened the trade route to %s for %u Dn.\n", json_string(order, "city"),
            c->cost_to_open);
    }
}

static void emperor(const char *what, const cJSON *order, char *report, size_t size)
{
    if (strcmp(what, "salary") == 0) {
        int rank = json_int(order, "rank", city_emperor_salary_rank());
        if (rank < 0 || rank > city_emperor_rank()) {
            append(report, size, "- salary: rank %d is above your own rank (%d).\n", rank, city_emperor_rank());
            return;
        }
        city_emperor_set_salary_rank(rank);
        city_finance_update_salary();
        append(report, size, "- salary set to %d Dn a month.\n", city_emperor_salary_amount());
    } else if (strcmp(what, "donate") == 0) {
        int amount = json_int(order, "amount", 0);
        if (amount <= 0 || amount > city_emperor_personal_savings()) {
            append(report, size, "- donate: your savings are %d Dn.\n", city_emperor_personal_savings());
            return;
        }
        city_emperor_set_donation_amount(amount);
        city_emperor_donate_savings_to_city();
        append(report, size, "- donated %d Dn of your savings to the city.\n", amount);
    } else { // gift
        const char *s = json_string(order, "size");
        int g = strcmp(s, "lavish") == 0 ? GIFT_LAVISH : strcmp(s, "generous") == 0 ? GIFT_GENEROUS : GIFT_MODEST;
        city_emperor_calculate_gift_costs();
        if (!city_emperor_can_send_gift(g)) {
            append(report, size, "- gift: your savings (%d Dn) cannot pay a %s gift.\n",
                city_emperor_personal_savings(), s[0] ? s : "modest");
            return;
        }
        city_emperor_set_gift_size(g);
        city_emperor_send_gift();
        append(report, size, "- a %s gift sent to Caesar.\n", s[0] ? s : "modest");
    }
}

// ---- Sites: where the game would accept a building (the doc's find_sites) ----

typedef struct {
    int x, y, kind, clear_tiles, road_gap, warehouse, house;
} site;

static int nearest_of(int x, int y, int (*test)(const building *))
{
    int best = 999;
    for (int i = 1; i < building_count(); i++) {
        building *b = building_get(i);
        if (b->state != BUILDING_STATE_IN_USE || !test(b)) {
            continue;
        }
        int d = abs(b->x - x) + abs(b->y - y);
        if (d < best) {
            best = d;
        }
    }
    return best;
}

static int is_warehouse(const building *b)
{
    return b->type == BUILDING_WAREHOUSE;
}

static int is_house(const building *b)
{
    return b->house_size && b->house_population > 0;
}

// Tiles of road within reach of the plot's edge: 0 if one touches it
static int road_gap(int x, int y, int size)
{
    for (int r = 1; r <= 6; r++) {
        for (int dy = -r; dy < size + r; dy++) {
            for (int dx = -r; dx < size + r; dx++) {
                int px = x + dx, py = y + dy;
                if (map_grid_is_inside(px, py, 1) && map_terrain_is(map_grid_offset(px, py), TERRAIN_ROAD)) {
                    return r - 1;
                }
            }
        }
    }
    return 99;
}

// 0 clear, -1 blocked for good (building, road, water, rock, off the map), else the tiles of trees to clear
static int plot_state(int x, int y, int size)
{
    int trees = 0;
    for (int dy = 0; dy < size; dy++) {
        for (int dx = 0; dx < size; dx++) {
            if (!map_grid_is_inside(x + dx, y + dy, 1)) {
                return -1;
            }
            int o = map_grid_offset(x + dx, y + dy);
            if (map_terrain_is(o, TERRAIN_BUILDING | TERRAIN_ROAD | TERRAIN_WATER | TERRAIN_ROCK | TERRAIN_AQUEDUCT |
                TERRAIN_WALL | TERRAIN_ELEVATION | TERRAIN_ACCESS_RAMP | TERRAIN_RUBBLE)) {
                return -1;
            }
            trees += map_terrain_is(o, TERRAIN_TREE | TERRAIN_SHRUB) != 0;
        }
    }
    return trees;
}

int controls_sites(const char *what, int has_tile, int cx, int cy, char *buf, size_t size)
{
    const named_type *n = type_named(what);
    if (!n || n->drag) {
        append(buf, size, "Sites: no building called '%s' that is placed on a plot.\n", what);
        return 1;
    }
    int bsize = holding_vanilla_size(n->type);
    int industry = model_get_building(n->type)->laborers > 0 && !building_is_house(n->type) &&
        (resource_get_data(RESOURCE_NONE) || 1) && building_menu_for_type(n->type) >= BUILD_MENU_INDUSTRY &&
        building_menu_for_type(n->type) <= BUILD_MENU_WORKSHOPS;
    int x0 = has_tile ? cx - 20 : 0, y0 = has_tile ? cy - 20 : 0;
    int x1 = has_tile ? cx + 20 : map_grid_width() - 1, y1 = has_tile ? cy + 20 : map_grid_height() - 1;
    static site found[600];
    int nf = 0;
    for (int y = y0; y <= y1 && nf < 600; y++) {
        for (int x = x0; x <= x1 && nf < 600; x++) {
            int st = holding_vanilla_on_shore(n->type) ? (holding_vanilla_fits(n->type, x, y, bsize) ? 0 : -1) : plot_state(x, y, bsize);
            if (st < 0) {
                continue;
            }
            site s = { x, y, 0, st, 0, 0, 0 };
            if (st == 0) {
                if (!holding_vanilla_fits(n->type, x, y, bsize)) {
                    continue; // the land does not suit it (a clay pit away from water, a farm off meadow...)
                }
                s.road_gap = needs_road(n->type) ? road_gap(x, y, bsize) : 0;
                s.kind = s.road_gap == 0 ? 0 : 1;
            } else {
                if (!holding_vanilla_land_suits(n->type, x, y)) {
                    continue; // the game would refuse it on this land even after clearing
                }
                s.kind = 2;
                s.road_gap = needs_road(n->type) ? road_gap(x, y, bsize) : 0;
            }
            s.warehouse = nearest_of(x, y, is_warehouse);
            s.house = nearest_of(x, y, is_house);
            found[nf++] = s;
        }
    }
    // Ready with a road first, then needing a road, then after clearing; industry near a warehouse, the rest near houses
    for (int a = 0; a < nf; a++) {
        for (int b = a + 1; b < nf; b++) {
            site *p = &found[a], *q = &found[b];
            int kp = p->kind * 1000 + p->road_gap * 50 + p->clear_tiles * 10 + (industry ? p->warehouse : p->house);
            int kq = q->kind * 1000 + q->road_gap * 50 + q->clear_tiles * 10 + (industry ? q->warehouse : q->house);
            if (kq < kp) {
                site t = *p;
                *p = *q;
                *q = t;
            }
        }
    }
    append(buf, size, "Sites for %s (%dx%d, %d Dn, %d workers)%s:\n", n->name, bsize, bsize,
        model_get_building(n->type)->cost, model_get_building(n->type)->laborers, nf ? "" : ": none fit");
    int shown = 0;
    site picked[8];
    for (int i = 0; i < nf && shown < 8; i++) {
        site *s = &found[i];
        int clash = 0;
        for (int k = 0; k < shown && !clash; k++) {
            clash = abs(picked[k].x - s->x) < bsize + 2 && abs(picked[k].y - s->y) < bsize + 2;
        }
        if (clash) {
            continue;
        }
        picked[shown++] = *s;
        append(buf, size, "- (%d,%d): %s", s->x, s->y, s->kind == 0 ? "fits now, road beside it" : s->kind == 1 ?
            "fits now" : "after clearing");
        if (s->kind == 2) {
            append(buf, size, " %d tiles of trees to clear first (about %d Dn; the land suits it)",
                s->clear_tiles, s->clear_tiles * 2);
        }
        if (s->road_gap > 0 && s->road_gap < 99) {
            append(buf, size, "; the nearest road is %d tiles away (build a road to it)", s->road_gap);
        } else if (s->road_gap >= 99) {
            append(buf, size, "; no road within 6 tiles");
        }
        append(buf, size, "; warehouse %d tiles, houses %d tiles%s.\n", s->warehouse, s->house,
            industry && s->house < 6 ? " (it would lower their desirability)" : "");
    }
    return 1;
}

char controls_plot_char(int type, int x, int y)
{
    int bsize = holding_vanilla_size(type), clear = holding_vanilla_on_shore(type) ? 0 : plot_state(x, y, bsize);
    if (clear < 0 || !(clear ? holding_vanilla_land_suits(type, x, y) : holding_vanilla_fits(type, x, y, bsize))) {
        return '.';
    }
    return (char) ('0' + (clear > 9 ? 9 : clear));
}

int controls_build_type(int type, int x, int y, char *report, size_t size)
{
    named_type n;
    memset(&n, 0, sizeof(n));
    n.type = (building_type) type;
    if (building_is_fort(n.type)) {
        snprintf(n.name, sizeof(n.name), "%s", controls_type_name(type));
    } else {
        slug((const char *) lang_get_building_type_string(type), n.name, sizeof(n.name));
    }
    size_t before = strlen(report);
    build(&n, x, y, report, size);
    return strstr(report + before, "- built ") != 0;
}

int controls_sites_for_type(int type, char *buf, size_t size)
{
    make_names();
    for (int i = 0; i < names.n_types; i++) {
        if ((int) names.types[i].type == type) {
            return controls_sites(names.types[i].name, 0, 0, 0, buf, size);
        }
    }
    return 0;
}

// ---- The dry run: a plan tried on a copy of the city, which is then thrown away (or, the old way, put back) ----

// Every step in order, then what it all costs. Changes the city it runs in; frees the steps.
static int run_steps(cJSON *steps, char *report, size_t size)
{
    int treasury = city_finance_treasury(), idle = city_labor_workers_unemployed();
    placed_workers = 0;
    int was_copy = in_copy;
    in_copy = 1;
    way_in_note();
    cJSON *wrap = cJSON_CreateObject();
    cJSON_AddItemToObject(wrap, "orders", steps);
    static char run[8192];
    char *text = cJSON_PrintUnformatted(wrap);
    int k = 0;
    // run the steps in order, every one (not only the first twelve)
    const cJSON *step;
    cJSON_ArrayForEach(step, steps) {
        cJSON *one = cJSON_CreateObject();
        cJSON *list = cJSON_AddArrayToObject(one, "orders");
        cJSON_AddItemToArray(list, cJSON_Duplicate(step, 1));
        char *t = cJSON_PrintUnformatted(one);
        controls_execute(t, run, sizeof(run));
        append(report, size, "%d. %s", ++k, run[0] ? run + 2 : "done.\n");
        cJSON_free(t);
        cJSON_Delete(one);
    }
    int workers = placed_workers;
    append(report, size, "The plan costs %d Dn of %d in the treasury and needs %d workers; %d are idle now%s.\n",
        treasury - city_finance_treasury(), treasury, workers, idle,
        workers > idle ? ": the rest would be taken from other work unless houses are added" : "");
    cJSON_free(text);
    cJSON_Delete(wrap); // the steps with it
    in_copy = was_copy;
    return k;
}

#ifndef _WIN32
static int write_all(int fd, const void *data, size_t n)
{
    for (const char *p = data; n;) {
        ssize_t w = write(fd, p, n);
        if (w < 0 && errno != EINTR) {
            return 0;
        }
        if (w > 0) {
            p += w;
            n -= (size_t) w;
        }
    }
    return 1;
}

// Reads until the buffer is full or the other end is closed; returns the bytes read.
static size_t read_up_to(int fd, char *data, size_t max)
{
    size_t n = 0;
    while (n < max) {
        ssize_t r = read(fd, data + n, max - n);
        if (r == 0 || (r < 0 && errno != EINTR)) {
            break;
        }
        if (r > 0) {
            n += (size_t) r;
        }
    }
    return n;
}

// The steps run in a child process, on its own copy of the city, which leaves with it. Returns the number of steps,
// 0 if the child died, or -1 if no child could be started (the steps are then still the caller's).
static int dry_run_forked(cJSON *steps, char *report, size_t size)
{
    int fd[2];
    if (pipe(fd)) {
        return -1;
    }
    fflush(0); // or what is buffered now could be written twice
    pid_t child = fork();
    if (child < 0) {
        close(fd[0]);
        close(fd[1]);
        return -1;
    }
    if (child == 0) {
        close(fd[0]);
        int k = run_steps(steps, report, size);
        fflush(0); // the log lines of the steps
        int sent = write_all(fd[1], &k, sizeof(k)) && write_all(fd[1], report, strlen(report));
        _exit(sent ? 0 : 1);
    }
    close(fd[1]);
    int k = 0;
    size_t got = read_up_to(fd[0], (char *) &k, sizeof(k));
    size_t length = read_up_to(fd[0], report, size - 1);
    report[length] = 0;
    char spare[512]; // to the end, so the child is not stopped on a full pipe
    while (read_up_to(fd[0], spare, sizeof(spare))) {
    }
    close(fd[0]);
    int status = 0;
    pid_t done;
    do {
        done = waitpid(child, &status, 0);
    } while (done < 0 && errno == EINTR);
    cJSON_Delete(steps);
    if (got != sizeof(k) || done != child || !WIFEXITED(status) || WEXITSTATUS(status)) {
        report[0] = 0;
        append(report, size, "- the dry run failed.\n");
        return 0;
    }
    return k;
}
#endif

int controls_dry_run(const char *answer, char *report, size_t size)
{
    report[0] = 0;
    const char *start = answer ? strstr(answer, "\"plan\"") : 0;
    const char *open = start ? strchr(start, '[') : 0;
    cJSON *steps = open ? cJSON_Parse(open) : 0;
    if (!steps) { // the array may be followed by more JSON: cut at the matching bracket
        int depth = 0;
        const char *p = open;
        for (; p && *p; p++) {
            depth += *p == '[' ? 1 : *p == ']' ? -1 : 0;
            if (depth == 0) {
                break;
            }
        }
        steps = p && *p ? cJSON_ParseWithLength(open, (size_t) (p - open + 1)) : 0;
    }
    if (!cJSON_IsArray(steps)) {
        cJSON_Delete(steps);
        return 0;
    }
#ifndef _WIN32
    // On a copy of the process. "reload" is the old way, by save and load: that changes how the city goes on,
    // so the two give different games (FORK.md "10.1 S6").
    const char *way = getenv("FORK_DRY_RUN");
    if (!way || strcmp(way, "reload") != 0) {
        int forked = dry_run_forked(steps, report, size);
        if (forked >= 0) {
            return forked;
        }
    }
#endif
    char tmp[64]; // per process, so parallel games do not swap cities through one shared file
    snprintf(tmp, sizeof(tmp), "fork_dry_run_%d.svx", (int) getpid());
    if (!game_file_write_saved_game(tmp)) {
        append(report, size, "- the dry run could not copy the city.\n");
        cJSON_Delete(steps);
        return 0;
    }
    int k = run_steps(steps, report, size);
    if (game_file_load_saved_game(tmp) != FILE_LOAD_SUCCESS) {
        append(report, size, "- WARNING: the city could not be put back after the dry run.\n");
    }
    return k;
}

static void do_order(const cJSON *order, char *report, size_t size)
{
    const char *what = json_string(order, "do");
    const char *name = json_string(order, "what");
    const char *tname = json_string(order, "type");
    if (!*name && strcmp(what, "drag") != 0) {
        name = tname; // "type" and "what" both name the building
    }
    const cJSON *reach = cJSON_GetObjectItemCaseSensitive(order, "reach");
    int block = strcmp(what, "clear_for") == 0 || strcmp(what, "demolish") == 0 || strcmp(what, "send_request") == 0 ||
        strcmp(what, "replace_houses") == 0 ||
        (strcmp(what, "aqueduct") == 0 && *json_string(order, "from")) ||
        (strcmp(what, "build") == 0 && (cJSON_IsTrue(reach) || (!*json_string(order, "what") && *tname)));
    const char *refused = block && strcmp(what, "demolish") != 0 && *name ?
        holding_vanilla_city_refuses(controls_type_named(name)) : 0;
    if (refused) { // before anything is cleared for it
        append(report, size, "- %s %s: not built: %s.\n", what, name, refused);
    } else if (block) {
        plays_order(order, report, size);
    } else if (strcmp(what, "build") == 0 || strcmp(what, "drag") == 0) {
        const named_type *n = type_named(name);
        if (!n && (strcmp(name, "road") == 0 || strcmp(name, "clear_land") == 0 || strcmp(name, "clear") == 0)) {
            static named_type extra;
            extra.type = strcmp(name, "road") == 0 ? BUILDING_ROAD : BUILDING_CLEAR_LAND;
            snprintf(extra.name, sizeof(extra.name), "%s", name);
            extra.drag = 1;
            n = &extra;
        }
        if (!n) {
            append(report, size, "- %s: no building called '%s' is allowed here.\n", what, name);
        } else if (n->drag) {
            cJSON *o = cJSON_Duplicate(order, 1);
            if (!cJSON_GetObjectItemCaseSensitive(o, "x1")) { // one tile
                cJSON_AddNumberToObject(o, "x1", json_int(order, "x", -1));
                cJSON_AddNumberToObject(o, "y1", json_int(order, "y", -1));
            }
            holding_vanilla_drag(n->type, n->name, o, report, size);
            cJSON_Delete(o);
        } else {
            build(n, json_int(order, "x", -1), json_int(order, "y", -1), report, size);
        }
    } else if (strcmp(what, "road") == 0 || strcmp(what, "aqueduct") == 0 || strcmp(what, "housing") == 0 ||
        strcmp(what, "clear") == 0 || strcmp(what, "wall") == 0) {
        building_type t = strcmp(what, "road") == 0 ? BUILDING_ROAD : strcmp(what, "aqueduct") == 0 ?
            BUILDING_AQUEDUCT : strcmp(what, "housing") == 0 ? BUILDING_HOUSE_VACANT_LOT :
            strcmp(what, "wall") == 0 ? BUILDING_WALL : BUILDING_CLEAR_LAND;
        holding_vanilla_drag(t, what, order, report, size);
    } else if (strcmp(what, "labour") == 0 || strcmp(what, "priority") == 0) {
        if (!cJSON_GetObjectItemCaseSensitive(order, "sector")) {
            cJSON *o = cJSON_Duplicate(order, 1);
            cJSON_AddStringToObject(o, "sector", name);
            labour(o, report, size);
            cJSON_Delete(o);
        } else {
            labour(order, report, size);
        }
    } else if (strcmp(what, "festival") == 0) {
        festival(order, report, size);
    } else if (strcmp(what, "open_route") == 0) {
        open_route(order, report, size);
    } else if (strcmp(what, "trade") == 0) {
        trade(order, report, size);
    } else if (strcmp(what, "storage") == 0) {
        storage(order, report, size);
    } else if (strcmp(what, "switch") == 0) {
        building *b = building_at(order);
        const cJSON *on = cJSON_GetObjectItemCaseSensitive(order, "on");
        if (!b || !model_get_building(b->type)->laborers) {
            append(report, size, "- switch: no workplace at (%d,%d).\n", json_int(order, "x", -1),
                json_int(order, "y", -1));
        } else {
            building_mothball_set(b, !cJSON_IsTrue(on));
            char bname[NAME_LENGTH];
            slug((const char *) lang_get_building_type_string(b->type), bname, sizeof(bname));
            append(report, size, "- %s at (%d,%d) is now %s.\n", bname, b->x, b->y,
                b->state == BUILDING_STATE_MOTHBALLED ? "off" : "on");
        }
    } else if (strcmp(what, "check") == 0) { // a dry run of a plan: nothing stays built
        char *t = cJSON_PrintUnformatted(order);
        static char dry[6144];
        if (!controls_dry_run(t, dry, sizeof(dry))) {
            append(report, size, "- check: give the steps as \"plan\":[orders...].\n");
        } else {
            append(report, size, "- check (a dry run; nothing was built or spent):\n%s", dry);
        }
        cJSON_free(t);
    } else if (strcmp(what, "salary") == 0 || strcmp(what, "donate") == 0 || strcmp(what, "gift") == 0) {
        emperor(what, order, report, size);
    } else if (strcmp(what, "drill") == 0) { // test only (FORK_DRILLS=1): make a crisis happen so the arbiter's answer can be tested
        if (!getenv("FORK_DRILLS")) {
            append(report, size, "- drill: only with FORK_DRILLS=1 in the game's environment.\n");
        } else {
            const char *kind = json_string(order, "kind");
            int value = json_int(order, "value", 0);
            if (strcmp(kind, "god_mood") == 0) {
                city_god_set_happiness(json_int(order, "god", 0), value);
                append(report, size, "- drill: god %d mood set to %d.\n", json_int(order, "god", 0), value);
            } else if (strcmp(kind, "favour") == 0) {
                city_ratings_change_favor(value - city_rating_favor());
                append(report, size, "- drill: favour set to %d.\n", city_rating_favor());
            } else if (strcmp(kind, "treasury") == 0) {
                city_finance_treasury_add(value);
                append(report, size, "- drill: treasury changed by %d.\n", value);
            } else if (strcmp(kind, "caesar_attack") == 0) {
                city_emperor_force_attack(value ? value : 1);
                append(report, size, "- drill: Caesar's army of size %d sent.\n", value ? value : 1);
            } else if (strcmp(kind, "food") == 0) { // empty every granary
                int taken = 0;
                for (int i = 1; i < building_count(); i++) {
                    building *b = building_get(i);
                    if (b->state == BUILDING_STATE_IN_USE && b->type == BUILDING_GRANARY) {
                        for (resource_type r = RESOURCE_MIN_FOOD; r < RESOURCE_MAX_FOOD; r++) {
                            taken += building_granary_try_remove_resource(b, r, 32000);
                        }
                    }
                }
                append(report, size, "- drill: granaries emptied (%d loads taken).\n", taken);
            } else if (strcmp(kind, "fire_risk") == 0 || strcmp(kind, "damage_risk") == 0) { // every working building to `value`
                int n = 0, fire = kind[0] == 'f';
                for (int i = 1; i < building_count(); i++) {
                    building *b = building_get(i);
                    if (b->state == BUILDING_STATE_IN_USE && !b->house_size) {
                        if (fire) b->fire_risk = value; else b->damage_risk = value;
                        n++;
                    }
                }
                append(report, size, "- drill: %s of %d buildings set to %d.\n", kind, n, value);
            } else if (strcmp(kind, "mood") == 0) { // everybody's mood changes by value (a crash breeds crime)
                city_sentiment_change_happiness(value);
                append(report, size, "- drill: mood changed by %d.\n", value);
            } else if (strcmp(kind, "health") == 0) {
                city_health_set(value);
                append(report, size, "- drill: city health set to %d.\n", value);
            } else if (strcmp(kind, "destroy") == 0) { // `count` buildings of building type `type` collapse (a reservoir: water; a house: fewer workers)
                int type = json_int(order, "type", 0), done = 0;
                for (int k = 0; k < json_int(order, "count", 1); k++) {
                    if (building_destroy_first_of_type(type)) done++;
                }
                append(report, size, "- drill: %d buildings of type %d collapsed.\n", done, type);
            } else if (strcmp(kind, "invasion") == 0) { // an enemy army of `value` soldiers now
                scenario_invasion_start_from_console(INVASION_TYPE_ENEMY_ARMY, value ? value : 20, json_int(order, "point", 0));
                append(report, size, "- drill: enemy army of %d sent.\n", value ? value : 20);
            } else {
                append(report, size, "- drill: kinds are god_mood (god 0-4, value), favour, treasury (change), caesar_attack (size), food, fire_risk, damage_risk (value), mood (change), health (value), destroy (type, count), invasion (value, point).\n");
            }
        }
    } else if (strcmp(what, "tax") == 0 || strcmp(what, "wages") == 0 || strcmp(what, "repair") == 0) {
        cJSON *one = cJSON_CreateObject();
        cJSON *list = cJSON_AddArrayToObject(one, "orders");
        cJSON_AddItemToArray(list, cJSON_Duplicate(order, 1));
        char *text = cJSON_PrintUnformatted(one);
        char sub[512];
        holding_play_execute(text, 0, 0, sub, sizeof(sub));
        append(report, size, "%s", sub);
        cJSON_free(text);
        cJSON_Delete(one);
    } else {
        append(report, size, "- \"%s\": not an order.\n", what);
    }
}

#ifndef _WIN32
// A real order is tried first in a child process: the houses it would cut off, or 0.
static int tried_cut(const cJSON *order)
{
    fflush(0);
    pid_t child = fork();
    if (child < 0) {
        return 0;
    }
    if (child == 0) {
        static char scratch[8192];
        in_copy = 1;
        way_in_note();
        do_order(order, scratch, sizeof(scratch));
        int lost = way_in_lost();
        fflush(0);
        _exit(lost > 250 ? 250 : lost);
    }
    int status = 0;
    pid_t done;
    do {
        done = waitpid(child, &status, 0);
    } while (done < 0 && errno == EINTR);
    return done == child && WIFEXITED(status) ? WEXITSTATUS(status) : 0;
}
#endif

static void run_order(const cJSON *order, char *report, size_t size)
{
    if (!places(json_string(order, "do"))) {
        do_order(order, report, size);
        return;
    }
    if (in_copy) { // a dry run: the step stays in the copy, and a step that cuts houses off reads as refused
        size_t before = strlen(report);
        do_order(order, report, size);
        int lost = way_in_lost();
        if (lost > houses_cut) {
            report[before] = 0;
            refuse_way_in(lost - houses_cut, report, size);
        }
        houses_cut = lost;
        return;
    }
#ifndef _WIN32
    int lost = tried_cut(order);
    if (lost) {
        refuse_way_in(lost, report, size);
        return;
    }
#endif
    do_order(order, report, size);
}

int controls_execute(const char *answer, char *report, size_t size)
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
            append(report, size, "- orders past the %dth were ignored.\n", MAX_ORDERS);
            break;
        }
        run_order(order, report, size);
    }
    cJSON_Delete(root);
    return k;
}

int controls_execute_in_copy(const char *answer, char *report, size_t size)
{
    in_copy = 1;
    way_in_note();
    return controls_execute(answer, report, size) == 1 && !houses_cut;
}
