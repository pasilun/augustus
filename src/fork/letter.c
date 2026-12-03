#include "fork/letter.h"

#include "cJSON/cJSON.h"
#include "fork/text.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void copy_clean(char *dest, size_t size, const char *src)
{
    snprintf(dest, size, "%s", src);
    fork_text_clean(dest);
}

static void trim(char *text)
{
    size_t start = strspn(text, " \n");
    size_t length = strlen(text + start);
    memmove(text, text + start, length + 1);
    while (length && (text[length - 1] == ' ' || text[length - 1] == '\n')) {
        text[--length] = 0;
    }
}

/**
 * A reply cut off by the token limit is broken JSON. If its "letter" string is complete,
 * returns it as a JSON document {"letter": "..."} (caller frees), else 0.
 */
static char *salvage_letter(const char *reply)
{
    const char *key = strstr(reply, "\"letter\"");
    if (!key) {
        return 0;
    }
    const char *start = strchr(key + 8, '"');
    if (!start) {
        return 0;
    }
    const char *end = start + 1;
    while (*end && *end != '"') {
        if (*end == '\\' && end[1]) {
            end++;
        }
        end++;
    }
    if (*end != '"') {
        return 0; // the letter itself was cut off
    }
    size_t length = (size_t) (end - start) + 1;
    char *json = malloc(length + 16);
    if (json) {
        snprintf(json, length + 16, "{\"letter\": %.*s}", (int) length, start);
    }
    return json;
}

int fork_letter_parse(const char *reply, fork_letter *out)
{
    memset(out, 0, sizeof(fork_letter));
    if (!reply) {
        return 0;
    }
    const char *start = strchr(reply, '{');
    const char *end = strrchr(reply, '}');
    cJSON *root = 0;
    if (start && end && end > start) {
        char *json = malloc((size_t) (end - start) + 2);
        if (json) {
            memcpy(json, start, (size_t) (end - start) + 1);
            json[end - start + 1] = 0;
            root = cJSON_Parse(json);
            free(json);
        }
    }
    int salvaged = 0;
    if (!root && strstr(reply, "\"letter\"")) {
        // Meant as JSON but broken: never show the raw JSON to the player
        char *json = salvage_letter(reply);
        root = json ? cJSON_Parse(json) : 0;
        free(json);
        if (!root) {
            return 0;
        }
        salvaged = 1;
    }
    const cJSON *letter = cJSON_GetObjectItemCaseSensitive(root, "letter");
    if (cJSON_IsString(letter) && letter->valuestring[0]) {
        out->structured = !salvaged;
        copy_clean(out->letter, sizeof(out->letter), letter->valuestring);
        const cJSON *summary = cJSON_GetObjectItemCaseSensitive(root, "summary");
        if (cJSON_IsString(summary)) {
            copy_clean(out->summary, sizeof(out->summary), summary->valuestring);
        }
        int value = 0;
        const cJSON *delta = cJSON_GetObjectItemCaseSensitive(root, "favour_delta");
        if (cJSON_IsNumber(delta)) {
            value = delta->valueint;
        }
        out->manipulative = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(root, "manipulative"));
        if (out->manipulative) {
            value--;
        }
        out->favour_delta = value > FORK_LETTER_MAX_FAVOUR ? FORK_LETTER_MAX_FAVOUR :
            value < -FORK_LETTER_MAX_FAVOUR ? -FORK_LETTER_MAX_FAVOUR : value;
        const cJSON *action = cJSON_GetObjectItemCaseSensitive(root, "action");
        if (cJSON_IsString(action)) {
            snprintf(out->action, sizeof(out->action), "%s", action->valuestring);
            for (char *c = out->action; *c; c++) {
                if (*c >= 'A' && *c <= 'Z') {
                    *c = (char) (*c - 'A' + 'a');
                }
            }
        }
        const cJSON *reply_option;
        cJSON_ArrayForEach(reply_option, cJSON_GetObjectItemCaseSensitive(root, "replies")) {
            if (out->num_replies >= FORK_LETTER_MAX_REPLIES) {
                break;
            }
            if (!cJSON_IsString(reply_option)) {
                continue;
            }
            char *option = out->replies[out->num_replies];
            snprintf(option, FORK_LETTER_REPLY_LENGTH, "%s", reply_option->valuestring);
            if (fork_letter_sanitize_reply(option)) {
                out->num_replies++;
            }
        }
    } else {
        copy_clean(out->letter, sizeof(out->letter), reply);
    }
    cJSON_Delete(root);
    trim(out->letter);
    trim(out->summary);
    if (!out->summary[0]) {
        // The chronicle needs something; the start of the letter will do
        snprintf(out->summary, sizeof(out->summary), "%.150s", out->letter);
    }
    return out->letter[0] != 0;
}

int fork_letter_sanitize_reply(char *text)
{
    fork_text_clean(text);
    char *out = text;
    for (const char *in = text; *in; in++) {
        char c = *in;
        if (strchr("<>{}`", c)) {
            continue;
        }
        if (c == '\n') {
            c = ' ';
        }
        if (c == ' ' && (out == text || out[-1] == ' ')) {
            continue; // no leading or doubled spaces
        }
        *out++ = c;
    }
    *out = 0;
    if (strlen(text) > FORK_LETTER_OWN_REPLY_LENGTH - 1) {
        text[FORK_LETTER_OWN_REPLY_LENGTH - 1] = 0;
    }
    trim(text);
    return text[0] != 0;
}
