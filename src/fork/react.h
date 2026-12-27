#ifndef FORK_REACT_H
#define FORK_REACT_H

/*
 * A defence that reacts (11.6z p9): what a captain answers to while his line stands. Orders only, those a player has for his
 * legions, and only from what a player sees. Used by defence.c in the opponent's city and by the battles in battlebench.c.
 */

#define FORK_REACT_SHOT 1 // shot at: legionaries into column, a free group charges the throwers
#define FORK_REACT_BREAKING 2 // about to break: back behind the line, a free group takes its place
#define FORK_REACT_HELP 4 // a free group goes to one that is threatened by more than it can handle

#define FORK_REACT_MAX 32 // groups on a side
#define FORK_REACT_BOUND 18 // a charge goes at most this far from the group's place; arrows reach 12

enum {
    FORK_REACT_NONE, // in its place, with its own formation
    FORK_REACT_SHIELD, // in its place, in column
    FORK_REACT_CHARGE,
    FORK_REACT_RETURN, // on its way back to its place
    FORK_REACT_REST, // behind the line
    FORK_REACT_RELIEVE, // in the place of one that rests
    FORK_REACT_HELPING // beside one that is threatened
};

// a group as a player sees it on the field
typedef struct {
    int id;
    int x, y; // the middle of its men
    int place_x, place_y; // his own: where it belongs
    int start_x, start_y; // the enemy's: where it was first seen
    int men;
    int strength;
    int morale;
    int throws, rides;
    int shields; // missiles do next to nothing to it in column
    int fighting; // men in a hand-to-hand fight
    int out; // broken or leaving
    int shot_by; // the group that shot at it in the last days, 0 for none
    int mode, target; // what it does now
    int waits; // its last order is too new for another
} fork_react_group;

typedef struct {
    int mode, target;
} fork_react_answer;

/** Morale at which the next death makes a group of so many men break */
int fork_react_breaking_point(int men);

/** No game code: which group does what. what: the FORK_REACT_ bits above */
void fork_react_choose(const fork_react_group *own, int count, const fork_react_group *enemies, int enemy_count, int what, fork_react_answer *answers);

typedef struct {
    int shields, charges, reached, returned; // reached: hand to hand with the throwers
    int rests, away, broke; // rests: ordered back; away: got there unbroken; broke: broke before that
    int relieved;
    int helps;
} fork_react_counts;

extern fork_react_counts fork_react_count; // since the game started, for tests

/** Forgets every group, for a new battle */
void fork_react_reset(void);

/** The captain looks at the field and gives his orders. ids: formations, his own first; tick: any clock with 50 to a day */
void fork_react_look(const int *own, int count, const int *enemies, int enemy_count, int what, int tick);

/** @return 1 while the group follows a reaction: nobody else sends it anywhere */
int fork_react_leads(int formation_id);

/** Is told every reaction with its reason, 0 for nobody */
void fork_react_tell(void (*listener)(int formation_id, const char *what));

#endif // FORK_REACT_H
