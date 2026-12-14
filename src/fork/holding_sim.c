#include "fork/holding_sim.h"
#include "fork/holding_supply.h"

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
#include "city/constants.h"
#include "city/festival.h"
#include "city/gods.h"
#include "city/ratings.h"
#include "scenario/request.h"
#include "figure/figure.h"
#include "game/resource.h"
#include "core/image.h"
#include "map/building.h"
#include "map/building_tiles.h"
#include "map/grid.h"
#include "map/routing_terrain.h"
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

#define HIGH_FIRE_RISK 50      /**< half way to burning: no prefect has passed in a while */
#define HIGH_COLLAPSE_RISK 100 /**< half way to collapse: no engineer has passed in a while */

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

// Anywhere on the map a building of this kind can stand on a road: for the farm or mine a workshop waits for,
// when no plot is free near the buildings it has (farms need meadow, mines need ore).
static void find_plots_anywhere(holding_growth_option *o)
{
    int size = building_properties_for_type(o->type)->size;
    for (int y = 0; y < map_grid_height() && o->plots < HOLDING_SIM_MAX_PLOTS; y++) {
        for (int x = 0; x < map_grid_width() && o->plots < HOLDING_SIM_MAX_PLOTS; x++) {
            if (!overlaps(o, x, y, size) && plot_ok(o->type, x, y, size)) {
                o->x[o->plots] = x;
                o->y[o->plots] = y;
                o->plots++;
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
    int is_food, int anywhere)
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
    if (!o->plots && anywhere) {
        find_plots_anywhere(o);
    }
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
        n = add_option(out, n, max, BUILDING_WHEAT_FARM, BUILDING_GRANARY, 1, 0);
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
        building_type type = best_type[best];
        building_type near_type = type;
        int anywhere = 0;
        // A workshop with no raw material makes nothing: when the workshops already outnumber what feeds them,
        // he builds the farm or mine instead (found on the Syracusae play: 17 oil workshops, one olive farm).
        resource_supply_chain chain;
        if (resource_get_supply_chain_for_good(&chain, r)) {
            const resource_data *raw = resource_get_data(chain.raw_material);
            if (raw && raw->industry > BUILDING_NONE && raw->industry < BUILDING_TYPE_MAX &&
                holding_supply_short(count_of(type), count_of(raw->industry))) {
                type = raw->industry;
                near_type = count_of(type) > 0 ? type : best_type[best];
                r = chain.raw_material;
                anywhere = 1;
            }
        }
        n = add_option(out, n, max, type, near_type, resource_is_food(r), anywhere);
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

// ---- Risks: build the answer where the city is exposed, as an overlay would show the player ----

// The six buildings scoring highest for a risk: fire or collapse risk no one tends; people without a doctor.
static int risk_score(holding_risk risk, const building *b)
{
    switch (risk) {
        case HOLDING_RISK_FIRE:
            return b->fire_risk >= HIGH_FIRE_RISK ? b->fire_risk : 0;
        case HOLDING_RISK_COLLAPSE:
            return b->damage_risk >= HIGH_COLLAPSE_RISK ? b->damage_risk : 0;
        case HOLDING_RISK_HEALTH:
            return b->house_size && b->house_population > 0 && !b->data.house.clinic ? b->house_population : 0;
        default:
            return 0;
    }
}

static int exposed(holding_risk risk, building **out)
{
    int score[6];
    int n = 0;
    for (int i = 1; i < building_count(); i++) {
        building *b = building_get(i);
        if (!is_in_use(b)) {
            continue;
        }
        int v = risk_score(risk, b);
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

int holding_sim_prepare_option(holding_risk risk, holding_growth_option *o)
{
    memset(o, 0, sizeof(*o));
    switch (risk) {
        case HOLDING_RISK_FIRE: o->type = BUILDING_PREFECTURE; break;
        case HOLDING_RISK_HEALTH: o->type = BUILDING_DOCTOR; break;
        case HOLDING_RISK_COLLAPSE: o->type = BUILDING_ENGINEERS_POST; break;
        default: return 0;
    }
    if (!scenario_allowed_building(o->type)) {
        return 0;
    }
    o->cost = model_get_building(o->type)->cost;
    o->workers = model_get_building(o->type)->laborers;
    building *anchors[6];
    int n = exposed(risk, anchors);
    find_plots_near(o, anchors, n);
    return o->plots > 0;
}

void holding_sim_briefing(holding_briefing *b)
{
    memset(b, 0, sizeof(*b));
    for (int i = 1; i < building_count(); i++) {
        building *x = building_get(i);
        if (!is_in_use(x)) {
            continue;
        }
        b->fire_risk += risk_score(HOLDING_RISK_FIRE, x) > 0;
        b->collapse_risk += risk_score(HOLDING_RISK_COLLAPSE, x) > 0;
        b->no_doctor += risk_score(HOLDING_RISK_HEALTH, x);
    }
    b->favor = city_rating_favor();
    for (int i = 0; i < scenario_request_count_visible(); i++) {
        const scenario_request *r = scenario_request_get_visible(i);
        if (!r || (r->state != REQUEST_STATE_NORMAL && r->state != REQUEST_STATE_OVERDUE)) {
            continue;
        }
        b->request_id = (int) r->id;
        b->request_resource = r->resource;
        b->request_amount = (int) r->amount.requested;
        b->request_months = r->months_to_comply;
        b->request_can_comply = scenario_request_can_comply((int) r->id);
        break;
    }
    b->angry_god = -1;
    int least = city_god_least_happy();
    if (least >= 0 && least < 5) {
        int mood = city_god_happiness(least);
        if (mood < 50 || city_god_wrath_bolts(least) > 0) {
            b->angry_god = least;
            b->god_mood = mood;
            b->god_bolts = city_god_wrath_bolts(least);
        }
    }
    city_festival_calculate_costs();
    b->festival_cost = city_festival_small_cost();
    b->wages = city_labor_wages();
    b->rome_wages = city_labor_wages_rome();
}

int holding_sim_festival(void)
{
    if (city_festival_is_planned()) {
        return 0;
    }
    int god = city_god_least_happy();
    if (god < 0 || god >= 5) {
        return 0;
    }
    city_festival_calculate_costs();
    int cost = city_festival_small_cost();
    if (cost <= 0 || city_finance_treasury() < cost) {
        return 0;
    }
    city_festival_select_god(god);
    city_festival_select_size(FESTIVAL_SMALL);
    city_festival_schedule(); // charges the treasury itself
    return cost;
}

int holding_sim_comply(int request_id)
{
    if (!scenario_request_can_comply(request_id)) {
        return 0;
    }
    scenario_request_dispatch(request_id);
    return 1;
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

void holding_sim_prepare(holding_risk risk)
{
    switch (risk) {
        case HOLDING_RISK_FIRE:
            city_labor_set_priority(LABOR_PREFECTURES - 1, 1); // the game's categories are 0-based
            break;
        case HOLDING_RISK_HEALTH:
            city_labor_set_priority(LABOR_HEALTH - 1, 1); // the game's categories are 0-based
            break;
        case HOLDING_RISK_COLLAPSE:
            city_labor_set_priority(LABOR_ENGINEERING - 1, 1); // the game's categories are 0-based
            break;
        default:
            break;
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

// ---- Housing: vacant lots on empty land by a road, as the player drags them (Empire mode step 2) ----

// A lot the game would accept: clear land, a road within two tiles (the game's own warning distance).
static int lot_ok(int x, int y)
{
    if (!map_grid_is_inside(x, y, 1)) {
        return 0;
    }
    int offset = map_grid_offset(x, y);
    return !map_terrain_is(offset, TERRAIN_NOT_CLEAR) &&
        map_terrain_exists_tile_in_radius_with_type(x, y, 1, 2, TERRAIN_ROAD);
}

// How a careful governor rates a lot: water from a fountain, and houses next door (wells, services, a street).
static int lot_score(int x, int y)
{
    int offset = map_grid_offset(x, y);
    int score = 0;
    if (map_terrain_is(offset, TERRAIN_FOUNTAIN_RANGE)) {
        score += 2;
    }
    for (int dy = -1; dy <= 1; dy++) {
        for (int dx = -1; dx <= 1; dx++) {
            if (!map_grid_is_inside(x + dx, y + dy, 1)) {
                continue;
            }
            int id = map_building_at(map_grid_offset(x + dx, y + dy));
            if (id && building_get(id)->house_size) {
                return score + 1;
            }
        }
    }
    return score;
}

int holding_sim_place_housing(int lots, int best)
{
    int lot_cost = model_get_building(BUILDING_HOUSE_VACANT_LOT)->cost;
    if (lot_cost <= 0) {
        lot_cost = 10;
    }
    int placed = 0;
    // best: lots with water and neighbours (3), then water alone (2); first: any lot the game accepts, map order
    for (int want = best ? 3 : 0; want >= (best ? 2 : 0) && placed < lots; want--) {
        for (int y = 0; y < map_grid_height() && placed < lots; y++) {
            for (int x = 0; x < map_grid_width() && placed < lots; x++) {
                if (city_finance_treasury() < lot_cost || !lot_ok(x, y) || (best && lot_score(x, y) < want)) {
                    continue;
                }
                building *b = building_create(BUILDING_HOUSE_VACANT_LOT, x, y);
                if (b->id <= 0) {
                    continue;
                }
                map_building_tiles_add(b->id, x, y, 1, image_group(GROUP_BUILDING_HOUSE_VACANT_LOT), TERRAIN_BUILDING);
                city_finance_process_construction(lot_cost);
                placed++;
            }
        }
    }
    if (placed) {
        map_routing_update_land();
    }
    return placed;
}

// ---- The player's toolkit at a place the model names (Empire mode step 2 experiment) ----

int holding_sim_build_near(building_type type, int cx, int cy, int radius)
{
    if (!scenario_allowed_building(type)) {
        return -1;
    }
    holding_growth_option o;
    memset(&o, 0, sizeof(o));
    o.type = type;
    o.cost = model_get_building(type)->cost;
    if (city_finance_treasury() < o.cost) {
        return -2;
    }
    int size = building_properties_for_type(type)->size;
    for (int r = 0; r <= radius; r++) {
        for (int dy = -r; dy <= r; dy++) {
            for (int dx = -r; dx <= r; dx++) {
                if (r && dx != -r && dx != r && dy != -r && dy != r) {
                    continue;
                }
                int x = cx + dx, y = cy + dy;
                if (plot_ok(type, x, y, size)) {
                    o.plots = 1;
                    o.x[0] = x;
                    o.y[0] = y;
                    int cost = holding_sim_build(&o, 0);
                    if (cost > 0) {
                        return cost;
                    }
                }
            }
        }
    }
    return 0;
}

int holding_sim_place_housing_in(int x0, int y0, int x1, int y1, int lots)
{
    int lot_cost = model_get_building(BUILDING_HOUSE_VACANT_LOT)->cost;
    if (lot_cost <= 0) {
        lot_cost = 10;
    }
    int placed = 0;
    for (int want = 3; want >= 0 && placed < lots; want--) { // watered lots next to houses first
        for (int y = y0; y <= y1 && placed < lots; y++) {
            for (int x = x0; x <= x1 && placed < lots; x++) {
                if (city_finance_treasury() < lot_cost || !lot_ok(x, y) || lot_score(x, y) < want) {
                    continue;
                }
                building *b = building_create(BUILDING_HOUSE_VACANT_LOT, x, y);
                if (b->id <= 0) {
                    continue;
                }
                map_building_tiles_add(b->id, x, y, 1, image_group(GROUP_BUILDING_HOUSE_VACANT_LOT), TERRAIN_BUILDING);
                city_finance_process_construction(lot_cost);
                placed++;
            }
        }
    }
    if (placed) {
        map_routing_update_land();
    }
    return placed;
}

int holding_sim_lot_ok(int x, int y)
{
    return lot_ok(x, y);
}
