#include "fork/controls.h"

#include "fork/holding_play.h"
#include "fork/holding_vanilla.h"

#include "building/building.h"
#include "building/construction.h"
#include "building/construction_building.h"
#include "building/menu.h"
#include "building/properties.h"
#include "building/storage.h"
#include "building/type.h"
#include "city/constants.h"
#include "city/emperor.h"
#include "city/festival.h"
#include "city/finance.h"
#include "city/labor.h"
#include "city/resource.h"
#include "core/lang.h"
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
    if (names.n_types >= BUILDING_TYPE_MAX || type <= BUILDING_NONE || building_is_fort(type) ||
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
    return 0;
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
        "\"notes\" is your own ledger: your plan in a few lines; the game shows it back to you next turn. Add "
        "\"escalate\":\"reason\" to ask the strategist for new goals.\n");
    append(menu, sizeof(menu), "NAME (size, cost in Dn):");
    for (int i = 0; i < names.n_types; i++) {
        const named_type *n = &names.types[i];
        if (!n->drag) {
            append(menu, sizeof(menu), " %s (%d, %d);", n->name, building_properties_for_type(n->type)->size,
                model_get_building(n->type)->cost);
        }
    }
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
    append(report, rsize, found ? "" : "; no plot within %d tiles fits it with a road beside it", SUGGEST_RADIUS);
}

static void build(const named_type *n, int x, int y, char *report, size_t size)
{
    int bsize = building_properties_for_type(n->type)->size;
    int cost = model_get_building(n->type)->cost;
    if (city_finance_treasury() < cost) {
        append(report, size, "- %s at (%d,%d): not enough money (%d Dn).\n", n->name, x, y, cost);
        return;
    }
    if (!map_grid_is_inside(x, y, bsize)) {
        append(report, size, "- %s at (%d,%d): off the map.\n", n->name, x, y);
        return;
    }
    const char *why = holding_vanilla_why_not_clear(x, y, bsize);
    if (why || !holding_vanilla_fits(n->type, x, y, bsize)) {
        append(report, size, "- %s at (%d,%d), %dx%d: not built: %s", n->name, x, y, bsize, bsize,
            why ? why : "the game does not allow it on this land");
        suggest(n->type, x, y, bsize, report, size);
        append(report, size, ".\n");
        return;
    }
    if (!has_road(n->type, x, y, bsize)) {
        append(report, size, "- %s at (%d,%d): not built: no road beside the plot, so no one could work there",
            n->name, x, y);
        suggest(n->type, x, y, bsize, report, size);
        append(report, size, ".\n");
        return;
    }
    int before = city_finance_treasury();
    building_construction_set_type(n->type, 0);
    int ok = building_construction_place_building(n->type, x, y, 1);
    building_construction_clear_type();
    if (!ok) {
        append(report, size, "- %s at (%d,%d): the game refused it.\n", n->name, x, y);
        return;
    }
    if (city_finance_treasury() == before) { // placing does not always charge; the player always pays
        city_finance_process_construction(cost);
    }
    append(report, size, "- built %s at (%d,%d) for %d Dn.\n", n->name, x, y, before - city_finance_treasury());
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
        const char *what = json_string(order, "do");
        const char *name = json_string(order, "what");
        if (strcmp(what, "build") == 0 || strcmp(what, "drag") == 0) {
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
        } else if (strcmp(what, "salary") == 0 || strcmp(what, "donate") == 0 || strcmp(what, "gift") == 0) {
            emperor(what, order, report, size);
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
    cJSON_Delete(root);
    return k;
}
