#include "fork/selftest.h"

#include "city/emperor.h"
#include "city/finance.h"
#include "city/victory.h"
#include "city/message.h"
#include "city/ratings.h"
#include "core/dir.h"
#include "core/file.h"
#include "core/log.h"
#include "core/string.h"
#include "fork/ai.h"
#include "figure/figure.h"
#include "figure/type.h"
#include "core/buffer.h"
#include "core/encoding.h"
#include "scenario/property.h"
#include "fork/simulate.h"
#include "fork/screens.h"
#include "building/storage.h"
#include "map/building.h"
#include "map/terrain.h"
#include "map/grid.h"
#include "fork/controls.h"
#include "city/labor.h"
#include "city/festival.h"
#include "city/resource.h"
#include "building/properties.h"
#include "game/resource.h"
#include "fork/playlog.h"
#include "scenario/property.h"
#include "building/building.h"
#include "city/population.h"
#include "city/data_private.h"
#include "city/festival.h"
#include "city/sentiment.h"
#include "fork/fork.h"
#include "fork/meta.h"
#include "fork/version.h"
#include "game/cheats.h"
#include "game/file.h"
#include "game/time.h"
#include "game/campaign.h"
#include "building/warehouse.h"
#include "city/population.h"
#include "city/resource.h"
#include "fork/meta.h"
#include "fork/save_ext.h"
#include "core/buffer.h"
#include "game/tick.h"
#include "core/lang.h"
#include "game/resource.h"
#include "scenario/custom_messages.h"
#include "scenario/event/controller.h"
#include "scenario/request.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define SELFTEST_MONTHS 3
#define SELFTEST_FILE "fork_selftest.svx"
#define TICKS_PER_MONTH (50 * 16)

static int failures;
static void (*pump_events)(void);

/** Lets the window answer the desktop, so it is not flagged as hung while the test runs */
static void pump(void)
{
    if (pump_events) {
        pump_events();
    }
}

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

static void run_months(int count)
{
    int target = game_time_total_months() + count;
    for (int ticks = 0; game_time_total_months() < target && ticks < TICKS_PER_MONTH * (count + 1); ticks++) {
        game_tick_run();
        if (ticks % 50 == 0) {
            pump();
        }
    }
}

// The governor's screens as text (screens.c) on the grown city: every screen draws, within its bounds
static void run_screens(void)
{
    static const char *LOOKS[] = {
        "chief", "labour", "military", "imperial", "ratings", "trade", "population", "health", "education",
        "entertainment", "religion", "finance", "housing", "risk", "supply", "overlay water", "overlay fire", "overlay damage", "overlay crime",
        "overlay desirability", "overlay tax", "overlay problems", "overlay temple_ceres", "overlay market",
        "overlay school", "overlay doctor", "overlay theater", "overlay religion", "map", "stores", "routes"
    };
    static char buf[16384];
    int all_drawn = 1, all_fit = 1;
    for (size_t i = 0; i < sizeof(LOOKS) / sizeof(LOOKS[0]); i++) {
        screen_look look;
        char error[160];
        buf[0] = 0;
        if (!screens_parse_look(LOOKS[i], &look, error, sizeof(error)) || screens_render(&look, buf, sizeof(buf)) <= 0) {
            printf("[fork selftest] screen '%s' drew nothing\n", LOOKS[i]);
            all_drawn = 0;
        }
        if (strlen(buf) > 6000) {
            printf("[fork selftest] screen '%s' is %d characters\n", LOOKS[i], (int) strlen(buf));
            all_fit = 0;
        }
    }
    check(all_drawn, "screens: every advisor, overlay and list draws as text");
    check(all_fit, "screens: each screen stays under 6,000 characters");
    // A house's info panel and the top bar
    building *house = 0;
    for (int i = 1; i < building_count() && !house; i++) {
        building *b = building_get(i);
        if (b->state == BUILDING_STATE_IN_USE && b->house_size && b->house_population > 0) {
            house = b;
        }
    }
    if (house) {
        char text[32];
        snprintf(text, sizeof(text), "building %d %d", house->x, house->y);
        screen_look look;
        buf[0] = 0;
        check(screens_parse_look(text, &look, 0, 0) && screens_render(&look, buf, sizeof(buf)) > 0 &&
            strstr(buf, "people") != 0, "screens: a house's panel shows its people");
    }
    buf[0] = 0;
    int seen = -1;
    screens_top_bar(buf, sizeof(buf), &seen);
    check(strstr(buf, "TOP BAR") != 0 && strstr(buf, "Win conditions") != 0, "screens: the top bar draws");
    int again = seen;
    buf[0] = 0;
    screens_top_bar(buf, sizeof(buf), &seen);
    check(seen == again && strstr(buf, "Messages since your last turn: none") != 0,
        "screens: messages already shown are not shown again");
}

// The governor's controls (controls.c) on the grown city: each order does what the player's click does
static void run_controls(void)
{
    static char report[4096];
    check(strstr(controls_menu(), "temple_ceres") != 0 && strstr(controls_menu(), "SECTOR:") != 0,
        "controls: the orders sheet lists the province's buildings and the labour sectors");
    // A well on rock is refused with a reason and the plots where it fits; then built at the first of them
    int rx = -1, ry = -1;
    for (int y = 0; y < map_grid_height() && rx < 0; y++) {
        for (int x = 0; x < map_grid_width() && rx < 0; x++) {
            if (map_terrain_is(map_grid_offset(x, y), TERRAIN_ROCK)) {
                rx = x;
                ry = y;
            }
        }
    }
    char order[256];
    snprintf(order, sizeof(order), "{\"orders\":[{\"do\":\"build\",\"what\":\"well\",\"x\":%d,\"y\":%d}]}", rx, ry);
    controls_execute(order, report, sizeof(report));
    const char *at = strstr(report, "it fits at (");
    check(rx >= 0 && strstr(report, "not built: rock") != 0, "controls: a building on rock is refused with the reason");
    if (at) {
        int fx = -1, fy = -1;
        sscanf(at, "it fits at (%d,%d)", &fx, &fy);
        int treasury = city_finance_treasury();
        snprintf(order, sizeof(order), "{\"orders\":[{\"do\":\"build\",\"what\":\"well\",\"x\":%d,\"y\":%d}]}", fx, fy);
        controls_execute(order, report, sizeof(report));
        int id = map_building_at(map_grid_offset(fx, fy));
        check(id && building_get(id)->type == BUILDING_WELL && city_finance_treasury() < treasury,
            "controls: a suggested plot takes the building, and it is paid for");
    } else {
        check(0, "controls: the refusal names plots where it fits");
    }
    controls_execute("{\"orders\":[{\"do\":\"labour\",\"sector\":\"water\",\"priority\":1}]}", report,
        sizeof(report));
    check(city_labor_category(3)->priority == 1, "controls: labour priority goes to the water sector");
    controls_execute("{\"orders\":[{\"do\":\"labour\",\"sector\":\"water\",\"priority\":0}]}", report,
        sizeof(report));
    check(city_labor_category(3)->priority == 0, "controls: a labour priority can be removed");
    controls_execute("{\"orders\":[{\"do\":\"tax\",\"value\":9}]}", report, sizeof(report));
    check(city_finance_tax_percentage() == 9, "controls: tax");
    building *store = 0;
    for (int i = 1; i < building_count() && !store; i++) {
        building *b = building_get(i);
        if (b->state == BUILDING_STATE_IN_USE && b->type == BUILDING_WAREHOUSE) {
            store = b;
        }
    }
    if (store) {
        snprintf(order, sizeof(order), "{\"orders\":[{\"do\":\"storage\",\"x\":%d,\"y\":%d,\"good\":\"pottery\","
            "\"set\":\"refuse\"}]}", store->x, store->y);
        controls_execute(order, report, sizeof(report));
        check(building_storage_get_state(store, RESOURCE_POTTERY, 0) == BUILDING_STORAGE_STATE_NOT_ACCEPTING,
            "controls: a warehouse order refuses a good");
    }
    building *work = 0;
    for (int i = 1; i < building_count() && !work; i++) {
        building *b = building_get(i);
        if (b->state == BUILDING_STATE_IN_USE && b->type == BUILDING_PREFECTURE) {
            work = b;
        }
    }
    if (work) {
        snprintf(order, sizeof(order), "{\"orders\":[{\"do\":\"switch\",\"x\":%d,\"y\":%d,\"on\":false}]}",
            work->x, work->y);
        controls_execute(order, report, sizeof(report));
        int off = work->state == BUILDING_STATE_MOTHBALLED;
        snprintf(order, sizeof(order), "{\"orders\":[{\"do\":\"switch\",\"x\":%d,\"y\":%d,\"on\":true}]}",
            work->x, work->y);
        controls_execute(order, report, sizeof(report));
        check(off && work->state == BUILDING_STATE_IN_USE, "controls: a workplace switches off and on again");
    }
    if (!city_festival_is_planned()) {
        controls_execute("{\"orders\":[{\"do\":\"festival\",\"god\":\"venus\",\"size\":\"small\"}]}", report,
            sizeof(report));
        check(city_festival_is_planned(), "controls: a small festival for Venus is planned");
    }
    controls_execute("{\"orders\":[{\"do\":\"build\",\"what\":\"palace_of_caesar\",\"x\":1,\"y\":1},"
        "{\"do\":\"dance\"}]}", report, sizeof(report));
    check(strstr(report, "no building called") != 0 && strstr(report, "not an order") != 0,
        "controls: unknown buildings and orders are refused by name");
}

static void check_playlog(void)
{
    const char *path = fork_playlog_path();
    FILE *fp = path && *path ? fopen(path, "r") : 0;
    check(fp != 0, "the play log file exists");
    if (!fp) {
        return;
    }
    static const char *EVENTS[] = { "game_started", "month",
        "game_saved" };
    int found[sizeof(EVENTS) / sizeof(EVENTS[0])] = { 0 };
    char line[2048];
    int lines = 0, malformed = 0;
    while (fgets(line, sizeof(line), fp)) {
        size_t length = strlen(line);
        lines++;
        if (length < 3 || line[0] != '{' || line[length - 1] != '\n' || line[length - 2] != '}') {
            malformed++;
        }
        for (size_t i = 0; i < sizeof(EVENTS) / sizeof(EVENTS[0]); i++) {
            char key[64];
            snprintf(key, sizeof(key), "\"event\":\"%s\"", EVENTS[i]);
            found[i] += strstr(line, key) != 0;
        }
    }
    fclose(fp);
    printf("[fork selftest] play log: %d lines in %s\n", lines, path);
    check(lines > 0 && malformed == 0, "every play log line is one JSON object");
    for (size_t i = 0; i < sizeof(EVENTS) / sizeof(EVENTS[0]); i++) {
        char what[96];
        snprintf(what, sizeof(what), "the play log has a %s line", EVENTS[i]);
        check(found[i] > 0, what);
    }
}

/**
 * A grown city for the tests: set FORK_SELFTEST_CITY to a saved game's file name.
 */
static int count_buildings(building_type from, building_type to)
{
    int count = 0;
    for (building_type type = from; type <= to; type++) {
        for (building *b = building_first_of_type(type); b; b = b->next_of_type) {
            count += b->state == BUILDING_STATE_IN_USE;
        }
    }
    return count;
}

static void print_city(void)
{
    int workshops = 0;
    for (int r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        building_type type = resource_get_data(r)->industry;
        if (type != BUILDING_NONE) {
            workshops += count_buildings(type, type);
        }
    }
    printf("[fork selftest] city: population %d, markets %d, warehouses %d, temples %d, industries %d, villas %d\n",
        city_population(), count_buildings(BUILDING_MARKET, BUILDING_MARKET),
        count_buildings(BUILDING_WAREHOUSE, BUILDING_WAREHOUSE),
        count_buildings(BUILDING_SMALL_TEMPLE_CERES, BUILDING_LARGE_TEMPLE_VENUS), workshops,
        count_buildings(BUILDING_HOUSE_SMALL_VILLA, BUILDING_HOUSE_LUXURY_PALACE));
}

/** The screens and controls tests run in a grown city: FORK_SELFTEST_CITY names a saved game */
static void load_grown_city(void)
{
    const char *city = getenv("FORK_SELFTEST_CITY");
    if (city && *city) {
        check(game_file_load_saved_game(dir_get_file_at_location(city, PATH_LOCATION_SAVEGAME)) == FILE_LOAD_SUCCESS,
            "load the grown city");
        print_city();
    }
}

int fork_selftest_requested(void)
{
    const char *value = getenv("FORK_SELFTEST");
    return (value && *value && strcmp(value, "0") != 0) || fork_simulate_requested();
}

int fork_selftest_run(void (*pump_window_events)(void))
{
    if (fork_simulate_requested()) {
        return fork_simulate_run(pump_window_events); // the experiment shares the self-test's door
    }
    pump_events = pump_window_events;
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
    run_months(SELFTEST_MONTHS);
    int months = game_time_total_months();
    check(months >= start_months + SELFTEST_MONTHS, "ran game months");

    load_grown_city();
    const char *grown = getenv("FORK_SELFTEST_CITY");
    if (grown && *grown) {
        run_screens();
        run_controls();
    }
    months = game_time_total_months();

    // Scenario texts and formulas must survive the round trip without gaining an empty slot
    unsigned int text_id = scenario_text_get_new(string_from_ascii("fork selftest text"));
    unsigned int formula_id = scenario_formula_add(string_from_ascii("7"), 0, 10);

    // A loaded city brings its own save count, so count from there
    int saves = fork_meta_save_count();
    const char *filename = dir_append_location(SELFTEST_FILE, PATH_LOCATION_SAVEGAME);
    check(game_file_write_saved_game(filename), "first save");
    check(fork_meta_save_count() == saves + 1, "save count goes up by one with the first save");
    check(file_has_trailer(filename), "save file contains CEFK trailer with META");

    // A fresh scenario resets fork state, so a passing check below proves it came from the file
    check(game_file_start_scenario_by_name(name), "start scenario again");
    check(fork_meta_save_count() == 0, "fork state reset by new scenario");

    check(game_file_load_saved_game(filename) == FILE_LOAD_SUCCESS, "load saved game");
    check(game_time_total_months() == months, "game time restored");
    check(fork_meta_save_count() == saves + 1, "META save count restored from file");
    check(strcmp(fork_meta_created_with(), FORK_VERSION) == 0, "META created_with restored from file");
    const uint8_t *text = scenario_text_get_text(text_id);
    check(text && strcmp((const char *) text, "fork selftest text") == 0, "scenario text restored from file");
    const uint8_t *formula = scenario_formula_get_string(formula_id);
    check(formula && strcmp((const char *) formula, "7") == 0, "scenario formula restored from file");
    check(scenario_text_get_new(string_from_ascii("next")) == text_id + 1, "loading adds no empty scenario text");
    check(scenario_formula_add(string_from_ascii("1"), 0, 10) == formula_id + 1, "loading adds no empty formula");

    check(game_file_write_saved_game(filename), "second save");
    check(fork_meta_save_count() == saves + 2, "save count goes up by one with the second save");
    check(game_file_load_saved_game(filename) == FILE_LOAD_SUCCESS, "load second save");
    check(fork_meta_save_count() == saves + 2, "META save count after the second save restored from file");

    remove(filename);
    check_playlog();
    printf("[fork selftest] %s\n", failures ? "FAILED" : "PASSED");
    return failures ? 1 : 0;
}
