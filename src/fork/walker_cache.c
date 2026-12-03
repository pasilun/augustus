#include "fork/walker_cache.h"

#include "fork/text.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    int used;
    fork_walker_key key;
    int month;
    unsigned int last_use;
    char line[FORK_WALKER_LINE_LENGTH];
} entry;

static entry cache[FORK_WALKER_CACHE_SIZE];
static unsigned int use_counter;

void fork_walker_cache_clear(void)
{
    memset(cache, 0, sizeof(cache));
    use_counter = 0;
}

static int same(const fork_walker_key *a, const fork_walker_key *b)
{
    return a->figure_type == b->figure_type && a->phrase == b->phrase && a->mood_step == b->mood_step;
}

static entry *find(const fork_walker_key *key)
{
    for (int i = 0; i < FORK_WALKER_CACHE_SIZE; i++) {
        if (cache[i].used && same(&cache[i].key, key)) {
            return &cache[i];
        }
    }
    return 0;
}

const char *fork_walker_cache_get(const fork_walker_key *key, int now_month)
{
    entry *e = find(key);
    if (!e) {
        return 0;
    }
    if (now_month - e->month >= FORK_WALKER_LINE_MONTHS || now_month < e->month) {
        e->used = 0;
        return 0;
    }
    e->last_use = ++use_counter;
    return e->line;
}

void fork_walker_cache_put(const fork_walker_key *key, const char *line, int now_month)
{
    entry *e = find(key);
    for (int i = 0; i < FORK_WALKER_CACHE_SIZE && !e; i++) {
        if (!cache[i].used) {
            e = &cache[i];
        }
    }
    if (!e) {
        e = &cache[0];
        for (int i = 1; i < FORK_WALKER_CACHE_SIZE; i++) {
            if (cache[i].last_use < e->last_use) {
                e = &cache[i];
            }
        }
    }
    e->used = 1;
    e->key = *key;
    e->month = now_month;
    e->last_use = ++use_counter;
    snprintf(e->line, sizeof(e->line), "%s", line);
}

int fork_walker_cache_count(void)
{
    int count = 0;
    for (int i = 0; i < FORK_WALKER_CACHE_SIZE; i++) {
        if (cache[i].used) {
            count++;
        }
    }
    return count;
}

int fork_walker_clean_line(char *line)
{
    fork_text_clean(line);
    // Markdown and quotes the model may wrap the line in
    char *w = line;
    for (char *r = line; *r; r++) {
        char ch = *r == '\n' || *r == '\r' || *r == '\t' ? ' ' : *r;
        if (ch == '*' || ch == '_' || ch == '`' || ch == '#' || ch == '"' || ch == '@') {
            continue;
        }
        if (ch == ' ' && (w == line || w[-1] == ' ')) {
            continue;
        }
        *w++ = ch;
    }
    *w = 0;
    // At most two sentences
    int sentences = 0;
    for (char *p = line; *p; p++) {
        if ((*p == '.' || *p == '!' || *p == '?') && (p[1] == ' ' || p[1] == 0)) {
            if (++sentences == 2) {
                p[1] = 0;
                break;
            }
        }
    }
    size_t length = strlen(line);
    if (length >= FORK_WALKER_LINE_LENGTH) {
        line[FORK_WALKER_LINE_LENGTH - 1] = 0;
        char *space = strrchr(line, ' ');
        if (space && space > line + FORK_WALKER_LINE_LENGTH / 2) {
            *space = 0;
        }
        length = strlen(line);
    }
    while (length > 0 && line[length - 1] == ' ') {
        line[--length] = 0;
    }
    // A line wrapped in single quotes loses them; an apostrophe inside stays
    if (length >= 2 && line[0] == '\'' && line[length - 1] == '\'') {
        line[length - 1] = 0;
        memmove(line, line + 1, length - 1);
    }
    for (char *p = line; *p; p++) {
        if (isalpha((unsigned char) *p)) {
            return 1;
        }
    }
    line[0] = 0;
    return 0;
}

int fork_walker_hold_phrase(int waiting, uint64_t asked_ms, uint64_t now_ms)
{
    return waiting && now_ms >= asked_ms && now_ms - asked_ms < FORK_WALKER_WAIT_MS;
}
