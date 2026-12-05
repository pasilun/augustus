#include "ai/roles.h"

#include "cJSON/cJSON.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void copy_field(char *dest, size_t size, const char *src)
{
    strncpy(dest, src, size - 1);
    dest[size - 1] = 0;
}

void ai_roles_defaults(ai_roles *roles)
{
    memset(roles, 0, sizeof(ai_roles));
    roles->budget_per_hour = 5.0;
    ai_role *emperor = &roles->roles[roles->num_roles++];
    copy_field(emperor->name, sizeof(emperor->name), "emperor");
    copy_field(emperor->provider, sizeof(emperor->provider), "anthropic");
    copy_field(emperor->model, sizeof(emperor->model), "claude-opus-5-5");
    copy_field(emperor->cheap_model, sizeof(emperor->cheap_model), "claude-sonnet-5-5");
    // A cap, not a cost: Opus reasons before longer answers, and reasoning counts as output
    emperor->max_tokens = 1500;
    emperor->interval_months = 3;
    // Placeholder prices; edit roles.json to match the provider's price list
    emperor->price.input = 5.0;
    emperor->price.output = 25.0;
    emperor->price.cache_read = 0.5;
    emperor->price.cache_write = 10.0;

    // Notable citizens: one Jev decision per citizen per month, about $0.00002 each
    ai_role *citizen = &roles->roles[roles->num_roles++];
    copy_field(citizen->name, sizeof(citizen->name), "citizen");
    copy_field(citizen->provider, sizeof(citizen->provider), "jev");
    copy_field(citizen->model, sizeof(citizen->model), "typesafe/jev-1.14");
    citizen->interval_months = 1;
    // Jev decision rule (4 December): at 0.5 or more its pick stands; below, the citizen does nothing
    citizen->min_confidence = 0.5f;
    citizen->price.input = 0.1;

    // Holding governors: a quarterly plan from a legal menu, about $0.00015 each (Haiku 5.5 on OpenRouter:
    // $0.10 in, $0.50 out per million tokens, 5 December)
    ai_role *plan = &roles->roles[roles->num_roles++];
    copy_field(plan->name, sizeof(plan->name), "governor_plan");
    copy_field(plan->provider, sizeof(plan->provider), "anthropic");
    copy_field(plan->model, sizeof(plan->model), "claude-haiku-5-5");
    copy_field(plan->reasoning, sizeof(plan->reasoning), "none");
    plan->max_tokens = 300;
    plan->interval_months = 3;
    plan->price.input = 0.1;
    plan->price.output = 0.5;
}

static ai_role *find_or_add(ai_roles *roles, const char *name)
{
    for (int i = 0; i < roles->num_roles; i++) {
        if (strcmp(roles->roles[i].name, name) == 0) {
            return &roles->roles[i];
        }
    }
    if (roles->num_roles >= AI_MAX_ROLES) {
        return 0;
    }
    ai_role *role = &roles->roles[roles->num_roles++];
    memset(role, 0, sizeof(ai_role));
    copy_field(role->name, sizeof(role->name), name);
    copy_field(role->provider, sizeof(role->provider), "mock");
    role->interval_months = 1;
    return role;
}

static void read_string(const cJSON *object, const char *key, char *dest, size_t size)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, key);
    if (cJSON_IsString(item) && item->valuestring) {
        copy_field(dest, size, item->valuestring);
    }
}

static void read_number(const cJSON *object, const char *key, double *dest)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, key);
    if (cJSON_IsNumber(item)) {
        *dest = item->valuedouble;
    }
}

static void read_int(const cJSON *object, const char *key, int *dest)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, key);
    if (cJSON_IsNumber(item)) {
        *dest = item->valueint;
    }
}

int ai_roles_parse(ai_roles *roles, const char *json, char *error, size_t error_size)
{
    cJSON *root = cJSON_Parse(json);
    if (!cJSON_IsObject(root)) {
        snprintf(error, error_size, "roles.json is not a JSON object");
        cJSON_Delete(root);
        return 0;
    }
    read_number(root, "budget_per_hour", &roles->budget_per_hour);
    const cJSON *list = cJSON_GetObjectItemCaseSensitive(root, "roles");
    const cJSON *entry;
    cJSON_ArrayForEach(entry, list) {
        if (!cJSON_IsObject(entry) || !entry->string) {
            continue;
        }
        ai_role *role = find_or_add(roles, entry->string);
        if (!role) {
            snprintf(error, error_size, "too many roles (at most %d)", AI_MAX_ROLES);
            cJSON_Delete(root);
            return 0;
        }
        read_string(entry, "provider", role->provider, sizeof(role->provider));
        read_string(entry, "model", role->model, sizeof(role->model));
        read_string(entry, "cheap_model", role->cheap_model, sizeof(role->cheap_model));
        read_int(entry, "max_tokens", &role->max_tokens);
        read_string(entry, "reasoning", role->reasoning, sizeof(role->reasoning));
        read_int(entry, "interval_months", &role->interval_months);
        double min_confidence = role->min_confidence;
        read_number(entry, "min_confidence", &min_confidence);
        role->min_confidence = (float) (min_confidence < 0.0 ? 0.0 : min_confidence > 1.0 ? 1.0 : min_confidence);
        const cJSON *price = cJSON_GetObjectItemCaseSensitive(entry, "price");
        if (cJSON_IsObject(price)) {
            read_number(price, "input", &role->price.input);
            read_number(price, "output", &role->price.output);
            read_number(price, "cache_read", &role->price.cache_read);
            read_number(price, "cache_write", &role->price.cache_write);
        }
    }
    cJSON_Delete(root);
    return 1;
}

int ai_roles_load_file(ai_roles *roles, const char *path, char *error, size_t error_size)
{
    FILE *fp = fopen(path, "rb");
    if (!fp) {
        return 1;
    }
    fseek(fp, 0, SEEK_END);
    long size = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    char *json = size >= 0 ? malloc((size_t) size + 1) : 0;
    int ok = json && fread(json, 1, (size_t) size, fp) == (size_t) size;
    fclose(fp);
    if (!ok) {
        snprintf(error, error_size, "unable to read %s", path);
        free(json);
        return 0;
    }
    json[size] = 0;
    ok = ai_roles_parse(roles, json, error, error_size);
    free(json);
    return ok;
}

const ai_role *ai_roles_find(const ai_roles *roles, const char *name)
{
    for (int i = 0; i < roles->num_roles; i++) {
        if (strcmp(roles->roles[i].name, name) == 0) {
            return &roles->roles[i];
        }
    }
    return 0;
}

double ai_price_cost(const ai_price *price, int input_tokens, int output_tokens,
    int cache_read_tokens, int cache_write_tokens)
{
    return (input_tokens * price->input + output_tokens * price->output +
        cache_read_tokens * price->cache_read + cache_write_tokens * price->cache_write) / 1e6;
}
