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
#define AGENT_MAX_NOTES 200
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

#endif // FORK_AGENT_PARSE_H
