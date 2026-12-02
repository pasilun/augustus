#include "fork/selftest.h"

#include "core/dir.h"
#include "core/file.h"
#include "core/log.h"
#include "core/string.h"
#include "fork/ai.h"
#include "fork/chronicle.h"
#include "fork/emperor.h"
#include "fork/meta.h"
#include "fork/version.h"
#include "game/file.h"
#include "game/time.h"
#include "game/tick.h"
#include "scenario/custom_messages.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SELFTEST_MONTHS 3
#define SELFTEST_FILE "fork_selftest.svx"
#define TICKS_PER_MONTH (50 * 16)

static int failures;

static void check(int ok, const char *what)
{
    log_info(ok ? "Fork selftest ok" : "Fork selftest FAILED", what, 0);
    printf("[fork selftest] %s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) {
        failures++;
    }
}

static int file_has_trailer(const char *filename)
{
    FILE *fp = fopen(filename, "rb");
    if (!fp) {
        return 0;
    }
    fseek(fp, 0, SEEK_END);
    long size = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    char *data = malloc(size > 0 ? size : 1);
    int found = 0;
    if (data && fread(data, 1, size, fp) == (size_t) size) {
        for (long i = 0; i + 4 <= size && !found; i++) {
            found = memcmp(data + i, "CEFK", 4) == 0 && i + 16 <= size;
        }
        // The META tag has to be inside the trailer
        long pos = 0;
        int meta = 0;
        for (long i = size - 4; i >= 0 && !meta; i--) {
            if (memcmp(data + i, "META", 4) == 0) {
                meta = 1;
                pos = i;
            }
        }
        found = found && meta && pos > 0;
    }
    free(data);
    fclose(fp);
    return found;
}

int fork_selftest_requested(void)
{
    const char *value = getenv("FORK_SELFTEST");
    return value && *value && strcmp(value, "0") != 0;
}

int fork_selftest_run(void)
{
    const char *scenario = getenv("FORK_SELFTEST_SCENARIO");
    if (!scenario || !*scenario) {
        scenario = "Valentia";
    }
    uint8_t name[FILE_NAME_MAX];
    string_copy(string_from_ascii(scenario), name, FILE_NAME_MAX);

    failures = 0;
    check(game_file_start_scenario_by_name(name), "start scenario");
    check(fork_meta_save_count() == 0, "new game has save count 0");
    check(strcmp(fork_meta_created_with(), FORK_VERSION) == 0, "new game created_with is the fork version");

    int start_months = game_time_total_months();
    int ticks = 0;
    while (game_time_total_months() < start_months + SELFTEST_MONTHS && ticks < TICKS_PER_MONTH * (SELFTEST_MONTHS + 1)) {
        game_tick_run();
        ticks++;
    }
    int months = game_time_total_months();
    check(months >= start_months + SELFTEST_MONTHS, "ran game months");

    int emperor = fork_emperor_ai_enabled();
    int letters = 0, chronicle = 0;
    if (emperor) {
        check(fork_ai_flush(120000), "AI worker finished");
        letters = fork_emperor_letters_sent();
        chronicle = fork_chronicle_count();
        check(letters >= 1, "the Emperor wrote a letter");
        check(custom_messages_count() >= letters, "letter is a custom message");
        check(chronicle >= 1 && fork_chronicle_get(chronicle - 1)->kind == FORK_CHRONICLE_LETTER,
            "letter is in the chronicle");
        if (letters) {
            const fork_chronicle_entry *entry = fork_chronicle_get(chronicle - 1);
            printf("[fork selftest] letter summary: %s\n", entry->text);
        }
    } else {
        printf("[fork selftest] Emperor AI off (no key or FORK_AI_PROVIDER), skipping letter checks\n");
    }

    const char *filename = dir_append_location(SELFTEST_FILE, PATH_LOCATION_SAVEGAME);
    check(game_file_write_saved_game(filename), "first save");
    check(fork_meta_save_count() == 1, "save count is 1 after first save");
    check(file_has_trailer(filename), "save file contains CEFK trailer with META");

    // A fresh scenario resets fork state, so a passing check below proves it came from the file
    check(game_file_start_scenario_by_name(name), "start scenario again");
    check(fork_meta_save_count() == 0, "fork state reset by new scenario");
    check(fork_chronicle_count() == 0, "chronicle reset by new scenario");

    check(game_file_load_saved_game(filename) == FILE_LOAD_SUCCESS, "load saved game");
    check(game_time_total_months() == months, "game time restored");
    check(fork_meta_save_count() == 1, "META save count restored from file");
    check(strcmp(fork_meta_created_with(), FORK_VERSION) == 0, "META created_with restored from file");
    check(fork_chronicle_count() == chronicle, "chronicle restored from file");
    check(fork_emperor_letters_sent() == letters, "Emperor state restored from file");

    check(game_file_write_saved_game(filename), "second save");
    check(fork_meta_save_count() == 2, "save count is 2 after second save");
    check(game_file_load_saved_game(filename) == FILE_LOAD_SUCCESS, "load second save");
    check(fork_meta_save_count() == 2, "META save count 2 restored from file");

    remove(filename);
    printf("[fork selftest] %s\n", failures ? "FAILED" : "PASSED");
    return failures ? 1 : 0;
}
