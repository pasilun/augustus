#ifndef FORK_DEBUG_H
#define FORK_DEBUG_H

/**
 * Debug commands, typed in Augustus's cheat console (or called by the self-test) to make a fork effect
 * happen now instead of waiting for it. They still go through the game's rules: a deed or an action
 * the legal menu would not offer is refused, and the reason goes to the log.
 *
 *   fork citizen <n> mood <0-100> [months unhappy]   n counts from 1, as in the Citizens panel's order
 *   fork citizen <n> do <deed>       hoard, sell, petition, praise, decry, strike, donate, leave
 *   fork citizens quiet on|off       stop asking the AI for citizen decisions (tests that wait months)
 *   fork citizens list               citizens, moods and grievances to the log
 *   fork emperor trust <0-100>
 *   fork emperor write <action>      a letter now with this action: praise, warn, extend, forgive, none,
 *                                    demand or demand_<good> (open play only)
 *   fork emperor fail                the next letter fails on every attempt (the messenger returns)
 *   fork holdings on|off             switch holdings (features.json) for this session
 *   fork holding grant               the Emperor grants the best town now, past the grant rules
 *   fork holding <n> loyalty <0-100> its governor's loyalty to you
 *   fork holding <n> mood <0-100>    its people's mood
 *   fork holding <n> plan            its governor plans now (the AI if on, else his trait)
 *   fork holding audit               the procurator audits every holding now
 *
 * The parser (debug_parse.c) has no game code, so the unit tests use it.
 */

typedef enum {
    FORK_DEBUG_NOT_FORK = 0,    /**< Not a fork command: the cheat console's own */
    FORK_DEBUG_INVALID,
    FORK_DEBUG_CITIZEN_MOOD,
    FORK_DEBUG_CITIZEN_DO,
    FORK_DEBUG_CITIZENS_QUIET,
    FORK_DEBUG_CITIZENS_LIST,
    FORK_DEBUG_EMPEROR_TRUST,
    FORK_DEBUG_EMPEROR_WRITE,
    FORK_DEBUG_EMPEROR_FAIL,
    FORK_DEBUG_HOLDINGS_SWITCH,
    FORK_DEBUG_HOLDING_GRANT,
    FORK_DEBUG_HOLDING_LOYALTY,
    FORK_DEBUG_HOLDING_MOOD,
    FORK_DEBUG_HOLDING_PLAN,
    FORK_DEBUG_HOLDING_AUDIT,
    FORK_DEBUG_OLDCITY_SWITCH,      /**< fork oldcity on|off */
    FORK_DEBUG_OLDCITY_KEEP,        /**< fork oldcity keep [builder|cautious|greedy]: keep this city, stay in it */
    FORK_DEBUG_OLDCITY_QUARTER,     /**< fork oldcity quarter: plays a quarter now */
    FORK_DEBUG_OLDCITY_THREAT,      /**< fork oldcity threat fire|sickness|levy <1-3>: Rome warns now */
    FORK_DEBUG_OLDCITY_KILL,        /**< fork oldcity kill: the background copy dies, as in a crash */
    FORK_DEBUG_OLDCITY_STATUS       /**< fork oldcity status: to the log */
} fork_debug_kind;

typedef struct {
    fork_debug_kind kind;
    int index;                  /**< Citizen or holding, from 0 */
    int value;                  /**< Mood, trust, or quiet on/off */
    int value2;                 /**< Months unhappy, -1 to keep */
    char word[32];              /**< Deed or action */
} fork_debug_command_t;

fork_debug_kind fork_debug_parse(const char *line, fork_debug_command_t *out);

/** Runs a console line. Returns 0 if it is not a fork command, 1 if done, -1 if refused or invalid. */
int fork_debug_command(const char *line);

#endif // FORK_DEBUG_H
