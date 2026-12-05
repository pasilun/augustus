#ifndef FORK_TOWN_PLAN_H
#define FORK_TOWN_PLAN_H

/**
 * The governor's quarterly plan: the game builds a legal menu of projects with their forecasts, the
 * governor (Haiku, or his trait without an AI) picks one and says why. Pure: no game state.
 * His answer is strict JSON: {"pick": <menu number>, "why": "<one sentence>"}; anything else falls back
 * to his trait and is logged.
 */

#include "fork/town_rules.h"

#define TOWN_MENU_MAX 6
#define TOWN_WHY_LENGTH 160

typedef enum {
    TOWN_TRAIT_HONEST = 0,
    TOWN_TRAIT_GREEDY,
    TOWN_TRAIT_AMBITIOUS,
    TOWN_TRAIT_TIMID,
    TOWN_TRAIT_BUILDER,
    TOWN_TRAIT_MISER,
    TOWN_TRAITS
} town_trait;

typedef struct {
    int building;               /**< town_building, or -1 for "build nothing, save the money" */
    int cost;
    int needs_grant;            /**< Costs more than the town has: the governor asks the capital */
    int months;
    char forecast[120];         /**< "religion 40% -> 75%; insulae can grow" */
} town_option;

typedef struct {
    int count;
    town_option options[TOWN_MENU_MAX];
} town_menu;

/** The legal projects now, most useful first, always ending with "save the money" */
void town_plan_menu(const town_state *s, const town_tables *t, town_menu *menu);

/** His trait's own pick, when no AI answers: an index into the menu */
int town_plan_rule_pick(const town_state *s, const town_menu *menu, int trait);

/** Parses his answer; returns the menu index, or -1 if the answer is unusable (why is then empty) */
int town_plan_parse(const char *json, const town_menu *menu, char *why, int why_size);

const char *town_trait_name(int trait);

#endif // FORK_TOWN_PLAN_H
