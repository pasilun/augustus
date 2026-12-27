#ifndef FORK_DUTY_H
#define FORK_DUTY_H

#include <stddef.h>

/**
 * @file
 * Can a building do its job where it stands? General for all types: a service needs houses its walkers reach by road, a
 * producer or workshop needs storage on its roads. Used by the build orders and the screens "why" and "idle". Reads the
 * city, changes nothing. Off unless FORK_DUTY=1; with FORK_DUTY=look only the screens "why" and "idle" answer, and the
 * build orders, checks and notes are as with it off.
 */

typedef enum {
    DUTY_NONE = 0,  /**< never judged: water, statues, forts, houses, storage, prefects, schools for performers... */
    DUTY_SERVICE,   /**< its walkers serve houses */
    DUTY_PRODUCER,  /**< food to a granary, a raw material to a warehouse */
    DUTY_WORKSHOP   /**< needs a warehouse on its roads */
} duty_kind_of;

typedef enum {
    DUTY_BUILD = 0, /**< none of the type reaches the house by road */
    DUTY_WORKERS,   /**< one reaches it, none of those has workers */
    DUTY_STOCK,     /**< a market reaches it without food, a granary on its roads has some */
    DUTY_GROW,      /**< a market reaches it without food, nor is there any in a granary on its roads */
    DUTY_OK
} duty_code;

#define DUTY_STEPS 20 /**< road tiles a walker is counted on to go from its building */

int duty_on(void);
duty_kind_of duty_kind(int type);

/** The first broken link, from the counts of buildings that reach the house. No game state (unit-tested). */
duty_code duty_choose(int is_market, int reaching, int staffed, int with_food, int granary_has_food);
const char *duty_code_name(duty_code code);

/** Walks the roads from the house at or nearest x,y. 0 if the check is off or the city has no house. */
int duty_aim(int x, int y);
/** After duty_aim: the steps from the house's roads to this road tile, or -1 if it is not reached. */
int duty_steps_to(int x, int y);
/** After duty_aim: whether a road beside the plot is reached. */
int duty_plot_reaches(int x, int y, int size);

/** After a build: one line "  note: ..." if the building cannot do its job as things stand. */
void duty_note(int type, int x, int y, int size, char *report, size_t rsize);

/** For the overlay "roads": numbers the road networks once, then a letter for each tile. */
void duty_roads_begin(void);
char duty_road_char(int x, int y);

void duty_why(const char *name, int x, int y, char *buf, size_t size);
void duty_idle(char *buf, size_t size);

#endif // FORK_DUTY_H
