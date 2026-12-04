#ifndef FORK_HOLDINGS_H
#define FORK_HOLDINGS_H

#include "fork/holdings_rules.h"

#include <stdint.h>

/**
 * Holdings: empire-map cities the governor owns by imperial grant (slice brief, 4 December). Each has a
 * focus (a good it sells, shipped home every 3 months, or trade, paid in denarii), a tax, and a governor
 * who picks one deed a month from a legal menu (Jev, or his trait without an AI). The Emperor's
 * procurator finds skimming. Rules in holdings_rules.c; `HOLD` save section. Off with features.json.
 */

#define FORK_HOLDING_CITY_NAME_LENGTH 32
#define FORK_GOVERNOR_NAME_LENGTH 40

typedef struct {
    int active;
    int city_id;
    uint8_t city_name[FORK_HOLDING_CITY_NAME_LENGTH];   /**< In game encoding, checked on load */
    fork_holding_state s;
    char governor[FORK_GOVERNOR_NAME_LENGTH];
    int governor_since;
    int granted_month;
    int last_deed;
    int last_deed_month;
    int skimmed_unfound;        /**< Loads or denarii skimmed that no procurator has found yet */
    int finding;                /**< The procurator found this much skimmed: replace or pardon */
    int finding_month;
    int help_month;             /**< When an ambitious governor asked for help */
    int last_arrival_month;
    int last_arrival;           /**< Loads or denarii that arrived last */
} fork_holding;

void fork_holdings_register(void);
void fork_holdings_month_end(void);

int fork_holdings_count(void);
/** The i-th active holding, 0 <= i < count */
const fork_holding *fork_holdings_get(int i);
/** The holding on this empire city, or -1 */
int fork_holdings_index_of_city(int city_id);

/** The holding's name in plain ASCII, for prompts, logs and buttons */
void fork_holdings_city_name(const fork_holding *h, char *out, int size);
/** The focus in words: "wine", or "trade (denarii)" */
const char *fork_holdings_focus_name(const fork_holding *h);
/** Next focus the city can take, in order: its sold goods, then trade */
int fork_holdings_next_focus(const fork_holding *h);

// Player actions; each returns 0 if done, else why not (for the panel's notice line)
const char *fork_holdings_cycle_focus(int i);
const char *fork_holdings_cycle_tax(int i);
const char *fork_holdings_replace_governor(int i);
const char *fork_holdings_pardon(int i);
const char *fork_holdings_give_help(int i);
const char *fork_holdings_refuse_help(int i);

// ---- Debug (fork/debug.c) and the self-test ----

/** Grants a holding now, past the grant rules; 0 if done, else why not */
const char *fork_holdings_debug_grant(void);
int fork_holdings_debug_loyalty(int i, int loyalty);
/** The deed now, if the legal menu offers it; 0 if done, else why not */
const char *fork_holdings_debug_deed(int i, const char *deed);
/** Runs the procurator's audit now */
void fork_holdings_debug_audit(void);

#endif // FORK_HOLDINGS_H
