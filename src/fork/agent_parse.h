#ifndef FORK_AGENT_PARSE_H
#define FORK_AGENT_PARSE_H

#include <stddef.h>

struct cJSON;

/**
 * @file
 * The agent tool server's pure parts (FORK.md "M1: the tool server"): reading a request file, trimming a response,
 * and checking and searching the playbook's notes and recipes. No game state, so they are unit-tested.
 */

#define AGENT_RESPONSE_MAX 3000    /**< characters a tool answers with, unless the screen itself is larger */
#define AGENT_LOOK_MAX 12000       /**< the most a look (a screen) may answer with */
#define AGENT_MAX_NOTES 40
#define AGENT_MAX_RECIPES 100

/** Reads {"tool":"look","arg":"housing"}. arg may be missing (empty). Returns 1 if a tool name was read. */
int agent_parse_request(const char *text, char *tool, size_t tool_size, char *arg, size_t arg_size);

/** Cuts text to at most max characters at a line end and appends "(cut: N more lines)". Returns the new length. */
size_t agent_truncate(char *text, size_t size, size_t max);

/** A note needs id, topic (array of strings), note (string); id not already in the book. 1 if valid, else error. */
int agent_note_valid(const struct cJSON *note, const struct cJSON *book, char *error, size_t error_size);

/** A recipe needs name, why, a non-empty steps array of {"do": a known building block}; name not already used. */
int agent_recipe_valid(const struct cJSON *recipe, const struct cJSON *book, char *error, size_t error_size);

/** Appends up to max entries (notes or recipes) that match every word, to out as JSON lines. Returns the count. */
int agent_search(const struct cJSON *entries, const char *words, int max, char *out, size_t size);

/** The date as the player sees it: "May 268 BC" (year < 0 is BC, month 0 = January). */
void agent_date_text(int year, int month, char *out, size_t size);

/** Months from (y0,m0) to (y1,m1). */
int agent_months_between(int y0, int m0, int y1, int m1);

/** Takes the next ';'-separated part from *cursor (trimmed) into out; advances the cursor. Returns 0 when no part is left. */
int agent_next_part(const char **cursor, char *out, size_t size);

/**
 * Revises a note in place from {"note":..,"confidence":low|medium|high,"evidence":..}: note and confidence replace,
 * evidence is appended after " | ". The id is kept. Returns 1 if something changed, else error.
 */
int agent_note_edit(struct cJSON *note, const struct cJSON *fields, char *error, size_t error_size);

/** Moves "confidence" one step (up=1, down=0). Returns 1 moved, 0 already at the top, -1 when down from low (caller removes). */
int agent_note_step_confidence(struct cJSON *note, int up);

/** Appends drop's evidence to keep's (after " | "), keeps the higher confidence and the larger uses. */
void agent_note_merge(struct cJSON *keep, const struct cJSON *drop);

/** Percent (0-100) of the words of the shorter note that the other also has. */
int agent_words_shared(const char *a, const char *b);

/** True when two notes share a topic and at least 40% of their words. */
int agent_notes_duplicate(const struct cJSON *a, const struct cJSON *b);

/** Writes the tidy report (duplicate pairs, low-confidence notes used 3+ times, count against the cap). Changes nothing. */
void agent_tidy_report(const struct cJSON *notes, char *out, size_t size);

/** One line per note: id, confidence, uses, topics, first 80 characters. */
void agent_note_line(const struct cJSON *note, char *out, size_t size);

/** Adds 1 to the "uses" counter of the note. */
void agent_note_use(struct cJSON *note);

/** True when the answer's "orders" hold one that clears or tears down (so it is tried first), without "force": true. */
int agent_orders_need_try(const char *answer);

/** True when one of the recipe's steps clears or tears down. */
int agent_recipe_needs_try(const struct cJSON *recipe);

/** Set beside a tile's TERRAIN_ flags when it is paved or planted by property only (a plaza on a road). */
#define AGENT_TILE_PLAZA (1u << 30)

/** True when a tile lost more than trees, shrubs or rubble (its TERRAIN_ flags before and after). Unknown flags count. */
int agent_tile_lost(unsigned int before, unsigned int after);

/** True when a standing building (its type and state before) is gone after. Rubble and burning ruins are not standing. */
int agent_building_lost(int type_before, int state_before, int type_after, int state_after);

/** True when the orders cost too many people after the tried month: over 20 and over 3% under doing nothing. */
int agent_try_refuses(int people_without, int people_with);

#define AGENT_FORT_GROUND_SIZE 4
#define AGENT_FORT_TURNS 4

/** Where a fort's 4x4 ground lies from the fort's corner, by building rotation 0-3 (construction_building.c, add_fort). */
void agent_fort_ground(int turn, int *dx, int *dy);

#endif // FORK_AGENT_PARSE_H
