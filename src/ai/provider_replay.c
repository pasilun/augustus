#include "ai/provider.h"

#include "ai/log.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    char hash[AI_HASH_LENGTH];
    ai_response response;
    int used;
} recorded_entry;

typedef struct {
    recorded_entry *entries;
    int num_entries;
    int capacity;
} replay_data;

static int add_entry(replay_data *data, const char *hash, const ai_response *resp)
{
    if (data->num_entries == data->capacity) {
        int capacity = data->capacity ? data->capacity * 2 : 64;
        recorded_entry *entries = realloc(data->entries, sizeof(recorded_entry) * (size_t) capacity);
        if (!entries) {
            return 0;
        }
        data->entries = entries;
        data->capacity = capacity;
    }
    recorded_entry *e = &data->entries[data->num_entries++];
    memcpy(e->hash, hash, AI_HASH_LENGTH);
    e->response = *resp; // takes ownership of resp->text
    e->used = 0;
    return 1;
}

/** Reads one line of any length; returns 0 at end of file. Caller frees *line. */
static int read_line(FILE *fp, char **line)
{
    size_t capacity = 1024, length = 0;
    char *buf = malloc(capacity);
    if (!buf) {
        return 0;
    }
    int c;
    while ((c = fgetc(fp)) != EOF && c != '\n') {
        if (length + 1 >= capacity) {
            capacity *= 2;
            char *bigger = realloc(buf, capacity);
            if (!bigger) {
                free(buf);
                return 0;
            }
            buf = bigger;
        }
        buf[length++] = (char) c;
    }
    if (c == EOF && length == 0) {
        free(buf);
        return 0;
    }
    buf[length] = 0;
    *line = buf;
    return 1;
}

static int execute(ai_provider *provider, const ai_request *req, ai_response *resp)
{
    replay_data *data = provider->data;
    char hash[AI_HASH_LENGTH];
    ai_request_hash(req, hash);
    ai_response_init(resp);
    for (int i = 0; i < data->num_entries; i++) {
        recorded_entry *e = &data->entries[i];
        if (!e->used && memcmp(e->hash, hash, AI_HASH_LENGTH) == 0) {
            e->used = 1;
            *resp = e->response;
            resp->text = 0;
            if (e->response.text) {
                ai_response_set_text(resp, e->response.text);
            }
            return resp->ok;
        }
    }
    char error[AI_ERROR_LENGTH];
    snprintf(error, sizeof(error), "replay: no recorded response for request %s", hash);
    ai_response_set_error(resp, error);
    return 0;
}

static void destroy(ai_provider *provider)
{
    replay_data *data = provider->data;
    for (int i = 0; i < data->num_entries; i++) {
        ai_response_free(&data->entries[i].response);
    }
    free(data->entries);
    free(data);
    free(provider);
}

int ai_provider_replay_remaining(const ai_provider *provider)
{
    const replay_data *data = provider->data;
    int remaining = 0;
    for (int i = 0; i < data->num_entries; i++) {
        remaining += !data->entries[i].used;
    }
    return remaining;
}

ai_provider *ai_provider_replay_create(const char *log_path)
{
    FILE *fp = fopen(log_path, "rb");
    if (!fp) {
        return 0;
    }
    replay_data *data = calloc(1, sizeof(replay_data));
    ai_provider *provider = calloc(1, sizeof(ai_provider));
    if (!data || !provider) {
        free(data);
        free(provider);
        fclose(fp);
        return 0;
    }
    char *line;
    while (read_line(fp, &line)) {
        char hash[AI_HASH_LENGTH];
        ai_response resp;
        if (line[0] && ai_log_entry_from_json(line, hash, &resp)) {
            if (!add_entry(data, hash, &resp)) {
                ai_response_free(&resp);
            }
        }
        free(line);
    }
    fclose(fp);
    provider->name = "replay";
    provider->execute = execute;
    provider->destroy = destroy;
    provider->data = data;
    return provider;
}

// ---- The answer-from-file mode ----

typedef struct {
    char dir[512];
} answers_data;

static char *read_whole_file(const char *path)
{
    FILE *fp = fopen(path, "rb");
    if (!fp) {
        return 0;
    }
    size_t capacity = 4096, length = 0;
    char *buf = malloc(capacity);
    size_t n;
    while (buf && (n = fread(buf + length, 1, capacity - length - 1, fp)) > 0) {
        length += n;
        if (length + 1 >= capacity) {
            capacity *= 2;
            char *bigger = realloc(buf, capacity);
            if (!bigger) {
                free(buf);
                buf = 0;
            }
            buf = bigger;
        }
    }
    fclose(fp);
    if (buf) {
        buf[length] = 0;
    }
    return buf;
}

static int answers_execute(ai_provider *provider, const ai_request *req, ai_response *resp)
{
    answers_data *data = provider->data;
    char hash[AI_HASH_LENGTH];
    ai_request_hash(req, hash);
    ai_response_init(resp);
    char path[600];
    snprintf(path, sizeof(path), "%s/%s.txt", data->dir, hash);
    char *text = read_whole_file(path);
    if (text) {
        ai_response_set_text(resp, text);
        free(text);
        resp->ok = 1;
        return 1;
    }
    snprintf(path, sizeof(path), "%s/pending.txt", data->dir);
    FILE *fp = fopen(path, "wb");
    if (fp) {
        fprintf(fp, "hash: %s\nanswer file: %s/%s.txt\n=== SYSTEM ===\n%s\n=== STATE ===\n%s\n=== QUESTION ===\n%s\n",
            hash, data->dir, hash, req->system ? req->system : "", req->state ? req->state : "",
            req->question ? req->question : "");
        fclose(fp);
    }
    char error[AI_ERROR_LENGTH];
    snprintf(error, sizeof(error), "answers: pending %s", hash);
    ai_response_set_error(resp, error);
    return 0;
}

static void answers_destroy(ai_provider *provider)
{
    free(provider->data);
    free(provider);
}

ai_provider *ai_provider_answers_create(const char *dir)
{
    if (!dir || !*dir) {
        return 0;
    }
    answers_data *data = calloc(1, sizeof(answers_data));
    ai_provider *provider = calloc(1, sizeof(ai_provider));
    if (!data || !provider) {
        free(data);
        free(provider);
        return 0;
    }
    snprintf(data->dir, sizeof(data->dir), "%s", dir);
    provider->name = "answers";
    provider->execute = answers_execute;
    provider->destroy = answers_destroy;
    provider->data = data;
    return provider;
}
