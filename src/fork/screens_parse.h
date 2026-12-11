#ifndef FORK_SCREENS_PARSE_H
#define FORK_SCREENS_PARSE_H

#include <stddef.h>

/**
 * @file
 * The governor's look loop, the part with no game state (unit-tested): the names of the screens a player can
 * open, reading one look ("overlay water 40 30 70 55") and reading the model's answer, which is either
 * {"look":[...]} or {"orders":[...]}. The screens themselves are drawn as text by screens.c.
 */

#define SCREENS_MAX_LOOKS_DEFAULT 4   /**< looks a turn before the model must give orders (FORK_SIM_LOOKS) */
#define SCREENS_MAX_PER_LOOK 6        /**< screens one look may open */
#define SCREENS_RECT_MAX 40           /**< the largest map or overlay rectangle, in tiles a side */
#define SCREENS_NAME_LENGTH 24

typedef enum {
    SCREEN_NONE = 0,
    SCREEN_ADVISOR,   /**< name: one of the advisors */
    SCREEN_OVERLAY,   /**< name: one of the overlays; a rectangle */
    SCREEN_MAP,       /**< a rectangle of the text map */
    SCREEN_BUILDING,  /**< what a right-click on the tile x0,y0 shows */
    SCREEN_STORES,    /**< every warehouse and granary, or the one at x0,y0 */
    SCREEN_ROUTES,    /**< the empire map: trade routes, what each city buys and sells, prices */
    SCREEN_SITES      /**< what: a building; the plots where the game would accept it, near x0,y0 if given */
} screen_kind;

typedef struct {
    screen_kind kind;
    char name[SCREENS_NAME_LENGTH];
    char what[SCREENS_NAME_LENGTH]; /**< for sites: the building asked about */
    int has_tile;     /**< x0,y0 given */
    int has_rect;     /**< x0,y0,x1,y1 given */
    int x0, y0, x1, y1;
} screen_look;

typedef enum {
    SCREENS_ANSWER_INVALID = 0,
    SCREENS_ANSWER_LOOK,
    SCREENS_ANSWER_ORDERS
} screens_answer;

/** Reads one look. Returns 1 if it names a screen; otherwise 0 and a reason in error. */
int screens_parse_look(const char *text, screen_look *out, char *error, size_t error_size);

/**
 * Reads the model's answer. Orders win if both are present. For a look, fills up to max looks; *n_looks is the
 * number read, *n_dropped the looks past max or not understood (their reasons are appended to notes).
 */
screens_answer screens_parse_answer(const char *answer, screen_look *looks, int max, int *n_looks, int *n_dropped,
    char *notes, size_t notes_size);

/** Orders the rectangle's corners, keeps it on a map of the given size and at most SCREENS_RECT_MAX a side. */
void screens_clamp_rect(screen_look *look, int map_width, int map_height);

/** The screens the governor can open, for the rules sheet. */
const char *screens_menu(void);

int screens_is_advisor(const char *name);
int screens_is_overlay(const char *name);

#endif // FORK_SCREENS_PARSE_H
