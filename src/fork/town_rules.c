#include "fork/town_rules.h"

#include <string.h>

#define WORKER_PERCENT 35           /**< Of all people, as in Caesar III roughly a third work */
#define CIVIL_JOBS_PERCENT 20       /**< Prefects, engineers, markets and stores, not modelled one by one */
#define TAX_PERCENT 8               /**< The town's own tax rate, set by its governor */
#define TAX_DIVISOR 160
#define FOOD_PER_PERSON_TENTHS 5    /**< Half a unit a month each, as Caesar III's granaries count */
#define GOODS_PEOPLE_PER_UNIT 10    /**< A unit of each good per ten people a month */
#define RESERVE_MONTHS 2            /**< Of its trade good the town keeps for its own houses */
#define IMPORT_RESERVE 100          /**< Denarii the town keeps before buying goods */
#define UNREST_MOOD 20
#define UNREST_MONTHS 3
#define DISOBEY_LOYALTY 30
#define TOWN_STOCK_LIMIT 10000000

static const int TRIBUTE_SHARE[] = { 20, 40, 70 };
static const int TRIBUTE_MOOD[] = { 0, 4, 28 };

static int bound(int v, int lo, int hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

static int percent(int part, int whole)
{
    return whole <= 0 ? 100 : bound(part * 100 / whole, 0, 100);
}

/** A small deterministic generator, its state in the save */
static int next_random(town_state *s, int range)
{
    s->seed = s->seed * 1103515245u + 12345u;
    return range > 0 ? (int) ((s->seed >> 16) % (uint32_t) range) : 0;
}

void town_tables_default(town_tables *t)
{
    memset(t, 0, sizeof(*t));
    // Caesar III's house models: large tent, small casa, medium insula, small villa
    static const town_tier_needs TIERS[TOWN_TIERS] = {
        { 1, 0, 0, 0, 0, { 0, 0, 0, 0 }, 1 },
        { 2, 1, 10, 1, 1, { 0, 0, 0, 0 }, 2 },
        { 3, 1, 25, 1, 1, { 1, 1, 0, 0 }, 3 },
        { 3, 2, 35, 2, 2, { 1, 1, 1, 1 }, 9 }
    };
    memcpy(t->tiers, TIERS, sizeof(TIERS));
    static const int LABORERS[TOWN_BUILDINGS] = { 10, 10, 4, 2, 8, 25, 20, 0, 10, 10 };
    static const int COST[TOWN_BUILDINGS] = { 160, 160, 90, 150, 200, 600, 400, 250, 160, 200 };
    static const int MONTHS[TOWN_BUILDINGS] = { 1, 1, 1, 2, 2, 3, 3, 2, 1, 2 };
    static const int SERVES[TOWN_BUILDINGS] = { 0, 0, 300, 750, 500, 1500, 700, 0, 0, 0 };
    memcpy(t->laborers, LABORERS, sizeof(LABORERS));
    memcpy(t->cost, COST, sizeof(COST));
    memcpy(t->build_months, MONTHS, sizeof(MONTHS));
    memcpy(t->serves, SERVES, sizeof(SERVES));
    t->staple_per_month = 160;
    t->food2_per_month = 80;
    t->raw_per_month = 80;
    t->workshop_per_month = 40;
    t->housing_per_block = 120;
    static const int PRICE[TOWN_GOODS] = { 120, 200, 180, 215 }; // Caesar III's default buy prices
    memcpy(t->good_price, PRICE, sizeof(PRICE));
    t->export_price = 120;
}

void town_tables_sanitize(town_tables *t)
{
    for (int tier = 0; tier < TOWN_TIERS; tier++) {
        town_tier_needs *n = &t->tiers[tier];
        n->water = bound(n->water, 0, 3);
        n->religion = bound(n->religion, 0, 5);
        n->entertainment = bound(n->entertainment, 0, 100);
        n->education = bound(n->education, 0, 3);
        n->food_types = bound(n->food_types, 0, TOWN_FOODS);
        for (int g = 0; g < TOWN_GOODS; g++) {
            n->goods[g] = bound(n->goods[g], 0, 1);
        }
        n->tax_multiplier = bound(n->tax_multiplier, 1, 20);
    }
    for (int b = 0; b < TOWN_BUILDINGS; b++) {
        t->laborers[b] = bound(t->laborers[b], 0, 200);
        t->cost[b] = bound(t->cost[b], 1, 10000);
        t->build_months[b] = bound(t->build_months[b], 1, 12);
        t->serves[b] = bound(t->serves[b], 0, 100000);
    }
    t->staple_per_month = bound(t->staple_per_month, 1, 1000);
    t->food2_per_month = bound(t->food2_per_month, 1, 1000);
    t->raw_per_month = bound(t->raw_per_month, 1, 1000);
    t->workshop_per_month = bound(t->workshop_per_month, 1, 1000);
    t->housing_per_block = bound(t->housing_per_block, 1, 1000);
    for (int g = 0; g < TOWN_GOODS; g++) {
        t->good_price[g] = bound(t->good_price[g], 1, 5000);
    }
    t->export_price = bound(t->export_price, 1, 5000);
}

int town_population(const town_state *s)
{
    int n = 0;
    for (int i = 0; i < TOWN_TIERS; i++) {
        n += s->people[i];
    }
    return n;
}

int town_capacity(const town_state *s, const town_tables *t)
{
    return s->buildings[TOWN_HOUSING] * t->housing_per_block;
}

static int ceil_div(int a, int b)
{
    return b > 0 ? (a + b - 1) / b : 0;
}

void town_seed(town_state *s, const town_tables *t, int people, int export_good, uint32_t seed)
{
    memset(s, 0, sizeof(*s));
    people = bound(people, 200, 5000);
    s->seed = seed ? seed : 1;
    s->people[0] = people * 40 / 100;
    s->people[1] = people - s->people[0];
    s->export_good = export_good >= 0 && export_good < TOWN_GOODS ? export_good : -1;
    // Enough to stand: its staple fed, water and a god for most, a theatre and civic block for the casae;
    // what insulae need (an amphitheatre, goods) is still to build, so its governor has work
    s->buildings[TOWN_FARM] = ceil_div(people * FOOD_PER_PERSON_TENTHS / 10 * 110 / 100, t->staple_per_month);
    s->buildings[TOWN_FOUNTAIN] = ceil_div(people * 90 / 100, t->serves[TOWN_FOUNTAIN]);
    s->buildings[TOWN_TEMPLE] = ceil_div(people * 90 / 100, t->serves[TOWN_TEMPLE]);
    s->buildings[TOWN_THEATRE] = ceil_div(people * 70 / 100, t->serves[TOWN_THEATRE]);
    s->buildings[TOWN_CIVIC] = ceil_div(people * 80 / 100, t->serves[TOWN_CIVIC]);
    s->buildings[TOWN_HOUSING] = ceil_div(people * 105 / 100, t->housing_per_block);
    int yards = people < 800 ? 1 : 2;   // a small town works its trade on a small scale
    s->buildings[TOWN_RAW] = yards;
    s->buildings[TOWN_WORKSHOP] = s->export_good >= 0 ? yards : 0;
    s->land = 40;
    s->food[0] = people * FOOD_PER_PERSON_TENTHS / 10 * 3; // three months
    for (int g = 0; g < TOWN_GOODS; g++) {
        if (t->tiers[2].goods[g]) {
            s->goods[g] = s->people[2] / GOODS_PEOPLE_PER_UNIT;
        }
    }
    s->treasury = 600;
    s->mood = 55;
    s->loyalty = 60;
    s->tribute = TOWN_TRIBUTE_NORMAL;
    s->shipping = TOWN_SHIP_SURPLUS;
    s->order = TOWN_ORDER_GROW;
    s->months_to_quarter = 3;
    s->project = -1;
}

static int coverage(const town_state *s, const town_tables *t, int building, int people)
{
    return percent(s->buildings[building] * t->serves[building], people);
}

static int goods_need(const town_state *s, const town_tables *t, int good)
{
    int n = 0;
    for (int tier = 0; tier < TOWN_TIERS; tier++) {
        if (t->tiers[tier].goods[good]) {
            n += s->people[tier];
        }
    }
    return ceil_div(n, GOODS_PEOPLE_PER_UNIT);
}

/** What the town stocks for: its own houses, and a quarter of the tier below who would move up */
static int goods_wanted(const town_state *s, const town_tables *t, int good)
{
    int n = 0;
    for (int tier = 1; tier < TOWN_TIERS; tier++) {
        if (t->tiers[tier].goods[good]) {
            n += s->people[tier] + (t->tiers[tier - 1].goods[good] ? 0 : s->people[tier - 1] / 4);
        }
    }
    return ceil_div(n, GOODS_PEOPLE_PER_UNIT);
}

/** Each need of a tier in percent: water, gods, fun, civic, food, goods; the tier stands on the weakest */
static int tier_needs(const town_tier_needs *need, const town_report *r, const town_state *s, int people_in_tier,
    int out[6])
{
    out[0] = need->water >= 2 ? r->water : 100;
    out[1] = need->religion > 0 ? (r->gods >= need->religion ? r->religion : r->religion * r->gods / need->religion / 2) : 100;
    out[2] = need->entertainment > 0 ? percent(r->entertainment, need->entertainment) : 100;
    out[3] = need->education > 0 ? r->civic : 100;
    out[4] = need->food_types > 0 ? (r->food_months <= 0 ? 0 : r->food_types >= need->food_types ? 100 : 50) : 100;
    out[5] = 100;
    for (int g = 0; g < TOWN_GOODS; g++) {
        if (need->goods[g]) {
            int want = ceil_div(people_in_tier > 0 ? people_in_tier : GOODS_PEOPLE_PER_UNIT, GOODS_PEOPLE_PER_UNIT);
            int have = percent(s->goods[g], want);
            out[5] = have < out[5] ? have : out[5];
        }
    }
    int met = 100;
    for (int i = 0; i < 6; i++) {
        met = out[i] < met ? out[i] : met;
    }
    return met;
}

void town_report_now(const town_state *s, const town_tables *t, town_report *r)
{
    memset(r, 0, sizeof(*r));
    int people = town_population(s);
    r->workers = people * WORKER_PERCENT / 100;
    r->jobs = people * CIVIL_JOBS_PERCENT / 100;
    for (int b = 0; b < TOWN_BUILDINGS; b++) {
        r->jobs += s->buildings[b] * t->laborers[b];
    }
    // Farms take workers first, as a governor would order in a famine; the rest share what is left
    int farm_jobs = s->buildings[TOWN_FARM] * t->laborers[TOWN_FARM] + s->buildings[TOWN_FARM2] * t->laborers[TOWN_FARM2];
    r->farms_staffed = percent(r->workers, farm_jobs);
    int left = r->workers > farm_jobs ? r->workers - farm_jobs : 0;
    r->staffed = percent(left, r->jobs - farm_jobs);
    r->unemployed = r->workers > r->jobs ? percent(r->workers - r->jobs, r->workers) : 0;
    r->water = coverage(s, t, TOWN_FOUNTAIN, people);
    r->religion = coverage(s, t, TOWN_TEMPLE, people);
    r->gods = s->buildings[TOWN_TEMPLE] < 5 ? s->buildings[TOWN_TEMPLE] : 5;
    r->entertainment = coverage(s, t, TOWN_THEATRE, people) * 15 / 100 + coverage(s, t, TOWN_ARENA, people) * 20 / 100;
    r->civic = coverage(s, t, TOWN_CIVIC, people);
    r->food_types = (s->food[0] > 0) + (s->food[1] > 0);
    int eats = people * FOOD_PER_PERSON_TENTHS / 10;
    r->food_months = eats > 0 ? (s->food[0] + s->food[1]) / eats : 99;
    for (int g = 0; g < TOWN_GOODS; g++) {
        int need = goods_need(s, t, g);
        r->goods[g] = need > 0 ? s->goods[g] / need : 99;
    }
    for (int tier = 0; tier < TOWN_TIERS; tier++) {
        r->satisfied[tier] = tier_needs(&t->tiers[tier], r, s, s->people[tier], r->needs[tier]);
    }
    r->capacity = town_capacity(s, t);
    int weighted = 0;
    for (int tier = 0; tier < TOWN_TIERS; tier++) {
        weighted += s->people[tier] * r->satisfied[tier];
    }
    int satisfaction = people > 0 ? weighted / people : 100;
    r->mood_target = bound(25 + satisfaction * 45 / 100 - r->unemployed / 3 - TRIBUTE_MOOD[bound(s->tribute, 0, 2)] -
        (r->food_months <= 0 ? 20 : 0), 0, 100);
}

static void produce_and_consume(town_state *s, const town_tables *t, const town_report *r)
{
    int staffed = r->staffed;
    s->food[0] += s->buildings[TOWN_FARM] * t->staple_per_month * r->farms_staffed / 100;
    s->food[1] += s->buildings[TOWN_FARM2] * t->food2_per_month * r->farms_staffed / 100;
    s->raw += s->buildings[TOWN_RAW] * t->raw_per_month * staffed / 100;
    if (s->export_good >= 0) {
        int made = s->buildings[TOWN_WORKSHOP] * t->workshop_per_month * staffed / 100;
        made = made < s->raw ? made : s->raw;
        s->raw -= made;
        s->goods[s->export_good] += made;
    }
    // People eat half from each kind they have
    int eats = town_population(s) * FOOD_PER_PERSON_TENTHS / 10;
    int from_second = s->food[1] < eats / 2 ? s->food[1] : eats / 2;
    s->food[1] -= from_second;
    eats -= from_second;
    if (s->food[0] >= eats) {
        s->food[0] -= eats;
    } else {
        eats -= s->food[0];
        s->food[0] = 0;
        int more = s->food[1] < eats ? s->food[1] : eats;
        s->food[1] -= more;
    }
    for (int g = 0; g < TOWN_GOODS; g++) {
        int need = goods_need(s, t, g);
        s->goods[g] = s->goods[g] > need ? s->goods[g] - need : 0;
    }
}

static int import_goods(town_state *s, const town_tables *t)
{
    int spent = 0;
    for (int g = 0; g < TOWN_GOODS; g++) {
        if (g == s->export_good) {
            continue;
        }
        int need = goods_wanted(s, t, g);
        if (need <= 0 || s->goods[g] >= need * 2) {
            continue;
        }
        int buy = need * 2 - s->goods[g];
        int cost = ceil_div(buy * t->good_price[g], TOWN_UNITS_PER_LOAD);
        if (s->treasury - cost < IMPORT_RESERVE) {
            continue; // the town can't afford it, so its houses go without
        }
        s->treasury -= cost;
        s->goods[g] += buy;
        spent += cost;
    }
    return spent;
}

static void evolve(town_state *s, const town_report *r)
{
    // Down first: a tier whose needs fail loses a fifth of what is unmet each month
    for (int tier = TOWN_TIERS - 1; tier >= 1; tier--) {
        int down = s->people[tier] * (100 - r->satisfied[tier]) / 100 / 5;
        s->people[tier] -= down;
        s->people[tier - 1] += down;
    }
    // Up: an eighth of the tier below moves up, as far as the higher tier's needs are met
    for (int tier = TOWN_TIERS - 1; tier >= 1; tier--) {
        int up = s->people[tier - 1] * r->satisfied[tier] / 100 / 8;
        s->people[tier - 1] -= up;
        s->people[tier] += up;
    }
}

static void migrate(town_state *s, const town_tables *t)
{
    int people = town_population(s);
    int room = town_capacity(s, t) - people;
    int change = 0;
    if (s->mood >= 50 && room > 0) {
        change = people * (s->mood - 45) / 1600 + 2;
        change = change < room ? change : room;
        s->people[0] += change;
    } else if (s->mood < 45) {
        int leave = people * (45 - s->mood) / 400 + 1;
        change = -leave;
        for (int tier = 0; tier < TOWN_TIERS && leave > 0; tier++) {
            int from = s->people[tier] < leave ? s->people[tier] : leave;
            s->people[tier] -= from;
            leave -= from;
        }
    }
    if (room < 0) {
        // Homes lost: people leave from the bottom
        int over = -room;
        for (int tier = 0; tier < TOWN_TIERS && over > 0; tier++) {
            int from = s->people[tier] < over ? s->people[tier] : over;
            s->people[tier] -= from;
            over -= from;
        }
        change += room;
    }
    s->last_change = change;
}

int town_next_shipment(const town_state *s, const town_tables *t)
{
    int shipping = s->shipping;
    if (shipping == TOWN_SHIP_EVERYTHING && s->loyalty < DISOBEY_LOYALTY) {
        shipping = TOWN_SHIP_SURPLUS;
    }
    if (shipping == TOWN_SHIP_NOTHING) {
        return 0;
    }
    int stock = s->export_good >= 0 ? s->goods[s->export_good] : s->raw;
    if (shipping == TOWN_SHIP_SURPLUS && s->export_good >= 0) {
        int reserve = goods_need(s, t, s->export_good) * RESERVE_MONTHS;
        stock = stock > reserve ? stock - reserve : 0;
    }
    return stock / TOWN_UNITS_PER_LOAD;
}

static void quarter(town_state *s, const town_tables *t, town_month *out)
{
    out->ship_loads = town_next_shipment(s, t);
    out->refused_everything = s->shipping == TOWN_SHIP_EVERYTHING && s->loyalty < DISOBEY_LOYALTY;
    int units = out->ship_loads * TOWN_UNITS_PER_LOAD;
    if (s->export_good >= 0) {
        s->goods[s->export_good] -= units;
    } else {
        s->raw -= units;
    }
    out->tribute = s->tribute_due;
    s->tribute_due = 0;
    s->months_to_quarter = 3;
}

int town_start_project(town_state *s, const town_tables *t, int building, int granted)
{
    if (building < 0 || building >= TOWN_BUILDINGS || s->project >= 0) {
        return 0;
    }
    int plots = building == TOWN_HOUSING ? 2 : 1;
    if (s->land < plots) {
        return 0;
    }
    if (building == TOWN_WORKSHOP && s->export_good < 0) {
        return 0;
    }
    if (!granted && s->treasury < t->cost[building]) {
        return 0;
    }
    if (!granted) {
        s->treasury -= t->cost[building];
    }
    s->land -= plots;
    s->project = building;
    s->project_months = t->build_months[building];
    return 1;
}

void town_month_tick(town_state *s, const town_tables *t, town_month *out)
{
    memset(out, 0, sizeof(*out));
    out->built = -1;
    out->decayed = -1;
    town_report r;
    town_report_now(s, t, &r);
    produce_and_consume(s, t, &r);
    out->imported = import_goods(s, t);
    town_report_now(s, t, &r); // needs after this month's goods
    evolve(s, &r);

    // Money: its tax, the capital's share, wages and upkeep
    int tax = 0;
    for (int tier = 0; tier < TOWN_TIERS; tier++) {
        tax += s->people[tier] * t->tiers[tier].tax_multiplier * TAX_PERCENT / TAX_DIVISOR;
    }
    int share = tax * TRIBUTE_SHARE[bound(s->tribute, 0, 2)] / 100;
    s->tribute_due += share;
    int employed = r.workers < r.jobs ? r.workers : r.jobs;
    int upkeep = 0;
    for (int b = 0; b < TOWN_BUILDINGS; b++) {
        upkeep += s->buildings[b];
    }
    s->treasury += tax - share - employed / 20 - upkeep / 2;
    if (s->treasury < 0) {
        // Unpaid wages and upkeep: the people grumble, and every other month a building falls into ruin
        s->treasury = 0;
        s->mood -= 3;
        if (++s->months_unpaid % 2 == 0) {
            int b = next_random(s, TOWN_BUILDINGS);
            for (int i = 0; i < TOWN_BUILDINGS && s->buildings[b] == 0; i++) {
                b = (b + 1) % TOWN_BUILDINGS;
            }
            if (s->buildings[b] > 0 && b != TOWN_HOUSING) {
                s->buildings[b]--;
                s->land++;
                out->decayed = b;
            }
        }
    } else {
        s->months_unpaid = 0;
    }

    // The people's mood follows what they have; the governor's loyalty follows the tribute
    s->mood = bound(s->mood + (r.mood_target - s->mood) / 4, 0, 100);
    s->loyalty = bound(s->loyalty + (s->tribute == TOWN_TRIBUTE_HEAVY ? -2 : s->tribute == TOWN_TRIBUTE_LIGHT ? 1 : 0),
        0, 100);
    migrate(s, t);

    if (s->project >= 0 && --s->project_months <= 0) {
        int batch = s->project == TOWN_FARM || s->project == TOWN_FARM2 || s->project == TOWN_RAW ||
            s->project == TOWN_WORKSHOP ? 2 : s->project == TOWN_FOUNTAIN ? 3 : 1;
        s->buildings[s->project] += batch;
        out->built = s->project;
        s->project = -1;
    }
    if (--s->months_to_quarter <= 0) {
        quarter(s, t, out);
    }
    // Stores and money stay far below integer limits, however long the game
    s->treasury = bound(s->treasury, 0, TOWN_STOCK_LIMIT);
    s->tribute_due = bound(s->tribute_due, 0, TOWN_STOCK_LIMIT);
    s->raw = bound(s->raw, 0, TOWN_STOCK_LIMIT);
    for (int i = 0; i < TOWN_FOODS; i++) {
        s->food[i] = bound(s->food[i], 0, TOWN_STOCK_LIMIT);
    }
    for (int g = 0; g < TOWN_GOODS; g++) {
        s->goods[g] = bound(s->goods[g], 0, TOWN_STOCK_LIMIT);
    }
    if (s->mood < UNREST_MOOD) {
        if (++s->months_unrest >= UNREST_MONTHS) {
            out->lost = 1;
        }
    } else {
        s->months_unrest = 0;
    }
}

const char *town_building_name(int building)
{
    static const char *NAMES[] = { "farms", "orchards", "fountains", "a temple", "a theatre", "an amphitheatre",
        "a school, doctor and baths", "a quarter of homes", "raw-material yards", "workshops" };
    return building >= 0 && building < TOWN_BUILDINGS ? NAMES[building] : "nothing";
}

const char *town_tier_name(int tier)
{
    static const char *NAMES[] = { "tents", "casae", "insulae", "villas" };
    return NAMES[bound(tier, 0, TOWN_TIERS - 1)];
}

const char *town_tribute_name(int tribute)
{
    static const char *NAMES[] = { "light", "normal", "heavy" };
    return NAMES[bound(tribute, 0, 2)];
}

const char *town_shipping_name(int shipping)
{
    static const char *NAMES[] = { "surplus", "everything", "nothing" };
    return NAMES[bound(shipping, 0, 2)];
}

const char *town_order_name(int order)
{
    static const char *NAMES[] = { "grow", "export", "save" };
    return NAMES[bound(order, 0, 2)];
}

const char *town_good_name(int good)
{
    static const char *NAMES[] = { "pottery", "furniture", "oil", "wine" };
    return good >= 0 && good < TOWN_GOODS ? NAMES[good] : "goods";
}
