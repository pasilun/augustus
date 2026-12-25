#ifndef FORK_EXPEDITION_STATE_H
#define FORK_EXPEDITION_STATE_H

/*
 * What the game remembers of the player's expedition (11.6z d), and its section "EXPD" in the save. No game code here,
 * so that the unit tests can use it.
 */

#define FORK_EXPEDITION_MARCH_MONTHS 3 // each way
#define FORK_EXPEDITION_MAX_LEGIONS 16
#define FORK_EXPEDITION_PATH 300

typedef enum {
    FORK_EXPEDITION_NONE = 0,
    FORK_EXPEDITION_OUT = 1,
    FORK_EXPEDITION_ARRIVED = 2, // the battle opens as soon as the player looks at his city
    FORK_EXPEDITION_HOMEWARD = 3
} fork_expedition_phase;

typedef struct {
    int formation_id;
    int sent;
    int men; // who arrived; after the battle, who survived it
} fork_expedition_legion;

typedef struct {
    int phase;
    int months_left;
    int count;
    fork_expedition_legion legions[FORK_EXPEDITION_MAX_LEGIONS];
    char his_save[FORK_EXPEDITION_PATH]; // empty: his city as the last visit left it
} fork_expedition_state;

extern fork_expedition_state fork_expedition;

void fork_expedition_state_reset(void);

/** Registers the section in the save */
void fork_expedition_state_register(void);

/** @return 1 if the legion is one of those on the expedition */
int fork_expedition_state_has(int formation_id);

/** A month has passed. @return the phase it ended (OUT or HOMEWARD), or 0 */
int fork_expedition_state_month(void);

#endif // FORK_EXPEDITION_STATE_H
