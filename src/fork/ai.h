#ifndef FORK_AI_H
#define FORK_AI_H

#include "ai/budget.h"
#include "ai/request.h"
#include "ai/roles.h"

/**
 * @file
 * The game's AI runtime: loads roles.json and keys, runs the worker thread and request log,
 * applies the budget governor and hands finished responses back on the game thread.
 *
 * Configuration, all optional:
 * - roles.json in the config directory (see ai/roles.h)
 * - keys: ANTHROPIC_API_KEY / OPENROUTER_API_KEY, or keys.json in the config directory:
 *   {"anthropic": "sk-ant-...", "openrouter": "sk-or-..."} (never commit it)
 * - FORK_AI=0 turns AI off; FORK_AI_PROVIDER=mock answers every role with the mock provider
 *
 * A role set to "anthropic" without an Anthropic key uses OpenRouter instead when there is an
 * OpenRouter key, with the model renamed (claude-opus-5-5 becomes anthropic/claude-opus-5.5).
 * Every request and response goes to ai_requests.jsonl in the savegame directory.
 */

typedef void (*fork_ai_callback)(const ai_request *req, const ai_response *resp);

void fork_ai_init(void);

void fork_ai_shutdown(void);

/** Drops responses to requests from an earlier game; call on new game and load */
void fork_ai_new_session(void);

/** 1 if the role has a working provider */
int fork_ai_role_enabled(const char *role);

const ai_role *fork_ai_role(const char *role);

ai_budget_level fork_ai_budget_level(void);

/**
 * Sends req to the worker. Applies the budget: at the CHEAP level the role's cheap model is used,
 * when EXHAUSTED nothing is sent. callback runs on the game thread from fork_ai_poll(), also when
 * the request failed (resp->ok is 0). It may submit again, e.g. to retry.
 * Returns 1 if the request was queued.
 */
int fork_ai_submit(const ai_request *req, fork_ai_callback callback);

/** Requests sent and not yet handed back */
int fork_ai_pending(void);

/** Delivers finished responses to their callbacks. Game thread only. */
void fork_ai_poll(void);

/**
 * Delivers finished responses for one role only; answers for other roles are held until the next
 * fork_ai_poll(). Lets walker voices arrive while the info window is open without the Emperor's
 * pop-up letters arriving there too.
 */
void fork_ai_poll_role(const char *role);

/** Waits for the worker to finish everything queued, then polls. For the self-test. */
int fork_ai_flush(int timeout_ms);

#endif // FORK_AI_H
