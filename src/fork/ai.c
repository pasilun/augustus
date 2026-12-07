#include "fork/ai.h"

#include "ai/decisions.h"
#include "ai/http.h"
#include "ai/llm.h"
#include "ai/log.h"
#include "ai/provider.h"
#include "ai/worker.h"
#include "cJSON/cJSON.h"
#include "core/dir.h"
#include "core/log.h"
#include "core/time.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_PENDING 64
#define KEY_LENGTH 256

typedef struct {
    unsigned int ticket;
    unsigned int session;
    fork_ai_callback callback;
    ai_request req;
} pending_request;

static struct {
    int initialized;
    int curl_ready;
    ai_roles roles;
    ai_worker *worker;
    ai_log *log;
    ai_provider *providers[AI_MAX_ROLES];
    unsigned int session;
    pending_request pending[MAX_PENDING];
    char anthropic_key[KEY_LENGTH];
    char openrouter_key[KEY_LENGTH];
} data;

static void read_keys(void)
{
    const char *env = getenv("ANTHROPIC_API_KEY");
    snprintf(data.anthropic_key, KEY_LENGTH, "%s", env ? env : "");
    env = getenv("OPENROUTER_API_KEY");
    snprintf(data.openrouter_key, KEY_LENGTH, "%s", env ? env : "");

    const char *path = dir_get_file_at_location("keys.json", PATH_LOCATION_CONFIG);
    FILE *fp = path ? fopen(path, "rb") : 0;
    if (!fp) {
        return;
    }
    char json[2048];
    size_t length = fread(json, 1, sizeof(json) - 1, fp);
    fclose(fp);
    json[length] = 0;
    cJSON *root = cJSON_Parse(json);
    const cJSON *anthropic = cJSON_GetObjectItemCaseSensitive(root, "anthropic");
    const cJSON *openrouter = cJSON_GetObjectItemCaseSensitive(root, "openrouter");
    if (!data.anthropic_key[0] && cJSON_IsString(anthropic)) {
        snprintf(data.anthropic_key, KEY_LENGTH, "%s", anthropic->valuestring);
    }
    if (!data.openrouter_key[0] && cJSON_IsString(openrouter)) {
        snprintf(data.openrouter_key, KEY_LENGTH, "%s", openrouter->valuestring);
    }
    if (!root) {
        log_error("keys.json is not valid JSON", 0, 0);
    }
    cJSON_Delete(root);
}

/** claude-opus-5-5 -> anthropic/claude-opus-5.5 */
static void to_openrouter_model(char *model, size_t size)
{
    if (!model[0] || strchr(model, '/')) {
        return;
    }
    char renamed[AI_MODEL_LENGTH];
    snprintf(renamed, sizeof(renamed), "anthropic/%s", model);
    size_t length = strlen(renamed);
    if (length >= 4 && renamed[length - 2] == '-' && renamed[length - 1] >= '0' && renamed[length - 1] <= '9' &&
        renamed[length - 3] >= '0' && renamed[length - 3] <= '9') {
        renamed[length - 2] = '.';
    }
    snprintf(model, size, "%s", renamed);
}

static ai_provider *create_provider(ai_role *role)
{
    const char *forced = getenv("FORK_AI_PROVIDER");
    if ((forced && strcmp(forced, "mock") == 0) || strcmp(role->provider, "mock") == 0) {
        return ai_provider_mock_create(AI_MOCK_HASHED_OPTION);
    }
    if (forced && strcmp(forced, "answers") == 0) { // the session writes each answer (FORK_AI_ANSWERS=<dir>)
        return ai_provider_answers_create(getenv("FORK_AI_ANSWERS"));
    }
    if (!data.curl_ready) {
        return 0;
    }
    if (strcmp(role->provider, "anthropic") == 0 && !data.anthropic_key[0] && data.openrouter_key[0]) {
        snprintf(role->provider, sizeof(role->provider), "openrouter");
        to_openrouter_model(role->model, sizeof(role->model));
        to_openrouter_model(role->cheap_model, sizeof(role->cheap_model));
        log_info("AI: no Anthropic key, using OpenRouter for role", role->name, 0);
    }
    if (strcmp(role->provider, "jev") == 0) {
        return ai_provider_decisions_create(role, data.openrouter_key, 0, ai_http_curl_post);
    }
    const char *key = strcmp(role->provider, "anthropic") == 0 ? data.anthropic_key : data.openrouter_key;
    return ai_provider_llm_create(role, key, 0, ai_http_curl_post);
}

void fork_ai_init(void)
{
    if (data.initialized) {
        return;
    }
    data.initialized = 1;
    ai_roles_defaults(&data.roles);
    const char *disabled = getenv("FORK_AI");
    if (disabled && strcmp(disabled, "0") == 0) {
        log_info("AI: turned off by FORK_AI=0", 0, 0);
        data.roles.num_roles = 0;
        return;
    }
    char error[128] = "";
    const char *roles_path = dir_get_file_at_location("roles.json", PATH_LOCATION_CONFIG);
    if (roles_path && !ai_roles_load_file(&data.roles, roles_path, error, sizeof(error))) {
        log_error("AI: ignoring roles.json:", error, 0);
        ai_roles_defaults(&data.roles);
    }
    ai_budget_init(data.roles.budget_per_hour);
    read_keys();
    data.curl_ready = ai_http_curl_init();

    data.log = ai_log_open(dir_append_location("ai_requests.jsonl", PATH_LOCATION_SAVEGAME));
    data.worker = ai_worker_create(data.log);
    if (!data.worker) {
        log_error("AI: unable to start the worker thread", 0, 0);
        return;
    }
    for (int i = 0; i < data.roles.num_roles; i++) {
        ai_role *role = &data.roles.roles[i];
        // Experiments only (FORK_SIMULATE): another model or reasoning effort for the governor's role
        const char *sim_model = getenv("FORK_SIMULATE") ? getenv("FORK_SIM_MODEL") : 0;
        const char *sim_reasoning = getenv("FORK_SIMULATE") ? getenv("FORK_SIM_REASONING") : 0;
        if (strcmp(role->name, "governor_plan") == 0) {
            if (sim_model && *sim_model) {
                snprintf(role->model, sizeof(role->model), "%s", sim_model);
                role->cheap_model[0] = 0;
            }
            if (sim_reasoning && *sim_reasoning) {
                snprintf(role->reasoning, sizeof(role->reasoning), "%s", sim_reasoning);
            }
        }
        // A governance experiment pays for the governor only: Caesar's letters and the rest stay off
        if (getenv("FORK_SIMULATE") && getenv("FORK_SIM_GOVERNANCE") && strcmp(role->name, "governor_plan") != 0) {
            data.providers[i] = 0;
            continue;
        }
        data.providers[i] = create_provider(role);
        if (data.providers[i]) {
            ai_worker_set_provider(data.worker, role->name, data.providers[i]);
            char description[160];
            snprintf(description, sizeof(description), "%s via %s, model %s", role->name,
                data.providers[i]->name, strcmp(data.providers[i]->name, "mock") ? role->model : "-");
            log_info("AI: role ready:", description, 0);
        } else {
            log_info("AI: no provider or key for role, it stays silent", role->name, 0);
        }
    }
}

void fork_ai_shutdown(void)
{
    if (!data.initialized) {
        return;
    }
    ai_worker_destroy(data.worker);
    data.worker = 0;
    for (int i = 0; i < AI_MAX_ROLES; i++) {
        ai_provider_destroy(data.providers[i]);
        data.providers[i] = 0;
    }
    for (int i = 0; i < MAX_PENDING; i++) {
        if (data.pending[i].ticket) {
            ai_request_free(&data.pending[i].req);
            data.pending[i].ticket = 0;
        }
    }
    ai_log_close(data.log);
    data.log = 0;
    if (data.curl_ready) {
        ai_http_curl_shutdown();
        data.curl_ready = 0;
    }
    data.initialized = 0;
}

void fork_ai_new_session(void)
{
    data.session++;
}

static int role_index(const char *role)
{
    for (int i = 0; i < data.roles.num_roles; i++) {
        if (strcmp(data.roles.roles[i].name, role) == 0) {
            return i;
        }
    }
    return -1;
}

int fork_ai_role_enabled(const char *role)
{
    int index = role_index(role);
    return data.worker && index >= 0 && data.providers[index];
}

const ai_role *fork_ai_role(const char *role)
{
    int index = role_index(role);
    return index >= 0 ? &data.roles.roles[index] : 0;
}

ai_budget_level fork_ai_budget_level(void)
{
    return ai_budget_level_at(time_get_millis());
}

int fork_ai_submit(const ai_request *req, fork_ai_callback callback)
{
    if (!fork_ai_role_enabled(req->role)) {
        return 0;
    }
    ai_budget_level level = fork_ai_budget_level();
    if (level == AI_BUDGET_EXHAUSTED) {
        log_info("AI: hourly budget used up, skipping request for", req->role, 0);
        return 0;
    }
    pending_request *slot = 0;
    for (int i = 0; i < MAX_PENDING && !slot; i++) {
        if (!data.pending[i].ticket) {
            slot = &data.pending[i];
        }
    }
    if (!slot || !ai_request_copy(&slot->req, req)) {
        return 0;
    }
    slot->req.use_cheap_model = level >= AI_BUDGET_CHEAP;
    slot->ticket = ai_worker_submit(data.worker, &slot->req);
    if (!slot->ticket) {
        ai_request_free(&slot->req);
        return 0;
    }
    slot->session = data.session;
    slot->callback = callback;
    return 1;
}

int fork_ai_pending(void)
{
    int count = 0;
    for (int i = 0; i < MAX_PENDING; i++) {
        count += data.pending[i].ticket != 0;
    }
    return count;
}

static void deliver(pending_request *p, ai_response *resp)
{
    if (!resp->ok) {
        log_error("AI: request failed:", resp->error, 0);
    }
    // Failures go to the callback too, so callers can retry or tell the player
    if (p->session == data.session && p->callback) {
        p->callback(&p->req, resp);
    }
    ai_request_free(&p->req);
    p->ticket = 0;
}

void fork_ai_poll(void)
{
    if (!data.worker) {
        return;
    }
    unsigned int ticket;
    ai_response resp;
    while (ai_worker_poll(data.worker, &ticket, &resp)) {
        ai_budget_record(time_get_millis(), resp.cost_usd);
        for (int i = 0; i < MAX_PENDING; i++) {
            if (data.pending[i].ticket == ticket) {
                deliver(&data.pending[i], &resp);
                break;
            }
        }
        ai_response_free(&resp);
    }
}

int fork_ai_flush(int timeout_ms)
{
    if (!data.worker) {
        return 1;
    }
    int idle = ai_worker_wait_idle(data.worker, timeout_ms);
    fork_ai_poll();
    return idle;
}
