#include "ai/http.h"

#include <stdio.h>
#include <string.h>

// Built when libcurl is not available: every request fails, so the AI roles stay silent

int ai_http_curl_init(void)
{
    return 0;
}

void ai_http_curl_shutdown(void)
{
}

int ai_http_curl_post(const char *url, const char *const *headers, const char *body,
    int timeout_seconds, ai_http_response *out)
{
    (void) url;
    (void) headers;
    (void) body;
    (void) timeout_seconds;
    memset(out, 0, sizeof(ai_http_response));
    snprintf(out->error, AI_HTTP_ERROR_LENGTH, "built without libcurl");
    return 0;
}
