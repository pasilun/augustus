#include "fork/voice.h"

#include "fork/save_ext.h"

#include <stdio.h>
#include <string.h>

#define VOICE_VERSION 1
#define LETTER_HEADER_SIZE (12 * 4)

static struct {
    fork_voice_letter letters[FORK_VOICE_MAX_LETTERS];
    int next_sequence;
} data;

void fork_voice_reset(void)
{
    memset(&data, 0, sizeof(data));
}

size_t fork_voice_size(void)
{
    return 4 + FORK_VOICE_MAX_LETTERS * (LETTER_HEADER_SIZE +
        FORK_VOICE_MAX_REPLIES * FORK_VOICE_REPLY_LENGTH + FORK_VOICE_TEXT_LENGTH);
}

void fork_voice_save(buffer *buf)
{
    buffer_write_i32(buf, data.next_sequence);
    for (int i = 0; i < FORK_VOICE_MAX_LETTERS; i++) {
        const fork_voice_letter *l = &data.letters[i];
        buffer_write_i32(buf, l->in_use);
        buffer_write_i32(buf, l->sequence);
        buffer_write_i32(buf, l->kind);
        buffer_write_i32(buf, l->state);
        buffer_write_i32(buf, l->message_type);
        buffer_write_i32(buf, l->year);
        buffer_write_i32(buf, l->month);
        buffer_write_i32(buf, l->param1);
        buffer_write_i32(buf, l->custom_id);
        buffer_write_i32(buf, l->total_month);
        buffer_write_i32(buf, l->answered);
        buffer_write_i32(buf, l->num_replies);
        for (int r = 0; r < FORK_VOICE_MAX_REPLIES; r++) {
            buffer_write_raw(buf, l->replies[r], FORK_VOICE_REPLY_LENGTH);
        }
        buffer_write_raw(buf, l->text, FORK_VOICE_TEXT_LENGTH);
    }
}

void fork_voice_load(buffer *buf, int version)
{
    (void) version;
    memset(&data, 0, sizeof(data));
    data.next_sequence = buffer_read_i32(buf);
    for (int i = 0; i < FORK_VOICE_MAX_LETTERS; i++) {
        fork_voice_letter *l = &data.letters[i];
        l->in_use = buffer_read_i32(buf);
        l->sequence = buffer_read_i32(buf);
        l->kind = (fork_voice_kind) buffer_read_i32(buf);
        l->state = (fork_voice_state) buffer_read_i32(buf);
        l->message_type = buffer_read_i32(buf);
        l->year = buffer_read_i32(buf);
        l->month = buffer_read_i32(buf);
        l->param1 = buffer_read_i32(buf);
        l->custom_id = buffer_read_i32(buf);
        l->total_month = buffer_read_i32(buf);
        l->answered = buffer_read_i32(buf);
        l->num_replies = buffer_read_i32(buf);
        for (int r = 0; r < FORK_VOICE_MAX_REPLIES; r++) {
            buffer_read_raw(buf, l->replies[r], FORK_VOICE_REPLY_LENGTH);
            l->replies[r][FORK_VOICE_REPLY_LENGTH - 1] = 0;
        }
        buffer_read_raw(buf, l->text, FORK_VOICE_TEXT_LENGTH);
        l->text[FORK_VOICE_TEXT_LENGTH - 1] = 0;
        if (l->num_replies < 0 || l->num_replies > FORK_VOICE_MAX_REPLIES) {
            l->num_replies = 0;
        }
        if (l->state == FORK_VOICE_PENDING) {
            // Its request died with the session that sent it: the game's own text stays
            l->state = FORK_VOICE_FAILED;
        }
    }
}

void fork_voice_register(void)
{
    static const fork_save_section section = {
        { 'V', 'O', 'I', 'C' }, VOICE_VERSION, fork_voice_size, fork_voice_save, fork_voice_load, fork_voice_reset
    };
    fork_voice_reset();
    fork_save_ext_register(&section);
}

static int take_slot(void)
{
    int slot = -1;
    for (int i = 0; i < FORK_VOICE_MAX_LETTERS; i++) {
        if (!data.letters[i].in_use) {
            slot = i;
            break;
        }
        if (slot < 0 || data.letters[i].sequence < data.letters[slot].sequence) {
            slot = i;
        }
    }
    fork_voice_letter *l = &data.letters[slot];
    memset(l, 0, sizeof(fork_voice_letter));
    l->in_use = 1;
    l->sequence = ++data.next_sequence;
    return slot;
}

int fork_voice_add_notice(int message_type, int year, int month, int param1, int total_month)
{
    int existing = fork_voice_find_notice(message_type, year, month, param1);
    int index = existing >= 0 ? existing : take_slot();
    fork_voice_letter *l = &data.letters[index];
    if (existing >= 0) {
        memset(l->text, 0, sizeof(l->text));
        l->num_replies = 0;
        l->answered = 0;
    }
    l->kind = FORK_VOICE_NOTICE;
    l->state = FORK_VOICE_PENDING;
    l->message_type = message_type;
    l->year = year;
    l->month = month;
    l->param1 = param1;
    l->total_month = total_month;
    return index;
}

int fork_voice_add_custom(int custom_id, int total_month, const char *text)
{
    int index = take_slot();
    fork_voice_letter *l = &data.letters[index];
    l->kind = FORK_VOICE_CUSTOM;
    l->custom_id = custom_id;
    l->total_month = total_month;
    fork_voice_set_text(index, text);
    return index;
}

fork_voice_letter *fork_voice_get(int index)
{
    if (index < 0 || index >= FORK_VOICE_MAX_LETTERS || !data.letters[index].in_use) {
        return 0;
    }
    return &data.letters[index];
}

int fork_voice_find_notice(int message_type, int year, int month, int param1)
{
    for (int i = 0; i < FORK_VOICE_MAX_LETTERS; i++) {
        const fork_voice_letter *l = &data.letters[i];
        if (l->in_use && l->kind == FORK_VOICE_NOTICE && l->message_type == message_type &&
            l->year == year && l->month == month && l->param1 == param1) {
            return i;
        }
    }
    return -1;
}

int fork_voice_find_custom(int custom_id)
{
    if (custom_id <= 0) {
        return -1;
    }
    for (int i = 0; i < FORK_VOICE_MAX_LETTERS; i++) {
        const fork_voice_letter *l = &data.letters[i];
        if (l->in_use && l->kind == FORK_VOICE_CUSTOM && l->custom_id == custom_id) {
            return i;
        }
    }
    return -1;
}

int fork_voice_latest(void)
{
    int latest = -1;
    for (int i = 0; i < FORK_VOICE_MAX_LETTERS; i++) {
        if (data.letters[i].in_use && (latest < 0 || data.letters[i].sequence > data.letters[latest].sequence)) {
            latest = i;
        }
    }
    return latest;
}

void fork_voice_to_rich_text(char *text, size_t size)
{
    // Newlines become " @P "; other @ would start a formatting code, so they go
    char out[FORK_VOICE_TEXT_LENGTH * 2];
    size_t n = 0;
    int newline = 0;
    for (const char *in = text; *in && n + 5 < sizeof(out); in++) {
        if (*in == '\n') {
            newline = 1;
            continue;
        }
        if (newline) {
            if (n > 0) {
                memcpy(out + n, " @P ", 4);
                n += 4;
            }
            newline = 0;
        }
        if (*in == '@') {
            continue;
        }
        out[n++] = *in;
    }
    out[n] = 0;
    snprintf(text, size, "%s", out);
}

void fork_voice_set_text(int index, const char *text)
{
    fork_voice_letter *l = fork_voice_get(index);
    if (!l) {
        return;
    }
    snprintf(l->text, sizeof(l->text), "%s", text ? text : "");
    fork_voice_to_rich_text(l->text, sizeof(l->text));
    l->state = l->text[0] ? FORK_VOICE_READY : FORK_VOICE_FAILED;
}

void fork_voice_set_replies(int index, int num_replies, char replies[][FORK_VOICE_REPLY_LENGTH])
{
    fork_voice_letter *l = fork_voice_get(index);
    if (!l) {
        return;
    }
    if (num_replies > FORK_VOICE_MAX_REPLIES) {
        num_replies = FORK_VOICE_MAX_REPLIES;
    }
    l->num_replies = num_replies < 0 ? 0 : num_replies;
    for (int r = 0; r < l->num_replies; r++) {
        snprintf(l->replies[r], FORK_VOICE_REPLY_LENGTH, "%s", replies[r]);
    }
}

int fork_voice_can_reply(int index, int now_total_month)
{
    const fork_voice_letter *l = fork_voice_get(index);
    return l && l->state == FORK_VOICE_READY && !l->answered &&
        now_total_month - l->total_month <= FORK_VOICE_REPLY_MONTHS;
}
