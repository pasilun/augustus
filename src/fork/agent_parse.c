#include "fork/agent_parse.h"

#include "building/type.h"
#include "cJSON/cJSON.h"
#include "map/terrain.h"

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
    if (strncmp(jstr(note, "id"), "rule-", 5) == 0 || strncmp(jstr(note, "id"), "manual-", 7) == 0) {
        snprintf(error, error_size, "ids starting with rule- or manual- are fixed notes; use another id");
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
        snprintf(error, error_size, "playbook full: merge or remove first");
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
    int uses_mark = 0;
    {
        const cJSON *first = cJSON_GetArrayItem(entries, 0);
        uses_mark = first && cJSON_GetObjectItem(first, "id") != 0;
    }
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
            if (uses_mark) {
                agent_note_use((cJSON *) e);
            }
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

static int conf_rank(const char *c)
{
    return strcmp(c, "high") == 0 ? 2 : strcmp(c, "medium") == 0 ? 1 : 0;
}

static const char *RANKS[] = { "low", "medium", "high" };

int agent_note_step_confidence(cJSON *note, int up)
{
    int r = conf_rank(jstr(note, "confidence"));
    if (!up && r == 0) {
        return -1;
    }
    if (up && r == 2) {
        return 0;
    }
    cJSON_DeleteItemFromObject(note, "confidence");
    cJSON_AddStringToObject(note, "confidence", RANKS[r + (up ? 1 : -1)]);
    return 1;
}

void agent_note_merge(cJSON *keep, const cJSON *drop)
{
    const char *ev = jstr(drop, "evidence");
    if (*ev) {
        char joined[1600];
        const char *old = jstr(keep, "evidence");
        snprintf(joined, sizeof(joined), "%s%s%.600s", old, *old ? " | " : "", ev);
        cJSON_DeleteItemFromObject(keep, "evidence");
        cJSON_AddStringToObject(keep, "evidence", joined);
    }
    int r = conf_rank(jstr(drop, "confidence"));
    if (r > conf_rank(jstr(keep, "confidence"))) {
        cJSON_DeleteItemFromObject(keep, "confidence");
        cJSON_AddStringToObject(keep, "confidence", RANKS[r]);
    }
    const cJSON *du = cJSON_GetObjectItem(drop, "uses"), *ku = cJSON_GetObjectItem(keep, "uses");
    if (cJSON_IsNumber(du) && (!cJSON_IsNumber(ku) || du->valueint > ku->valueint)) {
        cJSON_DeleteItemFromObject(keep, "uses");
        cJSON_AddNumberToObject(keep, "uses", du->valueint);
    }
}

#define MAXW 80
typedef struct { char w[MAXW][24]; int n; } words_t;

static void split_words(const char *t, words_t *ws)
{
    ws->n = 0;
    while (*t && ws->n < MAXW) {
        while (*t && !isalnum((unsigned char) *t)) {
            t++;
        }
        size_t k = 0;
        char word[24];
        while (*t && isalnum((unsigned char) *t)) {
            if (k < 23) {
                word[k++] = (char) tolower((unsigned char) *t);
            }
            t++;
        }
        word[k] = 0;
        if (k < 3) {
            continue;
        }
        int dup = 0;
        for (int i = 0; i < ws->n; i++) {
            dup |= strcmp(ws->w[i], word) == 0;
        }
        if (!dup) {
            strcpy(ws->w[ws->n++], word);
        }
    }
}

int agent_words_shared(const char *a, const char *b)
{
    words_t x, y;
    split_words(a, &x);
    split_words(b, &y);
    int small = x.n < y.n ? x.n : y.n, common = 0;
    if (!small) {
        return 0;
    }
    for (int i = 0; i < x.n; i++) {
        for (int j = 0; j < y.n; j++) {
            if (strcmp(x.w[i], y.w[j]) == 0) {
                common++;
                break;
            }
        }
    }
    return common * 100 / small;
}

int agent_notes_duplicate(const cJSON *a, const cJSON *b)
{
    int shared = 0;
    const cJSON *ta, *tb;
    cJSON_ArrayForEach(ta, cJSON_GetObjectItem(a, "topic")) {
        cJSON_ArrayForEach(tb, cJSON_GetObjectItem(b, "topic")) {
            shared |= cJSON_IsString(ta) && cJSON_IsString(tb) && strcmp(ta->valuestring, tb->valuestring) == 0;
        }
    }
    return shared && agent_words_shared(jstr(a, "note"), jstr(b, "note")) >= 40;
}

void agent_tidy_report(const cJSON *notes, char *out, size_t size)
{
    size_t used = 0;
    int pairs = 0, lows = 0, total = cJSON_GetArraySize(notes);
    out[0] = 0;
#define ADD(...) do { if (used < size) { int w_ = snprintf(out + used, size - used, __VA_ARGS__); \
    if (w_ > 0) { used += (size_t) w_; } } } while (0)
    for (int i = 0; i < total; i++) {
        for (int j = i + 1; j < total; j++) {
            const cJSON *a = cJSON_GetArrayItem(notes, i), *b = cJSON_GetArrayItem(notes, j);
            if (agent_notes_duplicate(a, b)) {
                if (!pairs) {
                    ADD("Possible duplicates (memory merge <keep> <drop>):\n");
                }
                pairs++;
                ADD("  %s + %s\n", jstr(a, "id"), jstr(b, "id"));
            }
        }
    }
    if (!pairs) {
        ADD("No duplicate candidates.\n");
    }
    for (int i = 0; i < total; i++) {
        const cJSON *n = cJSON_GetArrayItem(notes, i), *u = cJSON_GetObjectItem(n, "uses");
        if (conf_rank(jstr(n, "confidence")) == 0 && cJSON_IsNumber(u) && u->valueint >= 3) {
            if (!lows) {
                ADD("Used 3+ times, still low confidence (confirm, revise or remove):\n");
            }
            lows++;
            ADD("  %s (uses %d)\n", jstr(n, "id"), u->valueint);
        }
    }
    if (!lows) {
        ADD("No low-confidence notes used 3+ times.\n");
    }
    ADD("%d of %d notes.\n", total, AGENT_MAX_NOTES);
#undef ADD
}

void agent_note_line(const cJSON *note, char *out, size_t size)
{
    char topics[120] = "";
    const cJSON *t;
    cJSON_ArrayForEach(t, cJSON_GetObjectItem(note, "topic")) {
        if (cJSON_IsString(t) && strlen(topics) + strlen(t->valuestring) + 2 < sizeof(topics)) {
            strcat(topics, topics[0] ? "," : "");
            strcat(topics, t->valuestring);
        }
    }
    const cJSON *u = cJSON_GetObjectItem(note, "uses");
    const char *c = jstr(note, "confidence");
    snprintf(out, size, "%s | %s | uses %d | %s | %.80s\n", jstr(note, "id"), *c ? c : "low",
        cJSON_IsNumber(u) ? u->valueint : 0, topics, jstr(note, "note"));
}

void agent_note_use(cJSON *note)
{
    const cJSON *u = cJSON_GetObjectItem(note, "uses");
    int v = cJSON_IsNumber(u) ? u->valueint : 0;
    cJSON_DeleteItemFromObject(note, "uses");
    cJSON_AddNumberToObject(note, "uses", v + 1);
}

static int clears(const cJSON *order)
{
    const char *what = jstr(order, "do"), *name = jstr(order, "what");
    if (strcmp(what, "drag") == 0 || strcmp(what, "build") == 0) { // "clear" is another name for clear_land
        return strcmp(name, "clear_land") == 0 || strcmp(name, "clear_area") == 0 || strcmp(name, "clear") == 0;
    }
    return strcmp(what, "demolish") == 0 || strcmp(what, "clear_for") == 0 || strcmp(what, "replace_houses") == 0 ||
        strcmp(what, "clear") == 0;
}

int agent_orders_need_try(const char *answer)
{
    // read as controls_execute reads it
    const char *start = answer ? strchr(answer, '{') : 0;
    const char *end = answer ? strrchr(answer, '}') : 0;
    cJSON *root = start && end > start ? cJSON_ParseWithLength(start, (size_t) (end - start + 1)) : 0;
    int need = 0;
    const cJSON *order;
    cJSON_ArrayForEach(order, cJSON_GetObjectItemCaseSensitive(root, "orders")) {
        need |= clears(order);
    }
    if (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(root, "force"))) {
        need = 0;
    }
    cJSON_Delete(root);
    return need;
}

int agent_recipe_needs_try(const cJSON *recipe)
{
    const cJSON *step;
    cJSON_ArrayForEach(step, cJSON_GetObjectItem(recipe, "steps")) {
        if (clears(step)) {
            return 1;
        }
    }
    return 0;
}

int agent_tile_lost(unsigned int before, unsigned int after)
{
    const unsigned int loose = TERRAIN_TREE | TERRAIN_ORIGINALLY_TREE | TERRAIN_SHRUB | TERRAIN_RUBBLE;
    return (before & ~after & ~loose) != 0;
}

static int stands(int type, int state)
{
    return type != BUILDING_BURNING_RUIN && (state == BUILDING_STATE_IN_USE || state == BUILDING_STATE_CREATED ||
        state == BUILDING_STATE_UNDO || state == BUILDING_STATE_MOTHBALLED);
}

int agent_building_lost(int type_before, int state_before, int type_after, int state_after)
{
    return stands(type_before, state_before) && (type_after != type_before || !stands(type_after, state_after));
}

int agent_try_refuses(int people_without, int people_with)
{
    int lost = people_without - people_with;
    return lost > 20 && lost * 100 > people_without * 3;
}

void agent_fort_ground(int turn, int *dx, int *dy)
{
    static const int offsets_x[AGENT_FORT_TURNS] = { 3, -1, -4, 0 };
    static const int offsets_y[AGENT_FORT_TURNS] = { -1, -4, 0, 3 };
    *dx = offsets_x[turn];
    *dy = offsets_y[turn];
}
