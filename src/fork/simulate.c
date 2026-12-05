#include "fork/simulate.h"

#include "fork/holding_child.h"
#include "fork/holding_sim.h"

#include "building/building.h"
#include "building/type.h"
#include "building/properties.h"
#include "city/figures.h"
#include "city/finance.h"
#include "city/health.h"
#include "city/labor.h"
#include "city/population.h"
#include "city/resource.h"
#include "city/sentiment.h"
#include "core/dir.h"
#include "game/file.h"
#include "core/config.h"
#include "core/random.h"
#include "core/time.h"
#include "game/settings.h"
#include "game/tick.h"
#include "game/time.h"
#include "graphics/window.h"
#include "scenario/invasion.h"
#include "window/city.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <time.h>

/*
 * Experiment (5 December): can an old city run as a holding in a second, invisible copy of the game?
 *
 * FORK_SIMULATE=<save> FORK_SIM_MONTHS=12: loads the save without a window to look at and plays it at full
 * speed with nobody governing, printing one JSON line a month: people by house level, ruins, fires,
 * treasury, mood, work and food, and how long the month took. Entered through the self-test's door, so
 * no upstream hook.
 *
 * FORK_FRAMELOG=<save> FORK_FRAMELOG_SECONDS=60: the other side: a normal game at normal speed on that save,
 * printing its frame times every five seconds, to see whether a background copy makes it stutter.
 */

static double now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1000000.0;
}

static long peak_kb(void)
{
    struct rusage usage;
    getrusage(RUSAGE_SELF, &usage);
#ifdef __APPLE__
    return usage.ru_maxrss / 1024; // bytes on macOS
#else
    return usage.ru_maxrss;        // kilobytes on Linux
#endif
}

typedef struct {
    int people[5];      /**< tents and shacks, casae, insulae, villas, palaces */
    int houses;
    int buildings;
    int ruins;
    int burning;
} city_census;

static void census(city_census *c)
{
    memset(c, 0, sizeof(*c));
    for (int i = 1; i < building_count(); i++) {
        building *b = building_get(i);
        if (b->state == BUILDING_STATE_RUBBLE) {
            c->ruins++;
            continue;
        }
        if (b->state != BUILDING_STATE_IN_USE) {
            continue;
        }
        if (b->type == BUILDING_BURNING_RUIN) {
            c->burning++;
            continue;
        }
        c->buildings++;
        if (b->type >= BUILDING_HOUSE_SMALL_TENT && b->type <= BUILDING_HOUSE_LUXURY_PALACE) {
            int level = b->type - BUILDING_HOUSE_SMALL_TENT;
            int group = level < 6 ? 0 : level < 8 ? 1 : level < 12 ? 2 : level < 16 ? 3 : 4;
            c->people[group] += b->house_population;
            c->houses++;
        }
    }
}

static int city_count_prefect_workers(void)
{
    int workers = 0;
    for (building *b = building_first_of_type(BUILDING_PREFECTURE); b; b = b->next_of_type) {
        if (b->state == BUILDING_STATE_IN_USE) {
            workers += b->num_workers;
        }
    }
    return workers;
}

static void print_month(int month, double ms)
{
    city_census c;
    census(&c);
    printf("{\"month\":%d,\"ms\":%.1f,\"peak_kb\":%ld,\"population\":%d,\"tents\":%d,\"casae\":%d,\"insulae\":%d,"
        "\"villas\":%d,\"palaces\":%d,\"houses\":%d,\"buildings\":%d,\"ruins\":%d,\"burning\":%d,\"treasury\":%d,"
        "\"mood\":%d,\"unemployed\":%d,\"idle\":%d,\"food_months\":%d,\"enemies\":%d,\"prefects\":%d,"
        "\"health\":%d}\n", month, ms, peak_kb(), city_population(), c.people[0],
        c.people[1], c.people[2], c.people[3], c.people[4], c.houses, c.buildings, c.ruins, c.burning,
        city_finance_treasury(), city_sentiment(), city_labor_unemployment_percentage(),
        city_labor_workers_unemployed(), city_resource_food_supply_months(), city_figures_enemies(),
        city_count_prefect_workers(), city_health());
    fflush(stdout);
}

static time_millis background_clock = 1;

void fork_background_setup(void)
{
    // A background city keeps its own clock and seed, so the same save always plays out the same way. The
    // game's own clock only moves in the frame loop; frozen, it made house evolution skip every house
    // ("already updated this millisecond") after the first tick.
    // Never touch the player's files: no monthly autosave.svx, no yearly autosave (which also writes the
    // config). Changed in memory only; a background run exits without saving settings.
    if (setting_monthly_autosave()) {
        setting_toggle_monthly_autosave();
    }
    config_set(CONFIG_GP_CH_YEARLY_AUTOSAVE, 0);
    random_fix_stdlib_seed(1);
    background_clock = 1;
    time_set_millis(background_clock);
}

void fork_background_run_month(void (*pump_window_events)(void))
{
    int target = game_time_total_months() + 1;
    for (int ticks = 0; game_time_total_months() < target && ticks < 2000; ticks++) {
        background_clock += 10;
        time_set_millis(background_clock);
        game_tick_run();
        if (ticks % 200 == 0 && pump_window_events) {
            pump_window_events();
        }
    }
}

int fork_simulate_requested(void)
{
    const char *value = getenv("FORK_SIMULATE");
    return value && *value;
}

// Prototype (a) for holdings v3: can a background city rebuild its ruins with the game's own repair, no screen?
// FORK_SIM_REPAIR_AT=<month>: at that month repair every ruin the game would let the player repair.
static void repair_all_ruins(void)
{
    int treasury = city_finance_treasury();
    int asked = 0, repaired = 0, cost = 0;
    for (int i = 1; i < building_count(); i++) {
        building *b = building_get(i);
        if (b->state != BUILDING_STATE_RUBBLE || !b->grid_offset) {
            continue;
        }
        asked++;
        int spent = building_repair_at(b->grid_offset);
        if (spent > 0) {
            repaired++;
            cost += spent;
        }
    }
    printf("{\"repair\":true,\"ruins\":%d,\"repaired\":%d,\"cost\":%d,\"treasury_before\":%d,\"after\":%d}\n",
        asked, repaired, cost, treasury, city_finance_treasury());
}

// Experiment for holdings v3: a governor by rule, the floor Haiku must beat (FORK_SIM_GOVERNOR=1, each quarter).
// Labour: prefects, food, engineers, water first. Rebuild every ruined house (houses bring workers back); any
// other ruin only while idle workers can staff it; the rest is let go. The game does and charges everything.
enum { SIM_LABOR_FOOD = 2, SIM_LABOR_ENGINEERING = 3, SIM_LABOR_WATER = 4, SIM_LABOR_PREFECTURES = 5 }; // labor.c

static void rule_governor_quarter(void)
{
    city_labor_set_priority(SIM_LABOR_PREFECTURES, 1);
    city_labor_set_priority(SIM_LABOR_FOOD, 2);
    city_labor_set_priority(SIM_LABOR_ENGINEERING, 3);
    city_labor_set_priority(SIM_LABOR_WATER, 4);
    int spare = city_labor_workers_unemployed();
    int houses = 0, others = 0, let_go = 0, cost = 0;
    for (int pass = 0; pass < 2; pass++) { // houses first
        for (int i = 1; i < building_count(); i++) {
            building *b = building_get(i);
            if (b->state != BUILDING_STATE_RUBBLE || !b->grid_offset) {
                continue;
            }
            building_type type = b->data.rubble.og_type ? b->data.rubble.og_type : b->type;
            int is_house = building_is_house(type) || type == BUILDING_HOUSE_VACANT_LOT;
            if (is_house != (pass == 0)) {
                continue;
            }
            int needs = is_house ? 0 : model_get_building(type)->laborers;
            if (needs > spare) {
                let_go++;
                continue;
            }
            int spent = building_repair_at(b->grid_offset);
            if (spent > 0) {
                spare -= needs;
                cost += spent;
                if (is_house) {
                    houses++;
                } else {
                    others++;
                }
            }
        }
    }
    printf("{\"governor\":true,\"houses\":%d,\"others\":%d,\"let_go\":%d,\"cost\":%d}\n",
        houses, others, let_go, cost);
}

// Holdings v3 growth test (FORK_SIM_BUILD=1): each quarter a rule governor places the most useful building from
// the game-checked options, if the treasury allows. Prints what it chose; the monthly lines show idle workers.
static void build_quarter(void)
{
    holding_growth_option options[HOLDING_SIM_MAX_OPTIONS];
    double start = now_ms();
    int n = holding_sim_growth_options(options, HOLDING_SIM_MAX_OPTIONS);
    double search_ms = now_ms() - start;
    int cost = 0;
    building_type type = BUILDING_NONE;
    for (int i = 0; i < n && !cost; i++) {
        for (int p = 0; p < options[i].plots && !cost; p++) {
            cost = holding_sim_build(&options[i], p);
            type = options[i].type;
        }
    }
    printf("{\"build\":true,\"options\":%d,\"type\":%d,\"cost\":%d,\"first\":%d,\"plots\":%d,\"search_ms\":%.0f}\n", n,
        cost ? (int) type : 0, cost, n ? (int) options[0].type : 0, n ? options[0].plots : 0, search_ms);
}

// FORK_SIM_THREAT=<kind>:<severity>:<month>, kind fire_season, sickness or grain_levy; FORK_SIM_PREPARE=1 makes
// the governor prepare for it the quarter before.
static holding_threat parse_threat(const char *text, int *severity, int *month)
{
    *severity = 2;
    *month = -1;
    if (!text) {
        return HOLDING_THREAT_NONE;
    }
    for (int k = 1; k < HOLDING_THREAT_COUNT; k++) {
        size_t len = strlen(holding_threat_name(k));
        if (strncmp(text, holding_threat_name(k), len) == 0) {
            if (sscanf(text + len, ":%d:%d", severity, month) < 2) {
                *month = 3;
            }
            return k;
        }
    }
    return HOLDING_THREAT_NONE;
}

int fork_simulate_run(void (*pump_window_events)(void))
{
    const char *save = getenv("FORK_SIMULATE");
    const char *months_text = getenv("FORK_SIM_MONTHS");
    int months = months_text ? atoi(months_text) : 12;
    if (fork_holding_child_requested()) {
        return fork_holding_child_run(pump_window_events); // holdings v3: an old city, played for the game
    }
    double start = now_ms();
    fork_background_setup();
    int no_invasions = getenv("FORK_SIM_NO_INVASIONS") != 0; // design A: the empire raises a holding's threats
    int rule_governor = getenv("FORK_SIM_GOVERNOR") != 0;
    int rule_builder = getenv("FORK_SIM_BUILD") != 0;
    int prepare = getenv("FORK_SIM_PREPARE") != 0;
    int threat_severity, threat_month;
    holding_threat threat = parse_threat(getenv("FORK_SIM_THREAT"), &threat_severity, &threat_month);
    holding_threat_state threat_state = { 0 };
    if (game_file_load_saved_game(dir_get_file_at_location(save, PATH_LOCATION_SAVEGAME)) != FILE_LOAD_SUCCESS) {
        printf("{\"error\":\"cannot load %s\"}\n", save);
        return 1;
    }
    printf("{\"loaded\":\"%s\",\"ms\":%.1f,\"peak_kb\":%ld}\n", save, now_ms() - start, peak_kb());
    if (no_invasions) {
        scenario_invasion_clear();
    }
    if (getenv("FORK_SIM_NO_HERDS")) {
        printf("{\"herds_removed\":%d}\n", holding_sim_remove_herds());
    }
    print_month(0, 0);
    const char *repair_text = getenv("FORK_SIM_REPAIR_AT");
    int repair_at = repair_text ? atoi(repair_text) : -1;
    const char *every_text = getenv("FORK_SIM_REPAIR_EVERY"); // months between repairs: a governor's quarter
    int repair_every = every_text ? atoi(every_text) : 0;
    for (int m = 1; m <= months; m++) {
        if (rule_governor && (m - 1) % 3 == 0) {
            rule_governor_quarter();
        }
        if (getenv("FORK_SIM_NO_HERDS") && (m - 1) % 3 == 0) {
            holding_sim_remove_herds(); // in case the map brings new ones
        }
        if (rule_builder && (m - 1) % 3 == 0) {
            build_quarter();
        }
        if (threat && prepare && m - 1 == threat_month - 3) {
            holding_sim_prepare(threat);
            holding_growth_option o;
            int cost = 0, grain = 0;
            for (int k = 0; k < 2 && holding_sim_prepare_option(threat, &o); k++) { // two of them
                cost += holding_sim_build(&o, 0);
            }
            if (threat == HOLDING_THREAT_GRAIN_LEVY) {
                grain = holding_sim_buy_grain(20);
            }
            printf("{\"prepare\":\"%s\",\"cost\":%d,\"grain\":%d}\n", holding_threat_name(threat), cost, grain);
        }
        if (threat && m - 1 == threat_month) {
            int took = holding_sim_threat_start(&threat_state, threat, threat_severity);
            printf("{\"threat\":\"%s\",\"severity\":%d,\"took\":%d}\n", holding_threat_name(threat),
                threat_severity, took);
        }
        holding_sim_threat_month(&threat_state);
        if (m - 1 == repair_at || (repair_every > 0 && (m - 1) % repair_every == 0)) {
            repair_all_ruins();
        }
        double month_start = now_ms();
        fork_background_run_month(pump_window_events);
        print_month(m, now_ms() - month_start);
    }
    printf("{\"done\":true,\"total_ms\":%.1f}\n", now_ms() - start);
    return 0;
}

// ---- The frame log: a normal game, timed ----

static struct {
    int started;
    double begin;
    double window_start;
    double last;
    int frames;
    double worst;
    double seconds;
} frames;

void fork_framelog_on_frame(void)
{
    const char *save = getenv("FORK_FRAMELOG");
    if (!save || !*save) {
        return;
    }
    double t = now_ms();
    if (!frames.started) {
        frames.started = 1;
        const char *seconds = getenv("FORK_FRAMELOG_SECONDS");
        frames.seconds = seconds ? atof(seconds) : 60;
        if (game_file_load_saved_game(dir_get_file_at_location(save, PATH_LOCATION_SAVEGAME)) != FILE_LOAD_SUCCESS) {
            printf("{\"error\":\"cannot load %s\"}\n", save);
            exit(1);
        }
        window_city_show();
        frames.begin = frames.window_start = frames.last = t;
        return;
    }
    double dt = t - frames.last;
    frames.last = t;
    frames.frames++;
    if (dt > frames.worst) {
        frames.worst = dt;
    }
    if (t - frames.window_start >= 5000) {
        printf("{\"at_s\":%.0f,\"fps\":%.1f,\"worst_frame_ms\":%.1f,\"game_month\":%d}\n", (t - frames.begin) / 1000,
            frames.frames * 1000.0 / (t - frames.window_start), frames.worst, game_time_total_months());
        fflush(stdout);
        frames.window_start = t;
        frames.frames = 0;
        frames.worst = 0;
    }
    if (t - frames.begin >= frames.seconds * 1000) {
        exit(0);
    }
}
