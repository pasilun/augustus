#include "ai/log.h"

#include "cJSON/cJSON.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct ai_log {
    FILE *fp;
};

ai_log *ai_log_open(const char *path)
{
    FILE *fp = fopen(path, "ab");
    if (!fp) {
        return 0;
    }
    ai_log *log = calloc(1, sizeof(ai_log));
    if (!log) {
        fclose(fp);
        return 0;
    }
    log->fp = fp;
    return log;
}

char *ai_log_entry_to_json(const ai_request *req, const ai_response *resp, const char *provider_name)
{
    char hash[AI_HASH_LENGTH];
    ai_request_hash(req, hash);

    cJSON *root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "hash", hash);
    cJSON_AddStringToObject(root, "provider", provider_name ? provider_name : "");
    cJSON_AddStringToObject(root, "kind", req->kind == AI_REQUEST_DECIDE ? "decide" : "generate");
    cJSON_AddStringToObject(root, "role", req->role);
    if (req->system) {
        cJSON_AddStringToObject(root, "system", req->system);
    }
    cJSON_AddStringToObject(root, "state", req->state ? req->state : "");
    cJSON_AddStringToObject(root, "question", req->question ? req->question : "");
    cJSON *options = cJSON_AddArrayToObject(root, "options");
    for (int i = 0; i < req->num_options; i++) {
        cJSON_AddItemToArray(options, cJSON_CreateString(req->options[i] ? req->options[i] : ""));
    }

    cJSON *response = cJSON_AddObjectToObject(root, "response");
    cJSON_AddBoolToObject(response, "ok", resp->ok);
    if (req->kind == AI_REQUEST_DECIDE) {
        cJSON_AddNumberToObject(response, "choice", resp->choice);
        cJSON *probabilities = cJSON_AddArrayToObject(response, "probabilities");
        for (int i = 0; i < req->num_options; i++) {
            cJSON_AddItemToArray(probabilities, cJSON_CreateNumber(resp->probabilities[i]));
        }
        if (resp->confidence >= 0.0f) {
            cJSON_AddNumberToObject(response, "confidence", resp->confidence);
        }
    }
    if (resp->text) {
        cJSON_AddStringToObject(response, "text", resp->text);
    }
    cJSON_AddNumberToObject(response, "input_tokens", resp->input_tokens);
    cJSON_AddNumberToObject(response, "output_tokens", resp->output_tokens);
    cJSON_AddNumberToObject(response, "cache_read_tokens", resp->cache_read_tokens);
    cJSON_AddNumberToObject(response, "cost_usd", resp->cost_usd);
    if (!resp->ok) {
        cJSON_AddStringToObject(response, "error", resp->error);
    }

    char *json = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    return json;
}

int ai_log_write(ai_log *log, const ai_request *req, const ai_response *resp, const char *provider_name)
{
    if (!log) {
        return 0;
    }
    char *json = ai_log_entry_to_json(req, resp, provider_name);
    if (!json) {
        return 0;
    }
    int ok = fputs(json, log->fp) >= 0 && fputc('\n', log->fp) != EOF;
    fflush(log->fp);
    cJSON_free(json);
    return ok;
}

void ai_log_close(ai_log *log)
{
    if (log) {
        fclose(log->fp);
        free(log);
    }
}

int ai_log_entry_from_json(const char *line, char hash[AI_HASH_LENGTH], ai_response *resp)
{
    ai_response_init(resp);
    cJSON *root = cJSON_Parse(line);
    if (!root) {
        return 0;
    }
    const cJSON *h = cJSON_GetObjectItemCaseSensitive(root, "hash");
    const cJSON *response = cJSON_GetObjectItemCaseSensitive(root, "response");
    if (!cJSON_IsString(h) || strlen(h->valuestring) != AI_HASH_LENGTH - 1 || !cJSON_IsObject(response)) {
        cJSON_Delete(root);
        return 0;
    }
    memcpy(hash, h->valuestring, AI_HASH_LENGTH);

    resp->ok = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(response, "ok"));
    const cJSON *choice = cJSON_GetObjectItemCaseSensitive(response, "choice");
    if (cJSON_IsNumber(choice)) {
        resp->choice = choice->valueint;
    }
    const cJSON *probabilities = cJSON_GetObjectItemCaseSensitive(response, "probabilities");
    int i = 0;
    const cJSON *p;
    cJSON_ArrayForEach(p, probabilities) {
        if (i >= AI_MAX_OPTIONS) {
            break;
        }
        resp->probabilities[i++] = (float) p->valuedouble;
    }
    // Missing in older logs: stays -1, treated as low confidence, as when the provider gave none
    const cJSON *confidence = cJSON_GetObjectItemCaseSensitive(response, "confidence");
    if (cJSON_IsNumber(confidence) && confidence->valuedouble >= 0.0 && confidence->valuedouble <= 1.0) {
        resp->confidence = (float) confidence->valuedouble;
    }
    const cJSON *text = cJSON_GetObjectItemCaseSensitive(response, "text");
    if (cJSON_IsString(text)) {
        ai_response_set_text(resp, text->valuestring);
    }
    const cJSON *value = cJSON_GetObjectItemCaseSensitive(response, "input_tokens");
    resp->input_tokens = cJSON_IsNumber(value) ? value->valueint : 0;
    value = cJSON_GetObjectItemCaseSensitive(response, "output_tokens");
    resp->output_tokens = cJSON_IsNumber(value) ? value->valueint : 0;
    value = cJSON_GetObjectItemCaseSensitive(response, "cost_usd");
    resp->cost_usd = cJSON_IsNumber(value) ? value->valuedouble : 0;
    const cJSON *error = cJSON_GetObjectItemCaseSensitive(response, "error");
    if (cJSON_IsString(error)) {
        strncpy(resp->error, error->valuestring, AI_ERROR_LENGTH - 1);
    }
    cJSON_Delete(root);
    return 1;
}
