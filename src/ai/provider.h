#ifndef AI_PROVIDER_H
#define AI_PROVIDER_H

#include "ai/request.h"

/**
 * @file
 * A provider answers AI requests: a real API (Anthropic, OpenRouter, Jev, added in M1),
 * the mock provider (fixed answers, no network) or the replay provider (recorded answers).
 *
 * execute() is synchronous and may block; in M1 it is called from the AI worker thread,
 * never from the game thread.
 */

typedef struct ai_provider {
    const char *name;
    /** Fills resp. Returns resp->ok. */
    int (*execute)(struct ai_provider *provider, const ai_request *req, ai_response *resp);
    void (*destroy)(struct ai_provider *provider);
    void *data;
} ai_provider;

typedef enum {
    /** DECIDE always picks the first option: predictable tests */
    AI_MOCK_FIRST_OPTION = 0,
    /** DECIDE picks an option from the request hash: varied but reproducible play */
    AI_MOCK_HASHED_OPTION = 1
} ai_mock_mode;

/** Creates the mock provider. Never fails, never uses the network. */
ai_provider *ai_provider_mock_create(ai_mock_mode mode);

/**
 * Creates a replay provider from a request log written by ai_log (JSON lines).
 * Each request is answered with the recorded response for the same request hash;
 * repeated identical requests get the recorded responses in order.
 * Returns 0 if the file cannot be read.
 */
ai_provider *ai_provider_replay_create(const char *log_path);

/**
 * The answer-from-file mode of replay: answers are files in dir named <request hash>.txt, written by hand (the
 * Claude session playing a character, at no API cost). A request with no file is written to dir/pending.txt
 * (its hash, then the system text, state and question) and fails with an error starting "answers: pending".
 * Rerun the same deterministic run after writing the answer, and the run goes one request further.
 * Returns 0 if dir is empty.
 */
ai_provider *ai_provider_answers_create(const char *dir);

/** Number of recorded responses the replay provider has not yet returned */
int ai_provider_replay_remaining(const ai_provider *provider);

static inline int ai_provider_execute(ai_provider *provider, const ai_request *req, ai_response *resp)
{
    return provider->execute(provider, req, resp);
}

static inline void ai_provider_destroy(ai_provider *provider)
{
    if (provider) {
        provider->destroy(provider);
    }
}

#endif // AI_PROVIDER_H
