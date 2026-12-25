#ifndef FORK_RAID_STATE_H
#define FORK_RAID_STATE_H

#include "game/resource.h"

/*
 * What the game remembers of raids on warehouses (11.6z o), section "RAID" in the save: what each side's army is sent for, the
 * goods it carries, and how long men have held a warehouse of the city that is open. No game code here, so that the unit tests
 * can use it.
 */

#define FORK_RAID_DAYS 8 // then they load up
#define FORK_RAID_MEN 8 // at the warehouse, or a day doesn't count
#define FORK_RAID_MEN_A_LOAD 2
#define FORK_RAID_HOLDS 20

typedef enum {
    FORK_RAID_PLAYER = 0,
    FORK_RAID_OPPONENT = 1,
    FORK_RAID_SIDES = 2
} fork_raid_side;

typedef enum {
    FORK_RAID_LOADED = 1,
    FORK_RAID_NOTHING_THERE = 2
} fork_raid_end;

typedef struct {
    int raiding; // sent to raid, not to take the city; from the order to the next one
    int goods[RESOURCE_MAX]; // loads that the army carries
    int taken; // loads in all raids up to now, for the books: taken from warehouses, come home, put in store
    int home;
    int stored;
} fork_raid_army;

typedef struct {
    fork_raid_army armies[FORK_RAID_SIDES];
    int store; // the warehouse that led raiders go to, 0 for none yet
    int over; // fork_raid_end: they are to go home
    int told; // the warehouse the last letter was about
    int hold_count;
    struct {
        int store;
        int days;
    } holds[FORK_RAID_HOLDS];
} fork_raid_state;

extern fork_raid_state fork_raid;

void fork_raid_state_register(void);

void fork_raid_state_reset(void);

/** Another attack begins: no warehouse is held */
void fork_raid_state_let_go(void);

/** An army leaves with this purpose and empty hands */
void fork_raid_state_send(fork_raid_side side, int raiding);

/**
 * One day is over at a warehouse. It counts with enough men there; with nobody there the count starts anew.
 * @return 1 if it is the first day of a count, 2 if they load up now (and the count starts anew), else 0
 */
int fork_raid_state_day(int store, int men_there);

/** @return the days this warehouse has been held */
int fork_raid_state_days(int store);

/** @return how many loads the men there can take, if the army has so many men in all and carries so much already */
int fork_raid_state_loads(int men_there, int men_in_all, int carried);

/** Picks the most valuable goods first. @return the number of loads picked, at most loads */
int fork_raid_state_pick(const int *there, const int *prices, int loads, int *picked);

int fork_raid_state_sum(const int *goods);

/** So many men come home: they keep the most valuable goods they can carry */
void fork_raid_state_keep(int *goods, const int *prices, int men);

#endif // FORK_RAID_STATE_H
