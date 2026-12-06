#ifndef FORK_HOLDING_SIM_H
#define FORK_HOLDING_SIM_H

#include "building/type.h"

/*
 * Holdings v3: what a governor sees in a real city running in a background copy of the game (what the advisors
 * and overlays would show the player), and what he can do there, with the player's own tools. Every action goes through the game's own rules (placement, repair, granaries,
 * fire risk, health); this module only chooses where and charges the cost the way the player's build does.
 * Used by the background child (holding_child.c) and the FORK_SIMULATE experiment.
 */

#define HOLDING_SIM_MAX_PLOTS 3
#define HOLDING_SIM_MAX_OPTIONS 4

/** The risks an advisor or overlay shows the player; a governor builds against one */
typedef enum {
    HOLDING_RISK_NONE = 0,
    HOLDING_RISK_FIRE,        /**< buildings no prefect reaches: a prefecture, prefects first for labour */
    HOLDING_RISK_HEALTH,      /**< houses without a doctor: a clinic, health first */
    HOLDING_RISK_COLLAPSE,    /**< buildings no engineer reaches: an engineer's post, engineers first */
    HOLDING_RISK_COUNT
} holding_risk;

typedef struct {
    building_type type;
    int cost;
    int workers;
    int plots;
    int x[HOLDING_SIM_MAX_PLOTS];
    int y[HOLDING_SIM_MAX_PLOTS];
    int is_food;
} holding_growth_option;

typedef struct {
    int population;
    int houses;
    int buildings;
    int ruins;
    int burning;
    int treasury;
    int mood;
    int health;
    int unemployed_pct;
    int idle_workers;
    int food_months;
    int prefects;
    int doctors;      /**< workers in doctors, hospitals, barbers and baths */
    int people[5];    /**< tents, casae, insulae, villas, palaces */
} holding_status;

/** What the advisors and overlays would tell the player */
typedef struct {
    int fire_risk;         /**< buildings at high fire risk (no prefect passing) */
    int collapse_risk;     /**< buildings at high risk of collapse (no engineer passing) */
    int no_doctor;         /**< people in houses no doctor reaches */
    int favor;             /**< Caesar's favour */
    int request_resource;  /**< Caesar's oldest open request: 0 none */
    int request_amount;
    int request_months;    /**< months left to comply */
    int request_can_comply;
    int request_id;
    int angry_god;         /**< the least happy god, or -1 when all are content */
    int god_mood;
    int god_bolts;         /**< wrath bolts */
    int festival_cost;     /**< a small festival */
    int wages;
    int rome_wages;
} holding_briefing;

void holding_sim_status(holding_status *s);

/** Up to max options, most useful first: food when short, then more of what the city already makes. */
int holding_sim_growth_options(holding_growth_option *out, int max);

/** Builds option o on its plot p, charging the treasury. Returns the cost, or 0 if the game refused. */
int holding_sim_build(const holding_growth_option *o, int plot);

/** The building that answers a risk, on plots next to the most exposed buildings. 0 when there is none. */
int holding_sim_prepare_option(holding_risk risk, holding_growth_option *o);

/** The game's own repair on every ruin, houses first; others only while idle workers can staff them. */
int holding_sim_repair(int *repaired, int *let_go);

void holding_sim_briefing(holding_briefing *b);

/** Labour priority for a risk (prefects for fire, doctors for health, engineers for collapse). */
void holding_sim_prepare(holding_risk risk);

/** A small festival for the least happy god, as the player holds one. Returns the cost, 0 if not held. */
int holding_sim_festival(void);

/** Sends Caesar what his request asks for, as the player does from the advisor. 1 if sent. */
int holding_sim_comply(int request_id);

/** Sets the city's tax rate (0-25) and, with wages >= 0, its wages. */
void holding_sim_set_tax_wages(int tax, int wages);

/**
 * Herds (sheep, wolves, zebras) search the whole map on every step they can't make, which in a grown city costs
 * seconds a month. Nobody visits a holding, so its background copy has none. Returns how many went.
 */
int holding_sim_remove_herds(void);

/**
 * Places up to lots vacant lots by a road, charged as the player's. best: only lots in a fountain's reach, next
 * to houses first (an able governor); otherwise the first lots the game accepts in map order (a poor one).
 * Returns the number placed.
 */
int holding_sim_place_housing(int lots, int best);


/** Builds type on the nearest plot the game accepts within radius of (cx, cy). Cost, 0 no plot, -1 not allowed in
 * this scenario, -2 not enough money. */
int holding_sim_build_near(building_type type, int cx, int cy, int radius);
/** Up to lots vacant lots inside the block, watered ones next to houses first. Returns the number placed. */
int holding_sim_place_housing_in(int x0, int y0, int x1, int y1, int lots);
/** Clear land within two tiles of a road: a lot the game would take. */
int holding_sim_lot_ok(int x, int y);

#endif // FORK_HOLDING_SIM_H
