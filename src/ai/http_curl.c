#include "ai/http.h"

#include <curl/curl.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    char *data;
    size_t size;
} growing_buffer;

static size_t write_body(char *ptr, size_t size, size_t nmemb, void *userdata)
{
    growing_buffer *buf = userdata;
    size_t length = size * nmemb;
    char *grown = realloc(buf->data, buf->size + length + 1);
    if (!grown) {
        return 0;
    }
    memcpy(grown + buf->size, ptr, length);
    buf->data = grown;
    buf->size += length;
    buf->data[buf->size] = 0;
    return length;
}

int ai_http_curl_init(void)
{
    return curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK;
}

void ai_http_curl_shutdown(void)
{
    curl_global_cleanup();
}

int ai_http_curl_post(const char *url, const char *const *headers, const char *body,
    int timeout_seconds, ai_http_response *out)
{
    memset(out, 0, sizeof(ai_http_response));
    CURL *curl = curl_easy_init();
    if (!curl) {
        snprintf(out->error, AI_HTTP_ERROR_LENGTH, "curl_easy_init failed");
        return 0;
    }
    struct curl_slist *list = 0;
    for (int i = 0; headers && headers[i]; i++) {
        list = curl_slist_append(list, headers[i]);
    }
    growing_buffer buf = { 0, 0 };
    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, list);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_body);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &buf);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, (long) timeout_seconds);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 15L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L); // required on a worker thread
    CURLcode result = curl_easy_perform(curl);
    if (result == CURLE_OK) {
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &out->status);
        out->body = buf.data;
    } else {
        snprintf(out->error, AI_HTTP_ERROR_LENGTH, "%s", curl_easy_strerror(result));
        free(buf.data);
    }
    curl_slist_free_all(list);
    curl_easy_cleanup(curl);
    return result == CURLE_OK;
}
