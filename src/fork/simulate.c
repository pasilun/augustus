#include "fork/simulate.h"

#include "fork/holding_sim.h"
#include "fork/holding_play.h"
#include "fork/holding_vanilla.h"
#include "city/culture.h"
#include "fork/screens.h"
#include "fork/controls.h"
#include "fork/plays.h"
#include "fork/agent.h"
#include "fork/attack.h"
#include "core/calc.h"
#include "figure/formation.h"
#include "map/grid.h"
#include "map/terrain.h"
#include "empire/city.h"
#include "game/resource.h"
#include "city/ratings.h"
#include "fork/sim_exams.h"
#include "fork/ai.h"
#include "ai/request.h"
#include "cJSON/cJSON.h"

#include "building/building.h"
#include "building/type.h"
#include "building/properties.h"
#include "city/figures.h"
#include "city/finance.h"
#include "city/gods.h"
#include "city/health.h"
#include "city/labor.h"
#include "city/population.h"
#include "city/resource.h"
#include "city/sentiment.h"
#include "city/ratings.h"
#include "scenario/criteria.h"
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
#include <unistd.h>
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

/** FORK_SIM_CENSUS=1: every kind of building in use, with its count and its workers (what a quarter built). */
static void print_building_census(const char *label)
{
    int count[BUILDING_TYPE_MAX] = { 0 };
    int workers[BUILDING_TYPE_MAX] = { 0 };
    for (int i = 1; i < building_count(); i++) {
        building *b = building_get(i);
        if (b->state != BUILDING_STATE_IN_USE || b->type <= 0 || b->type >= BUILDING_TYPE_MAX) {
            continue;
        }
        count[b->type]++;
        workers[b->type] += b->num_workers;
    }
    printf("{\"census\":\"%s\",\"types\":{", label);
    int first = 1;
    for (int t = 1; t < BUILDING_TYPE_MAX; t++) {
        if (count[t]) {
            printf("%s\"%d\":[%d,%d]", first ? "" : ",", t, count[t], workers[t]);
            first = 0;
        }
    }
    printf("}}\n");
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

void fork_background_tick(void)
{
    background_clock += 10;
    time_set_millis(background_clock);
    game_tick_run();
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
// The index into the game's 0-based labour categories (labor.c: LABOR_CATEGORY_x - 1)
enum { SIM_LABOR_FOOD = 1, SIM_LABOR_ENGINEERING = 2, SIM_LABOR_WATER = 3, SIM_LABOR_PREFECTURES = 4 };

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

// ---- Empire mode step 2 prototype (FORK_SIM_GOVERNANCE=able|poor, FORK_SIM_HELP=<Dn a year>) ----
// Does who governs, and the player's help, change an old city? Rules only, no AI: an able governor takes 3 actions a
// quarter on the best plot, repairs, guards the worst risk and keeps the gods; a poor one takes 1 on the first legal
// plot and lets ruins lie. Both pay normal tribute (40% of the quarter's taxes). Help is an allowance from the
// capital, paid at the start of each year. One JSON line a year.
typedef struct {
    int lots;
    int built;
    int guarded;
    int repaired;
    int festivals;
    int tribute;
    int taxes_seen;
    int quarter_taxes;
} governance_totals;

static int sim_taxes_now(void)
{
    city_finance_estimate_taxes(); // the yearly total is only refreshed by the estimate
    return city_finance_overview_this_year()->income.taxes;
}

static int build_growth(int best, int pick)
{
    holding_growth_option options[HOLDING_SIM_MAX_OPTIONS];
    int n = holding_sim_growth_options(options, HOLDING_SIM_MAX_OPTIONS);
    if (!n) {
        return 0;
    }
    int i = best ? 0 : pick % n;
    int plot = best ? 0 : options[i].plots - 1;
    return holding_sim_build(&options[i], plot) > 0;
}

static int worst_risk(void)
{
    holding_briefing b;
    holding_sim_briefing(&b);
    if (b.fire_risk >= 3 && b.fire_risk >= b.collapse_risk) {
        return HOLDING_RISK_FIRE;
    }
    if (b.collapse_risk >= 3) {
        return HOLDING_RISK_COLLAPSE;
    }
    if (b.no_doctor >= 200) {
        return HOLDING_RISK_HEALTH;
    }
    return HOLDING_RISK_NONE;
}

// ---- The LLM governor (FORK_SIM_GOVERNANCE=llm or llm-careless): the player's toolkit, Haiku's orders ----

static struct {
    char answer[8192];
    int answered;
    double cost;
    int calls;
    int failures;
    char last_report[8192];
    int pending;          // the answer-from-file provider has no answer yet: stop the run here
    int messages_seen;    // the look loop's top bar shows messages after this sequence number
} llm;

static void llm_answered(const ai_request *req, const ai_response *resp)
{
    (void) req;
    llm.answered = 1;
    llm.calls++;
    llm.cost += resp->cost_usd;
    if (resp->ok && resp->text) {
        snprintf(llm.answer, sizeof(llm.answer), "%s", resp->text);
    } else {
        llm.failures++;
        llm.answer[0] = 0;
        if (strncmp(resp->error, "answers: pending", 16) == 0) {
            llm.pending = 1;
        }
    }
}

static void llm_quarter(int careless, int vanilla, int quarter, int year_month)
{
    holding_play_site sites[HOLDING_PLAY_MAX_SITES];
    int n_sites = 0;
    static char briefing[32768];
    if (vanilla) {
        holding_vanilla_briefing(briefing, sizeof(briefing));
    } else {
        n_sites = holding_play_find_sites(sites, HOLDING_PLAY_MAX_SITES);
        holding_play_briefing(briefing, sizeof(briefing), sites, n_sites);
    }
    static char system_text[12288];
    static char goals[12288];
    goals[0] = 0;
    const char *goals_file = getenv("FORK_SIM_GOALS"); // the strategist's goals for the term (a text file)
    FILE *gf = goals_file ? fopen(goals_file, "r") : 0;
    if (gf) {
        size_t n = fread(goals, 1, sizeof(goals) - 1, gf);
        goals[n] = 0;
        fclose(gf);
    }
    snprintf(system_text, sizeof(system_text), "%s\n%s%s%s", vanilla ? holding_vanilla_rules() : holding_play_rules(),
        careless ?
        "Your character: you are idle and careless. You do the least you can get away with, rarely spend, and "
        "prefer whatever is quickest." :
        "Your character: you are able and diligent. You want this city to grow large and prosperous.",
        goals[0] ? "\nTHE STRATEGIST'S GOALS FOR THIS TERM (from the owner's chief strategist; follow them, in their "
        "order, unless the city's state makes one impossible):\n" : "", goals);
    static char question[8192];
    snprintf(question, sizeof(question), "Turn %d (month %d of the city's 5-year term).\nWhat your last "
        "orders did:\n%s\nGive this quarter's orders as JSON.", quarter + 1, year_month,
        llm.last_report[0] ? llm.last_report : "- (first quarter)\n");
    ai_request req;
    memset(&req, 0, sizeof(req));
    req.kind = AI_REQUEST_GENERATE;
    snprintf(req.role, sizeof(req.role), "governor_plan");
    req.system = system_text;
    req.state = briefing;
    req.question = question;
    req.max_tokens = getenv("FORK_SIM_MAX_TOKENS") ? atoi(getenv("FORK_SIM_MAX_TOKENS")) : 1200;
    llm.answered = 0;
    llm.answer[0] = 0;
    if (!fork_ai_submit(&req, llm_answered)) {
        printf("{\"quarter\":%d,\"error\":\"not submitted\"}\n", quarter + 1);
        snprintf(llm.last_report, sizeof(llm.last_report), "- no orders reached the city.\n");
        return;
    }
    fork_ai_flush(120000);
    if (llm.pending) {
        return;
    }
    int done = vanilla ? holding_vanilla_execute(llm.answer, llm.last_report, sizeof(llm.last_report)) :
        holding_play_execute(llm.answer, sites, n_sites, llm.last_report, sizeof(llm.last_report));
    cJSON *line = cJSON_CreateObject();
    cJSON_AddNumberToObject(line, "quarter", quarter + 1);
    cJSON_AddNumberToObject(line, "sites", n_sites);
    cJSON_AddNumberToObject(line, "done", done);
    cJSON_AddNumberToObject(line, "chars", (double) (strlen(system_text) + strlen(briefing) + strlen(question)));
    cJSON_AddStringToObject(line, "answer", llm.answer);
    cJSON_AddStringToObject(line, "result", llm.last_report);
    if (getenv("FORK_SIM_SHOW_BRIEFING") && quarter == 0) {
        cJSON_AddStringToObject(line, "briefing", briefing);
    }
    char *text = cJSON_PrintUnformatted(line);
    printf("%s\n", text);
    fflush(stdout);
    cJSON_free(text);
    cJSON_Delete(line);
}

typedef struct {
    int people, treasury, culture, prosperity, peace, favour, ruins, buildings, houses, idle, mood;
    double house_level;
} city_snapshot;

static void snapshot(city_snapshot *c)
{
    holding_status s;
    holding_sim_status(&s);
    c->people = s.population;
    c->treasury = s.treasury;
    c->culture = city_rating_culture();
    c->prosperity = city_rating_prosperity();
    c->peace = city_rating_peace();
    c->favour = city_rating_favor();
    c->ruins = s.ruins;
    c->buildings = s.buildings;
    c->houses = s.houses;
    c->idle = s.idle_workers;
    c->mood = s.mood;
    long level_people = 0;
    int people = 0;
    for (int i = 1; i < building_count(); i++) {
        building *b = building_get(i);
        if (b->state == BUILDING_STATE_IN_USE && b->house_size && b->house_population > 0) {
            level_people += (long) b->subtype.house_level * b->house_population;
            people += b->house_population;
        }
    }
    c->house_level = people ? (double) level_people / people : 0.0;
}

static void since_last_turn(char *buf, size_t size, const city_snapshot *was, const city_snapshot *now)
{
    size_t used = strlen(buf);
    snprintf(buf + used, size - used, "Since your last turn: people %+d (%d), treasury %+d, culture %+d, prosperity "
        "%+d, peace %+d, favour %+d, mood %+d, buildings %+d, houses %+d, ruins %+d, idle workers %+d.\n",
        now->people - was->people, now->people, now->treasury - was->treasury, now->culture - was->culture,
        now->prosperity - was->prosperity, now->peace - was->peace, now->favour - was->favour, now->mood - was->mood,
        now->buildings - was->buildings, now->houses - was->houses, now->ruins - was->ruins, now->idle - was->idle);
}

// ---- The strategist: reads the city once a year (or when the governor escalates) and writes its directives ----

static char strategist_goals[12288]; // the directives in force, shown at the end of the governor's rules

// The project in force (the goods its plan's workshops make) and when it started, so the game can see whether it
// delivers and escalate to the senior strategist when it does not (FORK_SIM_ESCALATE_MONTHS, default 12)
static struct {
    int goods[4];
    int n;
    int start_month;
} project;

static void track_project(const char *answer)
{
    const char *start = answer ? strstr(answer, "\"plan\"") : 0;
    if (!start) {
        return;
    }
    project.n = 0;
    project.start_month = screens_game_month();
    for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX && project.n < 4; r++) {
        building_type workshop = resource_get_data(r)->industry;
        if (!workshop || resource_is_raw_material(r) || resource_is_food(r)) {
            continue;
        }
        char name[48];
        snprintf(name, sizeof(name), "%s_workshop", resource_get_data(r)->text ? (const char *) resource_get_data(r)->text :
            "");
        for (char *c = name; *c; c++) {
            *c = (char) (*c >= 'A' && *c <= 'Z' ? *c + 32 : *c);
        }
        if (strstr(start, name)) {
            project.goods[project.n++] = r;
        }
    }
}

// A project delivers when each of its goods was made and some market has it
static int project_stuck(void)
{
    for (int i = 0; i < project.n; i++) {
        resource_type r = (resource_type) project.goods[i];
        int made = city_finance_trade_ledger_get_produced(r, 0) + city_finance_trade_ledger_get_produced(r, 1);
        int stocked = 0;
        for (building *m = building_first_of_type(BUILDING_MARKET); m; m = m->next_of_type) {
            stocked += m->state == BUILDING_STATE_IN_USE && m->resources[r] > 0;
        }
        if (!made || !stocked) {
            return 1;
        }
    }
    return 0;
}

static int strategist_call(int months, int quarter, const char *governor_report)
{
    static char state[65536];
    state[0] = 0;
    screens_top_bar(state, sizeof(state), 0);
    static city_snapshot was;
    static int seen = -1, have_was = 0;
    city_snapshot now;
    snapshot(&now);
    size_t used0 = strlen(state);
    if (have_was) {
        snprintf(state + used0, sizeof(state) - used0, "--- the year in review (since your last directives) ---\n"
            "House level %.2f -> %.2f; people %d -> %d; treasury %d -> %d; culture %d -> %d; prosperity %d -> %d; "
            "peace %d -> %d; favour %d -> %d; ruins %d -> %d; houses %d -> %d.\n", was.house_level, now.house_level,
            was.people, now.people, was.treasury, now.treasury, was.culture, now.culture, was.prosperity,
            now.prosperity, was.peace, now.peace, was.favour, now.favour, was.ruins, now.ruins, was.houses, now.houses);
    } else {
        snprintf(state + used0, sizeof(state) - used0, "--- the city as you take it over ---\nHouse level %.2f, people "
            "%d, treasury %d.\n", now.house_level, now.people, now.treasury);
        seen = -1;
    }
    if (seen < 0) { // first call: the last three months of messages
        int s3 = -1;
        static char tmp[4096];
        tmp[0] = 0;
        screens_top_bar(tmp, sizeof(tmp), &s3); // marks what was already shown
        seen = s3;
    } else {
        screens_messages_summary(state, sizeof(state), &seen);
    }
    was = now;
    have_was = 1;
    static const char *LOOKS[] = { "housing", "risk", "supply", "ratings", "finance", "religion", "imperial",
        "labour" };
    for (size_t i = 0; i < sizeof(LOOKS) / sizeof(LOOKS[0]); i++) {
        screen_look look;
        if (screens_parse_look(LOOKS[i], &look, 0, 0)) {
            size_t used = strlen(state);
            snprintf(state + used, sizeof(state) - used, "--- %s ---\n", LOOKS[i]);
            screens_render(&look, state, sizeof(state));
        }
    }
    // Where a new industry could go: sites for the raw material and workshop of each good the houses use and the
    // city does not make
    static const resource_type HOUSE_GOODS[] = { RESOURCE_POTTERY, RESOURCE_FURNITURE, RESOURCE_OIL, RESOURCE_WINE };
    for (int i = 0; i < 4; i++) {
        resource_type good = HOUSE_GOODS[i];
        building_type workshop = resource_get_data(good)->industry;
        resource_supply_chain chain[2];
        if (!workshop || building_first_of_type(workshop) || !resource_get_supply_chain_for_good(chain, good) ||
            !empire_can_produce_resource(chain[0].raw_material)) {
            continue;
        }
        size_t used = strlen(state);
        snprintf(state + used, sizeof(state) - used, "--- sites for a %s industry ---\n", resource_get_data(good)->text ?
            (const char *) resource_get_data(good)->text : "goods");
        controls_sites_for_type(resource_get_data(chain[0].raw_material)->industry, state, sizeof(state));
        controls_sites_for_type(workshop, state, sizeof(state));
    }
    int escalate_after = getenv("FORK_SIM_ESCALATE_MONTHS") ? atoi(getenv("FORK_SIM_ESCALATE_MONTHS")) : 12;
    int months_in = project.n ? screens_game_month() - project.start_month : 0;
    int senior = project.n && months_in >= escalate_after && project_stuck();
    if (project.n) {
        size_t used = strlen(state);
        snprintf(state + used, sizeof(state) - used, "--- the project's status (%d months since it was planned%s) ---\n",
            months_in, senior ? "; IT HAS NOT DELIVERED: this review is escalated to you, the senior strategist" : "");
        for (int i = 0; i < project.n; i++) {
            screens_chain_status(project.goods[i], state, sizeof(state));
        }
    }
    if (governor_report && *governor_report) {
        size_t used = strlen(state);
        snprintf(state + used, sizeof(state) - used, "--- the governor's report ---\n%s\n", governor_report);
    }
    // The owner's strategy (FORK_SIM_STRATEGY, a text file), or the default aim: house level within guardrails
    static char strategy[4096];
    const char *strategy_file = getenv("FORK_SIM_STRATEGY");
    FILE *sf = strategy_file ? fopen(strategy_file, "r") : 0;
    if (sf) {
        size_t got = fread(strategy, 1, sizeof(strategy) - 2, sf);
        strategy[got] = 0;
        fclose(sf);
        if (got && strategy[got - 1] != '\n') {
            strategy[got] = '\n';
            strategy[got + 1] = 0;
        }
    } else {
        strategy_file = 0;
        snprintf(strategy, sizeof(strategy), "THE OWNER'S AIM: raise the average house level of the city's people (the "
            "housing report), while keeping these good enough: money (treasury and the year's balance), Caesar (favour "
            "at its target, requests sent), the gods (no god angry), food (stocks and markets), safety (nothing URGENT "
            "on the risk report, no riots). People follow, since higher houses hold more people.\n");
    }
    static char system_text[24000];
    snprintf(system_text, sizeof(system_text), "%sYou are the chief strategist of a Roman city in the game Caesar III. "
        "The owner has left. A cheaper governor runs the city every quarter: it opens the game's screens and gives "
        "orders with the player's tools, listed below. Once a year, or when the governor escalates, you read the "
        "city's reports and write its directives for the next %d months.\n"
        "%s"
        "Weigh what would be lost if left (an URGENT fire, a house that will decline, an angry god) against what each "
        "fix gains and costs, and choose; the reports price the fixes. Name places (tiles) from the reports so the "
        "governor can act on them.%s\n"
        "Answer with 3 to 5 directives, most important first, under 1,800 characters in all, each on its own line in "
        "this shape:\nD1 goal: ... | why: (a number from the reports) | constraints: (money, what not to touch) | "
        "done when: (a test the governor can read on a screen) | report by: (a month) | escalate if: (when to ask "
        "you again)\nIf a fix takes several steps (a new industry: its raw material site from the sites report, clearing, "
        "roads, the workshop, warehouse and trade settings, housing if workers are short), add ONE project after the "
        "directives, as JSON on its own line: {\"plan\":[orders in the governor's format, in the order they must "
        "happen]}. The game tries it on a copy of the city and shows you the result once, to correct it.\n\n"
        "THE GOVERNOR'S RULES AND ORDERS, for reference:\n%s", senior ? "SENIOR STRATEGIST (an escalated review: the "
        "project below has not delivered; find what in its chain is missing and fix it).\n" : "", months, strategy,
        strategy_file ? " Begin your answer with one line per strategic goal: PROGRESS S1: (what moved since last "
        "year, with numbers from the reports), and so on; then the directives." : "",
        getenv("FORK_SIM_CONTROLS") ? controls_menu() : holding_vanilla_rules());
    char question[200];
    snprintf(question, sizeof(question), "Write the governor's directives for the next %d months.", months);
    ai_request req;
    memset(&req, 0, sizeof(req));
    req.kind = AI_REQUEST_GENERATE;
    snprintf(req.role, sizeof(req.role), "governor_plan");
    req.system = system_text;
    req.state = state;
    req.question = question;
    req.max_tokens = 2000;
    llm.answer[0] = 0;
    if (!fork_ai_submit(&req, llm_answered)) {
        return 0;
    }
    fork_ai_flush(180000);
    if (llm.pending) {
        return -1;
    }
    static char dry[8192];
    dry[0] = 0;
    if (controls_dry_run(llm.answer, dry, sizeof(dry)) && (strstr(dry, "not built") || strstr(dry, "nothing was placed") ||
        strstr(dry, "refused") || strstr(dry, "no warehouse") || strstr(dry, "not an order") ||
        strstr(dry, "no building called") || strstr(dry, "not enough money"))) {
        // One correction: the strategist sees its plan's dry run and answers again
        size_t used = strlen(state);
        snprintf(state + used, sizeof(state) - used, "--- your first answer ---\n%s\n--- its plan's dry run ---\n%s",
            llm.answer, dry);
        snprintf(question, sizeof(question), "Correct your directives and plan: the dry run above shows what failed. "
            "Answer again in the same shape.");
        req.question = question;
        llm.answer[0] = 0;
        if (!fork_ai_submit(&req, llm_answered)) {
            return 0;
        }
        fork_ai_flush(180000);
        if (llm.pending) {
            return -1;
        }
        dry[0] = 0;
        controls_dry_run(llm.answer, dry, sizeof(dry));
    }
    if (strstr(llm.answer, "\"plan\"")) {
        track_project(llm.answer);
    }
    snprintf(strategist_goals, sizeof(strategist_goals), "%s%s%s", llm.answer,
        dry[0] ? "\nTHE PROJECT'S DRY RUN (the game tried the plan on a copy of the city): carry out the plan's steps "
        "in order over the coming turns, checking each with the supply screen.\n" : "", dry);
    const char *out = getenv("FORK_SIM_GOALS_OUT");
    FILE *fp = out ? fopen(out, "w") : 0;
    if (fp) {
        fputs(llm.answer, fp);
        fclose(fp);
    }
    cJSON *line = cJSON_CreateObject();
    cJSON_AddNumberToObject(line, "strategist", quarter + 1);
    cJSON_AddBoolToObject(line, "senior", senior);
    cJSON_AddNumberToObject(line, "chars", (double) (strlen(system_text) + strlen(state) + strlen(question)));
    cJSON_AddStringToObject(line, "goals", llm.answer);
    char *text = cJSON_PrintUnformatted(line);
    printf("%s\n", text);
    fflush(stdout);
    cJSON_free(text);
    cJSON_Delete(line);
    return 1;
}

static int strategist_run(int months)
{
    fork_ai_init();
    if (strategist_call(months, -1, 0) < 0) {
        printf("{\"pending\":\"%s/pending.txt\",\"month\":0}\n", getenv("FORK_AI_ANSWERS") ? getenv("FORK_AI_ANSWERS") :
            ".");
    }
    fork_ai_shutdown();
    return 0;
}

// ---- The look loop (FORK_SIM_GOVERNANCE=look): the top bar, the screens the model opens, then orders ----
// FORK_SIM_CONTROLS=1: the player's controls (controls.c), the governor's notes kept turn to turn, and a line of
// what changed since its last turn. FORK_SIM_STRATEGIST=1: directives from the strategist once a year and on
// escalation.

static const char *look_rules(int controls)
{
    static char rules[32768];
    const char *old = holding_vanilla_rules();
    const char *from = "Every few months you read the advisors' report and the map, and give orders";
    const char *at = strstr(old, from);
    const char *orders = controls ? strstr(old, "Orders: answer with JSON only") : 0;
    if (at) {
        snprintf(rules, sizeof(rules), "%.*sEvery quarter you glance at the top bar, open the screens you need, "
            "and give orders%.*s", (int) (at - old), old, orders ? (int) (orders - at - strlen(from)) :
            (int) strlen(at + strlen(from)), at + strlen(from));
    } else {
        snprintf(rules, sizeof(rules), "%s", old);
    }
    size_t used = strlen(rules);
    if (controls) {
        snprintf(rules + used, sizeof(rules) - used, "%s", controls_menu());
        used = strlen(rules);
    }
    snprintf(rules + used, sizeof(rules) - used, "\n%s\nEACH TURN you see the TOP BAR (date, treasury, the win "
        "conditions, the messages since your last turn, what your last orders did%s). Answer with JSON only, one of:\n"
        "{\"look\":[\"ratings\",\"overlay water 40 30 70 60\",\"building 45 52\"]} opens up to %d screens; the game "
        "shows them below the top bar and asks again; what you opened stays there for the rest of the turn. You have a "
        "few looks a turn, then you must give orders; most turns need one or two looks.\n"
        "{\"orders\":[...],\"why\":\"one sentence\"} acts, as above (an empty list is a valid answer).\n"
        "Look before you act: aim orders at tiles you have seen on a map or overlay.", screens_menu(),
        controls ? ", what changed since then, and your own notes" : "", SCREENS_MAX_PER_LOOK);
    used = strlen(rules);
    static char goals[12288];
    goals[0] = 0;
    if (strategist_goals[0]) {
        snprintf(goals, sizeof(goals), "%s", strategist_goals);
    } else {
        const char *goals_file = getenv("FORK_SIM_GOALS"); // the strategist's goals for the term (a text file)
        FILE *gf = goals_file ? fopen(goals_file, "r") : 0;
        if (gf) {
            size_t got = fread(goals, 1, sizeof(goals) - 1, gf);
            goals[got] = 0;
            fclose(gf);
        }
    }
    if (goals[0]) {
        snprintf(rules + used, sizeof(rules) - used, "\n\nTHE STRATEGIST'S DIRECTIVES (from the owner's chief "
            "strategist; follow them in their order unless the city's state makes one impossible, say in \"why\" which "
            "one an order serves%s):\n%s", controls ? ", keep each one's status in your notes, and escalate when "
            "one says to" : "", goals);
    }
    return rules;
}

static struct {
    char notes[1200];
    char escalate[400];
    city_snapshot last;
} ledger;

// The notes and escalation an orders answer carries
static void read_ledger(const char *answer)
{
    const char *start = answer ? strchr(answer, '{') : 0;
    const char *end = answer ? strrchr(answer, '}') : 0;
    cJSON *root = start && end > start ? cJSON_ParseWithLength(start, (size_t) (end - start + 1)) : 0;
    const cJSON *notes = root ? cJSON_GetObjectItemCaseSensitive(root, "notes") : 0;
    const cJSON *escalate = root ? cJSON_GetObjectItemCaseSensitive(root, "escalate") : 0;
    if (cJSON_IsString(notes)) {
        snprintf(ledger.notes, sizeof(ledger.notes), "%.1000s", notes->valuestring);
    }
    ledger.escalate[0] = 0;
    if (cJSON_IsString(escalate) && escalate->valuestring[0]) {
        snprintf(ledger.escalate, sizeof(ledger.escalate), "%s", escalate->valuestring);
    }
    cJSON_Delete(root);
}

static int look_quarter(int quarter, int year_month, int months)
{
    int max_looks = getenv("FORK_SIM_LOOKS") ? atoi(getenv("FORK_SIM_LOOKS")) : SCREENS_MAX_LOOKS_DEFAULT;
    if (max_looks < 0) {
        max_looks = 0;
    }
    int controls = getenv("FORK_SIM_CONTROLS") != 0;
    if (getenv("FORK_SIM_STRATEGIST") && (quarter % 4 == 0 || ledger.escalate[0])) {
        char report[1800];
        snprintf(report, sizeof(report), "%s%s%s", ledger.notes, ledger.escalate[0] ? "\nIt escalates: " : "",
            ledger.escalate);
        int remaining = months - (year_month - 1);
        if (strategist_call(remaining < 12 ? remaining : 12, quarter, quarter ? report : 0) < 0) {
            return -1;
        }
        ledger.escalate[0] = 0;
    }
    const char *system_text = look_rules(controls);
    static char state[65536];
    state[0] = 0;
    if (quarter == 0) {
        llm.messages_seen = -1;
        memset(&ledger, 0, sizeof(ledger));
        snapshot(&ledger.last);
    }
    screens_top_bar(state, sizeof(state), &llm.messages_seen);
    if (controls) {
        city_snapshot now;
        snapshot(&now);
        if (quarter > 0) {
            since_last_turn(state, sizeof(state), &ledger.last, &now);
        }
        ledger.last = now;
        if (ledger.notes[0]) {
            size_t used = strlen(state);
            snprintf(state + used, sizeof(state) - used, "Your notes from last turn: %s\n", ledger.notes);
        }
    }
    size_t top_bar = strlen(state);
    static char question[9000];
    cJSON *line = cJSON_CreateObject();
    cJSON_AddNumberToObject(line, "quarter", quarter + 1);
    cJSON *opened = cJSON_AddArrayToObject(line, "looks");
    double chars = 0, questions = 0;
    int requests = 0, done = -1, repeats = 0;
    screen_look seen[32]; // the screens opened this turn: a repeat is not shown twice
    int n_seen = 0;
    for (int step = 0; step <= max_looks; step++) {
        int left = max_looks - step;
        snprintf(question, sizeof(question), "Turn %d (month %d of the city's term).\nWhat your last orders did:\n"
            "%s\n%s", quarter + 1, year_month, llm.last_report[0] ? llm.last_report : "- (first turn)\n",
            left > 0 ? "" : "You have no looks left this turn: give your orders now.");
        if (left > 0) {
            size_t q = strlen(question);
            snprintf(question + q, sizeof(question) - q, "Looks left this turn: %d. Answer {\"look\":[...]} or "
                "{\"orders\":[...]}.", left);
        }
        ai_request req;
        memset(&req, 0, sizeof(req));
        req.kind = AI_REQUEST_GENERATE;
        snprintf(req.role, sizeof(req.role), "governor_plan");
        req.system = (char *) system_text;
        req.state = state;
        req.question = question;
        req.cache_state = 1;
        req.max_tokens = getenv("FORK_SIM_MAX_TOKENS") ? atoi(getenv("FORK_SIM_MAX_TOKENS")) : 1200;
        chars += (double) (strlen(system_text) + strlen(state) + strlen(question));
        questions += (double) strlen(question);
        requests++;
        llm.answered = 0;
        llm.answer[0] = 0;
        if (!fork_ai_submit(&req, llm_answered)) {
            snprintf(llm.last_report, sizeof(llm.last_report), "- no orders reached the city.\n");
            break;
        }
        fork_ai_flush(120000);
        if (llm.pending) {
            cJSON_Delete(line);
            return -1;
        }
        screen_look looks[SCREENS_MAX_PER_LOOK];
        int n = 0, dropped = 0;
        char notes[1024] = "";
        screens_answer kind = screens_parse_answer(llm.answer, looks, SCREENS_MAX_PER_LOOK, &n, &dropped, notes,
            sizeof(notes));
        if (kind == SCREENS_ANSWER_ORDERS || (kind == SCREENS_ANSWER_INVALID && left == 0)) {
            done = controls ? controls_execute(llm.answer, llm.last_report, sizeof(llm.last_report)) :
                holding_vanilla_execute(llm.answer, llm.last_report, sizeof(llm.last_report));
            if (controls) {
                read_ledger(llm.answer);
            }
            break;
        }
        if (left == 0) {
            snprintf(llm.last_report, sizeof(llm.last_report), "- you looked again with no looks left; no orders "
                "were given this turn.\n");
            done = 0;
            break;
        }
        char header[96];
        snprintf(header, sizeof(header), "\n=== LOOK %d ===\n", step + 1);
        size_t used = strlen(state);
        snprintf(state + used, sizeof(state) - used, "%s%s", header, kind == SCREENS_ANSWER_INVALID ?
            "- your answer was neither {\"look\":[...]} nor {\"orders\":[...]}.\n" : "");
        for (int i = 0; i < n; i++) {
            int repeat = 0;
            for (int k = 0; k < n_seen && !repeat; k++) {
                repeat = memcmp(&seen[k], &looks[i], sizeof(screen_look)) == 0;
            }
            used = strlen(state);
            if (repeat) {
                snprintf(state + used, sizeof(state) - used, "--- %s: already open above, unchanged ---\n",
                    looks[i].name);
                repeats++;
                continue;
            }
            if (n_seen < 32) {
                seen[n_seen++] = looks[i];
            }
            snprintf(state + used, sizeof(state) - used, "--- %s ---\n", looks[i].name);
            screens_render(&looks[i], state, sizeof(state));
            char label[64];
            snprintf(label, sizeof(label), "%s%s", looks[i].name, looks[i].has_rect ? " (rect)" :
                looks[i].has_tile ? " (tile)" : "");
            cJSON_AddItemToArray(opened, cJSON_CreateString(label));
        }
        used = strlen(state);
        snprintf(state + used, sizeof(state) - used, "%s", notes);
    }
    static char old_briefing[32768];
    holding_vanilla_briefing(old_briefing, sizeof(old_briefing));
    cJSON_AddNumberToObject(line, "requests", requests);
    cJSON_AddNumberToObject(line, "repeats", repeats);
    cJSON_AddNumberToObject(line, "chars", chars);
    // What a prompt cache could not save: the rules once, the turn's state once (it only grows), the questions
    cJSON_AddNumberToObject(line, "new_chars", (double) (strlen(system_text) + strlen(state)) + questions);
    cJSON_AddNumberToObject(line, "top_bar", (double) top_bar);
    cJSON_AddNumberToObject(line, "old_chars", (double) (strlen(holding_vanilla_rules()) + strlen(old_briefing) + 120));
    cJSON_AddNumberToObject(line, "done", done);
    cJSON_AddStringToObject(line, "answer", llm.answer);
    cJSON_AddStringToObject(line, "result", llm.last_report);
    char *text = cJSON_PrintUnformatted(line);
    printf("%s\n", text);
    fflush(stdout);
    cJSON_free(text);
    cJSON_Delete(line);
    return done;
}

static void governance_quarter(int able, int quarter, governance_totals *t)
{
    if (able) {
        int repaired = 0, let_go = 0;
        holding_sim_repair(&repaired, &let_go);
        t->repaired += repaired;
        holding_briefing b;
        holding_sim_briefing(&b);
        if (b.angry_god >= 0 && b.god_mood < 40 && holding_sim_festival()) {
            t->festivals++;
        }
        holding_sim_set_tax_wages(city_finance_tax_percentage(), b.rome_wages);
    }
    int actions = able ? 3 : 1;
    for (int a = 0; a < actions; a++) {
        int risk = able ? worst_risk() : HOLDING_RISK_NONE;
        if (risk != HOLDING_RISK_NONE) {
            holding_growth_option o;
            holding_sim_prepare(risk);
            if (holding_sim_prepare_option(risk, &o) && holding_sim_build(&o, 0)) {
                t->guarded++;
                continue;
            }
        }
        // Housing while the city has work for newcomers, otherwise more of what it makes
        int want_housing = able ? (getenv("FORK_SIM_HOUSING_ALWAYS") || city_labor_unemployment_percentage() < 8) :
            (quarter + a) % 2 == 0;
        if (want_housing) {
            int lots = holding_sim_place_housing(able ? 16 : 8, able);
            if (lots) {
                t->lots += lots;
                continue;
            }
        }
        if (build_growth(able, quarter + a)) {
            t->built++;
        }
    }
}

// The scorecard (every year line): what a governor can move within two years, besides people. Average house level
// of a citizen (0 small tent ... 19 luxury palace), houses that will decline or cannot grow, the prosperity the
// houses allow, buildings with fire or collapse risk building up, and how far temples, schools, theaters and
// doctors reach.
static void print_card(int year)
{
    long level_people = 0;
    int people = 0, declining = 0, stuck = 0, fire = 0, collapse = 0;
    for (int i = 1; i < building_count(); i++) {
        building *b = building_get(i);
        if (b->state != BUILDING_STATE_IN_USE) {
            continue;
        }
        fire += holding_vanilla_fire_watch(b);
        collapse += holding_vanilla_collapse_watch(b);
        if (b->house_size && b->house_population > 0) {
            level_people += (long) b->subtype.house_level * b->house_population;
            people += b->house_population;
            int reason = holding_play_house_reason(b);
            declining += reason < 30;
            stuck += reason >= 30;
        }
    }
    int religion = 0;
    for (int god = 0; god < 5; god++) {
        religion += city_culture_coverage_religion(god);
    }
    printf("{\"card\":%d,\"house_level\":%.2f,\"declining\":%d,\"stuck\":%d,\"prosperity_max\":%d,\"fire_watch\":%d,"
        "\"collapse_watch\":%d,\"food_months\":%d,\"religion\":%d,\"school\":%d,\"theater\":%d,\"doctor_people\":%d}\n",
        year, people ? (double) level_people / people : 0.0, declining, stuck, city_ratings_prosperity_max(), fire,
        collapse, city_resource_food_supply_months(), religion / 5, city_culture_coverage_school(),
        city_culture_coverage_theater(), city_health_get_population_with_clinic_access());
}

static void print_governance_year(int year, const governance_totals *t)
{
    holding_status s;
    holding_sim_status(&s);
    printf("{\"year\":%d,\"people\":%d,\"tents\":%d,\"casae\":%d,\"insulae\":%d,\"villas\":%d,\"houses\":%d,"
        "\"buildings\":%d,\"ruins\":%d,\"treasury\":%d,\"mood\":%d,\"health\":%d,\"idle\":%d,\"unemployed\":%d,"
        "\"food_months\":%d,\"tax\":%d,\"lots\":%d,\"built\":%d,\"guarded\":%d,\"repaired\":%d,\"festivals\":%d,"
        "\"tribute\":%d,\"favour\":%d,\"culture\":%d,\"prosperity\":%d,\"peace\":%d,"
        "\"goal_people\":%d,\"goal_culture\":%d,\"goal_prosperity\":%d,\"goal_peace\":%d,\"goal_favour\":%d}\n", year, s.population, s.people[0], s.people[1], s.people[2], s.people[3], s.houses,
        s.buildings, s.ruins, s.treasury, s.mood, s.health, s.idle_workers, s.unemployed_pct, s.food_months,
        city_finance_tax_percentage(), t->lots, t->built, t->guarded, t->repaired, t->festivals, t->tribute,
        city_rating_favor(), city_rating_culture(), city_rating_prosperity(), city_rating_peace(),
        scenario_criteria_population_enabled() ? scenario_criteria_population() : 0,
        scenario_criteria_culture_enabled() ? scenario_criteria_culture() : 0,
        scenario_criteria_prosperity_enabled() ? scenario_criteria_prosperity() : 0,
        scenario_criteria_peace_enabled() ? scenario_criteria_peace() : 0,
        scenario_criteria_favor_enabled() ? scenario_criteria_favor() : 0);
    print_card(year);
    fflush(stdout);
}

static void (*plays_pump)(void);
static pid_t plays_pump_process;

static void plays_run_month(void)
{
    // A month tried on a forked copy of the game must not ask for window events: on macOS that crashes the copy
    fork_background_run_month(getpid() == plays_pump_process ? plays_pump : 0);
}

// ---- "attack" (11.6z a): do attackers obey an order for a place? ----

#define MAX_ATTACK_GROUPS 20

typedef struct {
    int id;
    int x;
    int y;
} attack_group;

static int attack_distance_from_forts(int x, int y)
{
    int nearest = 1000;
    for (int i = 1; i < building_count(); i++) {
        const building *b = building_get(i);
        if (b->state == BUILDING_STATE_IN_USE && (building_is_fort(b->type) || b->type == BUILDING_FORT_GROUND)) {
            int distance = calc_maximum_distance(x, y, b->x, b->y);
            nearest = distance < nearest ? distance : nearest;
        }
    }
    return nearest;
}

// orders the group to the first tile that is far enough from its place and the others' tiles, and far from the forts
// or, to see it fight, beside one
static int attack_order_somewhere(attack_group *groups, int count, int index, int at_fort)
{
    attack_group *g = &groups[index];
    const formation *m = formation_get(g->id);
    for (int distance = 25; distance < 160; distance++) {
        for (int y = 5; y < map_grid_height() - 5; y++) {
            for (int x = 5; x < map_grid_width() - 5; x++) {
                if (calc_maximum_distance(x, y, m->x_home, m->y_home) != distance ||
                    map_terrain_is(map_grid_offset(x, y), TERRAIN_NOT_CLEAR) ||
                    (at_fort ? attack_distance_from_forts(x, y) > 3 : attack_distance_from_forts(x, y) < 20)) {
                    continue;
                }
                int apart = 1;
                for (int i = 0; i < count; i++) {
                    if (groups[i].x && calc_maximum_distance(x, y, groups[i].x, groups[i].y) < 12) {
                        apart = 0;
                    }
                }
                if (apart && fork_attack_order(g->id, x, y)) {
                    g->x = x;
                    g->y = y;
                    return 1;
                }
            }
        }
    }
    return 0;
}

static void attack_print(const char *when, const attack_group *groups, int count)
{
    printf("{\"when\":\"%s\",\"defenders\":%d,\"spirit_of_mars\":%d}\n", when,
        formation_legion_count_alive_soldiers_by_type(FIGURE_FORT_STANDARD), city_god_spirit_of_mars_power());
    for (int i = 0; i < count; i++) {
        const attack_group *g = &groups[i];
        const formation *m = formation_get(g->id);
        int alive = m->in_use && !m->is_legion && !m->is_herd ? m->num_figures : 0;
        int x, y;
        printf("{\"when\":\"%s\",\"formation\":%d,\"ordered\":[%d,%d],\"has_order\":%d,\"at\":[%d,%d],\"distance\":%d,"
            "\"soldiers\":%d,\"morale\":%d}\n", when, g->id, g->x, g->y, fork_attack_get_order(g->id, &x, &y),
            m->x_home, m->y_home, alive ? calc_maximum_distance(m->x_home, m->y_home, g->x, g->y) : -1, alive,
            m->morale);
    }
    fflush(stdout);
}

static int attack_run(int months, void (*pump_window_events)(void))
{
    attack_group groups[MAX_ATTACK_GROUPS];
    int count = 0;
    int no_orders = getenv("FORK_SIM_NO_ORDERS") != 0; // the same attack led by the game, to compare with
    memset(groups, 0, sizeof(groups));
    // Caesar's soldiers without the Emperor's own rules, by which they go home when his favour is high. (With
    // INVASION_TYPE_ENEMY_ARMY the last argument is a scenario's enemy number, where 11 means Celts.)
    scenario_invasion_start_from_action(INVASION_TYPE_CAESAR, 48, 0, FORMATION_ATTACK_BEST_BUILDINGS, ENEMY_11_CAESAR);
    for (int ticks = 0; ticks < 50; ticks++) { // the formations count their men
        background_clock += 10;
        time_set_millis(background_clock);
        game_tick_run();
    }
    for (int i = 1; i < formation_count() && count < MAX_ATTACK_GROUPS; i++) {
        const formation *m = formation_get(i);
        if (m->in_use && !m->is_legion && !m->is_herd && m->figure_type == FIGURE_ENEMY_CAESAR_LEGIONARY) {
            groups[count++].id = i;
        }
    }
    int water = 0, refused = 0; // tiles in the water must be refused
    for (int offset = 0; count && offset < GRID_SIZE * GRID_SIZE; offset += 97) {
        int x = map_grid_offset_to_x(offset), y = map_grid_offset_to_y(offset);
        if (map_grid_is_inside(x, y, 1) && map_terrain_is(offset, TERRAIN_WATER) &&
            map_terrain_count_directly_adjacent_with_type(offset, TERRAIN_WATER) == 4) {
            water++;
            refused += !fork_attack_order(groups[0].id, x, y) || (fork_attack_get_order(groups[0].id, &x, &y) &&
                !map_terrain_is(map_grid_offset(x, y), TERRAIN_WATER));
        }
    }
    fork_attack_clear_all();
    printf("{\"water_tiles\":%d,\"refused_or_put_ashore\":%d}\n", water, refused);
    for (int i = 0; i < count && !no_orders; i++) {
        if (!attack_order_somewhere(groups, count, i, 0)) {
            printf("{\"error\":\"no place found\",\"formation\":%d}\n", groups[i].id);
        }
    }
    attack_print("start", groups, count);
    char when[32];
    for (int m = 1; m <= months; m++) {
        fork_background_run_month(pump_window_events);
        snprintf(when, sizeof(when), "month %d", m);
        attack_print(when, groups, count);
    }
    if (count && !no_orders) {
        for (int i = count - 1; i >= 0; i--) { // the last group: the spirit of Mars strikes the first
            if (formation_get(groups[i].id)->num_figures > 0) {
                printf("{\"second_order\":%d,\"ok\":%d}\n", groups[i].id,
                    attack_order_somewhere(groups, count, i, getenv("FORK_SIM_AT_FORT") != 0));
                break;
            }
        }
        for (int m = 1; m <= months; m++) {
            fork_background_run_month(pump_window_events);
            snprintf(when, sizeof(when), "second month %d", m);
            attack_print(when, groups, count);
        }
    }
    return 0;
}

static int governance_run(const char *mode, int months, void (*pump_window_events)(void))
{
    int plays = strcmp(mode, "plays") == 0; // the automatic city manager (plays.c), no model
    plays_pump = pump_window_events;
    plays_pump_process = getpid();
    int able = strcmp(mode, "able") == 0;
    int vanilla = strncmp(mode, "map", 3) == 0;
    int look = strcmp(mode, "look") == 0; // the governor opens the game's screens itself (screens.c)
    int use_llm = strncmp(mode, "llm", 3) == 0 || vanilla || look;
    int careless = strstr(mode, "careless") != 0;
    int idle = strcmp(mode, "none") == 0;
    if (strcmp(mode, "agent") == 0) { // the game as a tool server (agent.c)
        return fork_agent_run(plays_run_month);
    }
    if (strcmp(mode, "attack") == 0) {
        return attack_run(months, pump_window_events);
    }
    if (strcmp(mode, "strategist") == 0) {
        return strategist_run(months);
    }
    if (strcmp(mode, "brief") == 0) { // the briefing the governor would read now, with no model called
        static char briefing[32768];
        holding_vanilla_briefing(briefing, sizeof(briefing));
        fputs(briefing, stdout);
        return 0;
    }
    if (use_llm) {
        fork_ai_init();
    }
    const char *help_text = getenv("FORK_SIM_HELP");
    int help = help_text ? atoi(help_text) : 0;
    governance_totals t;
    memset(&t, 0, sizeof(t));
    printf("{\"governance\":\"%s\",\"help\":%d}\n", mode, help);
    print_governance_year(0, &t);
    t.taxes_seen = sim_taxes_now();
    int llm_every = getenv("FORK_SIM_EVERY") ? atoi(getenv("FORK_SIM_EVERY")) : 3; // months between the model's turns
    if (llm_every < 1) {
        llm_every = 3;
    }
    for (int m = 1; m <= months; m++) {
        if ((m - 1) % 12 == 0 && help > 0) {
            city_finance_process_donation(help);
        }
        if (use_llm && (m - 1) % llm_every == 0) {
            if (look) {
                look_quarter((m - 1) / llm_every, m, months);
            } else {
                llm_quarter(careless, vanilla, (m - 1) / llm_every, m);
            }
            if (llm.pending) { // answer-from-file: the session writes the next answer, then reruns
                printf("{\"pending\":\"%s/pending.txt\",\"month\":%d}\n", getenv("FORK_AI_ANSWERS") ?
                    getenv("FORK_AI_ANSWERS") : ".", m);
                fflush(stdout);
                return 0;
            }
        }
        if ((m - 1) % 3 == 0) {
            if (getenv("FORK_SIM_AUDIT")) {
                sim_exam_audit_check();
            }
            holding_sim_remove_herds();
            if (plays) {
                plays_quarter((m - 1) / 3, getenv("FORK_SIM_CHOOSER") ? getenv("FORK_SIM_CHOOSER") : "rule",
                    getenv("FORK_SIM_TRYOUT_MONTHS") ? atoi(getenv("FORK_SIM_TRYOUT_MONTHS")) : 6, plays_run_month);
            } else if (use_llm) {
                // the model's turns run on their own clock (FORK_SIM_EVERY months)
            } else if (!idle) {
                governance_quarter(able, (m - 1) / 3, &t);
            }
            t.quarter_taxes = 0;
        }
        fork_background_run_month(pump_window_events);
        int now = sim_taxes_now();
        t.quarter_taxes += now >= t.taxes_seen ? now - t.taxes_seen : now; // a new year starts from zero
        t.taxes_seen = now;
        if (m % 3 == 0) {
            int tribute = t.quarter_taxes * 40 / 100;
            if (tribute > city_finance_treasury()) {
                tribute = city_finance_treasury() > 0 ? city_finance_treasury() : 0;
            }
            if (tribute > 0) {
                city_finance_process_sundry(tribute);
                t.tribute += tribute;
            }
        }
        if (m % 12 == 0) {
            print_governance_year(m / 12, &t);
        }
    }
    const char *save_out = getenv("FORK_SIM_SAVE_OUT"); // the city as the run left it, for a picture of it
    if (save_out && *save_out) {
        printf("{\"saved\":\"%s\",\"ok\":%d}\n", save_out, game_file_write_saved_game(save_out));
    }
    if (months % 12) { // a run that ends mid-year still gets its pillars: year -1 is the end of the run
        printf("{\"final_month\":%d}\n", months);
        print_governance_year(-1, &t);
    }
    if (use_llm) {
        printf("{\"llm_calls\":%d,\"failures\":%d,\"cost_usd\":%.4f}\n", llm.calls, llm.failures, llm.cost);
        fork_ai_shutdown();
    }
    return 0;
}

int fork_simulate_run(void (*pump_window_events)(void))
{
    const char *save = getenv("FORK_SIMULATE");
    const char *months_text = getenv("FORK_SIM_MONTHS");
    int months = months_text ? atoi(months_text) : 12;
    double start = now_ms();
    fork_background_setup();
    int no_invasions = getenv("FORK_SIM_NO_INVASIONS") != 0; // design A: no scenario invasions in an old city
    int rule_governor = getenv("FORK_SIM_GOVERNOR") != 0;
    int rule_builder = getenv("FORK_SIM_BUILD") != 0;
    if (game_file_load_saved_game(save[0] == '/' ? save : dir_get_file_at_location(save, PATH_LOCATION_SAVEGAME)) !=
        FILE_LOAD_SUCCESS) { // an absolute path is a run save (agent --resume)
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
    const char *governance = getenv("FORK_SIM_GOVERNANCE");
    if (governance && *governance) {
        scenario_invasion_clear(); // as in an old city (design A)
        holding_sim_remove_herds();
        const char *exam = getenv("FORK_SIM_BREAK"); // the test bed: break one thing (sim_exams.c)
        if (exam && *exam) {
            char what[160];
            if (!sim_exam_break(exam, what, sizeof(what))) {
                printf("{\"error\":\"unknown break %s; known: %s\"}\n", exam, sim_exam_names());
                return 1;
            }
            printf("{\"break\":\"%s\",\"what\":\"%s\"}\n", exam, what);
        }
        governance_run(governance, months, pump_window_events);
        if (getenv("FORK_SIM_AUDIT")) {
            sim_exam_audit_end(months);
        }
        if (getenv("FORK_SIM_CENSUS")) {
            print_building_census("end");
        }
        printf("{\"done\":true,\"total_ms\":%.1f}\n", now_ms() - start);
        return 0;
    }
    print_month(0, 0);
    if (getenv("FORK_SIM_CENSUS")) {
        print_building_census("start");
    }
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
        if (m - 1 == repair_at || (repair_every > 0 && (m - 1) % repair_every == 0)) {
            repair_all_ruins();
        }
        double month_start = now_ms();
        fork_background_run_month(pump_window_events);
        print_month(m, now_ms() - month_start);
    }
    if (getenv("FORK_SIM_CENSUS")) {
        print_building_census("end");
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
