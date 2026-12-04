#ifndef AI_ROLES_H
#define AI_ROLES_H

#include <stddef.h>

/**
 * @file
 * roles.json: which provider and model answers each AI role, with limits and prices.
 *
 * {
 *   "budget_per_hour": 5.0,
 *   "roles": {
 *     "emperor": { "provider": "anthropic", "model": "claude-opus-5-5", "cheap_model": "claude-sonnet-5-5",
 *                  "max_tokens": 1500, "interval_months": 3,
 *                  "price": { "input": 5, "output": 25, "cache_read": 0.5, "cache_write": 10 } },
 *     "citizen": { "provider": "jev", "model": "typesafe/jev-1.14", "min_confidence": 0.5 }
 *   }
 * }
 *
 * "reasoning" is the OpenRouter reasoning effort ("none", "low", "medium", "high", ...); empty or
 * missing leaves the model's default. Short lines need "none": with its default effort a model can spend
 * the whole token limit thinking and return no text.
 * "min_confidence" (DECIDE roles): a pick below it is not acted on; the caller decides what happens
 * instead (citizens do nothing that month). 0 = every pick with a confidence stands.
 * Prices are US dollars per million tokens and are only used when the API does not report a cost.
 * Provider names: "anthropic", "openrouter", "jev" (OpenRouter Decisions API, DECIDE only), "mock".
 */

#define AI_MAX_ROLES 16
#define AI_ROLE_NAME_LENGTH 32
#define AI_PROVIDER_NAME_LENGTH 24
#define AI_MODEL_LENGTH 96
#define AI_REASONING_LENGTH 16

typedef struct {
    double input;
    double output;
    double cache_read;
    double cache_write;
} ai_price;

typedef struct {
    char name[AI_ROLE_NAME_LENGTH];
    char provider[AI_PROVIDER_NAME_LENGTH];
    char model[AI_MODEL_LENGTH];
    char cheap_model[AI_MODEL_LENGTH];  /**< Used at the CHEAP budget level; empty = same model */
    int max_tokens;
    char reasoning[AI_REASONING_LENGTH]; /**< OpenRouter reasoning effort; empty = the model's default */
    int interval_months;
    float min_confidence;               /**< DECIDE: picks below this are not acted on; 0 = no threshold */
    ai_price price;
} ai_role;

typedef struct {
    double budget_per_hour;
    int num_roles;
    ai_role roles[AI_MAX_ROLES];
} ai_roles;

/** The built-in configuration, used when there is no roles.json */
void ai_roles_defaults(ai_roles *roles);

/**
 * Parses roles.json on top of the defaults: roles in the file replace or add to built-in ones,
 * fields missing from a role keep their default. Returns 0 and fills error on invalid JSON.
 */
int ai_roles_parse(ai_roles *roles, const char *json, char *error, size_t error_size);

/** Loads a roles.json file. A missing file is not an error: the defaults stay. */
int ai_roles_load_file(ai_roles *roles, const char *path, char *error, size_t error_size);

const ai_role *ai_roles_find(const ai_roles *roles, const char *name);

/** Cost of a call from token counts, for providers that don't report it */
double ai_price_cost(const ai_price *price, int input_tokens, int output_tokens,
    int cache_read_tokens, int cache_write_tokens);

#endif // AI_ROLES_H
