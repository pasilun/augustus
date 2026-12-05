#ifndef FORK_HOLDING_SIM_H
#define FORK_HOLDING_SIM_H

#include "building/type.h"

/*
 * Holdings v3: what a governor can do to a real city running in a background copy of the game, and the threats
 * the empire raises against it. Every action goes through the game's own rules (placement, repair, granaries,
 * fire risk, health); this module only chooses where and charges the cost the way the player's build does.
 * Used by the background child (holding_child.c) and the FORK_SIMULATE experiment.
 */

#define HOLDING_SIM_MAX_PLOTS 3
#define HOLDING_SIM_MAX_OPTIONS 4

typedef enum {
    HOLDING_THREAT_NONE = 0,
    HOLDING_THREAT_FIRE_SEASON,   /**< six months of raised fire risk; the prefects decide */
    HOLDING_THREAT_SICKNESS,      /**< city health cut; the game's own plague follows below 40 */
    HOLDING_THREAT_GRAIN_LEVY,    /**< Rome takes a share of the granaries */
    HOLDING_THREAT_COUNT
} holding_threat;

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

typedef struct {
    holding_threat kind;
    int severity;     /**< 1 mild, 2 serious, 3 severe */
    int months_left;  /**< for fire season */
    int prepared;     /**< the governor prepared for it this quarter */
} holding_threat_state;

void holding_sim_status(holding_status *s);

/** Up to max options, most useful first: food when short, then more of what the city already makes. */
int holding_sim_growth_options(holding_growth_option *out, int max);

/** Builds option o on its plot p, charging the treasury. Returns the cost, or 0 if the game refused. */
int holding_sim_build(const holding_growth_option *o, int plot);

/** The building that answers a threat (a prefecture for fire, a doctor for sickness), on plots next to the
 * most exposed houses. Returns 0 when there is none (a levy, or no plot). */
int holding_sim_prepare_option(holding_threat kind, holding_growth_option *o);

/** Buys loads of the food the granaries hold most of, at Rome's price; returns the loads bought. */
int holding_sim_buy_grain(int loads);
int holding_sim_grain_price(void);

/** The game's own repair on every ruin, houses first; others only while idle workers can staff them. */
int holding_sim_repair(int *repaired, int *let_go);

/** Labour priority for the coming threat (prefects for fire, doctors for sickness, food for a levy). */
void holding_sim_prepare(holding_threat kind);

/** Starts a threat now. Returns what it took at once (grain for a levy, health for sickness). */
int holding_sim_threat_start(holding_threat_state *t, holding_threat kind, int severity);

/** Called at the start of each month while a threat lasts. */
void holding_sim_threat_month(holding_threat_state *t);

/** Sets the city's tax rate (0-25) and, with wages >= 0, its wages. */
void holding_sim_set_tax_wages(int tax, int wages);

/**
 * Herds (sheep, wolves, zebras) search the whole map on every step they can't make, which in a grown city costs
 * seconds a month. Nobody visits a holding, so its background copy has none. Returns how many went.
 */
int holding_sim_remove_herds(void);

const char *holding_threat_name(holding_threat kind);

#endif // FORK_HOLDING_SIM_H
