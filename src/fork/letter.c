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
    const cJSON *letter = cJSON_GetObjectItemCaseSensitive(root, "letter");
    if (cJSON_IsString(letter) && letter->valuestring[0]) {
        out->structured = 1;
        copy_clean(out->letter, sizeof(out->letter), letter->valuestring);
        const cJSON *summary = cJSON_GetObjectItemCaseSensitive(root, "summary");
        if (cJSON_IsString(summary)) {
            copy_clean(out->summary, sizeof(out->summary), summary->valuestring);
        }
        const cJSON *delta = cJSON_GetObjectItemCaseSensitive(root, "favour_delta");
        if (cJSON_IsNumber(delta)) {
            int value = delta->valueint;
            out->favour_delta = value > FORK_LETTER_MAX_FAVOUR ? FORK_LETTER_MAX_FAVOUR :
                value < -FORK_LETTER_MAX_FAVOUR ? -FORK_LETTER_MAX_FAVOUR : value;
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
