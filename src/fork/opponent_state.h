#ifndef FORK_OPPONENT_STATE_H
#define FORK_OPPONENT_STATE_H

/*
 * What the game remembers of the opponent's attack on the player's city (11.6z f), and its section "OPPO" in the save.
 * No game code here, so that the unit tests can use it.
 */

#define FORK_OPPONENT_MARCH_MONTHS 3 // each way, as the player's own (FORK_EXPEDITION_MARCH_MONTHS)
#define FORK_OPPONENT_STAY_MONTHS 4 // then they leave
#define FORK_OPPONENT_LEAVE_MONTHS 6 // to walk out, which took one to three; whoever is still there then is taken off the map
#define FORK_OPPONENT_MAX_LEGIONS 16

typedef enum {
    FORK_OPPONENT_NONE = 0,
    FORK_OPPONENT_OUT = 1,
    FORK_OPPONENT_HERE = 2,
    FORK_OPPONENT_HOMEWARD = 3,
    FORK_OPPONENT_RETURNED = 4 // his city gets them back as soon as the player looks at his own
} fork_opponent_phase;

typedef struct {
    int his_formation_id; // the legion in his city
    int formation_id; // its group in the player's city; 0 when it isn't there or no longer
    int kind; // fork_attack_kind
    int trained;
    int morale;
    int sent;
    int men; // alive: on the march, or standing in the player's city
    int fled; // left the player's city over the edge of the map
} fork_opponent_legion;

typedef struct {
    int phase;
    int months_left;
    int leaving; // called home, on their way out of the city
    int count;
    fork_opponent_legion legions[FORK_OPPONENT_MAX_LEGIONS];
} fork_opponent_state;

extern fork_opponent_state fork_opponent;

#define FORK_OPPONENT_CITY_FILE 32

/** Which opponent belongs to the player's game (11.6z g), section "OPPC"; without one, all is empty */
typedef struct {
    int city_id; // his city on the player's empire map
    int months; // since he came
    int attacked; // the attack of the setting has been sent
    char file[FORK_OPPONENT_CITY_FILE]; // his city as it is now, in the visit folder; empty: no opponent
} fork_opponent_city_state;

extern fork_opponent_city_state fork_opponent_city;

void fork_opponent_city_state_reset(void);

void fork_opponent_state_reset(void);

/** Registers both sections in the save */
void fork_opponent_state_register(void);

/** A month has passed. @return the phase whose months are over with it, or 0 */
int fork_opponent_state_month(void);

/** @return 1 if so many of those who came have fallen or fled that the rest is to leave */
int fork_opponent_state_beaten(void);

#endif // FORK_OPPONENT_STATE_H
