#ifndef FORK_OPPONENT_TRADE_H
#define FORK_OPPONENT_TRADE_H

#include "fork/opponent_state.h"
#include "game/resource.h"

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
    FORK_OPPONENT_TRADE_TOO_SOON = -3, // the same city was hit within 24 months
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

#endif // FORK_OPPONENT_TRADE_H
