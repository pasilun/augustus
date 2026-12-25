#ifndef FORK_OPPONENT_H
#define FORK_OPPONENT_H

#include "figure/figure.h"

/*
 * The opponent, the governor of Tarraco, sends his own legions against the player's city (11.6z f): they leave his city
 * (its file is opened and saved for it, no time passes there), march, fight in the player's city as attackers led by
 * the game, and go home with their losses. Nothing in the game decides on an attack yet: only a setting
 * (opponent_city.c) and the check in attackcheck.c call it.
 */

typedef enum {
    FORK_OPPONENT_NOT_NOW = 0, // an attack or a visit is already under way
    FORK_OPPONENT_NO_CITY = -1, // his city could not be opened or saved
    FORK_OPPONENT_NO_LEGIONS = -2 // no legion with men is in its fort
} fork_opponent_refusal;

/**
 * Sends his fittest legions that are at home against the player's city.
 * @param his_save The opponent's saved game; 0 for his city as the last visit or attack left it
 * @param legions How many legions; fewer go if he has fewer at home
 * @return the number of soldiers who have left, or a fork_opponent_refusal (0 or less)
 */
int fork_opponent_attack(const char *his_save, int legions);

/** The same with these of his legions, by their number in his city; those not at home stay out of it */
int fork_opponent_attack_with(const int *ids, int count, int raiding);

/** As fork_opponent_attack, but they are sent to raid a warehouse (raid.h) */
int fork_opponent_raid(const char *his_save, int legions);

/** @return 1 from the departure until his city has its legions back: only its file in the visit folder knows of it */
int fork_opponent_away(void);

/** His city was taken (11.6z l): an army of his turns back */
void fork_opponent_give_up(void);

/** @return 1 if the figure is one of his soldiers in the player's city: Caesar's rules don't count him */
int fork_opponent_is_his(const figure *f);

void fork_opponent_on_month_end(void);

/** Gives his city its legions back once they are home and the player looks at his own city */
void fork_opponent_on_frame(void);

/** The player's city was loaded: his groups in it know their kind again */
void fork_opponent_on_loaded(void);

/** Counts his soldiers in the player's city and calls them home when they are beaten or their time is up */
void fork_opponent_update(void);

/** A soldier has left the city over the edge of the map: if he is the opponent's, he lives */
void fork_opponent_on_fled(const figure *f);

#endif // FORK_OPPONENT_H
