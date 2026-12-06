#include "fork/debug.h"

#include <stdlib.h>
#include <string.h>

#define MAX_WORDS 6

static int split(const char *line, char words[MAX_WORDS][32])
{
    int count = 0;
    while (line && *line && count < MAX_WORDS) {
        while (*line == ' ') {
            line++;
        }
        if (!*line) {
            break;
        }
        int n = 0;
        while (*line && *line != ' ') {
            if (n < 31) {
                words[count][n++] = *line;
            }
            line++;
        }
        words[count][n] = 0;
        count++;
    }
    return count;
}

static int number(const char *word, int min, int max, int *out)
{
    char *end;
    long value = strtol(word, &end, 10);
    if (!*word || *end || value < min || value > max) {
        return 0;
    }
    *out = (int) value;
    return 1;
}

fork_debug_kind fork_debug_parse(const char *line, fork_debug_command_t *out)
{
    char w[MAX_WORDS][32];
    memset(out, 0, sizeof(*out));
    out->value2 = -1;
    int count = split(line, w);
    if (count < 1 || strcmp(w[0], "fork") != 0) {
        return out->kind = FORK_DEBUG_NOT_FORK;
    }
    out->kind = FORK_DEBUG_INVALID;
    if (count >= 3 && strcmp(w[1], "oldcity") == 0) {
        if (count == 3 && (strcmp(w[2], "on") == 0 || strcmp(w[2], "off") == 0)) {
            out->value = strcmp(w[2], "on") == 0;
            out->kind = FORK_DEBUG_OLDCITY_SWITCH;
        } else if ((count == 3 || count == 4) && strcmp(w[2], "keep") == 0) {
            out->value = 0;
            if (count == 4) {
                out->value = strcmp(w[3], "cautious") == 0 ? 1 : strcmp(w[3], "greedy") == 0 ? 2 :
                    strcmp(w[3], "builder") == 0 ? 0 : -1;
            }
            if (out->value >= 0) {
                out->kind = FORK_DEBUG_OLDCITY_KEEP;
            }
        } else if (count == 3 && strcmp(w[2], "quarter") == 0) {
            out->kind = FORK_DEBUG_OLDCITY_QUARTER;
        } else if (count == 3 && strcmp(w[2], "kill") == 0) {
            out->kind = FORK_DEBUG_OLDCITY_KILL;
        } else if (count == 3 && strcmp(w[2], "status") == 0) {
            out->kind = FORK_DEBUG_OLDCITY_STATUS;
        } else if ((count == 4 || count == 5) && strcmp(w[2], "add") == 0 && number(w[3], 1, 99, &out->value)) {
            out->value2 = 0;
            if (count == 5) {
                out->value2 = strcmp(w[4], "cautious") == 0 ? 1 : strcmp(w[4], "greedy") == 0 ? 2 :
                    strcmp(w[4], "builder") == 0 ? 0 : -1;
            }
            if (out->value2 >= 0) {
                out->kind = FORK_DEBUG_OLDCITY_ADD;
            }
        }
    } else if (count == 3 && strcmp(w[1], "empire") == 0 && (strcmp(w[2], "on") == 0 || strcmp(w[2], "off") == 0)) {
        out->value = strcmp(w[2], "on") == 0;
        out->kind = FORK_DEBUG_EMPIRE_SWITCH;
    } else if (count >= 3 && strcmp(w[1], "emperor") == 0) {
        if (count == 4 && strcmp(w[2], "trust") == 0 && number(w[3], 0, 100, &out->value)) {
            out->kind = FORK_DEBUG_EMPEROR_TRUST;
        } else if (count == 4 && strcmp(w[2], "write") == 0) {
            strcpy(out->word, w[3]);
            out->kind = FORK_DEBUG_EMPEROR_WRITE;
        } else if (count == 3 && strcmp(w[2], "fail") == 0) {
            out->kind = FORK_DEBUG_EMPEROR_FAIL;
        }
    }
    return out->kind;
}
