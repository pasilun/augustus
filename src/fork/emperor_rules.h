#ifndef FORK_EMPEROR_RULES_H
#define FORK_EMPEROR_RULES_H

/**
 * @file
 * The Emperor's rules, as pure functions so the unit tests can check them without a game:
 * his hidden trust, how it bends favour, which actions are legal, and how big a demand is.
 * The numbers are first guesses from the implementation plan ("The Emperor acts").
 */

#define FORK_TRUST_START 50
#define FORK_TRUST_TRUSTING 65
#define FORK_TRUST_SUSPICIOUS 35
#define FORK_GRACE_MONTHS 24
#define FORK_DEMAND_PACE_MONTHS 12
#define FORK_DEMAND_MONTHS_TO_COMPLY 12
#define FORK_DEMAND_FAVOUR 8
#define FORK_PRAISE_FAVOUR 2
#define FORK_WARN_TRUST 5
#define FORK_EXTEND_MONTHS 6
#define FORK_LETTER_FAVOUR_CAP 5

typedef enum {
    FORK_TRUST_EARLY_DELIVERY = 0, /**< Delivered 3 or more months before the deadline */
    FORK_TRUST_ON_TIME,
    FORK_TRUST_LATE,
    FORK_TRUST_IGNORED,
    FORK_TRUST_GIFT,
    FORK_TRUST_LAVISH_GIFT,
    FORK_TRUST_MANIPULATION,
    FORK_TRUST_WARNING,
    FORK_TRUST_NUM_EVENTS
} fork_trust_event;

typedef enum {
    FORK_ACTION_NONE = 0,
    FORK_ACTION_DEMAND,
    FORK_ACTION_PRAISE,
    FORK_ACTION_WARN,
    FORK_ACTION_EXTEND,
    FORK_ACTION_FORGIVE,
    FORK_ACTION_NUM
} fork_emperor_action;

/** What the legality rules need to know, gathered by the game */
typedef struct {
    int trust;
    int open_play;
    int demand_review;           /**< This letter is a review where a demand may be made */
    int has_demand_candidate;
    int months_since_praise;     /**< Large if never */
    int months_since_forgive;
    int warn_cause;              /**< A late or ignored request, manipulation or a favour fall since his last warning, within 6 months */
    int extend_target;           /**< An open request that has not been extended, -1 if none */
    int governor_asked_more_time;
    int forgive_target;          /**< The last ignored request, if its penalty is not yet forgiven, -1 if none */
} fork_rules_context;

int fork_rules_trust_change(fork_trust_event event);

/** Trust after an event, kept within 0..100 */
int fork_rules_apply_trust(int trust, fork_trust_event event);

/** A year with none of the events moves trust one point back toward the start */
int fork_rules_trust_drift(int trust);

/** "trusting", "watchful" or "suspicious": the word his prompt gets, never shown to the player */
const char *fork_rules_stance(int trust);

/**
 * Scales his favour change by his stance: trusting, positive changes count 1.5 times and negative
 * ones half; suspicious, the reverse. Rounded toward zero and capped to +-FORK_LETTER_FAVOUR_CAP.
 */
int fork_rules_scale_favour(int delta, int trust);

int fork_rules_action_legal(fork_emperor_action action, const fork_rules_context *context);

const char *fork_rules_action_name(fork_emperor_action action);

/** FORK_ACTION_NONE for anything unknown */
fork_emperor_action fork_rules_action_from_name(const char *name);

/**
 * The share of the city's goods or treasury he may ask for, in percent: 5 in the grace period,
 * else 15, plus 1 per 3 ranks and 2 when suspicious, at most 20.
 */
int fork_rules_demand_share(int months_in_office, int rank, int trust);

/**
 * A demand for goods: the share of stock plus six months of net production, in multiples of 5.
 * 0 if that is under 5 (not worth asking).
 */
int fork_rules_demand_goods(int stock, int monthly_net, int share);

/**
 * A demand for denarii: the share of the city treasury (never personal savings), at most 15% of
 * the treasury, in multiples of 10. 0 if under 100.
 */
int fork_rules_demand_denarii(int treasury, int share);

#endif // FORK_EMPEROR_RULES_H
