#include "city/message.h"
#include "scenario/data.h"
#include "scenario/earthquake.h"
#include "scenario/invasion.h"
#include "scenario/request.h"
#include "fork/opponent_mind.h"
#include "fork/agent.h"
#include "fork/duel.h"

#include "fork/agent_parse.h"
#include "fork/city_log.h"
#include "fork/controls.h"
#include "fork/holding_sim.h"
#include "fork/house_log.h"
#include "fork/plays.h"
#include "fork/screens.h"
#include "fork/screens_parse.h"

#include "building/building.h"
#include "city/data_private.h"
#include "city/finance.h"
#include "city/labor.h"
#include "city/population.h"
#include "city/ratings.h"
#include "city/resource.h"
#include "city/sentiment.h"
#include "cJSON/cJSON.h"
#include "core/config.h"
#include "game/file.h"
#include "game/settings.h"
#include "game/time.h"
#include "map/grid.h"
#include "map/property.h"
#include "map/terrain.h"

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#ifndef _WIN32
#include <errno.h>
#include <fcntl.h>
#include <sys/wait.h>
#endif

#define BIG 65536

static char dir[512];
static char playbook[512];
static void (*month)(void);
static int messages_seen = -1;
static int start_year, start_month;
static int resumed;

static int gov_month(void);
static cJSON *read_book(const char *file, const char *key);
static void append_line(const char *file, const char *text);

static void date_line(char *buf, size_t size)
{
    char date[32];
    agent_date_text(game_time_year(), game_time_month(), date, sizeof(date));
    snprintf(buf, size, "%s (month %d of your governorship)", date,
        agent_months_between(start_year, start_month, game_time_year(), game_time_month()) + 1);
}

static void add(char *buf, size_t size, const char *format, ...)
{
    size_t used = strlen(buf);
    if (used >= size - 1) {
        return;
    }
    va_list ap;
    va_start(ap, format);
    vsnprintf(buf + used, size - used, format, ap);
    va_end(ap);
}

typedef struct {
    int year, month, treasury, people, mood, food, tax, wages;
    double level;
} state;

static void read_state(state *s)
{
    s->year = game_time_year();
    s->month = game_time_month();
    s->treasury = city_finance_treasury();
    s->people = city_population();
    s->mood = city_sentiment();
    s->food = city_resource_food_supply_months();
    s->tax = city_finance_tax_percentage();
    s->wages = city_labor_wages();
    s->level = plays_house_level();
}

static void tool_status(char *out, size_t size)
{
    state s;
    read_state(&s);
    char date[96];
    date_line(date, sizeof(date));
    add(out, size, "Date: %s. Treasury %d Dn. Tax %d%%, wages %d Dn.\n", date, s.treasury, s.tax, s.wages);
    add(out, size, "People %d, house level %.2f, mood %d, food for %d months.\n", s.people, s.level, s.mood, s.food);
    add(out, size, "Ratings: culture %d, prosperity %d, peace %d, favour %d.\n", city_rating_culture(),
        city_rating_prosperity(), city_rating_peace(), city_rating_favor());
}

static void look_one(const char *arg, char *out, size_t size);

static void tool_look(const char *arg, char *out, size_t size)
{
    if (strchr(arg, ';')) { // several screens in one answer
        const char *cursor = arg;
        char part[200];
        while (agent_next_part(&cursor, part, sizeof(part))) {
            add(out, size, "== %s\n", part);
            look_one(part, out, size);
        }
        return;
    }
    look_one(arg, out, size);
}

static void look_one(const char *arg, char *out, size_t size)
{
    while (*arg == ' ') {
        arg++;
    }
    if (strcmp(arg, "status") == 0) {
        tool_status(out, size);
        return;
    }
    if (strcmp(arg, "scenario") == 0) { // developer's view: the scenario's scripted disasters (not a screen of the game)
        add(out, size, "Scenario earthquake: severity %d (0 none, 1 small, 2 medium, 3 large), %d years after the start (%d), "
            "pattern %d, point (%d,%d), in progress: %d. Start year %d.\n", scenario.earthquake.severity,
            scenario.earthquake.year, scenario.start_year + scenario.earthquake.year, scenario.earthquake.pattern,
            scenario.earthquake_point.x, scenario.earthquake_point.y, scenario_earthquake_is_in_progress(),
            scenario.start_year);
        add(out, size, "Scenario scripted: %d invasions, %u requests.\n", scenario_invasion_count_total(), scenario_request_count_total());
        for (int i = 0; i < scenario_invasion_count_total(); i++) { // upcoming invasions and Caesar's scripted requests (years are real years)
            const invasion_t *inv = scenario_invasion_get(i);
            if (inv && inv->amount.max > 0) {
                add(out, size, "Scenario invasion: year %d month %d, %u-%u soldiers, type %d, from %d, repeats %d times.\n",
                    inv->year + scenario.start_year, inv->month, inv->amount.min, inv->amount.max, inv->type, inv->from, inv->repeat.times);
            }
        }
        for (unsigned int i = 0; i < scenario_request_count_total(); i++) {
            const scenario_request *rq = scenario_request_get(i);
            if (rq && (rq->state == REQUEST_STATE_NORMAL || rq->state == REQUEST_STATE_OVERDUE) && rq->visible) {
                add(out, size, "Scenario request: resource %d, amount %u, state %d, %d months to comply.\n", rq->resource, rq->amount.requested, rq->state, rq->months_to_comply);
            }
        }
        return;
    }
    if (strcmp(arg, "messages") == 0) { // developer's view: the city's message list (type, date, parameters)
        int n = city_message_count();
        add(out, size, "%d messages (newest last): type year month param1 param2\n", n);
        for (int i = 0; i < n; i++) {
            const city_message *m = city_message_get(i);
            if (m) {
                add(out, size, "- type %d, %d/%d, %d %d\n", m->message_type, m->year, m->month, m->param1, m->param2);
            }
        }
        return;
    }
    screen_look look;
    char error[200] = "";
    if (!screens_parse_look(arg, &look, error, sizeof(error))) {
        add(out, size, "ERROR: %s\nScreens:\n%s", error, screens_menu());
        return;
    }
    if (look.has_rect) {
        screens_clamp_rect(&look, map_grid_width(), map_grid_height());
    }
    if (!screens_render(&look, out, size)) {
        add(out, size, "(nothing to show for '%s')\n", arg);
    }
}

#ifndef _WIN32
static unsigned int tile_now(int offset)
{
    return (unsigned int) map_terrain_get(offset) |
        (map_property_is_plaza_earthquake_or_overgrown_garden(offset) ? AGENT_TILE_PLAZA : 0);
}

enum { AS_ORDERS, AS_ORDERS_FAST, AS_RECIPE };
enum { LOOSE, LOST, AGAIN };

// Runs the orders, or the recipe, in the copy; LOST if something other than trees, shrubs or rubble is gone after. AGAIN if the
// fast way did not do what the real orders would (several orders, or one refused for the houses it cuts off).
static int run_and_compare(const char *arg, int how)
{
    static unsigned int land[GRID_SIZE * GRID_SIZE];
    static char report[8192];
    for (int i = 0; i < GRID_SIZE * GRID_SIZE; i++) {
        land[i] = tile_now(i);
    }
    int n = building_count();
    int (*stood)[2] = malloc(sizeof(*stood) * (size_t) (n + 1));
    for (int i = 1; stood && i < n; i++) {
        const building *b = building_get(i);
        stood[i][0] = b->type;
        stood[i][1] = b->state;
    }
    int same = 1;
    if (how == AS_RECIPE) {
        plays_recipe_run(arg, report, sizeof(report));
    } else if (how == AS_ORDERS_FAST) {
        same = controls_execute_in_copy(arg, report, sizeof(report));
    } else {
        controls_execute(arg, report, sizeof(report));
    }
    int lost = !stood || building_count() < n;
    for (int i = 0; i < GRID_SIZE * GRID_SIZE && !lost; i++) {
        lost = agent_tile_lost(land[i], tile_now(i));
    }
    for (int i = 1; i < n && !lost; i++) {
        const building *b = building_get(i);
        lost = agent_building_lost(stood[i][0], stood[i][1], b->type, b->state);
    }
    free(stood);
    return !same ? AGAIN : lost ? LOST : LOOSE;
}

// One month in a child process, on its own copy of the city, with the orders or recipe (arg) or without (arg 0). Not by save and
// load as in `try`: a load changes how the city goes on (FORK.md "10.1 S6"), the copy leaves this city untouched.
static pid_t month_ahead(const char *arg, int how, int *from)
{
    int fd[2];
    if (pipe(fd)) {
        return -1;
    }
    fflush(0); // or what is buffered now could be written twice
    pid_t child = fork();
    if (child < 0) {
        close(fd[0]);
        close(fd[1]);
        return -1;
    }
    if (child == 0) {
        close(fd[0]);
        int null = open("/dev/null", O_WRONLY); // no log lines or autosaves from a month that never was
        dup2(null, STDOUT_FILENO);
        dup2(null, STDERR_FILENO);
        config_set(CONFIG_GP_CH_YEARLY_AUTOSAVE, 0);
        if (setting_monthly_autosave()) {
            setting_toggle_monthly_autosave();
        }
        if (arg) {
            int lost = run_and_compare(arg, how);
            if (write(fd[1], &lost, sizeof(lost)) != sizeof(lost) || lost != LOST) {
                _exit(0);
            }
        }
        month();
        int people = city_population();
        _exit(write(fd[1], &people, sizeof(people)) == sizeof(people) ? 0 : 1);
    }
    close(fd[1]);
    *from = fd[0];
    return child;
}

static int read_int(int fd, int *value) // so short a message comes whole
{
    ssize_t n;
    do {
        n = read(fd, value, sizeof(*value));
    } while (n < 0 && errno == EINTR);
    return n == sizeof(*value);
}

static void month_ahead_end(pid_t child, int fd)
{
    close(fd);
    while (waitpid(child, 0, 0) < 0 && errno == EINTR) {
    }
}

// Orders or a recipe that clear or tear down, played a month ahead beside doing nothing. Returns 1 if they are refused.
static int refused_by_try(const char *arg, int recipe, char *out, size_t size)
{
    const char *setting = getenv("FORK_TRY_FIRST"); // 0 switches it off, to compare games
    if (setting && strcmp(setting, "0") == 0) {
        return 0;
    }
    int fd, fd_idle, lost = LOST, with = 0, without = 0, ok = 0;
    pid_t child = month_ahead(arg, recipe ? AS_RECIPE : AS_ORDERS_FAST, &fd);
    if (child > 0) {
        ok = read_int(fd, &lost);
        if (ok && lost == AGAIN) {
            month_ahead_end(child, fd);
            child = month_ahead(arg, AS_ORDERS, &fd);
            ok = child > 0 && read_int(fd, &lost);
        }
        if (ok && lost) {
            pid_t idle = month_ahead(0, AS_ORDERS, &fd_idle); // beside the other, on its own processor
            ok = read_int(fd, &with);
            if (idle > 0) {
                ok &= read_int(fd_idle, &without);
                month_ahead_end(idle, fd_idle);
            } else {
                ok = 0;
            }
        }
        if (child > 0) {
            month_ahead_end(child, fd);
        }
    }
    int refused = ok && lost && agent_try_refuses(without, with);
    char line[120]; // loose: only trees, shrubs, rubble or nothing at all is gone, so no month was played
    snprintf(line, sizeof(line), "%d\t%s\t%d\t%d", gov_month(), !ok ? "failed" : !lost ? "loose" :
        refused ? "refused" : "passed", without, with);
    append_line("tryfirst.log", line);
    if (!ok) {
        add(out, size, "- the month's tryout of these orders did not run; they go through untried.\n");
    }
    if (refused) {
        add(out, size, "- refused, nothing was done: tried a month ahead on a copy, these orders leave %d people, doing nothing "
            "leaves %d (%d fewer). Something they clear is needed. To do it anyway: %s.\n",
            with, without, without - with, recipe ? "act recipe <name> force" : "\"force\":true beside \"orders\"");
    }
    return refused;
}
#else
static int refused_by_try(const char *arg, int recipe, char *out, size_t size)
{
    return 0;
}
#endif

static int recipe_needs_try(const char *name)
{
    cJSON *book = read_book("recipes.json", "recipes");
    const cJSON *r;
    int need = 0;
    cJSON_ArrayForEach(r, cJSON_GetObjectItem(book, "recipes")) {
        const cJSON *n = cJSON_GetObjectItem(r, "name");
        need |= cJSON_IsString(n) && strcmp(n->valuestring, name) == 0 && agent_recipe_needs_try(r);
    }
    cJSON_Delete(book);
    return need;
}

static void tool_act(const char *arg, char *out, size_t size)
{
    while (*arg == ' ') {
        arg++;
    }
    char report[8192] = "";
    if (strncmp(arg, "recipe", 6) == 0 && (arg[6] == ' ' || !arg[6])) {
        const char *start = arg + 6;
        while (*start == ' ') {
            start++;
        }
        char name[200];
        snprintf(name, sizeof(name), "%s", start);
        size_t length = strlen(name);
        int force = length > 6 && strcmp(name + length - 6, " force") == 0;
        if (force) {
            name[length - 6] = 0;
        }
        if (!force && recipe_needs_try(name) && refused_by_try(name, 1, out, size)) {
            return;
        }
        if (!plays_recipe_run(name, report, sizeof(report))) {
            add(out, size, "ERROR: no recipe called '%s'. Try: memory search <words>\n", name);
            return;
        }
        add(out, size, "%s", report);
        return;
    }
    if (agent_orders_need_try(arg) && refused_by_try(arg, 0, out, size)) {
        return;
    }
    int n = controls_execute(arg, report, sizeof(report));
    add(out, size, "%s", report);
    if (n == 0) {
        add(out, size, "ERROR: no orders read; give {\"orders\":[...]} (see: menu) or: act recipe <name>\n");
    }
}

static void tool_dry(const char *arg, char *out, size_t size)
{
    char *text = strdup(arg);
    char *key = text ? strstr(text, "\"orders\"") : 0;
    if (key && !strstr(text, "\"plan\"")) {
        memcpy(key, "\"plan\" ", 7); // same length as "orders" with its quotes (8): pad with a space
        key[7] = ' ';
    }
    char report[8192] = "";
    int n = text ? controls_dry_run(text, report, sizeof(report)) : 0;
    add(out, size, "%s", report);
    if (n == 0) {
        add(out, size, "ERROR: no plan read; give {\"plan\":[...]} or {\"orders\":[...]}\n");
    }
    free(text);
}

static void copy_path(char *path, size_t size)
{
    snprintf(path, size, "%s/tryout.svx", dir);
}

static void tool_try(const char *arg, char *out, size_t size)
{
    while (*arg == ' ') {
        arg++;
    }
    int months = atoi(arg);
    while (*arg && *arg != ' ') {
        arg++;
    }
    while (*arg == ' ') {
        arg++;
    }
    if (months < 1 || months > 24 || !*arg) {
        add(out, size, "ERROR: usage: try <months 1-24> <json orders | recipe name>\n");
        return;
    }
    char copy[600];
    copy_path(copy, sizeof(copy));
    if (!game_file_write_saved_game(copy)) {
        add(out, size, "ERROR: could not copy the city for the tryout\n");
        return;
    }
    state before, with, without;
    read_state(&before);
    char report[4096] = "";
    if (*arg == '{' || *arg == '[') {
        controls_execute(arg, report, sizeof(report));
    } else if (!plays_recipe_run(arg, report, sizeof(report))) {
        add(out, size, "ERROR: no recipe called '%s'\n", arg);
        game_file_load_saved_game(copy);
        remove(copy);
        return;
    }
    for (int i = 0; i < months; i++) {
        month();
    }
    read_state(&with);
    game_file_load_saved_game(copy);
    for (int i = 0; i < months; i++) {
        month();
    }
    read_state(&without);
    game_file_load_saved_game(copy);
    remove(copy);
    add(out, size, "Tryout %d months, with it: house level %.2f, treasury %d, people %d, mood %d, food %d months.\n",
        months, with.level, with.treasury, with.people, with.mood, with.food);
    add(out, size, "Doing nothing:      house level %.2f, treasury %d, people %d, mood %d, food %d months.\n",
        without.level, without.treasury, without.people, without.mood, without.food);
    add(out, size, "Difference: house level %+.2f, treasury %+d, people %+d, mood %+d (now: level %.2f, treasury %d). "
        "The city is back as it was.\n", with.level - without.level, with.treasury - without.treasury,
        with.people - without.people, with.mood - without.mood, before.level, before.treasury);
}

typedef struct {
    int donated, tribute, sundries, interest;
} outside;

static outside outside_of(const finance_overview *f)
{
    outside o = { f->income.donated, f->expenses.tribute, f->expenses.sundries, f->expenses.interest };
    return o;
}

static void tool_advance(const char *arg, char *out, size_t size)
{
    int months = atoi(arg);
    int quiet = strstr(arg, "quiet") != NULL; // "advance 2 quiet": no population alarm (the driver already knows)
    if (months < 1 || months > 12) {
        add(out, size, "ERROR: usage: advance <months 1-12> [quiet]\n");
        return;
    }
    state before, after;
    read_state(&before);
    outside out_before = outside_of(city_finance_overview_this_year());
    int debt_before = city_data.emperor.debt_state;
    screens_house_need was[16], now[16];
    int n_was = screens_house_needs(was, 16);
    int done = 0, alarm = 0, last_people = before.people;
    for (int i = 0; i < months; i++) {
        if (i % 3 == 0) {
            holding_sim_remove_herds();
        }
        month();
        done++;
        // alarm: people leaving fast (5% in a month, or 10% since the advance began): stop so the governor can act now
        int now_people = city_population();
        if (!quiet && before.people >= 300 &&
            ((last_people - now_people) * 100 > last_people * 5 || (before.people - now_people) * 100 > before.people * 10)) {
            alarm = 1;
            break;
        }
        last_people = now_people;
    }
    read_state(&after);
    int n_now = screens_house_needs(now, 16);
    char date[96];
    date_line(date, sizeof(date));
    add(out, size, "Now %s. Treasury %d (%+d). House level %.2f (%+.2f). People %d (%+d). Mood %d "
        "(%+d). Food %d months.\n", date, after.treasury, after.treasury - before.treasury,
        after.level, after.level - before.level, after.people, after.people - before.people, after.mood,
        after.mood - before.mood, after.food);
    if (alarm) {
        add(out, size, "ALARM: stopped after %d of %d months because people are leaving fast (%d -> %d). Look at what "
            "changed (water, food, jobs, fire, tax, favour) before the next month; %d months are still to run.\n",
            done, months, before.people, after.people, months - done);
    }
    outside here = outside_of(city_finance_overview_this_year());
    if (after.year != before.year) { // the year turned: add what the old year ended with
        outside last = outside_of(city_finance_overview_last_year());
        here.donated += last.donated - out_before.donated;
        here.sundries += last.sundries - out_before.sundries;
        here.tribute += last.tribute - out_before.tribute;
        here.interest += last.interest - out_before.interest;
        out_before = (outside) { 0, 0, 0, 0 };
    }
    int d_in = here.donated - out_before.donated, d_tribute = here.tribute - out_before.tribute,
        d_sundry = here.sundries - out_before.sundries, d_interest = here.interest - out_before.interest;
    if (d_in || d_tribute || d_sundry || d_interest) {
        add(out, size, "Other money:");
        if (d_in) {
            add(out, size, " +%d donations and gifts", d_in);
        }
        if (d_sundry) {
            add(out, size, " -%d sundries (theft, fines, gifts sent)", d_sundry);
        }
        if (d_tribute) {
            add(out, size, " -%d tribute to Rome", d_tribute);
        }
        if (d_interest) {
            add(out, size, " -%d loan interest", d_interest);
        }
        add(out, size, ".\n");
    }
    if (d_tribute) {
        add(out, size, "Tribute: Rome takes it once a year, at the year's end. In a year with a profit it is the larger of "
            "a fixed sum by population (50 Dn under 500 people, 150, 225 over 1,000, 300, 400, 500 over 5,000) and a "
            "quarter of the year's profit (donations, gifts and Rome's rescue loan count as income). In a year with "
            "a loss it is 100 or 200 Dn over 1,000 people; nothing if the treasury was empty. This time %d Dn.\n",
            d_tribute);
    }
    if (debt_before == 0 && city_data.emperor.debt_state >= 1) {
        add(out, size, "Rome's rescue loan: the treasury fell below zero, so Rome paid in a loan (the donation above), "
            "cut the prosperity rating, and charges interest on it. Falling below zero again costs 5 favour, and a "
            "year in debt costs 10 more.\n");
    } else if (debt_before < city_data.emperor.debt_state) {
        add(out, size, "The treasury is below zero again: Rome costs favour for it (5, then 10 after a year).\n");
    }
    char news[2048] = "";
    screens_messages_summary(news, sizeof(news), &messages_seen);
    add(out, size, "Messages: %s", *news ? news : "none\n");
    int shown = 0;
    for (int i = 0; i < n_now; i++) {
        int houses_before = 0;
        for (int k = 0; k < n_was; k++) {
            if (was[k].reason == now[i].reason) {
                houses_before = was[k].houses;
            }
        }
        if (houses_before != now[i].houses) {
            add(out, size, "%sGroup changed: %.80s: %d -> %d houses.\n", shown++ ? "" : "Housing: ", now[i].text,
                houses_before, now[i].houses);
        }
    }
    for (int k = 0; k < n_was; k++) {
        int still = 0;
        for (int i = 0; i < n_now; i++) {
            still |= was[k].reason == now[i].reason;
        }
        if (!still) {
            add(out, size, "%sGroup gone: %.80s (was %d houses).\n", shown++ ? "" : "Housing: ", was[k].text,
                was[k].houses);
        }
    }
    if (!shown) {
        add(out, size, "Housing groups unchanged.\n");
    }
}

static int write_book_in(const char *base, const char *file, const cJSON *root);
static int write_book(const char *file, const cJSON *root)
{
    return write_book_in(playbook, file, root);
}

// ---- memory ----

static cJSON *read_book_in(const char *base, const char *file, const char *key)
{
    char path[640];
    snprintf(path, sizeof(path), "%s/%s", base, file);
    FILE *f = fopen(path, "rb");
    cJSON *root = 0;
    if (f) {
        static char text[262144];
        size_t n = fread(text, 1, sizeof(text) - 1, f);
        text[n] = 0;
        fclose(f);
        root = cJSON_Parse(text);
    }
    if (!root) {
        root = cJSON_CreateObject();
    }
    if (!cJSON_IsArray(cJSON_GetObjectItem(root, key))) {
        cJSON_DeleteItemFromObject(root, key);
        cJSON_AddArrayToObject(root, key);
    }
    return root;
}

static cJSON *read_book(const char *file, const char *key)
{
    return read_book_in(playbook, file, key);
}

static int write_book_in(const char *base, const char *file, const cJSON *root)
{
    char path[640], tmp[660];
    snprintf(path, sizeof(path), "%s/%s", base, file);
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    char *text = cJSON_Print(root);
    FILE *f = text ? fopen(tmp, "wb") : 0;
    int ok = f && fputs(text, f) >= 0;
    if (f) {
        ok &= fclose(f) == 0;
    }
    cJSON_free(text);
    return ok && rename(tmp, path) == 0;
}

static void tool_memory(const char *arg, char *out, size_t size)
{
    while (*arg == ' ') {
        arg++;
    }
    const char *rest = arg;
    while (*rest && *rest != ' ') {
        rest++;
    }
    while (*rest == ' ') {
        rest++;
    }
    char error[300] = "";
    if (strncmp(arg, "search", 6) == 0) {
        cJSON *notes = read_book("notes.json", "notes");
        cJSON *recipes = read_book("recipes.json", "recipes");
        char found[8192] = "";
        int n = agent_search(cJSON_GetObjectItem(notes, "notes"), rest, 10, found, sizeof(found));
        int r = agent_search(cJSON_GetObjectItem(recipes, "recipes"), rest, 10 - (n > 9 ? 9 : n), found,
            sizeof(found));
        add(out, size, "%d notes, %d recipes match '%s'.\n%s", n, r, rest, found);
        if (n > 0) {
            write_book("notes.json", notes);
        }
        cJSON_Delete(notes);
        cJSON_Delete(recipes);
    } else if (strncmp(arg, "add-note", 8) == 0 || strncmp(arg, "add-recipe", 10) == 0) {
        int is_note = strncmp(arg, "add-note", 8) == 0;
        const char *file = is_note ? "notes.json" : "recipes.json", *key = is_note ? "notes" : "recipes";
        cJSON *entry = cJSON_Parse(rest);
        cJSON *root = read_book(file, key);
        cJSON *book = cJSON_GetObjectItem(root, key);
        if (!entry) {
            add(out, size, "ERROR: the entry is not JSON\n");
        } else if (!(is_note ? agent_note_valid(entry, book, error, sizeof(error)) :
            agent_recipe_valid(entry, book, error, sizeof(error)))) {
            add(out, size, "ERROR: %s\n", error);
        } else {
            cJSON_AddItemToArray(book, entry);
            entry = 0;
            if (write_book(file, root)) {
                if (!is_note) {
                    plays_recipes_reload();
                }
                add(out, size, "Added %s '%s' (%d now).\n", is_note ? "note" : "recipe",
                    cJSON_GetObjectItem(cJSON_GetArrayItem(book, cJSON_GetArraySize(book) - 1),
                    is_note ? "id" : "name")->valuestring, cJSON_GetArraySize(book));
            } else {
                add(out, size, "ERROR: could not write %s/%s\n", playbook, file);
            }
        }
        cJSON_Delete(entry);
        cJSON_Delete(root);
    } else if (strncmp(arg, "edit-note", 9) == 0) {
        char id[80] = "";
        int k = 0;
        while (*rest && *rest != ' ' && k < 79) {
            id[k++] = *rest++;
        }
        while (*rest == ' ') {
            rest++;
        }
        cJSON *root = read_book("notes.json", "notes");
        cJSON *note = 0, *n;
        cJSON_ArrayForEach(n, cJSON_GetObjectItem(root, "notes")) {
            const cJSON *nid = cJSON_GetObjectItem(n, "id");
            if (cJSON_IsString(nid) && strcmp(nid->valuestring, id) == 0) {
                note = n;
            }
        }
        cJSON *fields = cJSON_Parse(rest);
        if (!note) {
            add(out, size, "ERROR: no note with id '%s' (memory search <words> shows ids)\n", id);
        } else if (!agent_note_edit(note, fields, error, sizeof(error))) {
            add(out, size, "ERROR: %s\n", error);
        } else if (write_book("notes.json", root)) {
            add(out, size, "Revised note '%s'.\n", id);
        } else {
            add(out, size, "ERROR: could not write %s/notes.json\n", playbook);
        }
        cJSON_Delete(fields);
        cJSON_Delete(root);
    } else if (strncmp(arg, "list", 4) == 0 || strncmp(arg, "tidy", 4) == 0) {
        cJSON *root = read_book("notes.json", "notes");
        cJSON *book = cJSON_GetObjectItem(root, "notes");
        if (strncmp(arg, "list", 4) == 0) {
            cJSON *n;
            cJSON_ArrayForEach(n, book) {
                char line[400];
                agent_note_line(n, line, sizeof(line));
                add(out, size, "%s", line);
            }
            add(out, size, "%d of %d notes.\n", cJSON_GetArraySize(book), AGENT_MAX_NOTES);
        } else {
            char rep[3000];
            agent_tidy_report(book, rep, sizeof(rep));
            add(out, size, "%s", rep);
        }
        cJSON_Delete(root);
    } else if (strncmp(arg, "merge", 5) == 0 || strncmp(arg, "confidence", 10) == 0) {
        int is_merge = strncmp(arg, "merge", 5) == 0;
        char a[80] = "", b[80] = "";
        sscanf(rest, "%79s %79s", a, b);
        cJSON *root = read_book("notes.json", "notes");
        cJSON *book = cJSON_GetObjectItem(root, "notes"), *ka = 0, *kb = 0, *n;
        cJSON_ArrayForEach(n, book) {
            const cJSON *nid = cJSON_GetObjectItem(n, "id");
            if (cJSON_IsString(nid) && strcmp(nid->valuestring, a) == 0) {
                ka = n;
            }
            if (cJSON_IsString(nid) && strcmp(nid->valuestring, b) == 0) {
                kb = n;
            }
        }
        if (!ka || (is_merge && (!kb || kb == ka))) {
            add(out, size, "ERROR: %s (memory list shows ids)\n", is_merge ?
                "usage: memory merge <keep_id> <drop_id>, two different existing notes" :
                "usage: memory confidence <id> up|down, with an existing id");
        } else if (is_merge) {
            agent_note_merge(ka, kb);
            cJSON_DetachItemViaPointer(book, kb);
            cJSON_Delete(kb);
            add(out, size, write_book("notes.json", root) ? "Merged '%s' into '%s' (%d notes now).\n" :
                "ERROR: could not write notes.json (%s %s %d)\n", b, a, cJSON_GetArraySize(book));
        } else if (strcmp(b, "up") && strcmp(b, "down")) {
            add(out, size, "ERROR: usage: memory confidence <id> up|down\n");
        } else {
            int r = agent_note_step_confidence(ka, strcmp(b, "up") == 0);
            if (r < 0) {
                cJSON_Delete(cJSON_DetachItemViaPointer(book, ka));
            }
            if (!write_book("notes.json", root)) {
                add(out, size, "ERROR: could not write notes.json\n");
            } else if (r < 0) {
                add(out, size, "Note '%s' was at low confidence: removed (%d notes now).\n", a,
                    cJSON_GetArraySize(book));
            } else {
                add(out, size, r ? "Note '%s' confidence moved %s.\n" : "Note '%s' is already at high confidence.\n",
                    a, b);
            }
        }
        cJSON_Delete(root);
    } else {
        add(out, size, "ERROR: usage: memory search <words> | list | tidy | merge <keep> <drop> | confidence <id> up|down | add-note <json> | add-recipe <json> | edit-note <id> <json>\n");
    }
}

// ---- predictions and the journal (kept in the agent dir, not the playbook) ----

static void tool_predict(const char *arg, char *out, size_t size)
{
    while (*arg == ' ') {
        arg++;
    }
    if (!*arg) {
        add(out, size, "ERROR: usage: predict '<what you expect, and by when>'\n");
        return;
    }
    state s;
    read_state(&s);
    cJSON *root = read_book_in(dir, "predictions.json", "predictions");
    cJSON *list = cJSON_GetObjectItem(root, "predictions");
    char date[32];
    agent_date_text(s.year, s.month, date, sizeof(date));
    cJSON *p = cJSON_CreateObject();
    cJSON_AddNumberToObject(p, "id", cJSON_GetArraySize(list) + 1);
    cJSON_AddStringToObject(p, "text", arg);
    cJSON_AddStringToObject(p, "date", date);
    cJSON_AddNumberToObject(p, "year", s.year);
    cJSON_AddNumberToObject(p, "month", s.month);
    cJSON_AddNumberToObject(p, "level", (int) (s.level * 100 + 0.5) / 100.0);
    cJSON_AddNumberToObject(p, "treasury", s.treasury);
    cJSON_AddNumberToObject(p, "people", s.people);
    cJSON_AddNumberToObject(p, "mood", s.mood);
    cJSON_AddItemToArray(list, p);
    int id = cJSON_GetArraySize(list);
    add(out, size, write_book_in(dir, "predictions.json", root) ? "Stored prediction %d (%s). Check it with: review\n" :
        "ERROR: could not store prediction %d (%s)\n", id, date);
    cJSON_Delete(root);
}

static void tool_review(char *out, size_t size)
{
    state now;
    read_state(&now);
    cJSON *root = read_book_in(dir, "predictions.json", "predictions");
    cJSON *p;
    int shown = 0;
    cJSON_ArrayForEach(p, cJSON_GetObjectItem(root, "predictions")) { // stored oldest first
        int age = agent_months_between((int) cJSON_GetNumberValue(cJSON_GetObjectItem(p, "year")),
            (int) cJSON_GetNumberValue(cJSON_GetObjectItem(p, "month")), now.year, now.month);
        if (age < 6) {
            continue;
        }
        if (shown >= 20) {
            add(out, size, "(more old predictions exist; only the 20 oldest are shown)\n");
            break;
        }
        shown++;
        add(out, size, "#%d (%s, %d months ago): %s\n   then: house level %.2f, treasury %d, people %d, mood %d\n"
            "   now:  house level %.2f, treasury %d, people %d, mood %d\n",
            (int) cJSON_GetNumberValue(cJSON_GetObjectItem(p, "id")), cJSON_GetObjectItem(p, "date")->valuestring,
            age, cJSON_GetObjectItem(p, "text")->valuestring, cJSON_GetNumberValue(cJSON_GetObjectItem(p, "level")),
            (int) cJSON_GetNumberValue(cJSON_GetObjectItem(p, "treasury")),
            (int) cJSON_GetNumberValue(cJSON_GetObjectItem(p, "people")),
            (int) cJSON_GetNumberValue(cJSON_GetObjectItem(p, "mood")), now.level, now.treasury, now.people, now.mood);
    }
    if (!shown) {
        add(out, size, "No prediction is 6 months old yet (%d stored).\n",
            cJSON_GetArraySize(cJSON_GetObjectItem(root, "predictions")));
    }
    cJSON_Delete(root);
}

static void tool_journal(const char *arg, char *out, size_t size)
{
    while (*arg == ' ') {
        arg++;
    }
    cJSON *root = read_book_in(dir, "journal.json", "entries");
    cJSON *list = cJSON_GetObjectItem(root, "entries");
    if (strncmp(arg, "add", 3) == 0 && (arg[3] == ' ' || !arg[3])) {
        const char *text = arg + 3;
        while (*text == ' ') {
            text++;
        }
        if (!*text) {
            add(out, size, "ERROR: usage: journal add '<text>'\n");
        } else {
            char date[96];
            date_line(date, sizeof(date));
            cJSON *e = cJSON_CreateObject();
            cJSON_AddStringToObject(e, "date", date);
            cJSON_AddStringToObject(e, "text", text);
            cJSON_AddItemToArray(list, e);
            add(out, size, write_book_in(dir, "journal.json", root) ? "Journal entry %d added.\n" :
                "ERROR: could not write the journal (%d)\n", cJSON_GetArraySize(list));
        }
    } else if (*arg) {
        add(out, size, "ERROR: usage: journal | journal add '<text>'\n");
    } else {
        int n = cJSON_GetArraySize(list);
        if (!n) {
            add(out, size, "The journal is empty.\n");
        }
        for (int i = n > 10 ? n - 10 : 0; i < n; i++) {
            const cJSON *e = cJSON_GetArrayItem(list, i);
            add(out, size, "[%s] %s\n", cJSON_GetObjectItem(e, "date")->valuestring,
                cJSON_GetObjectItem(e, "text")->valuestring);
        }
    }
    cJSON_Delete(root);
}

// ---- the run's records: state.json (for --resume), history.jsonl (one line per advance), calls.log ----

static int gov_month(void)
{
    return agent_months_between(start_year, start_month, game_time_year(), game_time_month()) + 1;
}

static void write_state(const char *save_path)
{
    cJSON *o = cJSON_CreateObject();
    char date[32];
    agent_date_text(game_time_year(), game_time_month(), date, sizeof(date));
    cJSON_AddStringToObject(o, "save", save_path ? save_path : "");
    cJSON_AddNumberToObject(o, "start_year", start_year);
    cJSON_AddNumberToObject(o, "start_month", start_month);
    cJSON_AddNumberToObject(o, "month_of_governorship", gov_month());
    cJSON_AddNumberToObject(o, "year", game_time_year());
    cJSON_AddNumberToObject(o, "month", game_time_month());
    cJSON_AddStringToObject(o, "date", date);
    cJSON_AddStringToObject(o, "playbook", playbook);
    cJSON_AddNumberToObject(o, "resumes", resumed);
    write_book_in(dir, "state.json", o);
    cJSON_Delete(o);
}

static void append_line(const char *file, const char *text)
{
    char path[640];
    snprintf(path, sizeof(path), "%s/%s", dir, file);
    FILE *f = fopen(path, "ab");
    if (f) {
        fprintf(f, "%s\n", text);
        fclose(f);
    }
}

static void write_history(int is_start)
{
    state s;
    read_state(&s);
    city_finance_calculate_totals(); // the game only sums the books when an advisor window opens
    const finance_overview *this_y = city_finance_overview_this_year(), *last_y = city_finance_overview_last_year();
    cJSON *o = cJSON_CreateObject();
    if (is_start) {
        cJSON_AddTrueToObject(o, "start");
    }
    cJSON_AddNumberToObject(o, "gm_month", gov_month());
    cJSON_AddNumberToObject(o, "year", s.year);
    cJSON_AddNumberToObject(o, "month", s.month);
    char date[32];
    agent_date_text(s.year, s.month, date, sizeof(date));
    cJSON_AddStringToObject(o, "date", date);
    cJSON_AddNumberToObject(o, "level", (int) (s.level * 100 + 0.5) / 100.0);
    cJSON_AddNumberToObject(o, "people", s.people);
    cJSON_AddNumberToObject(o, "treasury", s.treasury);
    cJSON_AddNumberToObject(o, "mood", s.mood);
    cJSON_AddNumberToObject(o, "favour", city_rating_favor());
    cJSON_AddNumberToObject(o, "culture", city_rating_culture());
    cJSON_AddNumberToObject(o, "prosperity", city_rating_prosperity());
    cJSON_AddNumberToObject(o, "peace", city_rating_peace());
    cJSON_AddNumberToObject(o, "food", s.food);
    cJSON_AddNumberToObject(o, "tax", s.tax);
    cJSON_AddNumberToObject(o, "wages", s.wages);
    cJSON_AddNumberToObject(o, "exports", this_y->income.exports);
    cJSON_AddNumberToObject(o, "theft", city_data.finance.stolen_this_year);
    cJSON_AddNumberToObject(o, "taxes", this_y->income.taxes);
    cJSON_AddNumberToObject(o, "donated", this_y->income.donated);
    cJSON_AddNumberToObject(o, "tribute", this_y->expenses.tribute);
    cJSON_AddNumberToObject(o, "interest", this_y->expenses.interest);
    cJSON_AddNumberToObject(o, "sundries", this_y->expenses.sundries);
    cJSON_AddNumberToObject(o, "last_exports", last_y->income.exports);
    cJSON_AddNumberToObject(o, "last_theft", city_data.finance.stolen_last_year);
    cJSON_AddNumberToObject(o, "last_taxes", last_y->income.taxes);
    cJSON_AddNumberToObject(o, "last_tribute", last_y->expenses.tribute);
    cJSON_AddNumberToObject(o, "income", this_y->income.total);
    cJSON_AddNumberToObject(o, "expenses", this_y->expenses.total);
    cJSON_AddNumberToObject(o, "wages_paid", this_y->expenses.wages);
    cJSON_AddNumberToObject(o, "construction", this_y->expenses.construction);
    cJSON_AddNumberToObject(o, "unemployment", city_labor_unemployment_percentage());
    // the housing screen's groups (what houses wait for), so a turn can see whether its work moved them
    static screens_house_need needs[8];
    int nn = screens_house_needs(needs, 8);
    cJSON *ga = cJSON_AddArrayToObject(o, "needs");
    for (int k = 0; k < nn; k++) {
        cJSON *g = cJSON_CreateObject();
        cJSON_AddStringToObject(g, "text", needs[k].text);
        cJSON_AddNumberToObject(g, "houses", needs[k].houses);
        cJSON_AddNumberToObject(g, "declining", needs[k].declining);
        cJSON_AddItemToArray(ga, g);
    }
    char *text = cJSON_PrintUnformatted(o);
    if (text) {
        append_line("history.jsonl", text);
        house_log_month(dir, gov_month());
        city_log_month(dir, gov_month());
    }
    cJSON_free(text);
    cJSON_Delete(o);
}

// ---- the server loop ----

static char *read_file(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        return 0;
    }
    char *text = malloc(BIG);
    size_t n = text ? fread(text, 1, BIG - 1, f) : 0;
    if (text) {
        text[n] = 0;
    }
    fclose(f);
    return text;
}

static int quit_requested;

static void answer(const char *tool, const char *arg, char *out, size_t size)
{
    out[0] = 0;
    if (strcmp(tool, "look") == 0) {
        tool_look(arg, out, size);
    } else if (strcmp(tool, "act") == 0) {
        tool_act(arg, out, size);
    } else if (strcmp(tool, "menu") == 0) {
        add(out, size, "%s", controls_menu());
    } else if (strcmp(tool, "dry") == 0) {
        tool_dry(arg, out, size);
    } else if (strcmp(tool, "try") == 0) {
        tool_try(arg, out, size);
    } else if (strcmp(tool, "advance") == 0) {
        tool_advance(arg, out, size);
        if (strncmp(out, "ERROR", 5) != 0) {
            write_history(0);
        }
    } else if (strcmp(tool, "memory") == 0) {
        tool_memory(arg, out, size);
    } else if (strcmp(tool, "predict") == 0) {
        tool_predict(arg, out, size);
    } else if (strcmp(tool, "review") == 0) {
        tool_review(out, size);
    } else if (strcmp(tool, "journal") == 0) {
        tool_journal(arg, out, size);
    } else if (strcmp(tool, "duel") == 0) {
        fork_duel_tool(arg, out, size); // 11.6z k7
    } else if (strcmp(tool, "ping") == 0) {
        add(out, size, "ready\n");
    } else if (strcmp(tool, "snapshot") == 0) {
        // snapshot <name>: a copy of the city in the run folder as snap-<name>.svx (for pictures after the run)
        char path[700];
        snprintf(path, sizeof(path), "%s/snap-%.40s.svx", dir, arg && *arg ? arg : "now");
        add(out, size, game_file_write_saved_game(path) ? "Saved %s\n" : "ERROR: could not save %s\n", path);
    } else if (strcmp(tool, "quit") == 0) {
        const char *save_out = getenv("FORK_SIM_SAVE_OUT");
        if (save_out && *save_out) {
            int ok = game_file_write_saved_game(save_out);
            add(out, size, "Saved %s (%s).\n", save_out, ok ? "ok" : "failed");
            if (ok) {
                write_state(save_out);
                if (getenv("FORK_OPPONENT_MEANS")) {
                    fork_opponent_mind_write_means(save_out); // 11.6z k5
                }
                add(out, size, "State written to %s/state.json (resume: tools/agent/start.sh --resume %s).\n", dir, dir);
            }
        }
        add(out, size, "Bye.\n");
        quit_requested = 1;
    } else {
        add(out, size, "ERROR: no tool '%s'. Tools: look, act, menu, dry, try, advance, memory, predict, review, journal, quit\n", tool);
    }
}

static void respond(const char *text)
{
    char path[640], tmp[660];
    snprintf(path, sizeof(path), "%s/response.txt", dir);
    snprintf(tmp, sizeof(tmp), "%s/response.tmp", dir);
    FILE *f = fopen(tmp, "wb");
    if (f) {
        fputs(text, f);
        fclose(f);
        rename(tmp, path);
    }
}

static int64_t now_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t) ts.tv_sec * 1000000000 + ts.tv_nsec;
}

int fork_agent_run(void (*run_month)(void))
{
    const char *d = getenv("FORK_AGENT_DIR");
    if (!d || !*d) {
        printf("{\"error\":\"FORK_AGENT_DIR is not set\"}\n");
        return 1;
    }
    snprintf(dir, sizeof(dir), "%s", d);
    const char *pb = getenv("FORK_AGENT_PLAYBOOK");
    snprintf(playbook, sizeof(playbook), "%s", pb && *pb ? pb : "tools/plays");
    char recipes[700];
    snprintf(recipes, sizeof(recipes), "%s/recipes.json", playbook);
    setenv("FORK_PLAYS_RECIPES", recipes, 1);
    month = run_month;
    start_year = game_time_year();
    start_month = game_time_month();
    const char *resume = getenv("FORK_AGENT_RESUME");
    if (resume && *resume == '1') { // a resumed run keeps counting months of governorship from its first start
        cJSON *st = read_book_in(dir, "state.json", "none");
        const cJSON *sy = cJSON_GetObjectItem(st, "start_year"), *sm = cJSON_GetObjectItem(st, "start_month"),
            *rs = cJSON_GetObjectItem(st, "resumes");
        if (cJSON_IsNumber(sy) && cJSON_IsNumber(sm)) {
            start_year = (int) sy->valuedouble;
            start_month = (int) sm->valuedouble;
            resumed = (cJSON_IsNumber(rs) ? (int) rs->valuedouble : 0) + 1;
        }
        cJSON_Delete(st);
    }
    char scratch[256] = "";
    screens_messages_summary(scratch, sizeof(scratch), &messages_seen); // what was already said before we started
    char request[700];
    snprintf(request, sizeof(request), "%s/request.json", dir);
    remove(request);
    if (!resumed) {
        write_history(1);
        write_state("");
    }
    printf("{\"agent\":\"ready\",\"dir\":\"%s\"}\n", dir);
    fflush(stdout);
    static char out[BIG];
    int64_t since = now_ns(); // the last request: naps grow with the time waited since, long ones after 2 seconds
    while (!quit_requested) {
        char *text = read_file(request);
        if (!text) {
            int64_t waited = now_ns() - since, nap = waited / 8;
            if (waited >= 2000000000) {
                nap = 20 * 1000 * 1000;
            } else if (nap < 50 * 1000) {
                nap = 50 * 1000;
            } else if (nap > 500 * 1000) {
                nap = 500 * 1000;
            }
            struct timespec ts = { 0, (long) nap };
            nanosleep(&ts, 0);
            continue;
        }
        char tool[32] = "", arg[BIG / 2];
        if (!agent_parse_request(text, tool, sizeof(tool), arg, sizeof(arg))) {
            if (!strchr(text, '}')) { // half written: wait a moment and read again
                free(text);
                struct timespec ts = { 0, 20 * 1000 * 1000 };
                nanosleep(&ts, 0);
                text = read_file(request);
                if (text && agent_parse_request(text, tool, sizeof(tool), arg, sizeof(arg))) {
                    goto parsed;
                }
            }
            out[0] = 0;
            add(out, sizeof(out), "ERROR: the request is not {\"tool\":...,\"arg\":...}\n");
            goto reply;
        }
parsed:
        answer(tool, arg, out, sizeof(out));
reply:
        if (strcmp(tool, "duel") != 0) { // JSON for a program, whole
            agent_truncate(out, sizeof(out), strcmp(tool, "look") == 0 || strcmp(tool, "menu") == 0 ? AGENT_LOOK_MAX : AGENT_RESPONSE_MAX);
        }
        if (strcmp(tool, "ping") != 0) { // calls.log: tool, characters in, characters out, month of governorship, game year
            char line[160];
            snprintf(line, sizeof(line), "%s\t%d\t%d\t%d\t%d", tool, (int) strlen(arg), (int) strlen(out), gov_month(),
                game_time_year());
            append_line("calls.log", line);
        }
        remove(request); // before the answer: the caller may write its next request the moment it sees one
        respond(out);
        since = now_ns();
        free(text);
    }
    return 0;
}
