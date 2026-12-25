#ifndef FORK_CONQUEST_STATE_H
#define FORK_CONQUEST_STATE_H

/*
 * How long an army has held the city it attacks, and whether a city was taken (11.6z l); section "CONQ" in the save.
 * No game code here, so that the unit tests can use it.
 */

#define FORK_CONQUEST_DAYS 16 // then the city is taken: a month of the game
#define FORK_CONQUEST_MEN 8 // attackers at the place, or a day doesn't count

typedef enum {
    FORK_CONQUEST_NONE = 0,
    FORK_CONQUEST_BY_PLAYER = 1, // the opponent's city is loyal to the player
    FORK_CONQUEST_BY_OPPONENT = 2 // the player has lost his
} fork_conquest_winner;

typedef struct {
    int taken; // fork_conquest_winner
    int days; // held up to now, in the city that is open
    int last_day; // the last one looked at, by the game's calendar
    int told_month; // of the last letter that somebody stands there, so that a wavering fight doesn't fill the list
    int x; // the place that is held: it stays the same if the building falls meanwhile
    int y;
    int size;
    int place; // fork_conquest_place
} fork_conquest_state;

extern fork_conquest_state fork_conquest;

void fork_conquest_state_register(void);

/** The count starts anew, for another attack */
void fork_conquest_state_let_go(void);

/** @return 1 if the defenders are fewer than a quarter of the attackers */
int fork_conquest_state_too_few(int attackers, int defenders);

/**
 * One day is over. It counts with enough attackers there and too few defenders near; the count starts anew only if the
 * defenders are at least as many. @return 1 if it is the first day of a count, 2 if the city is taken with it, else 0
 */
int fork_conquest_state_day(int attackers_there, int defenders_near);

/** @return how many tiles lie between the tile and the held place, 1 for beside it */
int fork_conquest_state_distance(int x, int y);

#endif // FORK_CONQUEST_STATE_H
