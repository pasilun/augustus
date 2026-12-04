#ifndef FORK_CITIZENS_H
#define FORK_CITIZENS_H

#include <stddef.h>

/**
 * @file
 * "CTZN" save section: the capital's notable citizens. Five to eight named people appear from the
 * city's own buildings (a market trader, a priest of a temple's god, a workshop's guild leader, a
 * villa owner). Each month Jev picks one deed per citizen from a legal menu the game builds
 * (fork/citizens_rules.h), and the game applies the deed's capped effect through levers the game
 * already has: trade prices, house happiness, a workshop strike, a donation, a petition message.
 * A failed or refused decision means the citizen does nothing that month.
 * Their deeds go into a short list the Emperor's state summary draws on.
 */

#define FORK_CITIZEN_NAME_LENGTH 40
#define FORK_CITIZEN_DEEDS 12
#define FORK_CITIZEN_DEED_LENGTH 120

typedef struct {
    int serial;                 /**< Unique per game, so late answers can't reach a newcomer */
    int active;
    int kind;                   /**< fork_citizen_kind */
    int trait;                  /**< fork_citizen_trait */
    int female;
    char name[FORK_CITIZEN_NAME_LENGTH];
    int building_id;
    int building_type;
    int resource;               /**< Merchant and guild: their good, 0 if none */
    int god;                    /**< Priest: their god */
    int mood;
    int months_unhappy;
    int purse;
    int price_steps;
    int last_petition_month;
    int petition_grievance;     /**< What their open petition asked for, 0 if none */
    int last_strike_month;
    int arrival_month;
    int last_deed;
    int last_deed_month;
    int grievance;
} fork_citizen;

typedef struct {
    int month;                  /**< Total game months */
    int minor;                  /**< Went into a monthly digest instead of its own message */
    char text[FORK_CITIZEN_DEED_LENGTH];
} fork_citizen_deed_entry;

/** Size in bytes of one saved citizen and one saved deed */
#define FORK_CITIZEN_RECORD_SIZE (20 * 4 + FORK_CITIZEN_NAME_LENGTH)
#define FORK_CITIZEN_DEED_RECORD_SIZE (2 * 4 + FORK_CITIZEN_DEED_LENGTH)

#include "core/buffer.h"
#include "fork/citizen_finder_rules.h"

/** CTZN records (citizens_record.c, no game code, so the unit tests can round-trip them) */
void fork_citizen_write(buffer *buf, const fork_citizen *c);
/** Returns 0 if the record is out of range; the citizen is then inactive */
int fork_citizen_read(buffer *buf, fork_citizen *c);
void fork_citizen_deed_write(buffer *buf, const fork_citizen_deed_entry *d);
void fork_citizen_deed_read(buffer *buf, fork_citizen_deed_entry *d);

void fork_citizens_register(void);

/** Monthly: fills vacancies, updates moods and grievances, asks Jev for each citizen's deed */
void fork_citizens_month_end(void);

int fork_citizens_count(void);

/** index over active citizens, 0..count-1; 0 if out of range */
const fork_citizen *fork_citizens_get(int index);

int fork_citizens_deed_count(void);

/** index 0 is the oldest kept deed */
const fork_citizen_deed_entry *fork_citizens_deed(int index);

/** The latest deeds as a few lines for the Emperor's summary, "" if none. */
void fork_citizens_recent_deeds_text(char *out, size_t size, int max_deeds);

/** Total effects applied this game, for the self-test's cap checks */
typedef struct {
    int max_price_step;
    int max_sentiment_change;
    int max_strike_days;
    int max_donation;
    int deeds_applied;
    int decisions_requested;
    int decisions_acted;    /**< answers at or above the role's min_confidence */
    int decisions_skipped;  /**< answers below it: the citizen did nothing that month */
} fork_citizens_stats;

const fork_citizens_stats *fork_citizens_get_stats(void);

/** "a pious priestess of Ceres": who they are, for messages and the citizens panel */
void fork_citizens_describe(const fork_citizen *c, char *out, size_t size);

/** Their urgency, grievance with its city fact, next risk and open petition, for the panel */
void fork_citizens_explain(const fork_citizen *c, fork_finder_row *row);

/** Debug: sets a citizen's mood, and months unhappy if >= 0. 0 if there is no such citizen. */
int fork_citizens_debug_mood(int index, int mood, int months_unhappy);
/** Debug: the deed now, if the legal menu offers it. Returns 0 if done, else why not. */
const char *fork_citizens_debug_deed(int index, const char *deed);
/** Debug: stop or resume asking the AI for citizen decisions (not saved) */
void fork_citizens_debug_quiet(int quiet);
/** Debug: each citizen's mood, grievance and risk to the log */
void fork_citizens_debug_list(void);

#endif // FORK_CITIZENS_H
