#include "fork/chronicle.h"

#include "fork/save_ext.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ENTRY_SIZE (12 + FORK_CHRONICLE_TEXT_LENGTH)

static struct {
    fork_chronicle_entry entries[FORK_CHRONICLE_MAX_ENTRIES];
    int count;
} data;

static void reset(void)
{
    memset(&data, 0, sizeof(data));
}

static size_t size(void)
{
    return 4 + (size_t) data.count * ENTRY_SIZE;
}

static void save(buffer *buf)
{
    buffer_write_i32(buf, data.count);
    for (int i = 0; i < data.count; i++) {
        const fork_chronicle_entry *entry = &data.entries[i];
        buffer_write_i32(buf, entry->year);
        buffer_write_i32(buf, entry->month);
        buffer_write_i32(buf, entry->kind);
        buffer_write_raw(buf, entry->text, FORK_CHRONICLE_TEXT_LENGTH);
    }
}

static void load(buffer *buf, int version)
{
    (void) version;
    reset();
    int count = buffer_read_i32(buf);
    if (count < 0 || count > FORK_CHRONICLE_MAX_ENTRIES) {
        return;
    }
    for (int i = 0; i < count; i++) {
        fork_chronicle_entry *entry = &data.entries[i];
        entry->year = buffer_read_i32(buf);
        entry->month = buffer_read_i32(buf);
        entry->kind = (fork_chronicle_kind) buffer_read_i32(buf);
        buffer_read_raw(buf, entry->text, FORK_CHRONICLE_TEXT_LENGTH);
        entry->text[FORK_CHRONICLE_TEXT_LENGTH - 1] = 0;
    }
    data.count = count;
}

void fork_chronicle_register(void)
{
    static const fork_save_section section = { { 'C', 'H', 'R', 'N' }, 1, size, save, load, reset };
    reset();
    fork_save_ext_register(&section);
}

void fork_chronicle_add(int year, int month, fork_chronicle_kind kind, const char *text)
{
    if (data.count == FORK_CHRONICLE_MAX_ENTRIES) {
        memmove(&data.entries[0], &data.entries[1], sizeof(fork_chronicle_entry) * (FORK_CHRONICLE_MAX_ENTRIES - 1));
        data.count--;
    }
    fork_chronicle_entry *entry = &data.entries[data.count++];
    entry->year = year;
    entry->month = month;
    entry->kind = kind;
    snprintf(entry->text, FORK_CHRONICLE_TEXT_LENGTH, "%s", text ? text : "");
}

int fork_chronicle_count(void)
{
    return data.count;
}

const fork_chronicle_entry *fork_chronicle_get(int index)
{
    return index >= 0 && index < data.count ? &data.entries[index] : 0;
}

char *fork_chronicle_to_text(void)
{
    size_t length = 1 + (size_t) data.count * (FORK_CHRONICLE_TEXT_LENGTH + 48);
    char *text = malloc(length);
    if (!text) {
        return 0;
    }
    size_t used = 0;
    text[0] = 0;
    for (int i = 0; i < data.count; i++) {
        const fork_chronicle_entry *entry = &data.entries[i];
        used += snprintf(text + used, length - used, "Year %d, month %d, %s: %s\n", entry->year, entry->month + 1,
            entry->kind == FORK_CHRONICLE_LETTER ? "you wrote" :
            entry->kind == FORK_CHRONICLE_REPLY ? "the governor wrote" : "event", entry->text);
    }
    return text;
}
