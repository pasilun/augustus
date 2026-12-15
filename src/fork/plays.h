#ifndef FORK_PLAYS_H
#define FORK_PLAYS_H

#include <stddef.h>

struct cJSON;

/**
 * @file
 * The automatic city manager (FORK.md "Decided: plays the game carries out"): plays the game carries out competently
 * by its own rules (industry for a good end to end, lift a group of houses, a safety sweep), and a chooser that picks
 * one a quarter, by a rule or by trying each candidate forward on a copy of the city. No model is involved.
 */

typedef enum {
    PLAY_NOTHING = 0, PLAY_INDUSTRY, PLAY_LIFT, PLAY_SAFETY, PLAY_FOOD, PLAY_MONEY, PLAY_TRADE, PLAY_HOUSING, PLAY_TAX, PLAY_EXPORT, PLAY_ROUTE, PLAY_RECIPE, PLAY_IMPORT
} play_kind;

typedef struct {
    play_kind kind;
    int param;      /**< industry: the good; lift: the housing group's reason id */
    char label[96];
    double score;   /**< the forward tryout's score, if tried */
    double level;   /**< house level at the end of the tryout */
    int treasury;   /**< treasury at the end of the tryout */
    int months;     /**< how far ahead it was tried */
} play;

/** The candidate plays for the city now (always "nothing" first). Returns how many. */
int plays_candidates(play *out, int max);

/** Carries out a play now; one line per step in report. Returns the money spent. */
int plays_execute(const play *p, char *report, size_t size);

/**
 * One quarter of the city manager: lists the candidates, chooses one (chooser "rule", or "tryout": each candidate is
 * carried out on a copy of the city, months are simulated, the city is scored and put back) and carries it out.
 * Prints one JSON line. run_month simulates one month.
 */
void plays_quarter(int quarter, const char *chooser, int tryout_months, void (*run_month)(void));

/** The score a tryout keeps: a citizen's average house level, less penalties for breaking the guardrails. */
double plays_score(void);

/** Runs the named recipe from FORK_PLAYS_RECIPES now (report gets its steps); 0 if there is no such recipe. */
/** Runs one recipe block as an order ({"do":"clear_for"|"demolish"|"aqueduct"|"build" with type, x, y, ...} or
 * {"do":"send_request"}). Returns 1 if it was a block. */
/** Lays a road from the plot to the city's roads when one is within `reach` tiles; 1 when joined. */
int plays_join_road(int x, int y, int size, int reach, char *report, size_t rsize);

int plays_order(const struct cJSON *order, char *report, size_t size);

int plays_recipe_run(const char *name, char *report, size_t size);
/** Forget the recipe book so the file is read again (after the agent appended a recipe). */
void plays_recipes_reload(void);
/** The average house level of the citizens (people-weighted). */
double plays_house_level(void);

#endif // FORK_PLAYS_H
