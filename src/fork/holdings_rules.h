#ifndef FORK_HOLDINGS_RULES_H
#define FORK_HOLDINGS_RULES_H

/**
 * Holdings' rules as pure functions: no game state, so the unit tests run them, including a five-year
 * balance run. Numbers are the game designer's first guesses (slice brief, 4 December), for Patrik to tune.
 *
 * A holding is an empire-map city the governor owns by imperial grant. It has a focus: a good it sells,
 * shipped home every 3 months, or trade, paid in denarii. Its tax sets income against loyalty. A
 * governor with a trait runs it and picks one deed a month from a legal menu.
 */

#define FORK_HOLDINGS_MAX 3
#define FORK_HOLDING_START_LOYALTY 60
#define FORK_HOLDING_SHIP_MONTHS 3
#define FORK_HOLDING_LOST_LOYALTY 15        /**< Below this for FORK_HOLDING_LOST_MONTHS, the holding is lost */
#define FORK_HOLDING_LOST_MONTHS 3
#define FORK_HOLDING_REPLACE_COST 300       /**< Denarii from the treasury to replace a governor */
#define FORK_HOLDING_FIRST_GRANT_MONTH 6    /**< Months into a game before the first grant */
#define FORK_HOLDING_GRANT_TRUST 65         /**< Trust for later grants */
#define FORK_HOLDING_FIRST_GRANT_TRUST 50
#define FORK_HOLDING_GRANT_PACE_MONTHS 12
#define FORK_HOLDING_HELP_COST 150          /**< An ambitious governor asks for this much */
#define FORK_HOLDING_HELP_REFUSED_LOYALTY 5
#define FORK_HOLDING_SKIM_PERCENT 15

typedef enum {
    FORK_TAX_LOW = 0,
    FORK_TAX_NORMAL = 1,
    FORK_TAX_HIGH = 2
} fork_holding_tax;

typedef enum {
    FORK_GOV_HONEST = 0,
    FORK_GOV_GREEDY = 1,
    FORK_GOV_AMBITIOUS = 2,
    FORK_GOV_TIMID = 3,
    FORK_GOV_TRAITS = 4
} fork_governor_trait;

typedef enum {
    FORK_GOV_DEED_NOTHING = 0,
    FORK_GOV_DEED_INVEST,       /**< Puts this quarter's surplus into the town: next shipment smaller, loyalty up */
    FORK_GOV_DEED_SKIM,         /**< Keeps a share of the next shipment or payment */
    FORK_GOV_DEED_CRACK_DOWN,   /**< Stops unrest by force: loyalty up from a low point, at a cost to output */
    FORK_GOV_DEED_FEAST,        /**< Feeds the town at his own cost: loyalty up a little */
    FORK_GOV_DEED_ASK_HELP,     /**< Asks the governor for denarii; refusing costs loyalty */
    FORK_GOV_DEED_NUM
} fork_governor_deed;

/** What the rules need to know about a holding; the game copies it in and out */
typedef struct {
    int focus_good;             /**< A resource the city sells, or 0 for trade (denarii) */
    int tax;                    /**< fork_holding_tax */
    int trait;                  /**< fork_governor_trait */
    int loyalty;                /**< 0-100 */
    int months_disloyal;        /**< Consecutive months below FORK_HOLDING_LOST_LOYALTY */
    int months_to_shipment;
    int skim_next;              /**< The next shipment or payment is skimmed */
    int invest_next;            /**< The next shipment is smaller: invested */
    int crack_down_months;      /**< Output halved while above 0 */
    int help_asked;             /**< An open request for help: answered or refused by the player */
    int months_since_help;
    int months_since_deed;
} fork_holding_state;

/** What a month produced, for the game to carry out */
typedef struct {
    int ship_loads;             /**< Loads of focus_good arriving in the capital now */
    int pay_denarii;            /**< Denarii arriving now (trade focus) */
    int skimmed;                /**< Loads or denarii the governor kept from this arrival */
    int lost;                   /**< The holding rebels and is lost */
    int loyalty_change;
} fork_holding_month;

/** Starts a fresh holding */
void fork_holding_rules_init(fork_holding_state *s, int focus_good, int trait);

/** One month: loyalty drift, shipment countdown, arrivals, rebellion */
void fork_holding_rules_month(fork_holding_state *s, fork_holding_month *out);

/** Loyalty next month if nothing else happens: the forecast line in the panel */
int fork_holding_rules_forecast(const fork_holding_state *s);

/** Loads the next shipment would carry at today's loyalty (0 with trade focus) */
int fork_holding_rules_shipment_size(const fork_holding_state *s);

/** Denarii the next payment would bring (0 with a good as focus) */
int fork_holding_rules_payment(const fork_holding_state *s);

/** Output percent of a trait: greedy 120, honest 90, ambitious 110, timid 85 */
int fork_holding_rules_trait_output(int trait);

/** Legal deeds this month into deeds[]; returns how many (the first is always nothing) */
int fork_holding_rules_menu(const fork_holding_state *s, fork_governor_deed *deeds);
int fork_holding_rules_deed_legal(fork_governor_deed deed, const fork_holding_state *s);
/** Applies a deed's effect to the holding's state */
void fork_holding_rules_apply_deed(fork_governor_deed deed, fork_holding_state *s);

/** The governor's own pick when no AI answers: by trait, deterministic on month */
fork_governor_deed fork_holding_rules_default_deed(const fork_holding_state *s, int month);

/** The player refused an ambitious governor's request */
void fork_holding_rules_refuse_help(fork_holding_state *s);

/** Whether the Emperor may grant a holding now */
int fork_holding_rules_grant_legal(int holdings, int months_into_game, int months_since_grant, int trust,
    int candidates);

const char *fork_governor_trait_name(int trait);
const char *fork_governor_deed_name(fork_governor_deed deed);
const char *fork_holding_tax_name(int tax);

#endif // FORK_HOLDINGS_RULES_H
