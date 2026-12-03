#ifndef AI_DECISIONS_H
#define AI_DECISIONS_H

#include "ai/http.h"
#include "ai/provider.h"
#include "ai/roles.h"

/**
 * @file
 * The "jev" provider: OpenRouter's Decisions API (POST /api/alpha/decisions) with a System One
 * decision model such as typesafe/jev-1.14. It answers DECIDE requests only.
 *
 * A request becomes one "choice" question keyed "d": the question is its instructions and the
 * options become criteria keyed "o1", "o2", ... The answer's choice key maps back to the option
 * index, and its probabilities fill resp->probabilities. A refusal, a missing answer or an
 * unknown key is a failed request: callers fall back to their default ("fail closed").
 *
 * Body building and response parsing are exposed so tests can check them without a network.
 */

#define AI_DECISIONS_URL "https://openrouter.ai/api/alpha/decisions"

/** The model's view of the state: the request's system text, then its state. Caller frees. */
char *ai_decisions_build_body(const ai_request *req, const char *model);

int ai_decisions_parse_response(const ai_request *req, const char *json, const ai_price *price,
    ai_response *resp);

/** Provider kind "jev". url = 0 uses AI_DECISIONS_URL. Returns 0 without a key. */
ai_provider *ai_provider_decisions_create(const ai_role *role, const char *api_key, const char *url,
    ai_http_post_fn post);

#endif // AI_DECISIONS_H
