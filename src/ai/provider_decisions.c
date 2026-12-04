#include "ai/decisions.h"

#include "cJSON/cJSON.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TIMEOUT_SECONDS 30
#define KEY_HEADER_LENGTH 300
#define QUESTION_KEY "d"

typedef struct {
    ai_role role;
    char url[256];
    char key_header[KEY_HEADER_LENGTH];
    ai_http_post_fn post;
} decisions_data;

static char *state_text(const ai_request *req)
{
    const char *system = req->system ? req->system : "";
    const char *state = req->state ? req->state : "";
    size_t size = strlen(system) + strlen(state) + 4;
    char *text = malloc(size);
    if (text) {
        snprintf(text, size, "%s%s%s", system, *system && *state ? "\n\n" : "", state);
    }
    return text;
}

char *ai_decisions_build_body(const ai_request *req, const char *model)
{
    if (req->kind != AI_REQUEST_DECIDE || req->num_options < 1) {
        return 0;
    }
    char *state = state_text(req);
    if (!state) {
        return 0;
    }
    cJSON *root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "model", model);
    cJSON_AddStringToObject(root, "state", state);
    cJSON *questions = cJSON_AddObjectToObject(root, "questions");
    cJSON *question = cJSON_AddObjectToObject(questions, QUESTION_KEY);
    cJSON_AddStringToObject(question, "type", "choice");
    cJSON_AddStringToObject(question, "instructions", req->question ? req->question : "Choose one.");
    cJSON *criteria = cJSON_AddObjectToObject(question, "criteria");
    for (int i = 0; i < req->num_options; i++) {
        char key[16];
        snprintf(key, sizeof(key), "o%d", i + 1);
        cJSON_AddStringToObject(criteria, key, req->options[i] ? req->options[i] : "");
    }
    char *body = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    free(state);
    return body;
}

/** "o3" -> 2, or -1 if it is not one of the options */
static int option_index(const char *key, int num_options)
{
    if (!key || key[0] != 'o' || !key[1]) {
        return -1;
    }
    char *end;
    long n = strtol(key + 1, &end, 10);
    if (*end || n < 1 || n > num_options) {
        return -1;
    }
    return (int) n - 1;
}

int ai_decisions_parse_response(const ai_request *req, const char *json, const ai_price *price,
    ai_response *resp)
{
    ai_response_init(resp);
    cJSON *root = cJSON_Parse(json);
    if (!root) {
        ai_response_set_error(resp, "response is not JSON");
        return 0;
    }
    const cJSON *error = cJSON_GetObjectItemCaseSensitive(root, "error");
    if (error) {
        const cJSON *message = cJSON_GetObjectItemCaseSensitive(error, "message");
        ai_response_set_error(resp, cJSON_IsString(message) ? message->valuestring : "API error");
        cJSON_Delete(root);
        return 0;
    }
    const cJSON *usage = cJSON_GetObjectItemCaseSensitive(root, "usage");
    const cJSON *input = cJSON_GetObjectItemCaseSensitive(usage, "input_tokens");
    const cJSON *output = cJSON_GetObjectItemCaseSensitive(usage, "output_tokens");
    const cJSON *cost = cJSON_GetObjectItemCaseSensitive(usage, "cost");
    resp->input_tokens = cJSON_IsNumber(input) ? input->valueint : 0;
    resp->output_tokens = cJSON_IsNumber(output) ? output->valueint : 0;
    if (cJSON_IsNumber(cost)) {
        resp->cost_usd = cost->valuedouble;
    } else if (price) {
        resp->cost_usd = ai_price_cost(price, resp->input_tokens, resp->output_tokens, 0, 0);
    }
    const cJSON *answer = cJSON_GetObjectItemCaseSensitive(
        cJSON_GetObjectItemCaseSensitive(root, "answers"), QUESTION_KEY);
    const cJSON *type = cJSON_GetObjectItemCaseSensitive(answer, "type");
    const cJSON *choice = cJSON_GetObjectItemCaseSensitive(answer, "choice");
    int ok = 0;
    if (!answer) {
        ai_response_set_error(resp, "no answer");
    } else if (cJSON_IsString(type) && strcmp(type->valuestring, "refusal") == 0) {
        ai_response_set_error(resp, "the model refused");
    } else if (!cJSON_IsString(type) || strcmp(type->valuestring, "choice") != 0 || !cJSON_IsString(choice)) {
        ai_response_set_error(resp, "answer is not a choice");
    } else {
        int index = option_index(choice->valuestring, req->num_options);
        if (index < 0) {
            ai_response_set_error(resp, "answer is not one of the options");
        } else {
            resp->choice = index;
            const cJSON *p;
            int any = 0;
            cJSON_ArrayForEach(p, cJSON_GetObjectItemCaseSensitive(answer, "probabilities")) {
                int i = option_index(p->string, req->num_options);
                if (i >= 0 && cJSON_IsNumber(p)) {
                    resp->probabilities[i] = (float) p->valuedouble;
                    any = 1;
                }
            }
            if (!any) {
                resp->probabilities[index] = 1.0f;
            }
            // Jev's own confidence predicts its mistakes; missing or out of range stays -1 (low)
            const cJSON *confidence = cJSON_GetObjectItemCaseSensitive(answer, "confidence");
            if (cJSON_IsNumber(confidence) && confidence->valuedouble >= 0.0 && confidence->valuedouble <= 1.0) {
                resp->confidence = (float) confidence->valuedouble;
            }
            resp->ok = 1;
            ok = 1;
        }
    }
    cJSON_Delete(root);
    return ok;
}

static int execute(ai_provider *provider, const ai_request *req, ai_response *resp)
{
    decisions_data *data = provider->data;
    ai_response_init(resp);
    if (req->kind != AI_REQUEST_DECIDE) {
        ai_response_set_error(resp, "the decisions provider only decides");
        return 0;
    }
    const char *model = req->use_cheap_model && data->role.cheap_model[0] ?
        data->role.cheap_model : data->role.model;
    char *body = ai_decisions_build_body(req, model);
    if (!body) {
        ai_response_set_error(resp, "unable to build the request");
        return 0;
    }
    const char *headers[] = {
        "Content-Type: application/json", "X-Title: Caesar III empire fork", data->key_header, 0
    };
    ai_http_response http;
    int sent = data->post(data->url, headers, body, TIMEOUT_SECONDS, &http);
    free(body);
    if (!sent) {
        ai_response_set_error(resp, http.error[0] ? http.error : "network error");
        ai_http_response_free(&http);
        return 0;
    }
    int ok = 0;
    if (!http.body) {
        ai_response_set_error(resp, "empty response");
    } else {
        ok = ai_decisions_parse_response(req, http.body, &data->role.price, resp);
    }
    if (!ok && http.status >= 400) {
        char error[AI_ERROR_LENGTH + 32];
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

ai_provider *ai_provider_decisions_create(const ai_role *role, const char *api_key, const char *url,
    ai_http_post_fn post)
{
    if (!api_key || !*api_key || !post) {
        return 0;
    }
    ai_provider *provider = calloc(1, sizeof(ai_provider));
    decisions_data *data = calloc(1, sizeof(decisions_data));
    if (!provider || !data) {
        free(provider);
        free(data);
        return 0;
    }
    data->role = *role;
    data->post = post;
    snprintf(data->url, sizeof(data->url), "%s", url ? url : AI_DECISIONS_URL);
    snprintf(data->key_header, KEY_HEADER_LENGTH, "Authorization: Bearer %s", api_key);
    provider->name = "jev";
    provider->execute = execute;
    provider->destroy = destroy;
    provider->data = data;
    return provider;
}
