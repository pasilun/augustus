#include "fork/text.h"

#include <stdio.h>
#include <string.h>

// U+00C0..U+00FF without accents; 0 = drop
static const char LATIN1[64] = {
    'A', 'A', 'A', 'A', 'A', 'A', 'A', 'C', 'E', 'E', 'E', 'E', 'I', 'I', 'I', 'I',
    'D', 'N', 'O', 'O', 'O', 'O', 'O', 'x', 'O', 'U', 'U', 'U', 'U', 'Y', 0, 's',
    'a', 'a', 'a', 'a', 'a', 'a', 'a', 'c', 'e', 'e', 'e', 'e', 'i', 'i', 'i', 'i',
    'd', 'n', 'o', 'o', 'o', 'o', 'o', 0, 'o', 'u', 'u', 'u', 'u', 'y', 0, 'y'
};

static int sequence_length(unsigned char c)
{
    if (c < 0x80) {
        return 1;
    } else if ((c & 0xe0) == 0xc0) {
        return 2;
    } else if ((c & 0xf0) == 0xe0) {
        return 3;
    } else if ((c & 0xf8) == 0xf0) {
        return 4;
    }
    return 1; // stray continuation byte: dropped below
}

static unsigned int decode(const unsigned char *s, int length)
{
    switch (length) {
        case 2: return ((s[0] & 0x1fu) << 6) | (s[1] & 0x3fu);
        case 3: return ((s[0] & 0x0fu) << 12) | ((s[1] & 0x3fu) << 6) | (s[2] & 0x3fu);
        case 4: return ((s[0] & 0x07u) << 18) | ((s[1] & 0x3fu) << 12) | ((s[2] & 0x3fu) << 6) | (s[3] & 0x3fu);
        default: return s[0];
    }
}

static const char *replacement(unsigned int code, char *single)
{
    switch (code) {
        case 0x2018: case 0x2019: case 0x201a: case 0x2032: return "'";
        case 0x201c: case 0x201d: case 0x201e: case 0x2033: case 0xab: case 0xbb: return "\"";
        case 0x2010: case 0x2011: case 0x2012: case 0x2013: case 0x2014: case 0x2212: return "-";
        case 0x2026: return "...";
        case 0xa0: case 0x2002: case 0x2003: case 0x2009: case 0x202f: return " ";
        case 0xc6: return "AE";
        case 0xe6: return "ae";
        case 0x152: return "OE";
        case 0x153: return "oe";
        default: break;
    }
    if (code >= 0xc0 && code <= 0xff && LATIN1[code - 0xc0]) {
        single[0] = LATIN1[code - 0xc0];
        single[1] = 0;
        return single;
    }
    return "";
}

void fork_text_clean(char *text)
{
    unsigned char *in = (unsigned char *) text;
    char *out = text;
    while (*in) {
        int length = sequence_length(*in);
        int valid = 1;
        for (int i = 1; i < length; i++) {
            if ((in[i] & 0xc0) != 0x80) {
                valid = 0;
                length = i;
                break;
            }
        }
        if (length == 1 && *in < 0x80) {
            char c = (char) *in;
            *out++ = (c == '\n' || c >= 0x20) && c != 0x7f ? c : ' ';
        } else if (valid && length > 1) {
            char single[2];
            const char *ascii = replacement(decode(in, length), single);
            size_t ascii_length = strlen(ascii);
            // Replacements are never longer than the sequence they replace, except the ellipsis
            // (3 bytes for 3 bytes), so writing in place never overtakes the input
            memcpy(out, ascii, ascii_length);
            out += ascii_length;
        }
        in += length;
    }
    *out = 0;
}

void fork_text_to_rich(char *text, size_t size)
{
    char out[FORK_RICH_TEXT_LENGTH * 2];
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
