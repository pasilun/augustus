#ifndef FORK_OLDCITY_PLAN_H
#define FORK_OLDCITY_PLAN_H

#include "fork/holding_proto.h"

/*
 * Holdings v3: the governor of an old city. Each quarter the game builds a menu from the background copy's
 * report (with a forecast for each item), the governor picks one to three (Haiku, or his trait's rule), and
 * the picks become actions the background copy carries out. Pure: unit-tested.
 */

#define OLDCITY_MAX_OPTIONS 10
#define OLDCITY_MAX_PICKS 3
#define OLDCITY_TEXT 200
#define OLDCITY_WHY 200
#define OLDCITY_RESERVE 150       /**< denarii a governor keeps back for repairs */
#define OLDCITY_ASK_BELOW 400     /**< he may ask the capital for money below this */
#define OLDCITY_ASK_AMOUNT 600
#define OLDCITY_GRAIN_LOADS 15

typedef enum {
    OLDCITY_TRAIT_BUILDER = 0,   /**< grows the city; prepares only for a severe threat */
    OLDCITY_TRAIT_CAUTIOUS,      /**< prepares for every threat, repairs, saves; builds only when rich */
    OLDCITY_TRAIT_GREEDY,        /**< taxes, builds for export, keeps a tenth of the tribute */
    OLDCITY_TRAITS
} oldcity_trait;

typedef enum {
    OLDCITY_OPT_PREPARE = 0,
    OLDCITY_OPT_BUILD,
    OLDCITY_OPT_REPAIR,
    OLDCITY_OPT_TAX_UP,
    OLDCITY_OPT_TAX_DOWN,
    OLDCITY_OPT_ASK,
    OLDCITY_OPT_SAVE
} oldcity_option_kind;

typedef struct {
    int kind;
    int cost;              /**< denarii from the holding's treasury (0 for ask, tax, save) */
    int threat;            /**< for prepare */
    int loads;             /**< grain bought, for prepare against a levy */
    int amount;            /**< for ask */
    holding_menu_item item;
    char text[OLDCITY_TEXT];
} oldcity_option;

typedef struct {
    int count;
    oldcity_option options[OLDCITY_MAX_OPTIONS];
} oldcity_menu;

typedef struct {
    int kind;              /**< holding_threat; 0 none */
    int severity;
    int in_progress;       /**< it has started (a fire season lasts six months) */
} oldcity_forecast;

const char *oldcity_building_name(int type);
const char *oldcity_threat_words(int kind);
const char *oldcity_trait_name(int trait);
const char *oldcity_trait_line(int trait);

void oldcity_plan_menu(const holding_report *r, const oldcity_forecast *f, oldcity_menu *m);

/** The trait's picks (indexes into the menu), at most OLDCITY_MAX_PICKS, within the treasury. */
int oldcity_plan_rule(const oldcity_menu *m, const holding_report *r, const oldcity_forecast *f, int trait,
    int *picks);

/** Haiku's answer {"picks": [n, ...], "why": "..."}, numbers from 1. Returns how many picks, 0 if unusable. */
int oldcity_plan_parse(const char *text, const oldcity_menu *m, int treasury, int *picks, char *why, int size);

/** Turns picks into actions; an ask becomes *ask (denarii), not an action. Returns how many actions. */
int oldcity_plan_actions(const oldcity_menu *m, const int *picks, int n, holding_action *out, int *ask);

/** A short sentence for the governor's choice when no AI wrote one. */
void oldcity_plan_rule_why(const oldcity_menu *m, const int *picks, int n, int trait, char *why, int size);

#endif // FORK_OLDCITY_PLAN_H
