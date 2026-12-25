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
    int lived; // of these months, those his city lived through during the player's visits: they need not be played again
    char file[FORK_OPPONENT_CITY_FILE]; // his city as it is now, in the visit folder; empty: no opponent
    int kept; // number of the copy of his city that belongs to this saved game (opponent_kept.h), 0 for none
} fork_opponent_city_state;

extern fork_opponent_city_state fork_opponent_city;

#define FORK_OPPONENT_TRADE_NOTICE_MONTHS 2 // from his order and the letter to the start
#define FORK_OPPONENT_TRADE_SQUEEZE_MONTHS 12
#define FORK_OPPONENT_TRADE_BLOCKADE_MONTHS 6
#define FORK_OPPONENT_TRADE_MEMORY_MONTHS 36 // each move within them doubles the price, from order to order
#define FORK_OPPONENT_TRADE_HITS 4 // a move takes at least 8 months, so no more than 4 fit into them

typedef enum {
    FORK_OPPONENT_TRADE_NONE = 0,
    FORK_OPPONENT_TRADE_SQUEEZE = 1, // half as much of one good
    FORK_OPPONENT_TRADE_BLOCKADE = 2 // nothing at all
} fork_opponent_trade_kind;

/** His move against the player's trade (11.6z i), section "OPTR" */
typedef struct {
    int clock; // months since he came
    int tried; // the move of the setting has been made
    int kind;
    int route_id;
    int resource;
    int notice; // months until it starts
    int months_left; // once it has started
    struct {
        int route_id;
        int month; // by the clock
    } hits[FORK_OPPONENT_TRADE_HITS];
} fork_opponent_trade_state;

extern fork_opponent_trade_state fork_opponent_trade;

#define FORK_TRADE_NAME 40

/** The player's own move against his trade (11.6z m), section "PLTR". Routes and goods are those of his city */
typedef struct {
    fork_opponent_trade_state move;
    int applied; // his saved city carries the mark: 1 yes, 0 no, -1 not known (another copy of it was put back)
    char city[FORK_TRADE_NAME]; // names in UTF-8, as his map isn't open here
    char good[FORK_TRADE_NAME];
} fork_player_trade_state;

extern fork_player_trade_state fork_player_trade;

/** The mark in his own city's save while the player's move holds, section "OPBR"; so it goes back with his city */
typedef struct {
    int kind; // fork_opponent_trade_kind
    int route_id;
    int resource;
} fork_trade_mark;

extern fork_trade_mark fork_trade_marked;

/** @return 1 if his city should carry the mark now: the notice is over and the move isn't */
int fork_player_trade_holds(void);

/** A month has passed; the months of a move count only while his city carries the mark. @return 1 if it is over */
int fork_player_trade_month(void);

/** The same three for either side's moves */
void fork_trade_begin(fork_opponent_trade_state *move, int kind, int route_id, int resource);
int fork_trade_month(fork_opponent_trade_state *move);
int fork_trade_price_factor(const fork_opponent_trade_state *move);

void fork_opponent_trade_begin(int kind, int route_id, int resource);

/** A month has passed. @return 1 if the move is over with it; its kind is still set then */
int fork_opponent_trade_month(void);

/** @return how many times the plain price a move costs now: doubled by each move of the last 36 months,
 * whatever city it hit */
int fork_opponent_trade_price_factor(void);

/** @return how much of the route's own yearly amount can be traded now */
int fork_opponent_trade_limit(int route_id, int resource, int limit);

#define FORK_OPPONENT_SPY_MONTHS 3

/** The player's spy in his city, and what the opponent knows of him (11.6z j), section "OPSP" */
typedef struct {
    int away;
    int months_left; // until the letter
    int caught; // how many he has caught, and when the last
    int caught_year;
    int caught_month; // from 0
} fork_opponent_spy_state;

extern fork_opponent_spy_state fork_opponent_spy;

/** One in four. @param random One of the game's random bytes */
int fork_opponent_spy_caught(int random);

typedef enum {
    FORK_OPPONENT_EVENT_ARMY_SEEN = 1, // the player's men on the march
    FORK_OPPONENT_EVENT_BATTLE_HOME = 2, // won, lost, left, rival_lost (-1: not known)
    FORK_OPPONENT_EVENT_BATTLE_AWAY = 3, // the same
    FORK_OPPONENT_EVENT_OWN_SPY_CAUGHT = 4,
    FORK_OPPONENT_EVENT_RIVAL_SPY_CAUGHT = 5,
    FORK_OPPONENT_EVENT_TRADE_BEGUN = 6, // kind, route, resource
    FORK_OPPONENT_EVENT_TRADE_ENDED = 7,
    FORK_OPPONENT_EVENT_SPY_REPORT = 8, // the text is in report, for the last one only
    FORK_OPPONENT_EVENT_TRADE_HURT = 9, // by the player: kind, route, resource, the month it starts
    FORK_OPPONENT_EVENT_TRADE_FREE = 10, // the same is over
    // Goods, two in each value: resource * 256 + loads, the second one times 65536 (11.6z o)
    FORK_OPPONENT_EVENT_RAIDED = 11, // taken from his warehouses by the player
    FORK_OPPONENT_EVENT_RAID_TOOK = 12, // what his own raiders carry home, or nothing
    FORK_OPPONENT_EVENT_RAID_STORED = 13, // home and in his warehouses
    FORK_OPPONENT_EVENT_RAID_NO_ROOM = 14 // home, and lost
} fork_opponent_event_kind;

#define FORK_OPPONENT_EVENTS 20
#define FORK_OPPONENT_EVENT_VALUES 4

typedef struct {
    int number;
    int kind;
    int values[FORK_OPPONENT_EVENT_VALUES];
} fork_opponent_event;

/** What he has been told and what he has ordered (11.6z k5), section "OPMD": numbers first, as they are saved in one go */
typedef struct {
    struct {
        int last_event; // numbers are never used again
        int event_count;
        fork_opponent_event events[FORK_OPPONENT_EVENTS]; // the oldest first
        int order; // the last one taken up
        int waiting; // it isn't answered yet
        int tried_month;
        int tries;
        int move; // fork_opponent_move
        int route_id;
        int resource;
        int price;
        int legion_count;
        int legions[FORK_OPPONENT_MAX_LEGIONS];
        int answered; // the order the answer is for, 0 for none
        int done;
        int spy_months; // until his spy is back, 0: none is away
        int spy_caught;
        int rival_men; // in the player's city when his army came
    } n;
    char answer[200];
    char report[1000];
} fork_opponent_mind_state;

typedef enum {
    FORK_OPPONENT_MOVE_ATTACK = 1,
    FORK_OPPONENT_MOVE_SQUEEZE = 2,
    FORK_OPPONENT_MOVE_BLOCKADE = 3,
    FORK_OPPONENT_MOVE_SPY = 4,
    FORK_OPPONENT_MOVE_RAID = 5
} fork_opponent_move;

extern fork_opponent_mind_state fork_opponent_mind;

/** Something he hears of. Nothing if the player has no opponent */
void fork_opponent_event_add(int kind, int a, int b, int c, int d);

void fork_opponent_city_state_reset(void);

void fork_opponent_state_reset(void);

/** Registers the seven sections in the save */
void fork_opponent_state_register(void);

/** A month has passed. @return the phase whose months are over with it, or 0 */
int fork_opponent_state_month(void);

/** @return 1 if so many of those who came have fallen or fled that the rest is to leave */
int fork_opponent_state_beaten(void);

#endif // FORK_OPPONENT_STATE_H
