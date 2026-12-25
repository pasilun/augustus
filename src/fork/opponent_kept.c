#include "fork/opponent_kept.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define PATH_SIZE 1200

static char turn[FORK_OPPONENT_TURN];
static int turn_back;

static const char *PARTS[] = { "svx", "legions", "memory", "mind" };
#define NUM_PARTS 4

void fork_opponent_turn_new(int back)
{
    static int count;
    snprintf(turn, sizeof(turn), "%d-%ld-%d", (int) getpid(), (long) time(0), ++count);
    turn_back = back;
}

void fork_opponent_turn_set(const char *text)
{
    snprintf(turn, sizeof(turn), "%s", text);
    turn_back = 0;
}

const char *fork_opponent_turn(void)
{
    return turn;
}

int fork_opponent_turn_back(void)
{
    return turn_back;
}

// under another name first: the old file or the new one is there, never a part. @return 0 if it can't be read or written
static int copy(const char *from, const char *to)
{
    char temporary[PATH_SIZE + 10], block[65536];
    snprintf(temporary, sizeof(temporary), "%s.new", to);
    FILE *in = fopen(from, "rb");
    FILE *out = in ? fopen(temporary, "wb") : 0;
    int ok = out != 0;
    size_t length;
    while (ok && (length = fread(block, 1, sizeof(block), in)) > 0) {
        ok = fwrite(block, 1, length, out) == length;
    }
    ok = ok && !ferror(in);
    if (in) {
        fclose(in);
    }
    if (out) {
        ok = fclose(out) == 0 && ok;
    }
    if (out && (!ok || rename(temporary, to) != 0)) {
        remove(temporary);
        ok = 0;
    }
    return ok;
}

static void read_line(const char *path, char *text, int size)
{
    *text = 0;
    FILE *fp = fopen(path, "r");
    if (fp) {
        if (!fgets(text, size, fp)) {
            *text = 0;
        }
        fclose(fp);
    }
    text[strcspn(text, "\n")] = 0;
}

static void part_path(char *path, const char *folder, const char *city, int number, int part)
{
    snprintf(path, PATH_SIZE, "%skept/%s/%d.%s", folder, city, number, PARTS[part]);
}

// how many copies there are, the lowest and the highest number
static int count_kept(const char *folder, const char *city, int *lowest, int *highest)
{
    char path[PATH_SIZE];
    int count = 0;
    *lowest = *highest = 0;
    snprintf(path, sizeof(path), "%skept/%s", folder, city);
    DIR *dir = opendir(path);
    for (struct dirent *entry; dir && (entry = readdir(dir));) {
        char *end;
        long number = strtol(entry->d_name, &end, 10);
        if (number > 0 && !strcmp(end, ".svx")) {
            count++;
            *lowest = !*lowest || number < *lowest ? (int) number : *lowest;
            *highest = number > *highest ? (int) number : *highest;
        }
    }
    if (dir) {
        closedir(dir);
    }
    return count;
}

static void copy_memory(const char *folder, const char *city, int number)
{
    static const char *NAMES[] = { "memory.pickle", "mind.json" };
    char path[PATH_SIZE], own[PATH_SIZE], known[FORK_OPPONENT_TURN], from[PATH_SIZE], to[PATH_SIZE];
    snprintf(path, sizeof(path), "%sstate", folder); // the program's folder, written by it
    read_line(path, own, 1000);
    snprintf(path, sizeof(path), "%.1000s/%.100s/turn", own, city);
    read_line(path, known, sizeof(known));
    int stale = turn_back && strcmp(known, turn); // it hasn't gone back yet itself: its memory is still the old one
    for (int i = 0; i < 2; i++) {
        if (stale) {
            part_path(from, folder, city, turn_back, 2 + i);
        } else {
            snprintf(from, sizeof(from), "%.1000s/%.100s/%s", own, city, NAMES[i]);
        }
        part_path(to, folder, city, number, 2 + i);
        if (stale || *own) {
            copy(from, to); // none if the program has never played his city
        }
    }
}

int fork_opponent_kept_keep(const char *folder, const char *city)
{
    char from[PATH_SIZE], to[PATH_SIZE];
    int lowest, number;
    snprintf(to, sizeof(to), "%skept", folder);
    mkdir(to, 0755);
    snprintf(to, sizeof(to), "%skept/%s", folder, city);
    mkdir(to, 0755);
    int count = count_kept(folder, city, &lowest, &number);
    number++;
    copy_memory(folder, city, number);
    snprintf(from, sizeof(from), "%s%s.legions", folder, city);
    part_path(to, folder, city, number, 1);
    copy(from, to);
    snprintf(from, sizeof(from), "%s%s", folder, city);
    part_path(to, folder, city, number, 0);
    if (!copy(from, to)) {
        return 0;
    }
    for (count++; count > FORK_OPPONENT_KEPT; count--) {
        for (int i = 0; i < NUM_PARTS; i++) {
            part_path(to, folder, city, lowest, i);
            remove(to);
        }
        count_kept(folder, city, &lowest, &number);
    }
    count_kept(folder, city, &lowest, &number);
    return number;
}

int fork_opponent_kept_restore(const char *folder, const char *city, int number)
{
    char from[PATH_SIZE], to[PATH_SIZE];
    int lowest, highest;
    if (!count_kept(folder, city, &lowest, &highest)) {
        return 0;
    }
    part_path(from, folder, city, number, 0);
    if (number <= 0 || access(from, R_OK) != 0) {
        number = lowest;
        part_path(from, folder, city, number, 0);
    }
    snprintf(to, sizeof(to), "%s%s", folder, city);
    if (!copy(from, to)) {
        return 0;
    }
    part_path(from, folder, city, number, 1);
    snprintf(to, sizeof(to), "%s%s.legions", folder, city);
    copy(from, to);
    return number;
}
