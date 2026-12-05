#ifndef FORK_HOLDINGS_H
#define FORK_HOLDINGS_H

#include "fork/town_plan.h"
#include "fork/town_rules.h"

#include <stdint.h>

/**
 * Holdings v2 (5 December): each holding is a small Caesar III town without tiles (town_rules.c),
 * seeded from its empire-map city at about 40% of the capital's people, with the game's own numbers
 * copied in when granted. Its governor plans a project each quarter (Haiku from a legal menu with
 * forecasts, or his trait without an AI) and asks the capital for money when he can't afford it. The
 * player sets tribute, shipping and one standing order, funds or refuses requests, and keeps or replaces
 * the governor. `HOLD` v2; a v1 holding loads as a seeded town. Off with features.json.
 */

#define FORK_HOLDINGS_MAX 3
#define FORK_HOLDINGS_GRANT_CAP 1           /**< Grants stop at this many (one to begin with) */
#define FORK_HOLDING_FIRST_GRANT_MONTH 6
#define FORK_HOLDING_FIRST_GRANT_TRUST 50
#define FORK_HOLDING_REPLACE_COST 300
#define FORK_HOLDING_SIZE_PERCENT 40        /**< Of the capital's people when granted */
#define FORK_HOLDING_MAX_START 2000
#define FORK_HOLDING_CITY_NAME_LENGTH 32
#define FORK_GOVERNOR_NAME_LENGTH 40

typedef struct {
    int active;
    int city_id;
    uint8_t city_name[FORK_HOLDING_CITY_NAME_LENGTH];   /**< In game encoding, checked on load */
    int resource;               /**< The game resource it ships home */
    town_tables tables;         /**< The game's numbers when granted: the town never changes with a new scenario */
    town_state town;
    char governor[FORK_GOVERNOR_NAME_LENGTH];
    int trait;                  /**< town_trait */
    int governor_since;
    int granted_month;
    int plan_building;          /**< His current plan: a town_building, or -1 to save */
    int plan_month;
    int plan_by_ai;
    char why[TOWN_WHY_LENGTH];  /**< His sentence for it */
    int request_building;       /**< A project he asks the capital to pay for, or -1 */
    int request_cost;
    int request_month;
    int skimmed_unfound;        /**< Denarii a greedy governor kept that no procurator has found */
    int finding;                /**< Denarii the procurator found: pardon or replace */
    int finding_month;
    int last_arrival_month;
    int last_loads;
    int last_tribute;
} fork_holding;

void fork_holdings_register(void);
void fork_holdings_month_end(void);

int fork_holdings_count(void);
const fork_holding *fork_holdings_get(int i);
int fork_holdings_index_of_city(int city_id);

void fork_holdings_city_name(const fork_holding *h, char *out, int size);
/** What it ships: "pottery", "marble" */
const char *fork_holdings_resource_name(const fork_holding *h);

// Player actions; each returns 0 if done, else why not (for the panel's notice line)
const char *fork_holdings_cycle_tribute(int i);
const char *fork_holdings_cycle_shipping(int i);
const char *fork_holdings_cycle_order(int i);
const char *fork_holdings_replace_governor(int i);
const char *fork_holdings_fund(int i);
const char *fork_holdings_refuse(int i);
const char *fork_holdings_pardon(int i);

// ---- Debug (fork/debug.c) and the self-test ----

/** Grants a holding now, past the grant rules and the cap (up to the maximum); 0 if done, else why */
const char *fork_holdings_debug_grant(void);
int fork_holdings_debug_loyalty(int i, int loyalty);
int fork_holdings_debug_mood(int i, int mood);
/** The governor plans now (the AI if on, else his trait) */
void fork_holdings_debug_plan(int i);
/** Runs the procurator's audit now */
void fork_holdings_debug_audit(void);
/** Loads a HOLD section from bytes, as the save loader would (the self-test's v1 migration check) */
void fork_holdings_debug_load(const uint8_t *bytes, int length, int version);
/** Whether its governor is still working out this quarter's plan (an AI answer on its way) */
int fork_holdings_planning(int i);
/** For the self-test: the town itself */
town_state *fork_holdings_debug_town(int i);

#endif // FORK_HOLDINGS_H
