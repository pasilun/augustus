#include "ai/llm.h"

#include "cJSON/cJSON.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DEFAULT_MAX_TOKENS 600
#define TIMEOUT_SECONDS 90
#define KEY_HEADER_LENGTH 300

typedef enum {
    WIRE_ANTHROPIC,
    WIRE_OPENROUTER
} wire_format;

typedef struct {
    wire_format wire;
    ai_role role;
    char url[256];
    char key_header[KEY_HEADER_LENGTH];
    ai_http_post_fn post;
} llm_data;

char *ai_llm_user_text(const ai_request *req)
{
    size_t size = 64;
    size += req->state ? strlen(req->state) : 0;
    size += req->question ? strlen(req->question) : 0;
    for (int i = 0; i < req->num_options; i++) {
        size += (req->options[i] ? strlen(req->options[i]) : 0) + 16;
    }
    char *text = malloc(size);
    if (!text) {
        return 0;
    }
    int n = snprintf(text, size, "%s\n\n%s", req->state ? req->state : "", req->question ? req->question : "");
    if (req->kind == AI_REQUEST_DECIDE) {
        n += snprintf(text + n, size - n, "\n\nOptions:");
        for (int i = 0; i < req->num_options; i++) {
            n += snprintf(text + n, size - n, "\n%d. %s", i + 1, req->options[i] ? req->options[i] : "");
        }
        snprintf(text + n, size - n, "\n\nAnswer with the option number only.");
    }
    return text;
}

int ai_llm_parse_choice(const char *text, int num_options, ai_response *resp)
{
    for (const char *p = text; p && *p; p++) {
        if (isdigit((unsigned char) *p)) {
            int option = atoi(p);
            if (option >= 1 && option <= num_options) {
                resp->choice = option - 1;
                resp->probabilities[option - 1] = 1.0f;
                return 1;
            }
            return 0;
        }
    }
    return 0;
}

static int resolve_max_tokens(const ai_request *req, int role_default)
{
    if (req->max_tokens > 0) {
        return req->max_tokens;
    }
    return role_default > 0 ? role_default : DEFAULT_MAX_TOKENS;
}

static cJSON *cached_text_part(const char *text)
{
    cJSON *part = cJSON_CreateObject();
    cJSON_AddStringToObject(part, "type", "text");
    cJSON_AddStringToObject(part, "text", text);
    cJSON *cache = cJSON_AddObjectToObject(part, "cache_control");
    cJSON_AddStringToObject(cache, "type", "ephemeral");
    cJSON_AddStringToObject(cache, "ttl", "1h");
    return part;
}

// The user message: one string, or, when the state grows within a turn (the look loop), the state as a cached
// part and the question after it, so the next request of the turn reads the state from the cache.
static void add_user_content(cJSON *message, const ai_request *req, const char *user)
{
    size_t state_len = req->state ? strlen(req->state) : 0;
    if (!req->cache_state || state_len < 1024 || req->kind != AI_REQUEST_GENERATE) {
        cJSON_AddStringToObject(message, "content", user);
        return;
    }
    cJSON *content = cJSON_AddArrayToObject(message, "content");
    cJSON_AddItemToArray(content, cached_text_part(req->state));
    cJSON *part = cJSON_CreateObject();
    cJSON_AddStringToObject(part, "type", "text");
    cJSON_AddStringToObject(part, "text", req->question ? req->question : "");
    cJSON_AddItemToArray(content, part);
}

char *ai_anthropic_build_body(const ai_request *req, const char *model, int max_tokens)
{
    char *user = ai_llm_user_text(req);
    if (!user) {
        return 0;
    }
    cJSON *root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "model", model);
    cJSON_AddNumberToObject(root, "max_tokens", max_tokens);
    if (req->system && *req->system) {
        cJSON *system = cJSON_AddArrayToObject(root, "system");
        cJSON_AddItemToArray(system, cached_text_part(req->system));
    }
    cJSON *messages = cJSON_AddArrayToObject(root, "messages");
    cJSON *message = cJSON_CreateObject();
    cJSON_AddStringToObject(message, "role", "user");
    add_user_content(message, req, user);
    cJSON_AddItemToArray(messages, message);
    char *body = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    free(user);
    return body;
}

static int number_field(const cJSON *object, const char *key)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, key);
    return cJSON_IsNumber(item) ? item->valueint : 0;
}

static int finish_text(const ai_request *req, const char *text, ai_response *resp)
{
    if (!text) {
        ai_response_set_error(resp, "response has no text");
        return 0;
    }
    if (req->kind == AI_REQUEST_DECIDE) {
        if (!ai_llm_parse_choice(text, req->num_options, resp)) {
            ai_response_set_error(resp, "response is not a valid option number");
            return 0;
        }
    } else {
        ai_response_set_text(resp, text);
    }
    resp->ok = 1;
    return 1;
}

static int set_api_error(const cJSON *root, ai_response *resp)
{
    const cJSON *error = cJSON_GetObjectItemCaseSensitive(root, "error");
    if (!error) {
        return 0;
    }
    const cJSON *message = cJSON_GetObjectItemCaseSensitive(error, "message");
    ai_response_set_error(resp, cJSON_IsString(message) ? message->valuestring : "API error");
    return 1;
}

int ai_anthropic_parse_response(const ai_request *req, const char *json, const ai_price *price, ai_response *resp)
{
    ai_response_init(resp);
    cJSON *root = cJSON_Parse(json);
    if (!root) {
        ai_response_set_error(resp, "response is not JSON");
        return 0;
    }
    if (set_api_error(root, resp)) {
        cJSON_Delete(root);
        return 0;
    }
    const cJSON *usage = cJSON_GetObjectItemCaseSensitive(root, "usage");
    int input = number_field(usage, "input_tokens");
    int cache_read = number_field(usage, "cache_read_input_tokens");
    int cache_write = number_field(usage, "cache_creation_input_tokens");
    resp->input_tokens = input + cache_read + cache_write;
    resp->output_tokens = number_field(usage, "output_tokens");
    resp->cache_read_tokens = cache_read;
    if (price) {
        resp->cost_usd = ai_price_cost(price, input, resp->output_tokens, cache_read, cache_write);
    }
    const char *text = 0;
    const cJSON *part;
    cJSON_ArrayForEach(part, cJSON_GetObjectItemCaseSensitive(root, "content")) {
        const cJSON *type = cJSON_GetObjectItemCaseSensitive(part, "type");
        const cJSON *value = cJSON_GetObjectItemCaseSensitive(part, "text");
        if (cJSON_IsString(type) && strcmp(type->valuestring, "text") == 0 && cJSON_IsString(value)) {
            text = value->valuestring;
            break;
        }
    }
    int ok = finish_text(req, text, resp);
    cJSON_Delete(root);
    return ok;
}

char *ai_openrouter_build_body(const ai_request *req, const char *model, int max_tokens, const char *reasoning)
{
    char *user = ai_llm_user_text(req);
    if (!user) {
        return 0;
    }
    cJSON *root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "model", model);
    cJSON_AddNumberToObject(root, "max_tokens", max_tokens);
    if (reasoning && *reasoning) {
        cJSON *effort = cJSON_AddObjectToObject(root, "reasoning");
        cJSON_AddStringToObject(effort, "effort", reasoning);
    }
    cJSON *usage = cJSON_AddObjectToObject(root, "usage");
    cJSON_AddBoolToObject(usage, "include", 1);
    cJSON *messages = cJSON_AddArrayToObject(root, "messages");
    if (req->system && *req->system) {
        cJSON *system = cJSON_CreateObject();
        cJSON_AddStringToObject(system, "role", "system");
        cJSON *content = cJSON_AddArrayToObject(system, "content");
        cJSON_AddItemToArray(content, cached_text_part(req->system));
        cJSON_AddItemToArray(messages, system);
    }
    cJSON *message = cJSON_CreateObject();
    cJSON_AddStringToObject(message, "role", "user");
    add_user_content(message, req, user);
    cJSON_AddItemToArray(messages, message);
    char *body = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    free(user);
    return body;
}

int ai_openrouter_parse_response(const ai_request *req, const char *json, const ai_price *price, ai_response *resp)
{
    ai_response_init(resp);
    cJSON *root = cJSON_Parse(json);
    if (!root) {
        ai_response_set_error(resp, "response is not JSON");
        return 0;
    }
    if (set_api_error(root, resp)) {
        cJSON_Delete(root);
        return 0;
    }
    const cJSON *usage = cJSON_GetObjectItemCaseSensitive(root, "usage");
    resp->input_tokens = number_field(usage, "prompt_tokens");
    resp->output_tokens = number_field(usage, "completion_tokens");
    resp->cache_read_tokens = number_field(cJSON_GetObjectItemCaseSensitive(usage, "prompt_tokens_details"),
        "cached_tokens");
    const cJSON *cost = cJSON_GetObjectItemCaseSensitive(usage, "cost");
    if (cJSON_IsNumber(cost)) {
        resp->cost_usd = cost->valuedouble;
    } else if (price) {
        resp->cost_usd = ai_price_cost(price, resp->input_tokens - resp->cache_read_tokens,
            resp->output_tokens, resp->cache_read_tokens, 0);
    }
    const char *text = 0;
    const cJSON *choice = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(root, "choices"), 0);
    const cJSON *content = cJSON_GetObjectItemCaseSensitive(
        cJSON_GetObjectItemCaseSensitive(choice, "message"), "content");
    if (cJSON_IsString(content)) {
        text = content->valuestring;
    }
    int ok = finish_text(req, text, resp);
    cJSON_Delete(root);
    return ok;
}

static int execute(ai_provider *provider, const ai_request *req, ai_response *resp)
{
    llm_data *data = provider->data;
    const char *model = req->use_cheap_model && data->role.cheap_model[0] ?
        data->role.cheap_model : data->role.model;
    int max_tokens = resolve_max_tokens(req, data->role.max_tokens);
    char *body = data->wire == WIRE_ANTHROPIC ?
        ai_anthropic_build_body(req, model, max_tokens) : ai_openrouter_build_body(req, model, max_tokens, data->role.reasoning);
    ai_response_init(resp);
    if (!body) {
        ai_response_set_error(resp, "out of memory building request");
        return 0;
    }
    const char *anthropic_headers[] = {
        "Content-Type: application/json", "anthropic-version: 2023-06-01", data->key_header, 0
    };
    const char *openrouter_headers[] = {
        "Content-Type: application/json", "X-Title: Caesar III empire fork", data->key_header, 0
    };
    ai_http_response http;
    int sent = data->post(data->url, data->wire == WIRE_ANTHROPIC ? anthropic_headers : openrouter_headers,
        body, TIMEOUT_SECONDS, &http);
    free(body);
    if (!sent) {
        ai_response_set_error(resp, http.error[0] ? http.error : "network error");
        ai_http_response_free(&http);
        return 0;
    }
    int ok;
    if (!http.body) {
        ai_response_set_error(resp, "empty response");
        ok = 0;
    } else if (data->wire == WIRE_ANTHROPIC) {
        ok = ai_anthropic_parse_response(req, http.body, &data->role.price, resp);
    } else {
        ok = ai_openrouter_parse_response(req, http.body, &data->role.price, resp);
    }
    if (!ok && http.status >= 400) {
        char error[AI_ERROR_LENGTH + 32]; // ai_response_set_error() truncates
        snprintf(error, sizeof(error), "HTTP %ld: %s", http.status, resp->error);
        ai_response_set_error(resp, error);
    }
    ai_http_response_free(&http);
    return ok;
}

static void destroy(ai_provider *provider)
{
    free(provider->data);
    free(provider);
}

ai_provider *ai_provider_llm_create(const ai_role *role, const char *api_key, const char *url,
    ai_http_post_fn post)
{
    wire_format wire;
    if (strcmp(role->provider, "anthropic") == 0) {
        wire = WIRE_ANTHROPIC;
    } else if (strcmp(role->provider, "openrouter") == 0) {
        wire = WIRE_OPENROUTER;
    } else {
        return 0;
    }
    if (!api_key || !*api_key || !post) {
        return 0;
    }
    ai_provider *provider = calloc(1, sizeof(ai_provider));
    llm_data *data = calloc(1, sizeof(llm_data));
    if (!provider || !data) {
        free(provider);
        free(data);
        return 0;
    }
    data->wire = wire;
    data->role = *role;
    data->post = post;
    snprintf(data->url, sizeof(data->url), "%s",
        url ? url : wire == WIRE_ANTHROPIC ? AI_ANTHROPIC_URL : AI_OPENROUTER_URL);
    if (wire == WIRE_ANTHROPIC) {
        snprintf(data->key_header, KEY_HEADER_LENGTH, "x-api-key: %s", api_key);
    } else {
        snprintf(data->key_header, KEY_HEADER_LENGTH, "Authorization: Bearer %s", api_key);
    }
    provider->name = wire == WIRE_ANTHROPIC ? "anthropic" : "openrouter";
    provider->execute = execute;
    provider->destroy = destroy;
    provider->data = data;
    return provider;
}
