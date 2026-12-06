#ifndef FORK_OLDCITY_PLAN_H
#define FORK_OLDCITY_PLAN_H

#include "fork/holding_proto.h"

/*
 * Holdings v3: the governor of an old city. He sees what the player would have seen there: the game's own
 * messages of the quarter and what the advisors and overlays show (fire and collapse risk no one tends, people
 * without a doctor, an angry god, Caesar's request). The game builds a menu of the player's own tools from it,
 * the governor picks one to three (Haiku, or his trait's rule), and the background copy carries them out.
 * Pure: unit-tested.
 */

#define OLDCITY_MAX_OPTIONS 10
#define OLDCITY_MAX_PICKS 3
#define OLDCITY_TEXT 200
#define OLDCITY_WHY 200
#define OLDCITY_RESERVE 150       /**< denarii a governor keeps back for repairs */
#define OLDCITY_ASK_BELOW 400     /**< he may ask the capital for money below this */
#define OLDCITY_ASK_AMOUNT 600
#define OLDCITY_RISK_SHOWN 3       /**< buildings at risk before the menu offers a building against it */
#define OLDCITY_NO_DOCTOR_SHOWN 100

typedef enum {
    OLDCITY_TRAIT_BUILDER = 0,   /**< grows the city; guards against a risk only when it is large */
    OLDCITY_TRAIT_CAUTIOUS,      /**< guards against every risk, keeps gods and Caesar content; builds when rich */
    OLDCITY_TRAIT_GREEDY,        /**< taxes, builds what sells, pleases Caesar; keeps a tenth of the tribute */
    OLDCITY_TRAITS
} oldcity_trait;

typedef enum {
    OLDCITY_OPT_PREPARE = 0,
    OLDCITY_OPT_BUILD,
    OLDCITY_OPT_REPAIR,
    OLDCITY_OPT_FESTIVAL,
    OLDCITY_OPT_COMPLY,
    OLDCITY_OPT_TAX_UP,
    OLDCITY_OPT_TAX_DOWN,
    OLDCITY_OPT_ASK,
    OLDCITY_OPT_SAVE
} oldcity_option_kind;

typedef struct {
    int kind;
    int cost;              /**< denarii from the holding's treasury (0 for ask, tax, save, comply) */
    int risk;              /**< for prepare: holding_risk */
    int request;           /**< for comply: Caesar's request id */
    int amount;            /**< for ask */
    holding_menu_item item;
    char text[OLDCITY_TEXT];
} oldcity_option;

typedef struct {
    int count;
    oldcity_option options[OLDCITY_MAX_OPTIONS];
} oldcity_menu;

const char *oldcity_building_name(int type);
const char *oldcity_god_name(int god);
const char *oldcity_trait_name(int trait);
const char *oldcity_trait_line(int trait);

void oldcity_plan_menu(const holding_report *r, oldcity_menu *m);

/** The trait's picks (indexes into the menu), at most OLDCITY_MAX_PICKS, within the treasury. */
int oldcity_plan_rule(const oldcity_menu *m, const holding_report *r, int trait, int *picks);

/** What happened this quarter, from the game's messages: "Two fires and a riot; Ceres is angry." */
void oldcity_plan_events(const holding_report *r, char *out, int size);
/** What the advisors would warn of now: "14 buildings no prefect reaches; Caesar's request is due in 4 months." */
void oldcity_plan_concerns(const holding_report *r, char *out, int size);

/** Haiku's answer {"picks": [n, ...], "why": "..."}, numbers from 1. Returns how many picks, 0 if unusable. */
int oldcity_plan_parse(const char *text, const oldcity_menu *m, int treasury, int *picks, char *why, int size);

/** Turns picks into actions; an ask becomes *ask (denarii), not an action. Returns how many actions. */
int oldcity_plan_actions(const oldcity_menu *m, const int *picks, int n, holding_action *out, int *ask);

/** A short sentence for the governor's choice when no AI wrote one. */
void oldcity_plan_rule_why(const oldcity_menu *m, const int *picks, int n, int trait, char *why, int size);

// ---- Empire mode step 1 (pure, unit-tested) ----

/** Loads of goods a governor sends a year at this loyalty (0-100): 1 to 8 */
int oldcity_goods_loads(int loyalty);
/** Loyalty in the words a panel shows: devoted, loyal, dutiful, cool, resentful */
const char *oldcity_loyalty_word(int loyalty);
/**
 * Places old cities' markers on the empire map. Each wants its own city's spot (want_x/y); a marker never sits
 * within `radius` of a city already on the map (taken_x/y) or of a marker placed before it, so it is nudged to
 * the nearest free spot on rings around its own.
 */
void oldcity_place_markers(const int *want_x, const int *want_y, int n, const int *taken_x, const int *taken_y,
    int n_taken, int radius, int *out_x, int *out_y);

// ---- The province panel's report on the city (pure, unit-tested) ----

#define OLDCITY_CLAUSES 8
#define OLDCITY_CLAUSE_LENGTH 200

/** Buildings really placed in a quarter's report (a report from an older save only knew the last kind built) */
int oldcity_plan_built(const holding_report *r);
/** Mood in the words of a Roman city's own advisors: happy, content, uneasy, unhappy, on the edge of revolt */
const char *oldcity_mood_word(int mood);
/** What he did last quarter, as it really happened: "built an oil workshop, rebuilt 3 ruins, sent home 219 Dn" */
void oldcity_plan_did(const holding_report *r, char *out, int size);
/**
 * What a player in his place would look up, as short sentences, most important first (the panel packs as many as
 * fit): people and mood, treasury, buildings built since he took charge, his last quarter, what the quarter brought,
 * and the concerns he left. Returns how many.
 */
int oldcity_plan_summary(const holding_report *r, int prev_population, int built_total,
    char clauses[OLDCITY_CLAUSES][OLDCITY_CLAUSE_LENGTH]);
/** The letter the Report button posts, in his own voice: the facts above and his own reason (why, may be empty) */
void oldcity_plan_report_letter(const holding_report *r, int prev_population, int built_total, const char *why,
    const char *city, const char *governor, char *out, int size);

// ---- Old cities in the empire window's trade list (pure, unit-tested) ----

/**
 * Order of two entries of the trade list when one of them is a province (prov_a/prov_b non-zero). When sorting by
 * name they mix with the trade cities by name; by any other order a province has no trade figures and comes after the
 * trade cities, provinces among themselves by name. Not reversed: the caller reverses.
 */
int oldcity_sidebar_compare(int by_name, const char *name_a, int prov_a, const char *name_b, int prov_b);
/**
 * Whether a province is listed under the current filters. Open/closed/land/sea are about trade routes, so they hide it.
 * A resource filter matches the good it sends (good 0: it sends denarii, no good); selected 0 means any good. A
 * province sends you its good, as a trade city that sells it does, so the "buys" filter hides it.
 */
int oldcity_sidebar_matches(int trade_route_filter, int by_resource, int by_sells, int by_buys, int selected, int good);

#endif // FORK_OLDCITY_PLAN_H
