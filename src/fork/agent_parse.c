#include "fork/agent_parse.h"

#include "cJSON/cJSON.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

static const char *jstr(const cJSON *o, const char *key)
{
    const cJSON *v = o ? cJSON_GetObjectItem(o, key) : 0;
    return cJSON_IsString(v) ? v->valuestring : "";
}

int agent_parse_request(const char *text, char *tool, size_t tool_size, char *arg, size_t arg_size)
{
    cJSON *root = text ? cJSON_Parse(text) : 0;
    if (!root) {
        return 0;
    }
    const char *t = jstr(root, "tool");
    int ok = *t != 0;
    snprintf(tool, tool_size, "%s", t);
    snprintf(arg, arg_size, "%s", jstr(root, "arg"));
    cJSON_Delete(root);
    return ok;
}

size_t agent_truncate(char *text, size_t size, size_t max)
{
    size_t len = strlen(text);
    if (len <= max) {
        return len;
    }
    size_t cut = max;
    while (cut > 0 && text[cut - 1] != '\n') {
        cut--;
    }
    if (cut == 0) {
        cut = max; // one very long line
    }
    int more = 0;
    for (size_t i = cut; i < len; i++) {
        more += text[i] == '\n' || (i == len - 1 && text[i] != '\n');
    }
    char tail[48];
    int n = snprintf(tail, sizeof(tail), "%s(cut: %d more lines)\n", text[cut - 1] == '\n' ? "" : "\n", more);
    if (cut + (size_t) n + 1 > size) {
        cut = size > (size_t) n + 1 ? size - (size_t) n - 1 : 0;
    }
    memcpy(text + cut, tail, (size_t) n + 1);
    return cut + (size_t) n;
}

static int count(const cJSON *book, const char *key)
{
    return cJSON_IsArray(book) ? cJSON_GetArraySize(book) : 0;
    (void) key;
}

static int has_name(const cJSON *book, const char *key, const char *value)
{
    const cJSON *e;
    cJSON_ArrayForEach(e, book) {
        if (strcmp(jstr(e, key), value) == 0) {
            return 1;
        }
    }
    return 0;
}

int agent_note_valid(const cJSON *note, const cJSON *book, char *error, size_t error_size)
{
    const cJSON *topic = cJSON_GetObjectItem(note, "topic");
    if (!cJSON_IsObject(note) || !*jstr(note, "id") || !*jstr(note, "note")) {
        snprintf(error, error_size, "a note needs \"id\", \"topic\" (list of words) and \"note\" (text)");
        return 0;
    }
    if (!cJSON_IsArray(topic) || cJSON_GetArraySize(topic) == 0 || !cJSON_IsString(cJSON_GetArrayItem(topic, 0))) {
        snprintf(error, error_size, "\"topic\" must be a list of words, e.g. [\"money\",\"tax\"]");
        return 0;
    }
    if (strlen(jstr(note, "note")) > 600) {
        snprintf(error, error_size, "\"note\" is over 600 characters; say it shorter");
        return 0;
    }
    if (has_name(book, "id", jstr(note, "id"))) {
        snprintf(error, error_size, "a note with id '%s' exists; editing is not built yet, use a new id",
            jstr(note, "id"));
        return 0;
    }
    if (count(book, "id") >= AGENT_MAX_NOTES) {
        snprintf(error, error_size, "the notes are full (%d)", AGENT_MAX_NOTES);
        return 0;
    }
    return 1;
}

static const char *BLOCKS[] = { "build", "clear", "demolish", "clear_for", "aqueduct", "storage", 0 };

int agent_recipe_valid(const cJSON *recipe, const cJSON *book, char *error, size_t error_size)
{
    const cJSON *steps = cJSON_GetObjectItem(recipe, "steps");
    if (!cJSON_IsObject(recipe) || !*jstr(recipe, "name") || !*jstr(recipe, "why") || !cJSON_IsArray(steps) ||
        cJSON_GetArraySize(steps) == 0) {
        snprintf(error, error_size, "a recipe needs \"name\", \"why\", \"when\" and a non-empty \"steps\" list");
        return 0;
    }
    const cJSON *step;
    cJSON_ArrayForEach(step, steps) {
        int known = 0;
        for (int i = 0; BLOCKS[i]; i++) {
            known |= strcmp(jstr(step, "do"), BLOCKS[i]) == 0;
        }
        if (!known) {
            snprintf(error, error_size, "step \"do\" '%s' is not a building block (build, clear, demolish, "
                "clear_for, aqueduct, storage)", jstr(step, "do"));
            return 0;
        }
    }
    if (has_name(book, "name", jstr(recipe, "name"))) {
        snprintf(error, error_size, "a recipe called '%s' exists; use a new name", jstr(recipe, "name"));
        return 0;
    }
    if (count(book, "name") >= AGENT_MAX_RECIPES) {
        snprintf(error, error_size, "the recipes are full (%d)", AGENT_MAX_RECIPES);
        return 0;
    }
    return 1;
}

static int has_word(const char *haystack, const char *word)
{
    for (const char *h = haystack; *h; h++) {
        size_t i = 0;
        while (word[i] && h[i] && tolower((unsigned char) h[i]) == tolower((unsigned char) word[i])) {
            i++;
        }
        if (!word[i]) {
            return 1;
        }
    }
    return 0;
}

int agent_search(const cJSON *entries, const char *words, int max, char *out, size_t size)
{
    int found = 0;
    size_t used = strlen(out);
    const cJSON *e;
    cJSON_ArrayForEach(e, entries) {
        if (found >= max) {
            break;
        }
        char *text = cJSON_PrintUnformatted(e);
        if (!text) {
            continue;
        }
        int all = 1;
        char word[64];
        const char *p = words;
        int any = 0;
        while (*p) {
            while (*p == ' ') {
                p++;
            }
            size_t n = 0;
            while (*p && *p != ' ' && n < sizeof(word) - 1) {
                word[n++] = *p++;
            }
            word[n] = 0;
            if (n) {
                any = 1;
                all &= has_word(text, word);
            }
        }
        if (any && all) {
            int n = snprintf(out + used, size - used, "%s\n", text);
            if (n > 0 && used + (size_t) n < size) {
                used += (size_t) n;
                found++;
            }
        }
        cJSON_free(text);
    }
    return found;
}

void agent_date_text(int year, int month, char *out, size_t size)
{
    static const char *names[12] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    if (month < 0 || month > 11) {
        month = 0;
    }
    if (year < 0) {
        snprintf(out, size, "%s %d BC", names[month], -year);
    } else {
        snprintf(out, size, "%s %d AD", names[month], year);
    }
}

int agent_months_between(int y0, int m0, int y1, int m1)
{
    return (y1 * 12 + m1) - (y0 * 12 + m0);
}

int agent_next_part(const char **cursor, char *out, size_t size)
{
    const char *p = *cursor;
    while (*p == ' ' || *p == ';' || *p == '\n') {
        p++;
    }
    if (!*p) {
        *cursor = p;
        return 0;
    }
    const char *end = p;
    while (*end && *end != ';') {
        end++;
    }
    const char *last = end;
    while (last > p && (last[-1] == ' ' || last[-1] == '\n')) {
        last--;
    }
    size_t n = (size_t) (last - p);
    if (n >= size) {
        n = size - 1;
    }
    memcpy(out, p, n);
    out[n] = 0;
    *cursor = end;
    return 1;
}

int agent_note_edit(cJSON *note, const cJSON *fields, char *error, size_t error_size)
{
    if (!cJSON_IsObject(fields)) {
        snprintf(error, error_size, "give the fields as JSON: {\"note\":..,\"evidence\":..,\"confidence\":..}");
        return 0;
    }
    const char *text = jstr(fields, "note"), *evidence = jstr(fields, "evidence"), *conf = jstr(fields, "confidence");
    if (!*text && !*evidence && !*conf) {
        snprintf(error, error_size, "nothing to change; give \"note\", \"evidence\" or \"confidence\"");
        return 0;
    }
    if (strlen(text) > 600) {
        snprintf(error, error_size, "\"note\" is over 600 characters; say it shorter");
        return 0;
    }
    if (*conf && strcmp(conf, "low") && strcmp(conf, "medium") && strcmp(conf, "high")) {
        snprintf(error, error_size, "\"confidence\" is low, medium or high");
        return 0;
    }
    if (*text) {
        cJSON_ReplaceItemInObject(note, "note", cJSON_CreateString(text));
    }
    if (*conf) {
        cJSON_DeleteItemFromObject(note, "confidence");
        cJSON_AddStringToObject(note, "confidence", conf);
    }
    if (*evidence) {
        char joined[1600];
        const char *old = jstr(note, "evidence");
        snprintf(joined, sizeof(joined), "%s%s%.600s", old, *old ? " | " : "", evidence);
        cJSON_DeleteItemFromObject(note, "evidence");
        cJSON_AddStringToObject(note, "evidence", joined);
    }
    return 1;
}
