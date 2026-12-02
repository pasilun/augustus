#ifndef AI_WORKER_H
#define AI_WORKER_H

#include "ai/log.h"
#include "ai/provider.h"

/**
 * @file
 * The AI worker: one background thread that runs provider calls, so the game never waits on
 * the network. The game thread submits copies of requests and polls for finished responses.
 * The worker never touches game state; it only runs providers and writes the request log.
 */

typedef struct ai_worker ai_worker;

/** Starts the worker thread. log may be 0; the worker does not own it. Returns 0 on failure. */
ai_worker *ai_worker_create(ai_log *log);

/**
 * Sets the provider for a role, or the fallback for roles without one (role = 0).
 * Set providers before submitting requests for that role. The worker does not own them.
 */
void ai_worker_set_provider(ai_worker *worker, const char *role, ai_provider *provider);

/** Queues a copy of req. Returns a ticket (> 0) to match the response, or 0 on failure. */
unsigned int ai_worker_submit(ai_worker *worker, const ai_request *req);

/**
 * Non-blocking. If a response is ready, fills ticket and resp (caller frees resp) and returns 1.
 * A request with no provider for its role comes back with ok = 0.
 */
int ai_worker_poll(ai_worker *worker, unsigned int *ticket, ai_response *resp);

/** Requests queued or running */
int ai_worker_busy(ai_worker *worker);

/** Blocks until nothing is queued or running, or timeout_ms passes. Returns 1 if idle. For tests. */
int ai_worker_wait_idle(ai_worker *worker, int timeout_ms);

/** Stops the thread after the call in progress; queued requests and unread responses are dropped. */
void ai_worker_destroy(ai_worker *worker);

#endif // AI_WORKER_H
