#ifndef AI_LOG_H
#define AI_LOG_H

#include "ai/request.h"

/**
 * @file
 * Request log: every AI request and its response, one JSON object per line.
 * Used for debugging, cost tracking and as input for the replay provider.
 */

typedef struct ai_log ai_log;

/** Opens (appends to) a log file. Returns 0 on failure. */
ai_log *ai_log_open(const char *path);

/** Appends one entry. provider_name is recorded for reference. Returns 1 on success. */
int ai_log_write(ai_log *log, const ai_request *req, const ai_response *resp, const char *provider_name);

void ai_log_close(ai_log *log);

/**
 * Serializes one entry to a newly allocated single-line JSON string (caller frees).
 * Exposed for tests and for the replay provider.
 */
char *ai_log_entry_to_json(const ai_request *req, const ai_response *resp, const char *provider_name);

/**
 * Parses one log line. Fills hash (from the line) and resp.
 * Returns 1 on success.
 */
int ai_log_entry_from_json(const char *line, char hash[AI_HASH_LENGTH], ai_response *resp);

#endif // AI_LOG_H
