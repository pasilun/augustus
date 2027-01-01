#ifndef FORK_VISIT_H
#define FORK_VISIT_H

#include "fork/attack.h"

#include <stddef.h>

/*
 * A visit to the opponent's city (11.6z c): the game holds one city at a time, so the player's city is put in a file
 * of the fork's own, the opponent's is loaded and attacked, and afterwards it is put away with its damage and the
 * player's city is loaded again. While it lasts, the player may look at everything but govern nothing: whatever changes the
 * city asks fork_visit_active() (the places are listed in FORK.md "11.6z g").
 */

/**
 * Leaves the player's city and attacks the opponent's with exactly this many soldiers of each kind (at most 150 a kind).
 * @param his_save The opponent's saved game, which is only read; 0 for his city as the last visit left it
 * @return the number of soldiers who came, or 0 if the visit failed: the player is then in his own city
 */
int fork_visit_go(const char *his_save, const int soldiers[FORK_ATTACK_KINDS]);

/**
 * Calls the soldiers home and brings the player back to his own city, where the months he was away are played at once
 * (absence.h).
 * @return the number of soldiers who survived, or -1 if there is no visit or the city could not be loaded
 */
int fork_visit_home(void);

/** A legion's soldiers in the opponent's city (11.6z d) */
typedef struct {
    fork_attack_kind kind;
    int soldiers; // at most 16: one group
    int trained;
    int morale;
    int legion_id; // whose name and standard it has; 0: by its place in the list
} fork_visit_group;

/**
 * As fork_visit_go, with one group for each legion. When the visit ends, fork_expedition_on_battle_over() is told who
 * survived of each: those standing and those who fled over the edge of the map.
 */
int fork_visit_go_groups(const char *his_save, const fork_visit_group *groups, int count);

#define FORK_VISIT_BUSY -2 // the program that plays his city has it open: from the next month on it can be tried again

/**
 * Opens the opponent's city without an attack, runs the action in it, saves it if the action returned more than 0, and
 * returns to the player's city. No time passes in either.
 * @return what the action returned, -1 if a city could not be opened or saved, or FORK_VISIT_BUSY (after 3 seconds; for
 * the rest of that month at once)
 */
int fork_visit_quietly(const char *his_save, int (*action)(void));

/** Groups of soldiers arrive at the edge of the city on the screen; ids gets their formations, 0 for who didn't come */
void fork_visit_send_groups(const fork_visit_group *groups, int count, int *ids);

/** @return 1 if the attackers now arriving were sent by a player: exactly these men come, and they aren't Caesar's */
int fork_visit_sends_soldiers(void);

/** Whoever fights this soldier stops */
void fork_visit_let_go(const figure *f);

/** Takes a soldier off the map; whoever fights him is let go */
void fork_visit_remove_soldier(figure *f);

/** A soldier has fled over the edge of the map: if he is the player's, he lives */
void fork_visit_on_fled(const figure *f);

/** @return 1 if the last visit didn't begin only because the program that plays his city had it open */
int fork_visit_was_busy(void);

/** Tells that program the month (FORK.md "11.6z k2"), if it has changed since the last time */
void fork_visit_write_clock(void);

/** The path of a file in the visit folder, in a buffer of FILE_NAME_MAX */
const char *fork_visit_path(const char *name, char *path);

/** @return a name for a new opponent's city that no other game in the visit folder uses */
void fork_visit_new_city_file(char *name, size_t size);

/** @return 1 while the city on the screen is the opponent's */
int fork_visit_active(void);

/** @return 1 during a visit if Mars thinks well of the player at home: the spirit that guards the opponent's city leaves his men alone */
int fork_visit_spared_by_mars(void);

/** @return the number of the player's soldiers alive in the opponent's city */
int fork_visit_soldiers(void);

/** @return 1 if the game may not write a saved game now, as it would hold the opponent's city, or the player's
 * in the middle of the months he was away */
int fork_visit_blocks_saving(void);

/** The player loaded or started another game: the visit is over without a way back */
void fork_visit_on_other_game(void);

/** Ends the visit when no soldiers are left */
void fork_visit_on_frame(void);

#endif // FORK_VISIT_H
