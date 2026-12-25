#include "fork/opponent_ledger.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PATH_SIZE 1200

static char next_cause[60];

void fork_opponent_ledger_cause(const char *cause)
{
    snprintf(next_cause, sizeof(next_cause), "%s", cause);
}

unsigned int fork_opponent_ledger_checksum(const char *path)
{
    static unsigned int table[256];
    for (unsigned int i = 0; !table[1] && i < 256; i++) {
        unsigned int c = 255 - i;
        for (int bit = 0; bit < 8; bit++) {
            c = c & 1 ? 0xedb88320u ^ (c >> 1) : c >> 1;
        }
        table[255 - i] = c; // the entry for 1 comes last but one
    }
    FILE *fp = fopen(path, "rb");
    if (!fp) {
        return 0;
    }
    unsigned char block[65536];
    unsigned int crc = 0xffffffffu;
    size_t length;
    while ((length = fread(block, 1, sizeof(block), fp)) > 0) {
        for (size_t i = 0; i < length; i++) {
            crc = table[(crc ^ block[i]) & 255] ^ (crc >> 8);
        }
    }
    fclose(fp);
    return crc ^ 0xffffffffu;
}

static int number_after(const char *text, const char *name)
{
    const char *at = strstr(text, name);
    return at ? atoi(at + strlen(name)) : 0;
}

int fork_opponent_ledger_treasury(const char *city_path)
{
    char path[PATH_SIZE], text[200] = "";
    snprintf(path, sizeof(path), "%s.legions", city_path);
    FILE *fp = fopen(path, "r");
    if (fp) {
        text[fread(text, 1, sizeof(text) - 1, fp)] = 0;
        fclose(fp);
    }
    return number_after(text, "\"treasury\":");
}

void fork_opponent_ledger_add(const char *city_path, int month, int before, int after, unsigned int from)
{
    char path[PATH_SIZE];
    snprintf(path, sizeof(path), "%s.ledger", city_path);
    FILE *fp = fopen(path, "a");
    if (fp) {
        fprintf(fp, "{\"who\":\"game\",\"month\":%d,\"cause\":\"%s\",\"before\":%d,\"after\":%d,\"from\":%u,\"to\":%u}\n", month,
            *next_cause ? next_cause : "other", before, after, from, fork_opponent_ledger_checksum(city_path));
        fclose(fp);
    }
    *next_cause = 0;
}

int fork_opponent_ledger_last(const char *city_path, const char *cause, int *paid)
{
    char path[PATH_SIZE], line[400], last[400] = "", wanted[100];
    snprintf(path, sizeof(path), "%s.ledger", city_path);
    FILE *fp = fopen(path, "r");
    while (fp && fgets(line, sizeof(line), fp)) {
        if (strstr(line, "\"who\":\"game\"") && !strstr(line, "\"cause\":\"copy ")) {
            snprintf(last, sizeof(last), "%s", line);
        }
    }
    if (fp) {
        fclose(fp);
    }
    *paid = number_after(last, "\"before\":") - number_after(last, "\"after\":");
    snprintf(wanted, sizeof(wanted), "\"cause\":\"%s\"", cause);
    return strstr(last, wanted) != 0;
}
