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
    if (count >= 4 && strcmp(w[1], "citizen") == 0) {
        int n;
        if (!number(w[2], 1, 99, &n)) {
            return out->kind;
        }
        out->index = n - 1;
        if (strcmp(w[3], "mood") == 0 && (count == 5 || count == 6) && number(w[4], 0, 100, &out->value) &&
            (count == 5 || number(w[5], 0, 99, &out->value2))) {
            out->kind = FORK_DEBUG_CITIZEN_MOOD;
        } else if (strcmp(w[3], "do") == 0 && count == 5) {
            strcpy(out->word, w[4]);
            out->kind = FORK_DEBUG_CITIZEN_DO;
        }
    } else if (count == 4 && strcmp(w[1], "citizens") == 0 && strcmp(w[2], "quiet") == 0 &&
        (strcmp(w[3], "on") == 0 || strcmp(w[3], "off") == 0)) {
        out->value = strcmp(w[3], "on") == 0;
        out->kind = FORK_DEBUG_CITIZENS_QUIET;
    } else if (count == 3 && strcmp(w[1], "citizens") == 0 && strcmp(w[2], "list") == 0) {
        out->kind = FORK_DEBUG_CITIZENS_LIST;
    } else if (count == 3 && strcmp(w[1], "holdings") == 0 &&
        (strcmp(w[2], "on") == 0 || strcmp(w[2], "off") == 0)) {
        out->value = strcmp(w[2], "on") == 0;
        out->kind = FORK_DEBUG_HOLDINGS_SWITCH;
    } else if (count == 3 && strcmp(w[1], "holding") == 0 && strcmp(w[2], "grant") == 0) {
        out->kind = FORK_DEBUG_HOLDING_GRANT;
    } else if (count == 3 && strcmp(w[1], "holding") == 0 && strcmp(w[2], "audit") == 0) {
        out->kind = FORK_DEBUG_HOLDING_AUDIT;
    } else if ((count == 4 || count == 5) && strcmp(w[1], "holding") == 0) {
        int n;
        if (!number(w[2], 1, 9, &n)) {
            return out->kind;
        }
        out->index = n - 1;
        if (count == 5 && strcmp(w[3], "loyalty") == 0 && number(w[4], 0, 100, &out->value)) {
            out->kind = FORK_DEBUG_HOLDING_LOYALTY;
        } else if (count == 5 && strcmp(w[3], "mood") == 0 && number(w[4], 0, 100, &out->value)) {
            out->kind = FORK_DEBUG_HOLDING_MOOD;
        } else if (count == 4 && strcmp(w[3], "plan") == 0) {
            out->kind = FORK_DEBUG_HOLDING_PLAN;
        }
    } else if (count >= 3 && strcmp(w[1], "oldcity") == 0) {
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
        } else if (count == 5 && strcmp(w[2], "threat") == 0 && number(w[4], 1, 3, &out->value2)) {
            out->value = strcmp(w[3], "fire") == 0 ? 1 : strcmp(w[3], "sickness") == 0 ? 2 :
                strcmp(w[3], "levy") == 0 ? 3 : 0;
            if (out->value) {
                out->kind = FORK_DEBUG_OLDCITY_THREAT;
            }
        } else if (count == 3 && strcmp(w[2], "kill") == 0) {
            out->kind = FORK_DEBUG_OLDCITY_KILL;
        } else if (count == 3 && strcmp(w[2], "status") == 0) {
            out->kind = FORK_DEBUG_OLDCITY_STATUS;
        }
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
