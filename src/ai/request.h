#ifndef AI_REQUEST_H
#define AI_REQUEST_H

/**
 * @file
 * AI requests and responses, independent of which model or provider answers them.
 *
 * Two kinds of request exist:
 * - DECIDE: pick one of a list of legal options (Jev, or an LLM as fallback)
 * - GENERATE: write text such as a letter or a strategy (an LLM)
 *
 * The AI never changes game state. Callers turn a response into ordinary game actions.
 */

#define AI_MAX_OPTIONS 16
#define AI_ROLE_LENGTH 32
#define AI_ERROR_LENGTH 128
#define AI_HASH_LENGTH 17

typedef enum {
    AI_REQUEST_DECIDE = 0,
    AI_REQUEST_GENERATE = 1
} ai_request_kind;

typedef struct {
    ai_request_kind kind;
    char role[AI_ROLE_LENGTH];   /**< Role from roles.json, e.g. "emperor", "governor", "citizen" */
    char *system;                /**< Optional stable prefix (persona, chronicle); providers may cache it */
    char *state;                 /**< Short text summary of the relevant game state */
    char *question;              /**< What to decide, or what to write */
    int num_options;             /**< DECIDE only */
    char *options[AI_MAX_OPTIONS];
    int max_tokens;              /**< 0 = the role's default */
    int use_cheap_model;         /**< Set by the budget governor; not part of the hash */
    int cache_state;             /**< Mark the state as a cache prefix (a turn that grows); not part of the hash */
} ai_request;

typedef struct {
    int ok;
    int choice;                                /**< DECIDE: index into options */
    float probabilities[AI_MAX_OPTIONS];       /**< DECIDE: per option, may all be 0 if unknown */
    float confidence;                          /**< DECIDE: the provider's confidence 0..1, -1 = not given */
    char *text;                                /**< GENERATE: the written text */
    int input_tokens;
    int output_tokens;
    int cache_read_tokens;                     /**< Part of input_tokens read from the prompt cache */
    double cost_usd;
    char error[AI_ERROR_LENGTH];
} ai_response;

/** Initializes an empty request. Strings passed to the setters are copied. */
void ai_request_init(ai_request *req, ai_request_kind kind, const char *role);
void ai_request_set_system(ai_request *req, const char *system);
void ai_request_set_state(ai_request *req, const char *state);
void ai_request_set_question(ai_request *req, const char *question);
/** Returns 0 if the option list is full */
int ai_request_add_option(ai_request *req, const char *option);
/** Deep copy, so a request can be handed to the worker thread. Returns 0 if out of memory. */
int ai_request_copy(ai_request *dest, const ai_request *src);
void ai_request_free(ai_request *req);

void ai_response_init(ai_response *resp);
void ai_response_set_text(ai_response *resp, const char *text);
void ai_response_set_error(ai_response *resp, const char *error);
void ai_response_free(ai_response *resp);

/**
 * DECIDE: how far the chosen option's probability is ahead of the next best, 0..1.
 * -1 when the provider gave no probabilities (all zero), so the margin is unknown.
 */
float ai_response_margin(const ai_response *resp, int num_options);

/**
 * DECIDE: 1 if the response is ok and its confidence is at least min_confidence.
 * A missing confidence (-1) counts as low, so it never passes.
 */
int ai_response_confident(const ai_response *resp, float min_confidence);

/**
 * Stable fingerprint of a request (FNV-1a 64-bit, as 16 hex digits).
 * Identical requests produce identical hashes; the replay provider matches on it.
 */
void ai_request_hash(const ai_request *req, char out[AI_HASH_LENGTH]);

#endif // AI_REQUEST_H
