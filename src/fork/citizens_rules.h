#ifndef FORK_CITIZENS_RULES_H
#define FORK_CITIZENS_RULES_H

/**
 * @file
 * Rules for the capital's notable citizens, as pure functions so the unit tests can check them
 * without a game: their grievances, mood, which deeds are legal each month and how big each
 * effect may be. Jev picks one legal deed per citizen per month; the game applies its capped
 * effect. The numbers are first guesses from the implementation plan ("Citizens in the capital").
 */

#define FORK_CITIZENS_MAX 8
#define FORK_CITIZENS_MIN_TARGET 5
#define FORK_CITIZEN_PRICE_STEPS_MAX 3      /**< Net hoard/sell steps one citizen may hold */
#define FORK_CITIZEN_PRICE_STEP_MAX 10      /**< Denarii per step, at most */
#define FORK_CITIZEN_SENTIMENT 2            /**< Happiness change per praise or decry, per house */
#define FORK_CITIZEN_SENTIMENT_RADIUS 10    /**< Tiles around their building */
#define FORK_CITIZEN_STRIKE_DAYS 16         /**< One month */
#define FORK_CITIZEN_STRIKE_PACE_MONTHS 12
#define FORK_CITIZEN_STRIKE_MOOD 30
#define FORK_CITIZEN_DONATION 100
#define FORK_CITIZEN_MIN_CONFIDENCE 0.5f /**< If roles.json has no citizen role; see ai/roles.c */
#define FORK_CITIZEN_PETITION_PACE_MONTHS 6
#define FORK_CITIZEN_PETITION_WAIT_MONTHS 12 /**< A petition counts as granted if fixed this soon */
#define FORK_CITIZEN_GRANTED_MOOD 15
#define FORK_CITIZEN_LEAVE_MOOD 15
#define FORK_CITIZEN_LEAVE_MONTHS 3
#define FORK_CITIZEN_VACANCY_MONTHS 6
#define FORK_CITIZEN_DECRY_MOOD 40           /**< Decrying needs a grievance and a mood below this */
#define FORK_CITIZEN_PRAISE_MOOD 60

typedef enum {
    FORK_CITIZEN_MERCHANT = 0,  /**< A market trader or warehouse factor; trades one good */
    FORK_CITIZEN_PRIEST,        /**< A priest or priestess of one god */
    FORK_CITIZEN_GUILD,         /**< Leader of a workshop or producers' guild; makes one good */
    FORK_CITIZEN_PATRICIAN,     /**< A rich villa owner */
    FORK_CITIZEN_NUM_KINDS
} fork_citizen_kind;

typedef enum {
    FORK_TRAIT_GREEDY = 0,
    FORK_TRAIT_PIOUS,
    FORK_TRAIT_PROUD,
    FORK_TRAIT_GENEROUS,
    FORK_TRAIT_TIMID,
    FORK_TRAIT_AMBITIOUS,
    FORK_TRAIT_LOYAL,
    FORK_TRAIT_QUARRELSOME,
    FORK_TRAIT_NUM
} fork_citizen_trait;

typedef enum {
    FORK_GRIEVANCE_NONE = 0,
    FORK_GRIEVANCE_TAXES,
    FORK_GRIEVANCE_FOOD,
    FORK_GRIEVANCE_WORK,
    FORK_GRIEVANCE_GAMES,
    FORK_GRIEVANCE_GOD,         /**< Priests only: their god is angry */
    FORK_GRIEVANCE_NUM
} fork_citizen_grievance;

typedef enum {
    FORK_DEED_NOTHING = 0,
    FORK_DEED_HOARD,            /**< Their good's price rises a step */
    FORK_DEED_SELL,             /**< Their good's price falls a step */
    FORK_DEED_PETITION,         /**< A message asking the governor to fix their grievance */
    FORK_DEED_PRAISE,           /**< Happiness rises a little around their building */
    FORK_DEED_DECRY,            /**< Happiness falls a little around their building */
    FORK_DEED_STRIKE,           /**< Their workshop stops for a month */
    FORK_DEED_DONATE,           /**< A gift from their purse to the treasury */
    FORK_DEED_LEAVE,            /**< They move away; someone new appears later */
    FORK_DEED_NUM
} fork_citizen_deed;

/** City facts the rules need, gathered by the game each month */
typedef struct {
    int sentiment;              /**< City happiness 0..100 */
    int tax_percentage;
    int unemployment_percentage;
    int food_supply_months;
    int has_food_production;    /**< The city stores food at all; no food grievance before it does */
    int months_since_festival;
    int god_happiness;          /**< For a priest: their god's happiness 0..100 */
} fork_citizen_facts;

/** One citizen's state, as the rules see it */
typedef struct {
    fork_citizen_kind kind;
    fork_citizen_trait trait;
    int has_good;               /**< Merchant or guild with a tradable good */
    int has_workplace;          /**< Guild with a workshop that can strike */
    int mood;                   /**< 0..100 */
    int months_unhappy;         /**< Months in a row with mood under FORK_CITIZEN_LEAVE_MOOD */
    int purse;                  /**< Their own denarii, never the city's */
    int price_steps;            /**< Net hoard (+) and sell (-) steps they hold */
    int months_since_petition;  /**< Large if never */
    int months_since_strike;    /**< Large if never */
    fork_citizen_grievance grievance;
} fork_citizen_state;

const char *fork_citizen_kind_name(fork_citizen_kind kind);
const char *fork_citizen_trait_name(fork_citizen_trait trait);
const char *fork_citizen_deed_name(fork_citizen_deed deed);

/** The grievance that matters most to this kind of citizen, or NONE */
fork_citizen_grievance fork_citizen_rules_grievance(fork_citizen_kind kind, const fork_citizen_facts *facts);

/** What the petition asks for, e.g. "lower taxes" */
const char *fork_citizen_grievance_wish(fork_citizen_grievance grievance);

/** A short phrase for the prompt, e.g. "taxes are too high" */
const char *fork_citizen_grievance_text(fork_citizen_grievance grievance);

/**
 * Next month's mood: moves a third of the way toward the city's sentiment, 20 lower with a
 * grievance, 10 higher for loyal and generous citizens and 10 lower for quarrelsome and proud ones.
 * Always within 0..100.
 */
int fork_citizen_rules_mood(int mood, int trait, const fork_citizen_facts *facts, int has_grievance);

/** Monthly income into their purse: patricians 20, merchants 15, guild leaders 10, priests 5 */
int fork_citizen_rules_income(fork_citizen_kind kind);

int fork_citizen_rules_deed_legal(fork_citizen_deed deed, const fork_citizen_state *citizen,
    const fork_citizen_facts *facts);

/** Fills deeds with the legal ones, NOTHING first. Returns the count. */
int fork_citizen_rules_menu(const fork_citizen_state *citizen, const fork_citizen_facts *facts,
    fork_citizen_deed *deeds);

/** Denarii one hoard or sell step moves a good's price: 5% of base, at least 1, at most the cap */
int fork_citizen_rules_price_step(int base_price);

#endif // FORK_CITIZENS_RULES_H
