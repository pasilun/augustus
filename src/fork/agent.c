#include "fork/agent.h"

#include "fork/agent_parse.h"
#include "fork/controls.h"
#include "fork/holding_sim.h"
#include "fork/plays.h"
#include "fork/screens.h"
#include "fork/screens_parse.h"

#include "city/finance.h"
#include "city/labor.h"
#include "city/population.h"
#include "city/ratings.h"
#include "city/resource.h"
#include "city/sentiment.h"
#include "cJSON/cJSON.h"
#include "game/file.h"
#include "game/time.h"
#include "map/grid.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define BIG 65536

static char dir[512];
static char playbook[512];
static void (*month)(void);
static int messages_seen = -1;
static int start_year, start_month;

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

static void tool_act(const char *arg, char *out, size_t size)
{
    while (*arg == ' ') {
        arg++;
    }
    char report[8192] = "";
    if (strncmp(arg, "recipe", 6) == 0 && (arg[6] == ' ' || !arg[6])) {
        const char *name = arg + 6;
        while (*name == ' ') {
            name++;
        }
        if (!plays_recipe_run(name, report, sizeof(report))) {
            add(out, size, "ERROR: no recipe called '%s'. Try: memory search <words>\n", name);
            return;
        }
        add(out, size, "%s", report);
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
    if (months < 1 || months > 12) {
        add(out, size, "ERROR: usage: advance <months 1-12>\n");
        return;
    }
    state before, after;
    read_state(&before);
    outside out_before = outside_of(city_finance_overview_this_year());
    screens_house_need was[16], now[16];
    int n_was = screens_house_needs(was, 16);
    for (int i = 0; i < months; i++) {
        if (i % 3 == 0) {
            holding_sim_remove_herds();
        }
        month();
    }
    read_state(&after);
    int n_now = screens_house_needs(now, 16);
    char date[96];
    date_line(date, sizeof(date));
    add(out, size, "Now %s. Treasury %d (%+d). House level %.2f (%+.2f). People %d (%+d). Mood %d "
        "(%+d). Food %d months.\n", date, after.treasury, after.treasury - before.treasury,
        after.level, after.level - before.level, after.people, after.people - before.people, after.mood,
        after.mood - before.mood, after.food);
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
    } else {
        add(out, size, "ERROR: usage: memory search <words> | add-note <json> | add-recipe <json> | edit-note <id> <json>\n");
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
    cJSON_ArrayForEach(p, cJSON_GetObjectItem(root, "predictions")) {
        int age = agent_months_between((int) cJSON_GetNumberValue(cJSON_GetObjectItem(p, "year")),
            (int) cJSON_GetNumberValue(cJSON_GetObjectItem(p, "month")), now.year, now.month);
        if (age < 6) {
            continue;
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
    } else if (strcmp(tool, "memory") == 0) {
        tool_memory(arg, out, size);
    } else if (strcmp(tool, "predict") == 0) {
        tool_predict(arg, out, size);
    } else if (strcmp(tool, "review") == 0) {
        tool_review(out, size);
    } else if (strcmp(tool, "journal") == 0) {
        tool_journal(arg, out, size);
    } else if (strcmp(tool, "ping") == 0) {
        add(out, size, "ready\n");
    } else if (strcmp(tool, "quit") == 0) {
        const char *save_out = getenv("FORK_SIM_SAVE_OUT");
        if (save_out && *save_out) {
            add(out, size, "Saved %s (%s).\n", save_out, game_file_write_saved_game(save_out) ? "ok" : "failed");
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
    char scratch[256] = "";
    screens_messages_summary(scratch, sizeof(scratch), &messages_seen); // what was already said before we started
    char request[700];
    snprintf(request, sizeof(request), "%s/request.json", dir);
    remove(request);
    printf("{\"agent\":\"ready\",\"dir\":\"%s\"}\n", dir);
    fflush(stdout);
    static char out[BIG];
    while (!quit_requested) {
        char *text = read_file(request);
        if (!text) {
            struct timespec ts = { 0, 20 * 1000 * 1000 };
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
        agent_truncate(out, sizeof(out), strcmp(tool, "look") == 0 || strcmp(tool, "menu") == 0 ? AGENT_LOOK_MAX : AGENT_RESPONSE_MAX);
        respond(out);
        remove(request);
        free(text);
    }
    return 0;
}
