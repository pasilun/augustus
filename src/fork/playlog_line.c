#include "fork/playlog.h"

#include <stdio.h>
#include <string.h>

// Room kept for the closing ,"cut":1}
#define CLOSING_ROOM 12

static int append(fork_playlog_line *l, const char *piece, size_t length)
{
    if (l->length + length + CLOSING_ROOM >= sizeof(l->text)) {
        l->cut = 1;
        return 0;
    }
    memcpy(l->text + l->length, piece, length);
    l->length += length;
    l->text[l->length] = 0;
    return 1;
}

/** Writes value as a JSON string into out; returns its length, or 0 if it does not fit */
static size_t escape(const char *value, char *out, size_t size)
{
    size_t n = 0;
    if (size < 3) {
        return 0;
    }
    out[n++] = '"';
    for (const unsigned char *p = (const unsigned char *) (value ? value : ""); *p; p++) {
        char piece[8];
        size_t length;
        if (*p == '"' || *p == '\\') {
            piece[0] = '\\';
            piece[1] = (char) *p;
            length = 2;
        } else if (*p == '\n') {
            memcpy(piece, "\\n", 2);
            length = 2;
        } else if (*p < 0x20 || *p >= 0x7f) {
            // Game text is not UTF-8: bytes outside ASCII are written as escapes, so the line stays valid
            length = (size_t) snprintf(piece, sizeof(piece), "\\u%04x", *p);
        } else {
            piece[0] = (char) *p;
            length = 1;
        }
        if (n + length + 2 > size) {
            return 0;
        }
        memcpy(out + n, piece, length);
        n += length;
    }
    out[n++] = '"';
    out[n] = 0;
    return n;
}

static size_t key_prefix(const char *key, char *out, size_t size)
{
    char k[64];
    size_t n = escape(key, k, sizeof(k));
    return (size_t) snprintf(out, size, ",%s:", n ? k : "\"?\"");
}

void fork_playlog_line_begin(fork_playlog_line *l, const char *wall_time, int year, int month, const char *event)
{
    memset(l, 0, sizeof(*l));
    append(l, "{", 1);
    char piece[128];
    char value[96];
    size_t n = escape(wall_time, value, sizeof(value));
    int length = snprintf(piece, sizeof(piece), "\"time\":%s,\"year\":%d,\"month\":%d", n ? value : "\"\"", year, month);
    append(l, piece, (size_t) length);
    fork_playlog_line_str(l, "event", event);
}

void fork_playlog_line_str(fork_playlog_line *l, const char *key, const char *value)
{
    char piece[FORK_PLAYLOG_LINE_LENGTH];
    size_t prefix = key_prefix(key, piece, sizeof(piece));
    size_t n = escape(value, piece + prefix, sizeof(piece) - prefix);
    if (!n) {
        l->cut = 1;
        return;
    }
    append(l, piece, prefix + n);
}

void fork_playlog_line_int(fork_playlog_line *l, const char *key, int value)
{
    char piece[96];
    size_t prefix = key_prefix(key, piece, sizeof(piece));
    int n = snprintf(piece + prefix, sizeof(piece) - prefix, "%d", value);
    append(l, piece, prefix + (size_t) n);
}

const char *fork_playlog_line_end(fork_playlog_line *l)
{
    // CLOSING_ROOM guarantees these fit
    if (l->cut) {
        memcpy(l->text + l->length, ",\"cut\":1", 8);
        l->length += 8;
    }
    l->text[l->length++] = '}';
    l->text[l->length] = 0;
    return l->text;
}
