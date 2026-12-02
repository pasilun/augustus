#ifndef AI_HTTP_H
#define AI_HTTP_H

/**
 * @file
 * HTTP transport for the network providers. Providers take the post function as a parameter,
 * so tests pass a fake one and only the game links libcurl (http_curl.c).
 */

#include <stdlib.h>

#define AI_HTTP_ERROR_LENGTH 128

typedef struct {
    long status;           /**< HTTP status, 0 if the request never completed */
    char *body;            /**< Response body (malloc'd), may be 0 */
    char error[AI_HTTP_ERROR_LENGTH];
} ai_http_response;

/**
 * Posts body to url with the given headers ("Name: value", 0-terminated list).
 * Returns 1 if a response arrived (whatever its status), 0 on a transport error.
 */
typedef int (*ai_http_post_fn)(const char *url, const char *const *headers, const char *body,
    int timeout_seconds, ai_http_response *out);

static inline void ai_http_response_free(ai_http_response *response)
{
    free(response->body);
    response->body = 0;
}

/** libcurl implementation; thread-safe after ai_http_curl_init() */
int ai_http_curl_post(const char *url, const char *const *headers, const char *body,
    int timeout_seconds, ai_http_response *out);

/** Call once from the main thread before any worker starts. Returns 1 on success. */
int ai_http_curl_init(void);

void ai_http_curl_shutdown(void);

#endif // AI_HTTP_H
