#include "fork/holding_sim.h"

#include "building/building.h"
#include "building/construction.h"
#include "building/construction_building.h"
#include "building/granary.h"
#include "building/properties.h"
#include "city/figures.h"
#include "city/finance.h"
#include "city/health.h"
#include "city/labor.h"
#include "city/population.h"
#include "city/resource.h"
#include "city/sentiment.h"
#include "figure/figure.h"
#include "empire/trade_prices.h"
#include "game/resource.h"
#include "map/grid.h"
#include "map/road_access.h"
#include "map/terrain.h"
#include "map/tiles.h"
#include "scenario/allowed_building.h"

#include <string.h>

// city/labor.c's categories (not in its header)
enum {
    LABOR_INDUSTRY = 1, LABOR_FOOD = 2, LABOR_ENGINEERING = 3, LABOR_WATER = 4, LABOR_PREFECTURES = 5,
    LABOR_HEALTH = 8
};

static const char *THREAT_NAMES[HOLDING_THREAT_COUNT] = { "none", "fire_season", "sickness", "grain_levy" };

const char *holding_threat_name(holding_threat kind)
{
    return kind >= 0 && kind < HOLDING_THREAT_COUNT ? THREAT_NAMES[kind] : "none";
}

static int is_in_use(const building *b)
{
    return b->state == BUILDING_STATE_IN_USE && b->type != BUILDING_BURNING_RUIN;
}

static int workers_in(building_type type)
{
    int n = 0;
    for (building *b = building_first_of_type(type); b; b = b->next_of_type) {
        if (is_in_use(b)) {
            n += b->num_workers;
        }
    }
    return n;
}

static int count_of(building_type type)
{
    int n = 0;
    for (building *b = building_first_of_type(type); b; b = b->next_of_type) {
        if (is_in_use(b)) {
            n++;
        }
    }
    return n;
}

void holding_sim_status(holding_status *s)
{
    memset(s, 0, sizeof(*s));
    for (int i = 1; i < building_count(); i++) {
        building *b = building_get(i);
        if (b->state == BUILDING_STATE_RUBBLE) {
            s->ruins++;
            continue;
        }
        if (b->state != BUILDING_STATE_IN_USE) {
            continue;
        }
        if (b->type == BUILDING_BURNING_RUIN) {
            s->burning++;
            continue;
        }
        s->buildings++;
        if (b->type >= BUILDING_HOUSE_SMALL_TENT && b->type <= BUILDING_HOUSE_LUXURY_PALACE) {
            int level = b->type - BUILDING_HOUSE_SMALL_TENT;
            int group = level < 6 ? 0 : level < 8 ? 1 : level < 12 ? 2 : level < 16 ? 3 : 4;
            s->people[group] += b->house_population;
            s->houses++;
        }
    }
    s->population = city_population();
    s->treasury = city_finance_treasury();
    s->mood = city_sentiment();
    s->health = city_health();
    s->unemployed_pct = city_labor_unemployment_percentage();
    s->idle_workers = city_labor_workers_unemployed();
    s->food_months = city_resource_food_supply_months();
    s->prefects = workers_in(BUILDING_PREFECTURE);
    s->doctors = workers_in(BUILDING_DOCTOR) + workers_in(BUILDING_HOSPITAL) + workers_in(BUILDING_BARBER) +
        workers_in(BUILDING_BATHHOUSE);
}

// ---- Growth: more of what the city already makes, on plots the game's own rules accept ----

static int plot_ok(building_type type, int x, int y, int size)
{
    if (!map_grid_is_inside(x, y, size)) {
        return 0;
    }
    if (!map_tiles_are_clear(x, y, size, TERRAIN_NOT_CLEAR, 1)) {
        return 0;
    }
    map_point road;
    if (!map_has_road_access(x, y, size, &road)) {
        return 0;
    }
    int warning = 0;
    building_construction_set_type(type, 0);
    int ok = building_construction_can_place_on_terrain(x, y, &warning);
    building_construction_clear_type();
    return ok;
}

static int overlaps(const holding_growth_option *o, int x, int y, int size)
{
    for (int i = 0; i < o->plots; i++) {
        if (x < o->x[i] + size && o->x[i] < x + size && y < o->y[i] + size && o->y[i] < y + size) {
            return 1;
        }
    }
    return 0;
}

// Rings around anchor buildings, nearest first.
static void find_plots_near(holding_growth_option *o, building **anchors, int n_anchors)
{
    int size = building_properties_for_type(o->type)->size;
    for (int a = 0; a < n_anchors && o->plots < HOLDING_SIM_MAX_PLOTS; a++) {
        building *b = anchors[a];
        for (int r = 1; r <= 10 && o->plots < HOLDING_SIM_MAX_PLOTS; r++) {
            int found_here = 0;
            for (int dy = -r; dy <= r && !found_here; dy++) {
                for (int dx = -r; dx <= r && !found_here; dx++) {
                    if (dx != -r && dx != r && dy != -r && dy != r) {
                        continue; // ring only
                    }
                    int x = b->x + dx, y = b->y + dy;
                    if (!overlaps(o, x, y, size) && plot_ok(o->type, x, y, size)) {
                        o->x[o->plots] = x;
                        o->y[o->plots] = y;
                        o->plots++;
                        found_here = 1; // one plot per anchor: spread them out
                    }
                }
            }
            if (found_here) {
                break;
            }
        }
    }
}

// Existing buildings of the same type: workers and the supply chain are already there.
static void find_plots(holding_growth_option *o, building_type near_type)
{
    building *anchors[6];
    int n = 0;
    for (building *b = building_first_of_type(near_type); b && n < 6; b = b->next_of_type) {
        if (is_in_use(b)) {
            anchors[n++] = b;
        }
    }
    find_plots_near(o, anchors, n);
}

static int add_option(holding_growth_option *out, int n, int max, building_type type, building_type near_type,
    int is_food)
{
    if (n >= max || !scenario_allowed_building(type)) {
        return n;
    }
    for (int i = 0; i < n; i++) {
        if (out[i].type == type) {
            return n;
        }
    }
    holding_growth_option *o = &out[n];
    memset(o, 0, sizeof(*o));
    o->type = type;
    o->cost = model_get_building(type)->cost;
    o->workers = model_get_building(type)->laborers;
    o->is_food = is_food;
    find_plots(o, near_type);
    return o->plots ? n + 1 : n;
}

int holding_sim_growth_options(holding_growth_option *out, int max)
{
    if (max > HOLDING_SIM_MAX_OPTIONS) {
        max = HOLDING_SIM_MAX_OPTIONS;
    }
    int n = 0;
    // Food first when it runs short: another of the farms it has (else wheat), only with a granary to fill.
    int food_short = city_resource_food_supply_months() < 4 && count_of(BUILDING_GRANARY) > 0;
    building_type best_type[RESOURCE_MAX];
    int best_count[RESOURCE_MAX];
    int kinds = 0;
    for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        const resource_data *d = resource_get_data(r);
        if (!d || d->industry <= BUILDING_NONE || d->industry >= BUILDING_TYPE_MAX) {
            continue;
        }
        int c = count_of(d->industry);
        if (c > 0) {
            best_type[kinds] = d->industry;
            int house_good = r == RESOURCE_POTTERY || r == RESOURCE_FURNITURE || r == RESOURCE_OIL ||
                r == RESOURCE_WINE;
            // Useful first: food (most when short), goods the houses use, then raw materials; weapons and
            // the like last. Within a kind, what the city has most of: its roads, workers and buyers exist.
            best_count[kinds] = c * 10 + (resource_is_food(r) ? (food_short ? 1000 : 300) : 0) +
                (house_good ? 200 : 0) + (resource_is_raw_material(r) && !resource_is_food(r) ? 100 : 0);
            kinds++;
        }
    }
    if (food_short && !count_of(BUILDING_WHEAT_FARM)) {
        n = add_option(out, n, max, BUILDING_WHEAT_FARM, BUILDING_GRANARY, 1);
    }
    // Most common industry first: it has its roads, workers and buyers already.
    for (int pick = 0; pick < kinds && n < max; pick++) {
        int best = -1;
        for (int i = 0; i < kinds; i++) {
            if (best_count[i] >= 0 && (best < 0 || best_count[i] > best_count[best])) {
                best = i;
            }
        }
        if (best < 0) {
            break;
        }
        resource_type r = resource_get_from_industry(best_type[best]);
        n = add_option(out, n, max, best_type[best], best_type[best], resource_is_food(r));
        best_count[best] = -1;
    }
    return n;
}

int holding_sim_build(const holding_growth_option *o, int plot)
{
    if (!o || plot < 0 || plot >= o->plots || city_finance_treasury() < o->cost) {
        return 0;
    }
    int size = building_properties_for_type(o->type)->size;
    if (!plot_ok(o->type, o->x[plot], o->y[plot], size)) {
        return 0; // something moved in since the menu was built
    }
    building_construction_set_type(o->type, 0);
    int placed = building_construction_place_building(o->type, o->x[plot], o->y[plot], 1);
    building_construction_clear_type();
    if (!placed) {
        return 0;
    }
    city_finance_process_construction(o->cost);
    return o->cost;
}

// ---- Preparing for a threat: build the answer where the city is exposed ----

// The six houses scoring highest (fire risk the prefects don't reach; people without a doctor).
static int exposed_houses(holding_threat kind, building **out)
{
    int score[6];
    int n = 0;
    for (int i = 1; i < building_count(); i++) {
        building *b = building_get(i);
        if (!is_in_use(b) || !b->house_size || b->house_population <= 0) {
            continue;
        }
        int v = kind == HOLDING_THREAT_FIRE_SEASON ? b->fire_risk :
            (b->data.house.clinic ? 0 : b->house_population);
        if (v <= 0) {
            continue;
        }
        int at = n < 6 ? n++ : 5;
        if (at == 5 && n == 6 && v <= score[5]) {
            continue;
        }
        while (at > 0 && score[at - 1] < v) {
            score[at] = score[at - 1];
            out[at] = out[at - 1];
            at--;
        }
        score[at] = v;
        out[at] = b;
    }
    return n;
}

int holding_sim_prepare_option(holding_threat kind, holding_growth_option *o)
{
    memset(o, 0, sizeof(*o));
    if (kind == HOLDING_THREAT_FIRE_SEASON) {
        o->type = BUILDING_PREFECTURE;
    } else if (kind == HOLDING_THREAT_SICKNESS) {
        o->type = BUILDING_DOCTOR;
    } else {
        return 0;
    }
    if (!scenario_allowed_building(o->type)) {
        return 0;
    }
    o->cost = model_get_building(o->type)->cost;
    o->workers = model_get_building(o->type)->laborers;
    building *anchors[6];
    int n = exposed_houses(kind, anchors);
    find_plots_near(o, anchors, n);
    return o->plots > 0;
}

static resource_type stored_food(void)
{
    resource_type best = RESOURCE_WHEAT;
    int most = -1;
    for (resource_type r = RESOURCE_MIN_FOOD; r < RESOURCE_MAX_FOOD; r++) {
        int stored = 0;
        for (building *b = building_first_of_type(BUILDING_GRANARY); b; b = b->next_of_type) {
            if (b->state == BUILDING_STATE_IN_USE) {
                stored += b->resources[r];
            }
        }
        if (stored > most) {
            most = stored;
            best = r;
        }
    }
    return best;
}

int holding_sim_grain_price(void)
{
    return trade_price_buy(stored_food(), 1);
}

int holding_sim_buy_grain(int loads)
{
    resource_type r = stored_food();
    int price = trade_price_buy(r, 1);
    if (price <= 0 || loads <= 0) {
        return 0;
    }
    int affordable = city_finance_treasury() / price;
    if (loads > affordable) {
        loads = affordable;
    }
    int bought = loads - building_granaries_add_resource(r, loads, 0);
    if (bought > 0) {
        city_finance_process_import(bought * price);
    }
    return bought;
}

// ---- Repair ----

int holding_sim_repair(int *repaired, int *let_go)
{
    int spare = city_labor_workers_unemployed();
    int cost = 0, done = 0, skipped = 0;
    for (int pass = 0; pass < 2; pass++) { // houses first: they bring workers back
        for (int i = 1; i < building_count(); i++) {
            building *b = building_get(i);
            if (b->state != BUILDING_STATE_RUBBLE || !b->grid_offset) {
                continue;
            }
            building_type type = b->data.rubble.og_type ? b->data.rubble.og_type : b->type;
            int is_house = building_is_house(type) || type == BUILDING_HOUSE_VACANT_LOT;
            if (is_house != (pass == 0)) {
                continue;
            }
            int needs = is_house ? 0 : model_get_building(type)->laborers;
            if (needs > spare) {
                skipped++;
                continue;
            }
            int spent = building_repair_at(b->grid_offset);
            if (spent > 0) {
                spare -= needs;
                cost += spent;
                done++;
            }
        }
    }
    if (repaired) {
        *repaired = done;
    }
    if (let_go) {
        *let_go = skipped;
    }
    return cost;
}

// ---- Threats ----

void holding_sim_prepare(holding_threat kind)
{
    switch (kind) {
        case HOLDING_THREAT_FIRE_SEASON:
            city_labor_set_priority(LABOR_PREFECTURES, 1);
            city_labor_set_priority(LABOR_ENGINEERING, 2);
            city_labor_set_priority(LABOR_WATER, 3);
            break;
        case HOLDING_THREAT_SICKNESS:
            city_labor_set_priority(LABOR_HEALTH, 1);
            city_labor_set_priority(LABOR_WATER, 2);
            break;
        case HOLDING_THREAT_GRAIN_LEVY:
            city_labor_set_priority(LABOR_FOOD, 1);
            break;
        default:
            city_labor_set_priority(LABOR_PREFECTURES, 1);
            city_labor_set_priority(LABOR_FOOD, 2);
            break;
    }
}

static const int FIRE_RISK_PER_MONTH[4] = { 0, 20, 30, 36 };
static const int SICKNESS_HEALTH[4] = { 0, 25, 40, 55 };
static const int LEVY_PERCENT[4] = { 0, 40, 60, 80 };

static int levy_granaries(int percent)
{
    int taken = 0;
    for (resource_type r = RESOURCE_MIN_FOOD; r < RESOURCE_MAX_FOOD; r++) {
        int stored = 0;
        for (building *b = building_first_of_type(BUILDING_GRANARY); b; b = b->next_of_type) {
            if (b->state == BUILDING_STATE_IN_USE) {
                stored += b->resources[r];
            }
        }
        int want = stored * percent / 100;
        if (want > 0) {
            taken += want - building_granaries_remove_resource(r, want);
        }
    }
    return taken;
}

int holding_sim_threat_start(holding_threat_state *t, holding_threat kind, int severity)
{
    if (severity < 1) {
        severity = 1;
    } else if (severity > 3) {
        severity = 3;
    }
    int prepared = t->prepared;
    memset(t, 0, sizeof(*t));
    t->kind = kind;
    t->severity = severity;
    t->prepared = prepared;
    switch (kind) {
        case HOLDING_THREAT_FIRE_SEASON:
            t->months_left = 6;
            return 0;
        case HOLDING_THREAT_SICKNESS: {
            int cut = SICKNESS_HEALTH[severity];
            city_health_change(-cut);
            return cut;
        }
        case HOLDING_THREAT_GRAIN_LEVY:
            return levy_granaries(LEVY_PERCENT[severity]);
        default:
            t->kind = HOLDING_THREAT_NONE;
            return 0;
    }
}

void holding_sim_threat_month(holding_threat_state *t)
{
    if (t->kind != HOLDING_THREAT_FIRE_SEASON || t->months_left <= 0) {
        return;
    }
    int add = FIRE_RISK_PER_MONTH[t->severity];
    for (int i = 1; i < building_count(); i++) {
        building *b = building_get(i);
        if (is_in_use(b) && b->type != BUILDING_PREFECTURE) {
            b->fire_risk += add; // the prefects' rounds and the game's own fire check decide what burns
        }
    }
    if (--t->months_left <= 0) {
        t->kind = HOLDING_THREAT_NONE;
    }
}

void holding_sim_set_tax_wages(int tax, int wages)
{
    if (tax >= 0 && tax <= 25) {
        city_finance_set_tax_percentage(tax);
    }
    if (wages >= 0 && wages <= 50) {
        city_labor_change_wages(wages - city_labor_wages());
    }
}

int holding_sim_remove_herds(void)
{
    int removed = 0;
    for (unsigned int i = 1; i < figure_count(); i++) {
        figure *f = figure_get(i);
        if (f && f->state == FIGURE_STATE_ALIVE && figure_is_herd(f)) {
            figure_delete(f);
            removed++;
        }
    }
    return removed;
}
