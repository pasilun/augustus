#ifndef FORK_OPPONENT_TRADE_H
#define FORK_OPPONENT_TRADE_H

#include "fork/opponent_state.h"
#include "game/resource.h"

#include "cJSON/cJSON.h"

/*
 * The opponent hurts the player's trade (11.6z i), only with "opponent" on in features.json: he pays a trading city's
 * merchants from his own treasury. The routes' own amounts are never changed: trade_route.c asks
 * fork_opponent_trade_limit() for the amount that holds now, so the game's own changes to a route are kept.
 * Nothing in the game decides on a move yet: only a setting and the check in attackcheck.c.
 */

typedef enum {
    FORK_OPPONENT_TRADE_NOT_NOW = 0, // no opponent, a visit is under way, or his last move isn't over
    FORK_OPPONENT_TRADE_NO_CITY = -1, // his city could not be opened or saved
    FORK_OPPONENT_TRADE_NO_TRADE = -2, // the route isn't open, or carries too little of the good
    FORK_OPPONENT_TRADE_NO_MONEY = -4
} fork_opponent_trade_refusal;

typedef struct {
    int kind; // fork_opponent_trade_kind
    int route_id;
    int resource; // RESOURCE_NONE for a blockade
    int price; // what he pays
} fork_opponent_trade_option;

/**
 * Pays for a move against one of the player's open trade routes; it starts two months later.
 * @param resource The good for a squeeze; ignored for a blockade
 * @return the price he paid, or a fork_opponent_trade_refusal (0 or less)
 */
int fork_opponent_trade_move(int kind, int route_id, int resource);

/** Fills in the moves open to him now, whether or not he can pay for them. @return how many there are, at most max */
int fork_opponent_trade_options(fork_opponent_trade_option *options, int max);

/** The good and route that brought the player most last year. @return 0 if he sold nothing */
int fork_opponent_trade_best_export(int *route_id, int *resource);

/** The setting's move, for trying out */
void fork_opponent_trade_on_frame(void);

void fork_opponent_trade_on_month_end(void);

/*
 * The player's own two moves against his trade (11.6z m), paid by the player. While one holds, his saved city carries
 * a mark (fork_trade_marked) that is set and taken away under his city's lock, so tools/agent/opponent.py plays with it.
 */

#define FORK_PLAYER_TRADE_CHOICES 6

typedef struct {
    fork_opponent_trade_option move; // route and good are those of his city; the price is what the player pays now
    char city[FORK_TRADE_NAME]; // UTF-8
    char good[FORK_TRADE_NAME]; // in small letters; empty for a blockade
} fork_player_trade_choice;

/** Is there an opponent at home to the player's moves, and is none of them running? */
int fork_player_trade_can_move(void);

/** What the merchants offer now. @return how many, at most FORK_PLAYER_TRADE_CHOICES */
int fork_player_trade_choices(fork_player_trade_choice *choices);

/** Pays for one of the choices. @return the price, or 0 if the player can't; without money the game's own warning shows */
int fork_player_trade_order(int kind, int route_id, int resource);

/** The months until the running move is over, 0 if there is none */
int fork_player_trade_months_left(void);

/** Another copy of his city was put back: whether it carries the mark isn't known */
void fork_player_trade_forget_mark(void);

/** In his city: what every merchant knows of his trade, written with his treasury and legions into <his save>.legions */
void fork_player_trade_write_known(cJSON *root);

/** The name of the city on one of his routes, empty if it isn't known */
void fork_player_trade_route_city(int route_id, char *name, int size);

#endif // FORK_OPPONENT_TRADE_H
