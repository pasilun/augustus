#include "ai/request.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *copy_string(const char *s)
{
    if (!s) {
        return 0;
    }
    size_t len = strlen(s);
    char *copy = malloc(len + 1);
    if (copy) {
        memcpy(copy, s, len + 1);
    }
    return copy;
}

void ai_request_init(ai_request *req, ai_request_kind kind, const char *role)
{
    memset(req, 0, sizeof(ai_request));
    req->kind = kind;
    if (role) {
        strncpy(req->role, role, AI_ROLE_LENGTH - 1);
    }
}

void ai_request_set_system(ai_request *req, const char *system)
{
    free(req->system);
    req->system = copy_string(system);
}

void ai_request_set_state(ai_request *req, const char *state)
{
    free(req->state);
    req->state = copy_string(state);
}

void ai_request_set_question(ai_request *req, const char *question)
{
    free(req->question);
    req->question = copy_string(question);
}

int ai_request_add_option(ai_request *req, const char *option)
{
    if (req->num_options >= AI_MAX_OPTIONS) {
        return 0;
    }
    req->options[req->num_options++] = copy_string(option);
    return 1;
}

int ai_request_copy(ai_request *dest, const ai_request *src)
{
    ai_request_init(dest, src->kind, src->role);
    dest->max_tokens = src->max_tokens;
    dest->use_cheap_model = src->use_cheap_model;
    dest->cache_state = src->cache_state;
    dest->system = copy_string(src->system);
    dest->state = copy_string(src->state);
    dest->question = copy_string(src->question);
    int ok = (!src->system || dest->system) && (!src->state || dest->state) && (!src->question || dest->question);
    for (int i = 0; i < src->num_options && ok; i++) {
        ok = ai_request_add_option(dest, src->options[i]) && dest->options[i];
    }
    if (!ok) {
        ai_request_free(dest);
    }
    return ok;
}

void ai_request_free(ai_request *req)
{
    free(req->system);
    free(req->state);
    free(req->question);
    for (int i = 0; i < req->num_options; i++) {
        free(req->options[i]);
    }
    memset(req, 0, sizeof(ai_request));
}

void ai_response_init(ai_response *resp)
{
    memset(resp, 0, sizeof(ai_response));
    resp->choice = -1;
    resp->confidence = -1.0f;
}

void ai_response_set_text(ai_response *resp, const char *text)
{
    free(resp->text);
    resp->text = copy_string(text);
}

void ai_response_set_error(ai_response *resp, const char *error)
{
    resp->ok = 0;
    strncpy(resp->error, error ? error : "unknown error", AI_ERROR_LENGTH - 1);
    resp->error[AI_ERROR_LENGTH - 1] = 0;
}

void ai_response_free(ai_response *resp)
{
    free(resp->text);
    ai_response_init(resp);
}

float ai_response_margin(const ai_response *resp, int num_options)
{
    float best = 0.0f, second = 0.0f;
    if (num_options > AI_MAX_OPTIONS) {
        num_options = AI_MAX_OPTIONS;
    }
    for (int i = 0; i < num_options; i++) {
        float p = resp->probabilities[i];
        if (p > best) {
            second = best;
            best = p;
        } else if (p > second) {
            second = p;
        }
    }
    if (best <= 0.0f) {
        return -1.0f;
    }
    return best - second;
}

int ai_response_confident(const ai_response *resp, float min_confidence)
{
    return resp->ok && resp->confidence >= 0.0f && resp->confidence >= min_confidence;
}

static uint64_t fnv_update(uint64_t hash, const void *data, size_t length)
{
    const uint8_t *bytes = data;
    for (size_t i = 0; i < length; i++) {
        hash ^= bytes[i];
        hash *= 1099511628211ULL;
    }
    return hash;
}

static uint64_t fnv_string(uint64_t hash, const char *s)
{
    // A separator byte keeps ("ab", "c") and ("a", "bc") apart
    static const uint8_t separator = 0x1f;
    if (s) {
        hash = fnv_update(hash, s, strlen(s));
    }
    return fnv_update(hash, &separator, 1);
}

void ai_request_hash(const ai_request *req, char out[AI_HASH_LENGTH])
{
    uint64_t hash = 14695981039346656037ULL;
    uint8_t kind = (uint8_t) req->kind;
    hash = fnv_update(hash, &kind, 1);
    hash = fnv_string(hash, req->role);
    if (req->system) { // only when present, so hashes of requests without one stay as recorded
        hash = fnv_string(hash, req->system);
    }
    hash = fnv_string(hash, req->state);
    hash = fnv_string(hash, req->question);
    for (int i = 0; i < req->num_options; i++) {
        hash = fnv_string(hash, req->options[i]);
    }
    snprintf(out, AI_HASH_LENGTH, "%016llx", (unsigned long long) hash);
}
