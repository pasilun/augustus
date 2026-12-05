#ifndef FORK_TOWN_RULES_H
#define FORK_TOWN_RULES_H

/**
 * A town without tiles: Caesar III's rules as counts and rates, ticked monthly (Holdings v2, 5 December).
 * Holdings now, rival cities later. Pure: integer maths, no game state, so the unit tests and the balance
 * harness run it. The game copies its own numbers into town_tables when a town is seeded (town_seed in
 * holdings.c); town_tables_default() holds Caesar III's defaults for tests.
 *
 * Units: people; goods and food in units, 100 to a cartload, as the game counts them; denarii.
 */

#include <stdint.h>

#define TOWN_TIERS 4            /**< Tents, casae, insulae, villas */
#define TOWN_GOODS 4            /**< Pottery, furniture, oil, wine */
#define TOWN_FOODS 2            /**< A staple, and a second type for villas */
#define TOWN_UNITS_PER_LOAD 100

typedef enum {
    TOWN_FARM = 0,              /**< The staple: wheat, as a wheat farm makes it */
    TOWN_FARM2,                 /**< A second food (fruit, vegetables, meat) */
    TOWN_FOUNTAIN,
    TOWN_TEMPLE,                /**< Each a different god, up to five */
    TOWN_THEATRE,
    TOWN_ARENA,
    TOWN_CIVIC,                 /**< School, doctor and baths, as one block */
    TOWN_HOUSING,               /**< A block of homes */
    TOWN_RAW,                   /**< The raw material of the town's own trade (clay, timber, olives, vines...) */
    TOWN_WORKSHOP,              /**< Turns it into its good, if the town's trade is a house good */
    TOWN_BUILDINGS
} town_building;

typedef enum {
    TOWN_TRIBUTE_LIGHT = 0,
    TOWN_TRIBUTE_NORMAL = 1,
    TOWN_TRIBUTE_HEAVY = 2
} town_tribute;

typedef enum {
    TOWN_SHIP_SURPLUS = 0,      /**< What the town's own houses don't need */
    TOWN_SHIP_EVERYTHING = 1,   /**< All of it: its own houses go without */
    TOWN_SHIP_NOTHING = 2
} town_shipping;

typedef enum {
    TOWN_ORDER_GROW = 0,
    TOWN_ORDER_EXPORT = 1,
    TOWN_ORDER_SAVE = 2
} town_order;

/** What one tier needs, from the game's house models */
typedef struct {
    int water;                  /**< 1 well, 2 or 3 fountains */
    int religion;               /**< Gods */
    int entertainment;          /**< Points */
    int education;              /**< Civic: 0 none, 1 or more needs the civic block */
    int food_types;
    int goods[TOWN_GOODS];      /**< 1 if needed */
    int tax_multiplier;
} town_tier_needs;

typedef struct {
    town_tier_needs tiers[TOWN_TIERS];
    int laborers[TOWN_BUILDINGS];       /**< Workers each building needs */
    int cost[TOWN_BUILDINGS];           /**< Denarii a project of this kind costs */
    int build_months[TOWN_BUILDINGS];
    int serves[TOWN_BUILDINGS];         /**< People a service building covers */
    int staple_per_month;               /**< Units a staple farm makes at full staff (wheat 160) */
    int food2_per_month;                /**< Units the second farm makes (80) */
    int raw_per_month;                  /**< 80 */
    int workshop_per_month;             /**< 40 */
    int housing_per_block;              /**< People a housing project adds room for */
    int good_price[TOWN_GOODS];         /**< Denarii a load costs to import */
    int export_price;                   /**< Denarii a load of its trade good fetches */
} town_tables;

typedef struct {
    int people[TOWN_TIERS];
    int buildings[TOWN_BUILDINGS];
    int land;                           /**< Building plots left: growth stops when they run out */
    int food[TOWN_FOODS];               /**< Units in the granary */
    int goods[TOWN_GOODS];              /**< Units of house goods in store */
    int raw;                            /**< Units of raw material */
    int export_good;                    /**< Which house good it makes (0-3), or -1 if it exports its raw material */
    int export_stock;                   /**< Units of its trade good waiting to be shipped (raw or made) */
    int treasury;
    int mood;                           /**< 0-100: the people's */
    int loyalty;                        /**< 0-100: the governor's, to the player */
    int months_unrest;
    int tribute;                        /**< town_tribute */
    int shipping;                       /**< town_shipping */
    int order;                          /**< town_order */
    int tribute_due;                    /**< Denarii set aside for the capital this quarter */
    int months_to_quarter;
    int project;                        /**< town_building under construction, or -1 */
    int project_months;
    int last_change;                    /**< People gained or lost last month */
    int months_unpaid;                  /**< Months the treasury could not pay upkeep */
    uint32_t seed;
} town_state;

/** What a month produced for the game to carry out */
typedef struct {
    int ship_loads;                     /**< Loads of the town's trade good for the capital */
    int tribute;                        /**< Denarii for the capital */
    int imported;                       /**< Denarii the town spent buying house goods */
    int built;                          /**< A finished project, or -1 */
    int decayed;                        /**< A building fell into ruin for want of upkeep, or -1 */
    int refused_everything;             /**< The governor openly shipped only the surplus */
    int lost;                           /**< In revolt too long: the town is lost */
} town_month;

/** What the town's people have and lack, for the panel and the governor */
typedef struct {
    int workers;
    int jobs;
    int staffed;                        /**< Percent of jobs filled, farms excepted */
    int farms_staffed;                  /**< Percent of farm jobs filled: farms get workers first */
    int unemployed;                     /**< Percent of workers without a job */
    int water;                          /**< Percent of people a fountain reaches */
    int religion;                       /**< Percent a temple reaches */
    int gods;
    int entertainment;                  /**< Points */
    int civic;                          /**< Percent the civic block reaches */
    int food_types;
    int food_months;                    /**< Months of food in store */
    int goods[TOWN_GOODS];              /**< Months of each good its houses need (99 if not needed) */
    int satisfied[TOWN_TIERS];          /**< Percent of each tier's needs met: the weakest need */
    int needs[TOWN_TIERS][6];           /**< Each need's percent per tier: water, gods, fun, civic, food, goods */
    int capacity;
    int mood_target;
} town_report;

void town_tables_default(town_tables *t);
/** Bounds every number in tables read from a file, so a corrupt save gives odd numbers, never overflow */
void town_tables_sanitize(town_tables *t);
int town_population(const town_state *s);
int town_capacity(const town_state *s, const town_tables *t);

/** A new town of about `people`, its trade good (-1 for raw) and its food: the seed for holdings */
void town_seed(town_state *s, const town_tables *t, int people, int export_good, uint32_t seed);

void town_report_now(const town_state *s, const town_tables *t, town_report *r);
void town_month_tick(town_state *s, const town_tables *t, town_month *out);

/** Starts a project; returns 0 if it can't be built (one at a time, land, money unless granted) */
int town_start_project(town_state *s, const town_tables *t, int building, int granted);

/** Loads the next shipment would carry at today's stock and orders */
int town_next_shipment(const town_state *s, const town_tables *t);

const char *town_building_name(int building);
const char *town_tier_name(int tier);
const char *town_tribute_name(int tribute);
const char *town_shipping_name(int shipping);
const char *town_order_name(int order);
const char *town_good_name(int good);

#endif // FORK_TOWN_RULES_H
