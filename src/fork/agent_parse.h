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

#endif // FORK_AGENT_PARSE_H
