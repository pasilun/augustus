#include "fork/holding_play.h"

#include "fork/holding_sim.h"

#include "building/building.h"
#include "building/house_evolution.h"
#include "building/properties.h"
#include "building/type.h"
#include "city/finance.h"
#include "city/festival.h"
#include "city/gods.h"
#include "city/labor.h"
#include "city/population.h"
#include "city/ratings.h"
#include "city/resource.h"
#include "city/sentiment.h"
#include "core/lang.h"
#include "map/building.h"
#include "map/grid.h"
#include "map/terrain.h"
#include "scenario/allowed_building.h"

#include "cJSON/cJSON.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define BLOCK 8

// ---- What the model may build, by the names it uses ----

typedef struct {
    const char *name;
    building_type type;
} buildable;

static const buildable BUILDABLE[] = {
    { "well", BUILDING_WELL }, { "fountain", BUILDING_FOUNTAIN }, { "reservoir", BUILDING_RESERVOIR },
    { "wheat_farm", BUILDING_WHEAT_FARM }, { "vegetable_farm", BUILDING_VEGETABLE_FARM },
    { "fruit_farm", BUILDING_FRUIT_FARM }, { "olive_farm", BUILDING_OLIVE_FARM }, { "vines_farm", BUILDING_VINES_FARM },
    { "pig_farm", BUILDING_PIG_FARM }, { "clay_pit", BUILDING_CLAY_PIT }, { "timber_yard", BUILDING_TIMBER_YARD },
    { "iron_mine", BUILDING_IRON_MINE }, { "marble_quarry", BUILDING_MARBLE_QUARRY },
    { "pottery_workshop", BUILDING_POTTERY_WORKSHOP }, { "furniture_workshop", BUILDING_FURNITURE_WORKSHOP },
    { "oil_workshop", BUILDING_OIL_WORKSHOP }, { "wine_workshop", BUILDING_WINE_WORKSHOP },
    { "weapons_workshop", BUILDING_WEAPONS_WORKSHOP }, { "market", BUILDING_MARKET }, { "granary", BUILDING_GRANARY },
    { "warehouse", BUILDING_WAREHOUSE }, { "prefecture", BUILDING_PREFECTURE },
    { "engineers_post", BUILDING_ENGINEERS_POST }, { "doctor", BUILDING_DOCTOR }, { "barber", BUILDING_BARBER },
    { "bathhouse", BUILDING_BATHHOUSE }, { "hospital", BUILDING_HOSPITAL }, { "school", BUILDING_SCHOOL },
    { "library", BUILDING_LIBRARY }, { "theater", BUILDING_THEATER }, { "actor_colony", BUILDING_ACTOR_COLONY },
    { "amphitheater", BUILDING_AMPHITHEATER }, { "gladiator_school", BUILDING_GLADIATOR_SCHOOL },
    { "temple_ceres", BUILDING_SMALL_TEMPLE_CERES }, { "temple_neptune", BUILDING_SMALL_TEMPLE_NEPTUNE },
    { "temple_mercury", BUILDING_SMALL_TEMPLE_MERCURY }, { "temple_mars", BUILDING_SMALL_TEMPLE_MARS },
    { "temple_venus", BUILDING_SMALL_TEMPLE_VENUS }, { "forum", BUILDING_FORUM }, { "small_statue", BUILDING_SMALL_STATUE },
};
#define NUM_BUILDABLE (int) (sizeof(BUILDABLE) / sizeof(BUILDABLE[0]))

building_type holding_play_buildable_type(const char *name)
{
    for (int i = 0; i < NUM_BUILDABLE; i++) {
        if (strcmp(BUILDABLE[i].name, name) == 0) {
            return BUILDABLE[i].type;
        }
    }
    return BUILDING_NONE;
}

static const char *buildable_name(building_type type)
{
    for (int i = 0; i < NUM_BUILDABLE; i++) {
        if (BUILDABLE[i].type == type) {
            return BUILDABLE[i].name;
        }
    }
    return 0;
}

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

// ---- Sites: blocks of the map with room by a road ----

static int in_use(const building *b)
{
    return b->state == BUILDING_STATE_IN_USE;
}

static void survey(holding_play_site *s)
{
    for (int y = s->y0; y <= s->y1; y++) {
        for (int x = s->x0; x <= s->x1; x++) {
            if (!map_grid_is_inside(x, y, 1)) {
                continue;
            }
            int offset = map_grid_offset(x, y);
            if (map_terrain_is(offset, TERRAIN_ROCK)) {
                s->rock++;
            }
            if (map_terrain_is(offset, TERRAIN_TREE)) {
                s->trees++;
            }
            if (!map_terrain_is(offset, TERRAIN_WATER) &&
                map_terrain_exists_tile_in_radius_with_type(x, y, 1, 1, TERRAIN_WATER)) {
                s->water_edge++;
            }
            int id = map_building_at(offset);
            if (id) {
                building *b = building_get(id);
                if (in_use(b) && b->house_size && b->x == x && b->y == y) {
                    s->houses++;
                    s->people += b->house_population;
                    if (b->has_well_access && !b->has_water_access) {
                        s->well_water++;
                    }
                    int reason = holding_play_house_reason(b);
                    if (reason == 1 || reason == 2 || reason == 31 || reason == 32) { // water (house_evolution.c)
                        s->dry_houses++;
                        s->dry_people += b->house_population;
                    }
                }
                continue;
            }
            if (holding_sim_lot_ok(x, y)) {
                s->free_lots++;
                if (map_terrain_is(offset, TERRAIN_RESERVOIR_RANGE)) {
                    s->fountain_water++;
                }
                if (map_terrain_is(offset, TERRAIN_MEADOW)) {
                    s->meadow++;
                }
            }
        }
    }
}

static int site_value(const holding_play_site *s)
{
    // Room to build counts most; land next to the city's people next; farmland and raw materials keep a site
    return s->free_lots * 2 + s->dry_houses * 10 + s->houses * 4 + s->people / 10 + s->meadow + (s->rock ? 10 : 0) + (s->trees > 5 ? 5 : 0);
}

int holding_play_find_sites(holding_play_site *out, int max)
{
    int n = 0;
    holding_play_site all[300];
    int count = 0;
    for (int by = 0; by < map_grid_height() && count < 300; by += BLOCK) {
        for (int bx = 0; bx < map_grid_width() && count < 300; bx += BLOCK) {
            holding_play_site s;
            memset(&s, 0, sizeof(s));
            s.x0 = bx;
            s.y0 = by;
            s.x1 = bx + BLOCK - 1;
            s.y1 = by + BLOCK - 1;
            s.x = bx + BLOCK / 2;
            s.y = by + BLOCK / 2;
            survey(&s);
            if (s.free_lots >= 4 || s.houses >= 3) {
                all[count++] = s;
            }
        }
    }
    while (n < max && count > 0) {
        int best = 0;
        for (int i = 1; i < count; i++) {
            if (site_value(&all[i]) > site_value(&all[best])) {
                best = i;
            }
        }
        out[n] = all[best];
        out[n].label = (char) ('A' + n);
        n++;
        all[best] = all[--count];
    }
    return n;
}

// ---- The briefing: what the advisors and overlays would tell the player ----

// What the house's info panel says: the game writes it only when the player opens the panel, so ask for it.
// 0-29 and the latrine/good texts: the house will decline because...; 30-65: it cannot grow because...
int holding_play_house_reason(building *b)
{
    building_house_determine_evolve_text(b, 0);
    return b->data.house.evolve_text_id;
}

static const char *evolve_reason(int id, char *buf, size_t size)
{
    const uint8_t *text = id >= 0 && id < 62 ? lang_get_string(127, 40 + id) : 0;
    if (text && text[0]) {
        snprintf(buf, size, "%s", (const char *) text);
    } else {
        snprintf(buf, size, "reason %d", id);
    }
    return buf;
}

static void house_needs(char *buf, size_t size)
{
    int reason_count[80] = { 0 };
    int reason_people[80] = { 0 };
    for (int i = 1; i < building_count(); i++) {
        building *b = building_get(i);
        if (!in_use(b) || !b->house_size || b->house_population <= 0) {
            continue;
        }
        int id = holding_play_house_reason(b);
        if (id >= 0 && id < 80) {
            reason_count[id]++;
            reason_people[id] += b->house_population;
        }
    }
    append(buf, size, "What the houses say (the house info panel, most people first):\n");
    for (int k = 0; k < 6; k++) {
        int best = -1;
        for (int i = 0; i < 80; i++) {
            if (reason_count[i] && (best < 0 || reason_people[i] > reason_people[best])) {
                best = i;
            }
        }
        if (best < 0) {
            break;
        }
        char text[200];
        append(buf, size, "- %d houses, %d people: %s\n", reason_count[best], reason_people[best],
            evolve_reason(best, text, sizeof(text)));
        reason_count[best] = 0;
    }
}

static void city_buildings(char *buf, size_t size)
{
    int count[BUILDING_TYPE_MAX] = { 0 };
    int workers[BUILDING_TYPE_MAX] = { 0 };
    int needed[BUILDING_TYPE_MAX] = { 0 };
    for (int i = 1; i < building_count(); i++) {
        building *b = building_get(i);
        if (in_use(b) && b->type > 0 && b->type < BUILDING_TYPE_MAX) {
            count[b->type]++;
            workers[b->type] += b->num_workers;
            needed[b->type] += model_get_building(b->type)->laborers;
        }
    }
    append(buf, size, "Buildings (count, workers/needed):");
    for (int i = 0; i < NUM_BUILDABLE; i++) {
        building_type t = BUILDABLE[i].type;
        if (count[t]) {
            append(buf, size, " %s %d (%d/%d);", BUILDABLE[i].name, count[t], workers[t], needed[t]);
        }
    }
    append(buf, size, "\nAllowed in this province:");
    for (int i = 0; i < NUM_BUILDABLE; i++) {
        if (scenario_allowed_building(BUILDABLE[i].type)) {
            append(buf, size, " %s (%d Dn)", BUILDABLE[i].name, model_get_building(BUILDABLE[i].type)->cost);
        }
    }
    append(buf, size, "\n");
}

static void stocks(char *buf, size_t size)
{
    static const struct { const char *name; resource_type r; } GOODS[] = {
        { "wheat", RESOURCE_WHEAT }, { "vegetables", RESOURCE_VEGETABLES }, { "fruit", RESOURCE_FRUIT },
        { "meat", RESOURCE_MEAT }, { "olives", RESOURCE_OLIVES }, { "vines", RESOURCE_VINES }, { "clay", RESOURCE_CLAY },
        { "timber", RESOURCE_TIMBER }, { "iron", RESOURCE_IRON }, { "marble", RESOURCE_MARBLE },
        { "pottery", RESOURCE_POTTERY }, { "furniture", RESOURCE_FURNITURE }, { "oil", RESOURCE_OIL },
        { "wine", RESOURCE_WINE }, { "weapons", RESOURCE_WEAPONS },
    };
    append(buf, size, "Stores (granaries / warehouses, loads):");
    for (size_t i = 0; i < sizeof(GOODS) / sizeof(GOODS[0]); i++) {
        int granary = resource_is_food(GOODS[i].r) ? city_resource_count_food_on_granaries(GOODS[i].r) / 100 : 0;
        int warehouse = city_resource_count_warehouses_amount(GOODS[i].r);
        if (granary || warehouse) {
            append(buf, size, " %s %d/%d;", GOODS[i].name, granary, warehouse);
        }
    }
    append(buf, size, "\n");
}

void holding_play_briefing(char *buf, size_t size, const holding_play_site *sites, int n_sites)
{
    buf[0] = 0;
    holding_status st;
    holding_sim_status(&st);
    holding_briefing br;
    holding_sim_briefing(&br);
    append(buf, size, "City: %d people (tents %d, casae %d, insulae %d, villas %d, palaces %d) in %d houses. "
        "Treasury %d Dn. Tax %d%%, wages %d (Rome pays %d). Mood %d/100, health %d/100.\n", st.population,
        st.people[0], st.people[1], st.people[2], st.people[3], st.people[4], st.houses, st.treasury,
        city_finance_tax_percentage(), city_labor_wages(), city_labor_wages_rome(), st.mood, st.health);
    append(buf, size, "Labour: %d employed, %d idle (%d%% unemployed), buildings short of %d workers.\n",
        city_labor_workers_employed(), st.idle_workers, st.unemployed_pct, city_labor_workers_needed());
    append(buf, size, "Food: %d months in the granaries. Ratings: culture %d, prosperity %d, peace %d, favour %d.\n",
        st.food_months, city_rating_culture(), city_rating_prosperity(), city_rating_peace(), city_rating_favor());
    append(buf, size, "Risks: %d buildings at high fire risk, %d near collapse, %d people no doctor reaches. "
        "%d ruins.\n", br.fire_risk, br.collapse_risk, br.no_doctor, st.ruins);
    if (br.angry_god >= 0) {
        append(buf, size, "The least happy god (0 Ceres, 1 Neptune, 2 Mercury, 3 Mars, 4 Venus): %d, mood %d.\n",
            br.angry_god, br.god_mood);
    }
    house_needs(buf, size);
    city_buildings(buf, size);
    stocks(buf, size);
    if (!n_sites) {
        return;
    }
    append(buf, size, "Sites (blocks of %dx%d tiles by a road; build orders name a site):\n", BLOCK, BLOCK);
    for (int i = 0; i < n_sites; i++) {
        const holding_play_site *s = &sites[i];
        append(buf, size, "- %c at (%d,%d): %d free lots, %d of them a fountain would water; %d houses, %d people "
            "(%d on a well only, %d houses with %d people lacking water); meadow %d, rock %d, trees %d, by open water %d.\n", s->label, s->x, s->y,
            s->free_lots, s->fountain_water, s->houses, s->people, s->well_water, s->dry_houses, s->dry_people, s->meadow, s->rock, s->trees,
            s->water_edge);
    }
}

// ---- The rules sheet ----

const char *holding_play_rules(void)
{
    return
        "You govern a Roman city in the game Caesar III for its owner, who left you in charge. Each quarter (three "
        "months) you read the advisors' report and give orders with the player's own tools. The game carries them "
        "out by its own rules and charges the city's treasury; it refuses what a player could not do.\n"
        "How the city works:\n"
        "- People live in houses that start as vacant lots near a road and grow by themselves while their needs "
        "are met: water (a well waters tents and shacks; casae and better need a fountain, which only works in a "
        "reservoir's range), food (farms -> granary -> market -> houses), then temples, entertainment (theater, "
        "amphitheater with their colony/school), education, health (doctor, barber, bathhouse), and goods from "
        "the market (pottery, then furniture, oil, wine). The house info lines tell you what holds houses back.\n"
        "- New houses fill only while the city is attractive and has work and food. Bigger houses hold more "
        "people. Industry, wells and farms make nearby land less desirable for good houses; temples and statues "
        "make it more.\n"
        "- Every working building needs workers from the houses. Idle workers mean build workplaces; too few "
        "workers mean build houses, or the city decays: prefects (fire), engineers (collapse) and markets need "
        "staff walking the roads past every building.\n"
        "- Raw materials need the right land: farms on meadow, clay pits by open water, mines and quarries next to "
        "rock, timber yards by trees. Workshops need their raw material (oil from olives, wine from vines, pottery "
        "from clay, furniture from timber, weapons from iron) through a warehouse.\n"
        "- Taxes come only from houses a forum's or senate's tax collector reaches. Gods punish neglect.\n"
        "Orders: answer with JSON only, at most 8 orders, cheapest results first, staying within the treasury:\n"
        "{\"orders\":[{\"do\":\"housing\",\"site\":\"A\",\"lots\":12},{\"do\":\"build\",\"what\":\"well\",\"site\":"
        "\"A\"},{\"do\":\"repair\"},{\"do\":\"festival\"},{\"do\":\"tax\",\"value\":8},{\"do\":\"wages\",\"value\":"
        "30},{\"do\":\"priority\",\"what\":\"water|fire|collapse|health\"}],\"why\":\"one sentence\"}\n"
        "housing places vacant lots (10 Dn each) on a site; build places a building on the nearest plot by a road "
        "to a site's centre (a well waters houses within about two tiles of it; a fountain only works where a "
        "reservoir reaches); repair rebuilds every ruin the game allows; festival honours the least happy god; tax is 0-25; "
        "wages are what the city pays (Rome pays the figure in the report). An empty list is a valid answer.";
}

// ---- Orders ----

static const holding_play_site *site_named(const char *label, const holding_play_site *sites, int n_sites)
{
    if (!label || !label[0]) {
        return 0;
    }
    for (int i = 0; i < n_sites; i++) {
        if (sites[i].label == label[0]) {
            return &sites[i];
        }
    }
    return 0;
}

static const char *json_string(const cJSON *o, const char *key)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, key);
    return cJSON_IsString(v) ? v->valuestring : "";
}

static int json_int(const cJSON *o, const char *key, int fallback)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, key);
    return cJSON_IsNumber(v) ? v->valueint : fallback;
}

int holding_play_execute(const char *answer, const holding_play_site *sites, int n_sites, char *report, size_t size)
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
    int done = 0;
    int k = 0;
    const cJSON *order;
    cJSON_ArrayForEach(order, orders) {
        if (k++ >= HOLDING_PLAY_MAX_ORDERS) {
            append(report, size, "- orders past the eighth were ignored.\n");
            break;
        }
        const char *what = json_string(order, "do");
        const holding_play_site *site = site_named(json_string(order, "site"), sites, n_sites);
        if (strcmp(what, "housing") == 0) {
            int lots = json_int(order, "lots", 8);
            lots = lots < 1 ? 1 : lots > 40 ? 40 : lots;
            if (!site) {
                append(report, size, "- housing: no such site.\n");
                continue;
            }
            int placed = holding_sim_place_housing_in(site->x0, site->y0, site->x1, site->y1, lots);
            append(report, size, "- housing at %c: %d of %d lots placed.\n", site->label, placed, lots);
            done += placed > 0;
        } else if (strcmp(what, "build") == 0) {
            const char *name = json_string(order, "what");
            building_type type = holding_play_buildable_type(name);
            if (type == BUILDING_NONE) {
                append(report, size, "- build %s: not a building you can order.\n", name);
                continue;
            }
            if (!site) {
                append(report, size, "- build %s: no such site.\n", name);
                continue;
            }
            int cost = holding_sim_build_near(type, site->x, site->y, BLOCK);
            if (cost > 0) {
                append(report, size, "- built a %s at %c for %d Dn.\n", name, site->label, cost);
                done++;
            } else {
                append(report, size, "- %s at %c refused: %s.\n", name, site->label, cost == -1 ?
                    "not allowed in this province" : cost == -2 ? "not enough money" :
                    "no plot by a road there takes it (check the land it needs)");
            }
        } else if (strcmp(what, "repair") == 0) {
            int repaired = 0, let_go = 0;
            int cost = holding_sim_repair(&repaired, &let_go);
            append(report, size, "- repaired %d ruins for %d Dn (%d left: no workers for them).\n", repaired, cost,
                let_go);
            done += repaired > 0;
        } else if (strcmp(what, "festival") == 0) {
            int cost = holding_sim_festival();
            if (cost) {
                append(report, size, "- held a festival for %d Dn.\n", cost);
            } else {
                append(report, size, "- no festival: %s.\n", city_festival_is_planned() ?
                    "one is already planned and still to come" : city_god_least_happy() < 0 ?
                    "no god is unhappy enough to want one" : "not enough money");
            }
            done += cost > 0;
        } else if (strcmp(what, "tax") == 0) {
            int value = json_int(order, "value", city_finance_tax_percentage());
            holding_sim_set_tax_wages(value < 0 ? 0 : value > 25 ? 25 : value, -1);
            append(report, size, "- tax set to %d%%.\n", city_finance_tax_percentage());
            done++;
        } else if (strcmp(what, "wages") == 0) {
            int value = json_int(order, "value", city_labor_wages());
            holding_sim_set_tax_wages(city_finance_tax_percentage(), value < 0 ? 0 : value > 100 ? 100 : value);
            append(report, size, "- wages set to %d.\n", city_labor_wages());
            done++;
        } else if (strcmp(what, "priority") == 0) {
            const char *p = json_string(order, "what");
            holding_risk risk = strcmp(p, "fire") == 0 ? HOLDING_RISK_FIRE : strcmp(p, "collapse") == 0 ?
                HOLDING_RISK_COLLAPSE : strcmp(p, "health") == 0 ? HOLDING_RISK_HEALTH : HOLDING_RISK_NONE;
            if (strcmp(p, "water") == 0) {
                city_labor_set_priority(3, 1); // the water category: LABOR_CATEGORY_WATER - 1 (labor.c is 0-based)
                append(report, size, "- labour priority to water.\n");
                done++;
                continue;
            }
            if (risk == HOLDING_RISK_NONE) {
                append(report, size, "- priority %s: unknown.\n", p);
                continue;
            }
            holding_sim_prepare(risk);
            append(report, size, "- labour priority to %s.\n", p);
            done++;
        } else {
            append(report, size, "- \"%s\": not an order.\n", what);
        }
    }
    const char *why = json_string(root, "why");
    if (why[0]) {
        append(report, size, "Your reason: %s\n", why);
    }
    cJSON_Delete(root);
    (void) buildable_name;
    return done;
}
