#include "ai/provider.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int execute(ai_provider *provider, const ai_request *req, ai_response *resp)
{
    ai_mock_mode mode = (ai_mock_mode) (size_t) provider->data;
    ai_response_init(resp);
    if (req->kind == AI_REQUEST_DECIDE) {
        if (req->num_options <= 0) {
            ai_response_set_error(resp, "mock: decide request without options");
            return 0;
        }
        int choice = 0;
        if (mode == AI_MOCK_HASHED_OPTION) {
            char hash[AI_HASH_LENGTH];
            ai_request_hash(req, hash);
            choice = (int) (strtoull(hash + 8, 0, 16) % (unsigned long long) req->num_options);
        }
        for (int i = 0; i < req->num_options; i++) {
            resp->probabilities[i] = i == choice ? 0.9f : 0.1f / (float) (req->num_options > 1 ? req->num_options - 1 : 1);
        }
        resp->choice = choice;
        // Hashed mode gives some low-confidence answers too, so callers' "too unsure" branch is exercised
        resp->confidence = 0.9f;
        if (mode == AI_MOCK_HASHED_OPTION) {
            char hash[AI_HASH_LENGTH], high[9];
            ai_request_hash(req, hash);
            memcpy(high, hash, 8);
            high[8] = 0;
            resp->confidence = strtoul(high, 0, 16) % 3 == 0 ? 0.3f : 0.8f;
        }
    } else {
        char text[256];
        snprintf(text, sizeof(text), "[mock %s] %s", req->role, req->question ? req->question : "");
        ai_response_set_text(resp, text);
    }
    resp->ok = 1;
    return 1;
}

static void destroy(ai_provider *provider)
{
    free(provider);
}

ai_provider *ai_provider_mock_create(ai_mock_mode mode)
{
    ai_provider *provider = calloc(1, sizeof(ai_provider));
    if (!provider) {
        return 0;
    }
    provider->name = "mock";
    provider->execute = execute;
    provider->destroy = destroy;
    provider->data = (void *) (size_t) mode;
    return provider;
}
