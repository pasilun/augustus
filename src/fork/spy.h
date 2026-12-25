#ifndef FORK_SPY_H
#define FORK_SPY_H

#include <stddef.h>

/*
 * Spies (11.6z j). The player sends one from the empire map (opponent_city.c); after three months a letter tells what
 * is in the opponent's city at that moment, or that the spy was caught. The opponent can spy on the player with
 * fork_spy_his(); nothing in the game decides on that yet, only the check in attackcheck.c calls it.
 */

#define FORK_SPY_PRICE 300
#define FORK_SPY_KINDS 6 // fork_attack_kind

/** What a spy sees in a city; the text rounds some of it */
typedef struct {
    int home[FORK_SPY_KINDS]; // soldiers alive whose legion isn't away, by fork_attack_kind
    int men_home;
    int legions_away;
    int men_away;
    int morale; // of the men at home, 0 to 100
    int forts;
    int towers;
    int gatehouses;
    int treasury;
    int food_months;
    int people;
    int goods[2]; // what it sold most of in the last full year; 0 for none
} fork_spy_facts;

typedef enum {
    FORK_SPY_CAUGHT = 0,
    FORK_SPY_NOT_NOW = -1, // no opponent, or a visit is under way
    FORK_SPY_NO_MONEY = -2,
    FORK_SPY_NO_CITY = -3 // his city could not be opened or saved
} fork_spy_refusal;

/** The city that is open now */
void fork_spy_look(fork_spy_facts *facts);

/** @return 1 if the player can send one now: he has an opponent, no spy is away and no visit is under way */
int fork_spy_can_send(void);

/** Pays for the spy and sends him. @return 0 if none can go, or the city can't pay: then the game's warning is shown */
int fork_spy_send(void);

void fork_spy_on_month_end(void);

/** Brings the spy's letter once his months are over and the player looks at his city */
void fork_spy_on_frame(void);

/**
 * The opponent's spy in the player's city: paid from his treasury, with his report at once, for the model later.
 * If he is caught, the player gets a letter and text is empty.
 * @return 1 with the report, or a fork_spy_refusal (0 or less)
 */
int fork_spy_his(char *text, size_t size);

/*
 * The same in two steps, for his own decisions (opponent_mind.c): he pays now, and the spy looks when he has had his months.
 */

/** @return 1 if he is paid and on his way, or a fork_spy_refusal; caught is set to what will become of him */
int fork_spy_his_pay(int *caught);

/** What the spy tells of the city on the screen, or the player's letter if he is caught. @return 1 with the report, else 0 */
int fork_spy_his_report(int caught, char *text, size_t size);

/** What the opponent knows of the player's city without a spy, for the model later: only what a neighbour could see */
void fork_spy_neighbour(char *text, size_t size);

/** For the check: 1 the next spies are caught, 0 they are not, -1 the game's random numbers decide */
void fork_spy_force(int caught);

#endif // FORK_SPY_H
