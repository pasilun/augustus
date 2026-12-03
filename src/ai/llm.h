#ifndef AI_LLM_H
#define AI_LLM_H

#include "ai/http.h"
#include "ai/provider.h"
#include "ai/roles.h"

/**
 * @file
 * Network LLM providers. Both cache the request's system text (persona, chronicle):
 * - "anthropic": the Anthropic Messages API, with a 1-hour cache breakpoint on the system text
 * - "openrouter": OpenAI-compatible chat completions (OpenRouter), with the same cache_control
 *   hint, which OpenRouter passes on to Anthropic models; the cost comes from the API
 *
 * DECIDE requests list the options numbered from 1 and ask for the number only.
 * Body building and response parsing are exposed so tests can check them without a network.
 */

#define AI_ANTHROPIC_URL "https://api.anthropic.com/v1/messages"
#define AI_OPENROUTER_URL "https://openrouter.ai/api/v1/chat/completions"

/** The user message: state, question and (DECIDE) numbered options. Caller frees. */
char *ai_llm_user_text(const ai_request *req);

/** Reads the first number in text as a 1-based option. Returns 1 if it is a valid option. */
int ai_llm_parse_choice(const char *text, int num_options, ai_response *resp);

char *ai_anthropic_build_body(const ai_request *req, const char *model, int max_tokens);
int ai_anthropic_parse_response(const ai_request *req, const char *json, const ai_price *price, ai_response *resp);

/** reasoning: OpenRouter reasoning effort, or empty or null for the model's default */
char *ai_openrouter_build_body(const ai_request *req, const char *model, int max_tokens, const char *reasoning);
int ai_openrouter_parse_response(const ai_request *req, const char *json, const ai_price *price, ai_response *resp);

/**
 * Creates a provider for one role. url = 0 uses the default endpoint for the provider kind.
 * The role is copied. Returns 0 for an unknown provider kind or a missing key.
 */
ai_provider *ai_provider_llm_create(const ai_role *role, const char *api_key, const char *url,
    ai_http_post_fn post);

#endif // AI_LLM_H
