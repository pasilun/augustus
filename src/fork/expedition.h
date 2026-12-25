#ifndef FORK_EXPEDITION_H
#define FORK_EXPEDITION_H

#include "fork/visit.h"

/*
 * The player's own legions attack the opponent's city (11.6z d): those marked for Empire service march off as to one of
 * Caesar's battles, fight in the opponent's city (visit.c) and come home with their losses. Started from his city on the
 * empire map (opponent_city.c).
 */

/**
 * Sends the legions that are marked for Empire service, in their forts and not away for Caesar.
 * @param his_save The opponent's saved game; 0 for his city as the last visit left it
 * @return the number of soldiers sent, or 0 if there are none or an expedition is already under way
 */
int fork_expedition_start(const char *his_save);

/** The same for a raid on his warehouses (raid.h) */
int fork_expedition_start_raid(const char *his_save);

/** @return the number of soldiers fork_expedition_start would send */
int fork_expedition_marked_soldiers(void);

/** @return 1 if the legion is away on the player's expedition: Caesar's battles leave it alone */
int fork_expedition_has(int formation_id);

void fork_expedition_on_month_end(void);

/** Opens the battle once the legions have arrived and the player looks at his city */
void fork_expedition_on_frame(void);

/** The player is back in his own city; the groups in the order they were sent, with who survived */
void fork_expedition_on_battle_over(const fork_visit_group *groups, int count);

/** A dated letter in the message list; the game's own ones on troops tell of Caesar's battles */
void fork_expedition_post(const char *title, const char *text);

/** What legion number index of the expedition is as a group of attackers */
void fork_expedition_group(int index, fork_visit_group *group);

/*
 * In the opponent's city, while its file is open (opponent.c): his legions leave and come back at once, and the city's
 * own expedition section remembers in between who is away.
 */

/** Sends the fittest legions that are at home, at most this many. @return the number of soldiers */
int fork_expedition_send_fittest(int legions);

/** Sends those of these legions that are at home. @return the number of soldiers */
int fork_expedition_send_named(const int *ids, int count);

/** @return 1 if the legion could march now */
int fork_expedition_can_send(int formation_id);

/** The legion is back in its fort with this many men; nothing if it isn't away */
void fork_expedition_take_back(int formation_id, int men, int morale);

/** All who are still away are back without losses, and none is away any more */
void fork_expedition_take_back_rest(void);

#endif // FORK_EXPEDITION_H
