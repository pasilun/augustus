#include "fork/oldcity.h"

#include "cJSON/cJSON.h"
#include "city/finance.h"
#include "city/message.h"
#include "core/buffer.h"
#include "core/encoding.h"
#include "core/log.h"
#include "fork/ai.h"
#include "fork/features.h"
#include "fork/holding_proc.h"
#include "fork/playlog.h"
#include "fork/text.h"
#include "fork/voice.h"
#include "game/file.h"
#include "game/resource.h"
#include "building/warehouse.h"
#include "fork/empire_mode.h"
#include "fork/save_ext.h"
#include "game/time.h"
#include "scenario/custom_messages.h"
#include "scenario/message_media_text_blob.h"
#include "scenario/property.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define ROLE_PLAN "governor_plan"
#define SAVE_VERSION 2
#define MAX_STATE_JSON 32768
#define OLDCITY_MAX_HELD 32

static const int TRIBUTE_PERCENT[OLDCITY_TRIBUTES] = { 20, 40, 70 };
static const char *TRIBUTE_NAMES[OLDCITY_TRIBUTES] = { "light", "normal", "heavy" };

static const char *PRAENOMINA[] = { "Quintus", "Gaius", "Lucius", "Aulus", "Titus", "Servius", "Decimus", "Publius" };
static const char *NOMINA[] = { "Fabius Rufus", "Licinius Crassus", "Valerius Flaccus", "Sempronius Gracchus",
    "Aemilius Lepidus", "Junius Brutus", "Cassius Longinus", "Domitius Ahenobarbus" };

// Up to OLDCITY_MAX old cities, kept dense: [0, n) are in use (playing on, or pending a new mission).
// Every function below works on `city`, the one selected with select_city(); the list functions select in turn.
static fork_oldcity cities[OLDCITY_MAX];
static fork_oldcity *cur = cities;
#define city (*cur)
#define letters (cur->mail)
#define MAX_LETTERS OLDCITY_MAX_LETTERS


static struct {
    int carry;                 /**< keep the old city across the next new game */
    int carried;               /**< attached to a new game, which must not turn out to be a load */
    int next_name;
    unsigned int seq;
    unsigned int plan_seq;
    int busy;                  /**< the city planning or playing a quarter in the background copy, -1: none */
    int next_turn;             /**< round robin: the next city to look at for a due quarter */
    int reply_city;            /**< the city whose letter is being answered */
    oldcity_menu plan_menu;    /**< the menu the governor was asked about */
    char in_path[512];
    char out_path[512];
    char snap_path[512];       /**< a kept city's snapshot: never the file the background copy may be reading */
} data;

static int now_month(void)
{
    return game_time_total_months();
}

static int bound(int v, int lo, int hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

static void select_city(int i)
{
    cur = &cities[i >= 0 && i < OLDCITY_MAX ? i : 0];
}

static int in_use(int i)
{
    return cities[i].active || cities[i].pending;
}

static int used_count(void)
{
    int n = 0;
    while (n < OLDCITY_MAX && in_use(n)) {
        n++;
    }
    return n;
}

const fork_oldcity *fork_oldcity_get(void)
{
    for (int i = 0; i < OLDCITY_MAX; i++) {
        if (cities[i].active) {
            return &cities[i];
        }
    }
    return 0;
}

int fork_oldcity_count(void)
{
    int n = 0;
    for (int i = 0; i < OLDCITY_MAX; i++) {
        n += cities[i].active;
    }
    return n;
}

const fork_oldcity *fork_oldcity_at(int index)
{
    for (int i = 0, k = 0; i < OLDCITY_MAX; i++) {
        if (cities[i].active && k++ == index) {
            return &cities[i];
        }
    }
    return 0;
}

/** The list index of the index-th active city, or -1 */
static int active_index(int index)
{
    const fork_oldcity *c = fork_oldcity_at(index);
    return c ? (int) (c - cities) : -1;
}



const char *fork_oldcity_tribute_name(int tribute)
{
    return tribute >= 0 && tribute < OLDCITY_TRIBUTES ? TRIBUTE_NAMES[tribute] : "normal";
}

static void clear_city(void)
{
    free(city.save);
    memset(&city, 0, sizeof(city));
    city.kept_month = -1;
    city.home_x = city.home_y = -1;
}

static void clear_all(void)
{
    for (int i = 0; i < OLDCITY_MAX; i++) {
        select_city(i);
        clear_city();
    }
    select_city(0);
    data.busy = -1;
    data.reply_city = -1;
}

/** Removes the selected city from the list; the ones after it move up */
static void remove_city(void)
{
    int i = (int) (cur - cities);
    free(city.save);
    memmove(&cities[i], &cities[i + 1], sizeof(fork_oldcity) * (OLDCITY_MAX - 1 - i));
    select_city(OLDCITY_MAX - 1);
    memset(&city, 0, sizeof(city));
    city.kept_month = -1;
    city.home_x = city.home_y = -1;
    if (data.busy == i) {
        data.busy = -1;
    } else if (data.busy > i) {
        data.busy--;
    }
    data.reply_city = -1;
    select_city(0);
}

// ---- Messages and the play log ----

static void remember_letter(int id)
{
    if (letters.count == MAX_LETTERS) {
        memmove(letters.ids, letters.ids + 1, sizeof(int) * (MAX_LETTERS - 1));
        letters.count--;
    }
    letters.ids[letters.count++] = id;
}

static void post_message(const char *title, const char *text)
{
    custom_message_t *message = custom_messages_create_blank();
    if (!message) {
        log_error("Old city: unable to create a message", title, 0);
        return;
    }
    char rich[FORK_VOICE_TEXT_LENGTH];
    snprintf(rich, sizeof(rich), "%s", text);
    fork_text_clean(rich);
    fork_voice_to_rich_text(rich, sizeof(rich));
    char clean_title[96];
    snprintf(clean_title, sizeof(clean_title), "%s", title);
    fork_text_clean(clean_title);
    message->title = message_media_text_blob_add_encoded(clean_title);
    message->display_text = message_media_text_blob_add_encoded(rich);
    city_message_post(0, MESSAGE_CUSTOM_MESSAGE, message->id, 0);
    remember_letter(message->id);
    letters.last_quarter = city.quarters;
}

/** A letter from the governor, titled as the game titles its own: "From the governor of Syracusae" */
static void post_letter(const char *text)
{
    char title[96];
    snprintf(title, sizeof(title), "From the governor of %s", city.name);
    post_message(title, text);
}

static void log_event(const char *event, const char *key, const char *value, int amount)
{
    fork_playlog_line line;
    fork_playlog_begin(&line, event);
    fork_playlog_line_str(&line, "old_city", city.name);
    fork_playlog_line_str(&line, "governor", city.governor);
    fork_playlog_line_str(&line, "trait", oldcity_trait_name(city.trait));
    fork_playlog_line_int(&line, "people", city.last.population);
    fork_playlog_line_int(&line, "loyalty", city.loyalty);
    if (key) {
        fork_playlog_line_str(&line, key, value);
    }
    if (amount) {
        fork_playlog_line_int(&line, "amount", amount);
    }
    fork_playlog_write(&line);
}

// ---- The save section: a JSON object of the state, then the city's own save bytes ----

static cJSON *state_to_json(void)
{
    cJSON *o = cJSON_CreateObject();
#define I(field) cJSON_AddNumberToObject(o, #field, city.field);
#define S(field) cJSON_AddStringToObject(o, #field, city.field);
    I(active) I(trait) I(loyalty) I(kept_month) I(quarters) I(frozen) I(tribute) I(prev_population)
    I(ask_amount) I(ask_month) I(fund_pending) I(danger_quarters) I(year_people) I(year_built) I(year_spent)
    I(year_repaired) I(year_burned) I(year_tribute) I(kept_population) I(total_tribute) I(total_skimmed)
    I(seen_risks) I(acted_on) I(home_x) I(home_y) I(form) I(good) I(last_tribute) I(last_goods)
    I(last_goods_resource) I(good_stock) I(due) I(held_goods) I(held_resource) I(total_built)
    S(name) S(governor) S(why) S(last_did) S(year_why) S(outcome)
#undef I
#undef S
    char report[HOLDING_PROTO_MAX_LINE];
    if (holding_proto_write_report(&city.last, report, sizeof(report))) {
        cJSON_AddStringToObject(o, "last", report);
    }
    cJSON_AddNumberToObject(o, "next_name", data.next_name);
    cJSON_AddItemToObject(o, "letters", cJSON_CreateIntArray(letters.ids, letters.count));
    cJSON_AddNumberToObject(o, "last_letter_quarter", letters.last_quarter);
    return o;
}

static void state_from_json(const cJSON *o)
{
#define I(field) { const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, #field); \
    if (cJSON_IsNumber(v)) city.field = (int) v->valuedouble; }
#define S(field) { const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, #field); \
    if (cJSON_IsString(v) && v->valuestring) snprintf(city.field, sizeof(city.field), "%s", v->valuestring); }
    I(active) I(trait) I(loyalty) I(kept_month) I(quarters) I(frozen) I(tribute) I(prev_population)
    I(ask_amount) I(ask_month) I(fund_pending) I(danger_quarters) I(year_people) I(year_built) I(year_spent)
    I(year_repaired) I(year_burned) I(year_tribute) I(kept_population) I(total_tribute) I(total_skimmed)
    I(seen_risks) I(acted_on) I(home_x) I(home_y) I(form) I(good) I(last_tribute) I(last_goods)
    I(last_goods_resource) I(good_stock) I(due) I(held_goods) I(held_resource) I(total_built)
    S(name) S(governor) S(why) S(last_did) S(year_why) S(outcome)
#undef I
#undef S
    const cJSON *last = cJSON_GetObjectItemCaseSensitive(o, "last");
    if (cJSON_IsString(last) && last->valuestring) {
        holding_proto_parse_report(last->valuestring, &city.last);
    }
    letters.count = 0;
    const cJSON *ids = cJSON_GetObjectItemCaseSensitive(o, "letters");
    const cJSON *id;
    cJSON_ArrayForEach(id, ids) {
        if (cJSON_IsNumber(id) && letters.count < MAX_LETTERS) {
            letters.ids[letters.count++] = (int) id->valuedouble;
        }
    }
    const cJSON *lq = cJSON_GetObjectItemCaseSensitive(o, "last_letter_quarter");
    letters.last_quarter = cJSON_IsNumber(lq) ? (int) lq->valuedouble : 0;
    const cJSON *n = cJSON_GetObjectItemCaseSensitive(o, "next_name");
    if (cJSON_IsNumber(n)) {
        data.next_name = (int) n->valuedouble;
    }
    // bound everything a file could have changed
    city.trait = bound(city.trait, 0, OLDCITY_TRAITS - 1);
    city.loyalty = bound(city.loyalty, 0, 100);
    city.tribute = bound(city.tribute, 0, OLDCITY_TRIBUTES - 1);
    city.ask_amount = bound(city.ask_amount, 0, 100000);
    city.fund_pending = bound(city.fund_pending, 0, 1000000);
    city.form = bound(city.form, 0, OLDCITY_FORMS - 1);
    city.good = bound(city.good, 0, RESOURCE_MAX - 1);
    city.due = city.due ? 1 : 0;
    city.held_goods = bound(city.held_goods, 0, OLDCITY_MAX_HELD);
    city.held_resource = bound(city.held_resource, 0, RESOURCE_MAX - 1);
    if (!city.held_resource) {
        city.held_goods = 0;
    }
}

static char *state_text(void)
{
    cJSON *o = state_to_json();
    char *text = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    return text;
}

static size_t city_size(void)
{
    char *text = state_text();
    size_t n = 4 + (text ? strlen(text) : 0) + 4 + (size_t) city.save_len;
    free(text);
    return n;
}

static void city_save(buffer *buf)
{
    char *text = state_text();
    int len = text ? (int) strlen(text) : 0;
    buffer_write_i32(buf, len);
    buffer_write_raw(buf, text ? text : "", len);
    free(text);
    buffer_write_i32(buf, city.save_len);
    buffer_write_raw(buf, city.save, city.save_len);
}

// v2: i32 count, then per city the JSON state and its save. Only cities playing on are saved: one kept from a
// victory joins the list when the next mission starts.
static size_t section_size(void)
{
    size_t n = 4;
    for (int i = 0; i < OLDCITY_MAX; i++) {
        if (cities[i].active) {
            select_city(i);
            n += city_size();
        }
    }
    select_city(0);
    return n;
}

static void section_save(buffer *buf)
{
    buffer_write_i32(buf, fork_oldcity_count());
    for (int i = 0; i < OLDCITY_MAX; i++) {
        if (cities[i].active) {
            select_city(i);
            city_save(buf);
        }
    }
    select_city(0);
}

/** Drops cities kept from a victory that never reached a new mission */
static void cancel_keep(const char *why)
{
    data.carry = 0;
    data.carried = 0;
    for (int i = OLDCITY_MAX - 1; i >= 0; i--) {
        if (cities[i].pending) {
            select_city(i);
            log_event("oldcity_keep_cancelled", "why", why, 0);
            remove_city();
        }
    }
}

static void section_reset(void)
{
    if (data.carry) {
        return; // a new game's reset: fork_oldcity_on_new_game() attaches the kept cities right after
    }
    if (data.carried) {
        cancel_keep("a save was loaded instead of a new city"); // a save without OLDC, after the new-game reset
    }
    clear_all();
}

void fork_oldcity_on_new_game(void)
{
    if (!data.carry) {
        return;
    }
    // "found a new city": the old ones come along, and a kept one starts with the new city's first month. If
    // this new-game reset is really the start of a load, the save's trailer cancels it (section_load or _reset).
    data.carry = 0;
    data.carried = 1;
    for (int i = 0; i < OLDCITY_MAX; i++) {
        if (cities[i].pending) {
            cities[i].pending = 0;
            cities[i].active = 1;
            cities[i].kept_month = -1;
        }
    }
}

void fork_oldcity_carry_list(void)
{
    if (fork_oldcity_count()) {
        data.carry = 1;
    }
}

/** One city: its JSON state and its save. Returns 0 if it cannot play on. */
static int load_city(buffer *buf)
{
    clear_city();
    int len = buffer_read_i32(buf);
    if (len <= 0 || len > MAX_STATE_JSON) {
        return 0;
    }
    char *text = malloc(len + 1);
    if (!text) {
        return 0;
    }
    buffer_read_raw(buf, text, len);
    text[len] = 0;
    cJSON *o = cJSON_Parse(text);
    free(text);
    if (!cJSON_IsObject(o)) {
        cJSON_Delete(o);
        return 0;
    }
    state_from_json(o);
    cJSON_Delete(o);
    int save_len = buffer_read_i32(buf);
    if (save_len <= 0 || save_len > OLDCITY_MAX_SAVE) {
        clear_city(); // an old city without its save cannot play on
        return 0;
    }
    city.save = malloc(save_len);
    if (!city.save || (int) buffer_read_raw(buf, city.save, save_len) != save_len) {
        clear_city();
        return 0;
    }
    city.save_len = save_len;
    city.active = 1;
    city.pending = 0;
    city.in_flight = 0;  // a quarter that was playing when the game was saved is played again
    city.planning = 0;
    return 1;
}

static void section_load(buffer *buf, int version)
{
    if (data.carry || data.carried) {
        cancel_keep("a save was loaded instead of a new city");
    }
    holding_proc_reset(); // a quarter of the city that was open is abandoned
    clear_all();
    int count = buffer_read_i32(buf);
    if (version < 2) {
        count = count == 1 ? 1 : 0; // v1: a flag, then one city
    }
    int n = 0;
    for (int i = 0; i < count && i < OLDCITY_MAX && !buf->overflow; i++) {
        select_city(n);
        if (!load_city(buf)) {
            log_error("Old cities: a city in the save cannot be read; it and those after it are dropped", 0, i);
            break;
        }
        n++;
    }
    select_city(0);
}

void fork_oldcity_register(void)
{
    clear_all();
    static const fork_save_section section = { { 'O', 'L', 'D', 'C' }, SAVE_VERSION, section_size, section_save,
        section_load, section_reset };
    fork_save_ext_register(&section);
}

// ---- Files for the background copy ----

static const char *temp_dir(void)
{
    const char *t = getenv("TMPDIR");
    return t && *t ? t : "/tmp";
}

// Created once with mkstemps, so the names can't be guessed and no one else's file or link is followed.
static int make_one(char *path, int size, const char *which)
{
    snprintf(path, size, "%s/augustus-oldcity-%s-XXXXXX.svx", temp_dir(), which);
    int fd = mkstemps(path, 4);
    if (fd < 0) {
        path[0] = 0;
        return 0;
    }
    close(fd);
    return 1;
}

static int make_paths(void)
{
    if (data.in_path[0] && data.out_path[0]) {
        return 1;
    }
    return make_one(data.in_path, sizeof(data.in_path), "in") &&
        make_one(data.out_path, sizeof(data.out_path), "out");
}

static int write_file(const char *path, const uint8_t *bytes, int len)
{
    FILE *fp = fopen(path, "wb");
    if (!fp) {
        return 0;
    }
    int ok = fwrite(bytes, 1, len, fp) == (size_t) len;
    return fclose(fp) == 0 && ok;
}

static uint8_t *read_file(const char *path, int *len)
{
    FILE *fp = fopen(path, "rb");
    if (!fp) {
        return 0;
    }
    fseek(fp, 0, SEEK_END);
    long size = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    uint8_t *bytes = size > 0 && size <= OLDCITY_MAX_SAVE ? malloc(size) : 0;
    if (bytes && fread(bytes, 1, size, fp) != (size_t) size) {
        free(bytes);
        bytes = 0;
    }
    fclose(fp);
    *len = bytes ? (int) size : 0;
    return bytes;
}

// ---- Governors ----

static void candidate(int n, char *name, int size, int *trait)
{
    snprintf(name, size, "%s %s", PRAENOMINA[(n * 7 + 3) % 8], NOMINA[(n * 5 + 1) % 8]);
    *trait = n % OLDCITY_TRAITS;
}

void fork_oldcity_candidates(char names[2][OLDCITY_GOVERNOR_LENGTH], int traits[2])
{
    candidate(data.next_name, names[0], OLDCITY_GOVERNOR_LENGTH, &traits[0]);
    int second = data.next_name + 1;
    candidate(second, names[1], OLDCITY_GOVERNOR_LENGTH, &traits[1]);
    if (traits[1] == traits[0]) {
        candidate(second + 1, names[1], OLDCITY_GOVERNOR_LENGTH, &traits[1]);
    }
}

static void appoint(const char *name, int trait)
{
    snprintf(city.governor, sizeof(city.governor), "%s", name);
    city.trait = trait;
    city.loyalty = 60;
    city.why[0] = 0;
    city.ask_amount = 0;
    city.total_built = 0; // counted from the day he takes charge
    data.next_name += 2;
}

// ---- The quarter ----

static void build_menu(oldcity_menu *m)
{
    holding_report r = city.last;
    if (!fork_feature_v3_growth()) {
        r.n_growth = 0;
    }
    oldcity_plan_menu(&r, m);
}

static void describe(const oldcity_menu *m, const int *picks, int n)
{
    int len = 0;
    city.last_did[0] = 0;
    for (int i = 0; i < n; i++) {
        if (picks[i] < 0 || picks[i] >= m->count) {
            continue;
        }
        const oldcity_option *o = &m->options[picks[i]];
        const char *what;
        char buf[80];
        switch (o->kind) {
            case OLDCITY_OPT_PREPARE:
                snprintf(buf, sizeof(buf), "built %s where the city was exposed", oldcity_building_name(o->item.type));
                what = buf;
                break;
            case OLDCITY_OPT_FESTIVAL: what = "held a festival"; break;
            case OLDCITY_OPT_COMPLY: what = "sent Caesar his request"; break;
            case OLDCITY_OPT_BUILD:
                snprintf(buf, sizeof(buf), "built %s", oldcity_building_name(o->item.type));
                what = buf;
                break;
            case OLDCITY_OPT_REPAIR: what = "rebuilt ruins"; break;
            case OLDCITY_OPT_TAX_UP: what = "raised taxes"; break;
            case OLDCITY_OPT_TAX_DOWN: what = "lowered taxes"; break;
            case OLDCITY_OPT_ASK: what = "asked you for money"; break;
            default: what = "saved"; break;
        }
        len += snprintf(city.last_did + len, sizeof(city.last_did) - len, "%s%s", len ? ", " : "", what);
        if (len >= (int) sizeof(city.last_did)) {
            break;
        }
    }
}

static void dispatch(const oldcity_menu *m, const int *picks, int n, const char *why, int by_ai)
{
    holding_command c;
    memset(&c, 0, sizeof(c));
    int ask = 0;
    c.n_actions = oldcity_plan_actions(m, picks, n, c.actions, &ask);
    // the capital's money and the tribute ride along, if there is room
    if (city.fund_pending > 0 && c.n_actions < HOLDING_PROTO_MAX_ACTIONS) {
        holding_action *a = &c.actions[c.n_actions++];
        memset(a, 0, sizeof(*a));
        a->kind = HOLDING_ACT_FUND;
        a->arg = city.fund_pending;
    } else if (city.fund_pending > 0) {
        // no room: put it first, his least useful pick goes
        memmove(&c.actions[1], &c.actions[0], sizeof(holding_action) * (HOLDING_PROTO_MAX_ACTIONS - 1));
        memset(&c.actions[0], 0, sizeof(holding_action));
        c.actions[0].kind = HOLDING_ACT_FUND;
        c.actions[0].arg = city.fund_pending;
    }
    holding_action tribute;
    memset(&tribute, 0, sizeof(tribute));
    tribute.kind = HOLDING_ACT_TRIBUTE;
    tribute.arg = city.form == OLDCITY_FORM_DENARII ? TRIBUTE_PERCENT[city.tribute] : 0; // goods or nothing instead
    if (c.n_actions < HOLDING_PROTO_MAX_ACTIONS) {
        c.actions[c.n_actions++] = tribute;
    } else {
        c.actions[HOLDING_PROTO_MAX_ACTIONS - 1] = tribute; // tribute is never skipped
    }
    if (ask && !city.ask_amount) {
        city.ask_amount = ask;
        city.ask_month = now_month();
        char text[600];
        snprintf(text, sizeof(text), "The treasury of %s runs low, and I must ask you for %d denarii. %s "
            "If no answer comes within three months, I shall take it that you refuse. %s, governor.",
            city.name, ask, why, city.governor);
        post_letter(text);
        log_event("oldcity_request", "why", why, ask);
    }
    snprintf(city.why, sizeof(city.why), "%s", why);
    describe(m, picks, n);
    const holding_report *seen = &city.last;
    city.seen_risks = (seen->fire_risk >= OLDCITY_RISK_SHOWN ? 1 : 0) |
        (seen->no_doctor >= OLDCITY_NO_DOCTOR_SHOWN ? 2 : 0) | (seen->angry_god >= 0 ? 4 : 0) |
        (seen->request_amount > 0 ? 8 : 0);
    city.acted_on = 0;
    for (int i = 0; i < n; i++) {
        if (picks[i] < 0 || picks[i] >= m->count) {
            continue;
        }
        const oldcity_option *o = &m->options[picks[i]];
        if (o->kind == OLDCITY_OPT_PREPARE) {
            city.acted_on |= o->risk == 1 ? 1 : o->risk == 2 ? 2 : 0;
        } else if (o->kind == OLDCITY_OPT_FESTIVAL) {
            city.acted_on |= 4;
        } else if (o->kind == OLDCITY_OPT_COMPLY) {
            city.acted_on |= 8;
        }
    }
    log_event(by_ai ? "oldcity_plan_ai" : "oldcity_plan", "did", city.last_did, 0);

    data.busy = -1;
    if (!make_paths() || !write_file(data.in_path, city.save, city.save_len)) {
        log_error("Old city: cannot write its save for the background copy", data.in_path, 0);
        return;
    }
    snprintf(c.in, sizeof(c.in), "%s", data.in_path);
    snprintf(c.out, sizeof(c.out), "%s", data.out_path);
    c.seq = (int) (++data.seq & 0x3fffffff);
    c.months = 3;
    c.invasions = fork_feature_v3_invasions();
    if (city.form == OLDCITY_FORM_GOODS && fork_feature_empire_goods() && city.quarters % 4 == 3) {
        c.good = city.good;
        c.goods_loads = oldcity_goods_loads(city.loyalty); // once a year, more the more loyal he is
    }
    c.cmd = HOLDING_CMD_QUARTER;
    if (holding_proc_send(&c)) {
        city.in_flight = 1;
        city.fund_pending = 0;
        data.busy = (int) (cur - cities);
    } else {
        log_event("oldcity_quarter_failed", "error", holding_proc_status() == HOLDING_PROC_BUSY ?
            "the background copy was busy" : "the background copy could not start", 0);
        if (holding_proc_status() == HOLDING_PROC_FAILED) {
            city.frozen = 1;
        } else {
            city.due = 1; // tried again when the copy is free
        }
    }
}

static void plan_by_rule(const oldcity_menu *m)
{
    int picks[OLDCITY_MAX_PICKS];
    int n = oldcity_plan_rule(m, &city.last, city.trait, picks);
    char why[OLDCITY_WHY];
    oldcity_plan_rule_why(m, picks, n, city.trait, why, sizeof(why));
    dispatch(m, picks, n, why, 0);
}

static void on_plan(const ai_request *req, const ai_response *resp)
{
    unsigned int seq = 0;
    if (data.busy < 0) {
        return;
    }
    select_city(data.busy);
    if (!req->state || sscanf(req->state, "Old city plan %u", &seq) != 1 || seq != data.plan_seq ||
        !city.active || !city.planning) {
        return; // late: a fallback already went, or the city is gone
    }
    city.planning = 0;
    int picks[OLDCITY_MAX_PICKS];
    char why[OLDCITY_WHY];
    int n = resp->ok ? oldcity_plan_parse(resp->text, &data.plan_menu, city.last.treasury, picks, why,
        sizeof(why)) : 0;
    if (n > 0) {
        dispatch(&data.plan_menu, picks, n, why, 1);
    } else {
        log_event("oldcity_plan_fallback", "why", resp->ok ? "unusable answer" : resp->error, 0);
        plan_by_rule(&data.plan_menu);
    }
}

static void plan_quarter(void)
{
    oldcity_menu m;
    build_menu(&m);
    if (!fork_ai_role_enabled(ROLE_PLAN)) {
        plan_by_rule(&m);
        return;
    }
    const holding_report *r = &city.last;
    char system[1400], state[900], question[2000];
    snprintf(system, sizeof(system),
        "You are %s, a Roman who governs %s for the player in Caesar III. The player built this city himself and "
        "left it in your care; it is a real city, and the game plays it out. Each quarter you pick one to three "
        "things from the game's menu. %s Never pick what is not on the menu, and never more than the treasury "
        "holds. You know what the player would have known here: the city's messages and what its advisors show. If "
        "you are resentful let it show; if loyal, sound eager. Speak as yourself about the one pick you care most "
        "about, with feeling, not a list. Do not recount the quarter; the player has read it. No greeting, no numbers or percentages "
        "in any form. Reply with JSON only: {\"picks\": [<numbers>], \"why\": \"<one sentence, under 15 words>\"}",
        city.governor, city.name, oldcity_trait_line(city.trait));
    char events[300], concerns[300];
    oldcity_plan_events(r, events, sizeof(events));
    oldcity_plan_concerns(r, concerns, sizeof(concerns));
    snprintf(state, sizeof(state),
        "Old city plan %u: %s, %d people (%d in tents, %d in casae, %d in insulae, %d in villas). The people are "
        "%s (mood %d of 100), health %d of 100. %d%% of workers idle. Food for %d months. Treasury %d denarii, "
        "tax %d%%. %d ruins. Caesar's favour %d. You are %s to the player (loyalty %d). Tribute is %s. This quarter: %s "
        "Your advisors warn: %s",
        data.plan_seq + 1, city.name, r->population, r->people[0], r->people[1], r->people[2], r->people[3],
        r->mood >= 60 ? "content" : r->mood >= 45 ? "uneasy" : "angry", r->mood, r->health, r->unemployed_pct,
        r->food_months, r->treasury, r->tax, r->ruins, r->favor,
        city.loyalty >= 60 ? "loyal" : city.loyalty >= 30 ? "cool" : "resentful", city.loyalty,
        TRIBUTE_NAMES[city.tribute], events, concerns[0] ? concerns : "nothing pressing.");
    int n = snprintf(question, sizeof(question), "Menu:\n");
    for (int i = 0; i < m.count && n < (int) sizeof(question); i++) {
        n += snprintf(question + n, sizeof(question) - n, "%d. %s\n", i + 1, m.options[i].text);
    }
    if (n < (int) sizeof(question)) {
        snprintf(question + n, sizeof(question) - n, "Which do you choose, and why?");
    }
    ai_request req;
    ai_request_init(&req, AI_REQUEST_GENERATE, ROLE_PLAN);
    ai_request_set_system(&req, system);
    ai_request_set_state(&req, state);
    ai_request_set_question(&req, question);
    data.plan_seq++;
    data.plan_menu = m;
    city.planning = 1;
    data.busy = (int) (cur - cities);
    if (!fork_ai_submit(&req, on_plan)) {
        city.planning = 0;
        data.busy = -1;
        plan_by_rule(&m);
    }
    ai_request_free(&req);
}

static void start_quarter(void)
{
    if (data.busy >= 0 || city.in_flight || city.planning || city.frozen || !city.save) {
        return; // the background copy serves one city at a time: this one waits its turn (due)
    }
    city.due = 0;
    if (!city.last.seq && !city.last.population) {
        // never played yet: one quiet quarter first, so the governor has a report to plan from
        oldcity_menu none;
        memset(&none, 0, sizeof(none));
        dispatch(&none, 0, 0, "I am taking stock of the city.", 0);
        return;
    }
    plan_quarter();
}

/** Starts the next city whose quarter is due, if the background copy is free; cities take turns */
static void pump(void)
{
    if (data.busy >= 0) {
        return;
    }
    int n = used_count();
    for (int k = 0; k < n; k++) {
        int i = (data.next_turn + k) % n;
        if (cities[i].active && cities[i].due && !cities[i].frozen) {
            select_city(i);
            data.next_turn = i + 1;
            start_quarter();
            if (data.busy >= 0) {
                break;
            }
        }
    }
    select_city(0);
}

// ---- A quarter's report ----

/** A routine letter, every two or three game years when nothing else made him write */
static void routine_letter(void)
{
    char text[900], events[300];
    const holding_report *r = &city.last;
    oldcity_plan_events(r, events, sizeof(events));
    char skim[80] = "";
    if (city.total_skimmed) {
        snprintf(skim, sizeof(skim), " (and, between us, %d for my own trouble)", city.total_skimmed);
    }
    snprintf(text, sizeof(text), "All is in order in %s. %s %s%s The city has %d people, against %d when you "
        "left it, and has sent %d denarii home%s. %s, governor.", city.name,
        city.year_why[0] ? city.year_why : city.why, city.outcome[0] ? city.outcome : "", city.outcome[0] ? " " : "",
        r->population, city.kept_population, city.total_tribute, skim, city.governor);
    post_letter(text);
    log_event("oldcity_letter", 0, 0, r->population);
    city.year_people = r->population;
    city.year_built = city.year_spent = city.year_repaired = city.year_burned = city.year_tribute = 0;
    city.year_why[0] = 0;
}

static void lose(const char *why)
{
    char text[500];
    snprintf(text, sizeof(text), "%s is lost to you: %s. %s goes home in disgrace.", city.name, why, city.governor);
    post_message("A city is lost", text);
    log_event("oldcity_lost", "why", why, 0);
    remove_city();
}

static void good_name(int resource, char *out, int size)
{
    out[0] = 0;
    if (resource > RESOURCE_NONE && resource < RESOURCE_MAX) {
        encoding_to_utf8(resource_get_data(resource)->text, out, size, 0);
    }
    for (char *c = out; *c; c++) {
        *c = (char) (*c >= 'A' && *c <= 'Z' ? *c - 'A' + 'a' : *c);
    }
    if (!out[0]) {
        snprintf(out, size, "goods");
    }
}

/** Keeps what found no room, up to a cap, for one good at a time. Returns the loads kept. */
static int hold_goods(int resource, int loads)
{
    if (loads <= 0) {
        return 0;
    }
    if (city.held_goods > 0 && city.held_resource != resource) {
        return 0; // he holds another good already: these are lost
    }
    int room = OLDCITY_MAX_HELD - city.held_goods;
    int kept = loads < room ? loads : room;
    city.held_goods += kept;
    city.held_resource = resource;
    return kept;
}

/** Each quarter: the goods he held back go to your warehouses once they have room. Returns 1 if he wrote. */
static int send_held_goods(void)
{
    if (city.held_goods <= 0 || city.held_resource <= RESOURCE_NONE || city.held_resource >= RESOURCE_MAX) {
        return 0;
    }
    int no_room = building_warehouses_add_resource(city.held_resource, city.held_goods, 1);
    int sent = city.held_goods - no_room;
    if (sent <= 0) {
        return 0;
    }
    city.held_goods = no_room;
    char good[48], text[500];
    good_name(city.held_resource, good, sizeof(good));
    if (no_room > 0) {
        snprintf(text, sizeof(text), "Your warehouses have room again: I send you %d %s of the %s I kept for you, and "
            "keep %d more until there is space. %s, governor.", sent, sent == 1 ? "load" : "loads", good, no_room,
            city.governor);
    } else {
        snprintf(text, sizeof(text), "Your warehouses have room again: the %d %s of %s I kept for you are stored in "
            "them now. %s, governor.", sent, sent == 1 ? "load" : "loads", good, city.governor);
        city.held_resource = 0;
    }
    post_letter(text);
    log_event("oldcity_goods_held_sent", "good", good, sent);
    return 1;
}

/** The year's goods: unloaded straight into the capital's warehouses, with his letter. Returns 1 if he wrote. */
static int deliver_goods(const holding_report *r)
{
    if (city.form != OLDCITY_FORM_GOODS || !fork_feature_empire_goods() || city.quarters % 4 != 0) {
        return 0; // goods ride with every fourth quarter: the one that just ended, if this is zero
    }
    char good[48];
    good_name(r->goods_resource ? r->goods_resource : city.good, good, sizeof(good));
    char text[700];
    city.last_goods_resource = r->goods_resource;
    if (r->goods_sent <= 0) {
        city.last_goods = 0;
        snprintf(text, sizeof(text), "Our warehouses hold no %s to spare this year; the city needs what little it has. "
            "%s, governor.", good, city.governor);
        post_letter(text);
        log_event("oldcity_goods", "good", good, 0);
        return 1;
    }
    int no_room = building_warehouses_add_resource(r->goods_resource, r->goods_sent, 1);
    int arrived = r->goods_sent - no_room;
    city.last_goods = arrived;
    int was_holding = city.held_goods > 0;
    int kept = hold_goods(r->goods_resource, no_room);
    if (arrived > 0) {
        char kept_text[240] = "";
        if (kept > 0 && !was_holding) {
            snprintf(kept_text, sizeof(kept_text), " Your city had no room for %d %s more. I keep %s in my stores "
                "at %s, and will send %s when your warehouses can take %s.", kept, kept == 1 ? "load" : "loads",
                kept == 1 ? "it" : "them", city.name, kept == 1 ? "it" : "them", kept == 1 ? "it" : "them");
        }
        snprintf(text, sizeof(text), "As you asked, %s sends you %d %s of %s. They are stored in your warehouses.%s "
            "%s, governor.", city.name, arrived, arrived == 1 ? "load" : "loads", good, kept_text, city.governor);
    } else if (kept > 0 && !was_holding) {
        snprintf(text, sizeof(text), "Your city had no room for %d %s of %s. I keep %s in my stores at %s, and will "
            "send %s when your warehouses can take %s. %s, governor.", kept, kept == 1 ? "load" : "loads", good,
            kept == 1 ? "it" : "them", city.name, kept == 1 ? "it" : "them", kept == 1 ? "it" : "them",
            city.governor);
    } else {
        log_event("oldcity_goods", "good", good, 0);
        return 0; // still no room, and he has said so already: no second letter
    }
    post_letter(text);
    log_event("oldcity_goods", "good", good, arrived);
    return 1;
}

static void on_report(const holding_report *r)
{
    city.in_flight = 0;
    if (!r->ok) {
        log_event("oldcity_quarter_failed", "error", r->error, 0);
        return; // the next month tries again from the same save
    }
    int len = 0;
    uint8_t *bytes = read_file(data.out_path, &len);
    if (!bytes) {
        log_event("oldcity_quarter_failed", "error", "no save from the background copy", 0);
        return;
    }
    free(city.save);
    city.save = bytes;
    city.save_len = len;
    int first = !city.last.population;
    int before = city.last.population;
    city.prev_population = before;
    city.last = *r;
    city.quarters++;
    if (r->home_x >= 0 && r->home_y >= 0 && (r->home_x || r->home_y)) {
        city.home_x = r->home_x;
        city.home_y = r->home_y;
    }
    city.good_stock = r->good_stock;
    city.last_tribute = 0;
    if (first) {
        city.year_people = r->population;
    }
    if (first) {
        city.kept_population = r->population;
    }
    city.outcome[0] = 0;
    {
        // the bet's result: a worry he left or answered, and what the quarter brought (the city's own messages)
        static const struct { int bit; const char *left_hit, *left_spared, *answered_spared, *answered_hit; } BETS[] = {
            { 1, "I left the streets no prefect walks unguarded, and fire came.",
                "I left the streets no prefect walks unguarded; no fire came this time.",
                "I guarded the streets no prefect walked, and no fire came.",
                "I guarded the streets, but fire came all the same." },
            { 4, "I let the angry god wait, and the god struck.", "I let the angry god wait; no wrath has come yet.",
                "I held a festival, and the god was quiet.", "I held a festival, but the god struck anyway." },
            { 2, "I left the houses without a doctor, and sickness came.",
                "I left the houses without a doctor; they stayed well this time.",
                "I built a clinic where none reached, and the houses stayed well.",
                "I built a clinic, but sickness came all the same." },
            { 8, "I kept back Caesar's request, and Caesar is angry.",
                "I kept back Caesar's request; Caesar has not noticed yet.", "I sent Caesar his request.",
                "I sent Caesar his request." },
        };
        int hit[4] = { r->ev_fires > 0, r->ev_god_wrath > 0, r->ev_sickness > 0, r->ev_caesar_wrath > 0 };
        for (int i = 0; i < 4 && !city.outcome[0]; i++) {
            if (!(city.seen_risks & BETS[i].bit)) {
                continue;
            }
            int answered = (city.acted_on & BETS[i].bit) != 0;
            const char *text = answered ? (hit[i] ? BETS[i].answered_hit : BETS[i].answered_spared) :
                (hit[i] ? BETS[i].left_hit : BETS[i].left_spared);
            if (text) {
                snprintf(city.outcome, sizeof(city.outcome), "%s", text);
            }
        }
    }
    if (r->tribute > 0) {
        int home = city.trait == OLDCITY_TRAIT_GREEDY ? r->tribute * 9 / 10 : r->tribute; // a tenth stays with him
        city.total_tribute += home;
        city.last_tribute = home;
        city.total_skimmed += r->tribute - home;
        city_finance_process_donation(home);
        city.year_tribute += home;
        log_event("oldcity_tribute", 0, 0, home);
    }
    if (r->built_type) {
        city.year_built++;
    }
    city.total_built += oldcity_plan_built(r);
    city.year_spent += r->spent;
    city.year_repaired += r->repaired;
    city.year_burned += r->burned;
    if (!city.year_why[0] || r->burned) {
        snprintf(city.year_why, sizeof(city.year_why), "%s", city.why);
    }
    log_event("oldcity_quarter", "did", city.last_did, r->population);
    int wrote = send_held_goods();
    wrote = deliver_goods(r) || wrote;
    // disasters come at once
    if (r->burned >= 6 || (before > 0 && r->population < before * 85 / 100)) {
        char text[500];
        char events[300];
        oldcity_plan_events(r, events, sizeof(events));
        snprintf(text, sizeof(text), "I write with bad news. %s %d buildings are lost, and the people have fallen from "
            "%d to %d. %s%s%s %s, governor.", events, r->burned, before, r->population, city.outcome,
            city.outcome[0] ? " " : "", city.why, city.governor);
        post_letter(text);
        wrote = 1;
    }
    // in danger: revolt, hunger or an empty chest
    int danger = r->mood < 20 || (r->food_months == 0 && r->population < before * 90 / 100) || r->treasury < -1000 ||
        r->population < 50;
    city.danger_quarters = danger ? city.danger_quarters + 1 : 0;
    if (city.danger_quarters == 1) {
        char text[400];
        snprintf(text, sizeof(text), "%s is in danger: %s. If nothing changes, it will be lost within two quarters. "
            "Send funds, or send a better man in my place. %s, governor.", city.name,
            r->mood < 20 ? "the people are close to revolt" : r->treasury < -1000 ? "the treasury is deep in debt" :
            "it is starving and emptying", city.governor);
        post_letter(text);
        wrote = 1;
        log_event("oldcity_danger", 0, 0, city.danger_quarters);
    } else if (city.danger_quarters >= 3) {
        lose(r->mood < 20 ? "its people rose against the governor" : r->treasury < -1000 ? "it went bankrupt" :
            "it starved and emptied");
        return;
    }
    if (first) {
        char text[700];
        snprintf(text, sizeof(text), "I have taken charge of %s in your name, as you commanded. It has %d people, "
            "and its treasury holds %d denarii. I will send the tribute each quarter and write when there is news. "
            "Should you wish to change the tribute, send funds, or recall me, you need only reply to any of my letters. "
            "%s, governor.", city.name, r->population, r->treasury, city.governor);
        post_letter(text);
        wrote = 1;
    }
    // a bet clearly lost: he left a worry and it struck (at most every other quarter)
    int struck = r->ev_fires || r->ev_god_wrath || r->ev_sickness || r->ev_caesar_wrath;
    if (!wrote && struck && city.outcome[0] && city.quarters - letters.last_quarter >= 2) {
        char text[600];
        snprintf(text, sizeof(text), "News from %s. %s %s %s, governor.", city.name, city.outcome, city.why,
            city.governor);
        post_letter(text);
        wrote = 1;
    }
    if (!wrote && city.quarters - letters.last_quarter >= 10) {
        routine_letter();
    }
}

void fork_oldcity_on_frame(void)
{
    if (data.busy >= 0 && cities[data.busy].in_flight) {
        select_city(data.busy);
        holding_report r;
        if (holding_proc_poll(&r)) {
            data.busy = -1;
            on_report(&r);
        } else if (holding_proc_status() == HOLDING_PROC_FAILED) {
            data.busy = -1;
            city.in_flight = 0;
            city.frozen = 1;
            char text[400];
            snprintf(text, sizeof(text), "No messenger has come from %s for many months. Nothing is known of its "
                "affairs; they will stand as they were until you next load this game.", city.name);
            post_message("Silence from a city", text);
            log_event("oldcity_frozen", 0, 0, holding_proc_restarts());
            holding_proc_reset(); // the other cities get a fresh background copy
        }
        select_city(0);
    }
    pump();
}

/** One city's month: its first quiet quarter, an unanswered plan or request, and whether its quarter is due */
static void city_month_end(void)
{
    if (city.kept_month < 0) {
        city.kept_month = now_month();
        log_event("oldcity_begins", 0, 0, 0);
        city.due = 1; // the first quiet quarter
        return;
    }
    if (city.frozen) {
        return;
    }
    if (city.planning) {
        // no answer within the month: his trait decides
        city.planning = 0;
        data.busy = -1;
        log_event("oldcity_plan_fallback", "why", "no answer in time", 0);
        plan_by_rule(&data.plan_menu);
    }
    if (city.ask_amount && now_month() - city.ask_month >= 3) {
        fork_oldcity_refuse_request();
    }
    int since = now_month() - city.kept_month;
    if (since > 0 && since % 3 == 0) {
        city.due = 1;
    }
}

void fork_oldcity_month_end(void)
{
    if (data.carry && !data.carried) {
        cancel_keep("the player stayed in the same city");
    }
    data.carried = 0; // a month has passed in the new city: it was a real new game
    if (!fork_feature_holdings_v3()) {
        return;
    }
    for (int i = 0; i < OLDCITY_MAX; i++) {
        if (cities[i].active) {
            select_city(i);
            city_month_end();
        }
    }
    select_city(0);
    pump();
}

void fork_oldcity_shutdown(void)
{
    holding_proc_shutdown();
    if (data.in_path[0]) {
        remove(data.in_path);
        remove(data.out_path);
        data.in_path[0] = data.out_path[0] = 0;
    }
    if (data.snap_path[0]) {
        remove(data.snap_path);
        data.snap_path[0] = 0;
    }
}

// ---- The player ----

int fork_oldcity_can_keep(const char **why)
{
    const char *reason = 0;
    if (!fork_feature_holdings_v3()) {
        reason = "old cities are not kept in this game"; // holdings_v3 is off in features.json
    } else if (used_count() >= OLDCITY_MAX) {
        reason = "you already keep as many old cities as you can govern";
    } else if (!fork_empire_mode_active() && used_count() > 0) {
        reason = "you already keep an old city"; // outside Empire mode, one old city as before
    }
    if (why) {
        *why = reason;
    }
    return reason == 0;
}

static void name_city(const char *from)
{
    char name[OLDCITY_NAME_LENGTH * 2];
    snprintf(name, sizeof(name), "%s", from ? from : "");
    int k = 0;
    for (int i = 0; name[i] && k < OLDCITY_NAME_LENGTH - 1; i++) {
        if ((unsigned char) name[i] < 128) {
            city.name[k++] = name[i];
        }
    }
    city.name[k] = 0;
    if (!city.name[0]) {
        snprintf(city.name, sizeof(city.name), "your old city");
    }
}

/** Saves the city being played as a plain save, without the fork's trailer: the empire stays in the player's save */
static int snapshot_current_city(void)
{
    int was = fork_save_ext_set_bare(1);
    int ok = (data.snap_path[0] || make_one(data.snap_path, sizeof(data.snap_path), "keep")) &&
        game_file_write_saved_game(data.snap_path);
    fork_save_ext_set_bare(was);
    if (!ok) {
        return 0;
    }
    int len = 0;
    uint8_t *bytes = read_file(data.snap_path, &len);
    if (!bytes) {
        return 0;
    }
    free(city.save);
    city.save = bytes;
    city.save_len = len;
    char name[OLDCITY_NAME_LENGTH * 2];
    encoding_to_utf8(scenario_name(), name, sizeof(name), 0);
    name_city(name);
    fork_empire_home_position(&city.home_x, &city.home_y);
    return 1;
}

static void begin(int trait, const char *governor)
{
    city.tribute = OLDCITY_TRIBUTE_NORMAL;
    city.form = OLDCITY_FORM_DENARII;
    appoint(governor, trait);
    memset(&city.last, 0, sizeof(city.last));
    city.quarters = 0;
    city.frozen = 0;
}

/** Selects a free slot at the end of the list, or returns 0 */
static int new_slot(void)
{
    int n = used_count();
    if (n >= OLDCITY_MAX) {
        return 0;
    }
    select_city(n);
    clear_city();
    return 1;
}

const char *fork_oldcity_keep(int candidate_index)
{
    const char *why;
    if (!fork_oldcity_can_keep(&why)) {
        return why;
    }
    char names[2][OLDCITY_GOVERNOR_LENGTH];
    int traits[2];
    fork_oldcity_candidates(names, traits);
    int c = candidate_index ? 1 : 0;
    if (!new_slot() || !snapshot_current_city()) {
        clear_city();
        select_city(0);
        return "the city could not be saved for its governor";
    }
    begin(traits[c], names[c]);
    city.pending = 1;  // it becomes an old city when the new one starts
    city.kept_month = -1;
    data.carry = 1;
    fork_empire_mode_carry();
    log_event("oldcity_kept", "governor", names[c], 0);
    select_city(0);
    return 0;
}

const char *fork_oldcity_cycle_tribute(void)
{
    if (!city.active) {
        return "you have no old city";
    }
    city.tribute = (city.tribute + 1) % OLDCITY_TRIBUTES;
    log_event("oldcity_tribute_set", "tribute", TRIBUTE_NAMES[city.tribute], 0);
    return 0;
}

const char *fork_oldcity_send_money(void)
{
    if (!city.active) {
        return "you have no old city";
    }
    if (city_finance_treasury() < OLDCITY_FUND_AMOUNT) {
        return "the treasury cannot spare it";
    }
    city_finance_process_sundry(OLDCITY_FUND_AMOUNT);
    city.fund_pending += OLDCITY_FUND_AMOUNT;
    city.loyalty = bound(city.loyalty + 3, 0, 100);
    log_event("oldcity_money_sent", 0, 0, OLDCITY_FUND_AMOUNT);
    return 0;
}

const char *fork_oldcity_fund_request(void)
{
    if (!city.active || !city.ask_amount) {
        return "he has not asked for anything";
    }
    if (city_finance_treasury() < city.ask_amount) {
        return "the treasury cannot spare it";
    }
    city_finance_process_sundry(city.ask_amount);
    city.fund_pending += city.ask_amount;
    city.loyalty = bound(city.loyalty + 5, 0, 100);
    log_event("oldcity_request_funded", 0, 0, city.ask_amount);
    city.ask_amount = 0;
    return 0;
}

const char *fork_oldcity_refuse_request(void)
{
    if (!city.active || !city.ask_amount) {
        return "he has not asked for anything";
    }
    city.loyalty = bound(city.loyalty - 3, 0, 100);
    log_event("oldcity_request_refused", 0, 0, city.ask_amount);
    city.ask_amount = 0;
    return 0;
}

static const char *replace_governor(int candidate)
{
    if (!city.active) {
        return "you have no old city";
    }
    if (city_finance_treasury() < OLDCITY_REPLACE_COST) {
        return "the treasury cannot spare it";
    }
    char names[2][OLDCITY_GOVERNOR_LENGTH];
    int traits[2];
    fork_oldcity_candidates(names, traits);
    int c = candidate ? 1 : 0;
    city_finance_process_sundry(OLDCITY_REPLACE_COST);
    char old[OLDCITY_GOVERNOR_LENGTH];
    snprintf(old, sizeof(old), "%s", city.governor);
    appoint(names[c], traits[c]);
    static const char *HE_IS[OLDCITY_TRAITS] = { "a man who likes to build", "a careful man",
        "a man who knows the worth of a denarius" };
    char text[500];
    snprintf(text, sizeof(text), "Greetings from %s. %s is recalled, and I, %s, govern in his place. I am %s, and "
        "will rule as I see fit until you order otherwise.", city.name, old, city.governor,
        HE_IS[city.trait >= 0 && city.trait < OLDCITY_TRAITS ? city.trait : 0]);
    post_letter(text);
    log_event("oldcity_governor_replaced", "previous", old, OLDCITY_REPLACE_COST);
    return 0;
}

const char *fork_oldcity_replace_governor(void)
{
    return replace_governor(0);
}

int fork_oldcity_needs_attention(void)
{
    for (int i = 0; i < OLDCITY_MAX; i++) {
        if (cities[i].active && (cities[i].ask_amount || cities[i].danger_quarters || cities[i].frozen)) {
            return 1;
        }
    }
    return 0;
}

// ---- Standing orders, from the province panel on the empire map ----

/** Light, normal and heavy tribute in denarii, then goods once a year, then nothing so it grows */
const char *fork_oldcity_post_report(int index)
{
    int i = active_index(index);
    if (i < 0) {
        return "no such city";
    }
    select_city(i);
    const char *error = 0;
    if (!city.last.population) {
        error = "he has not yet reported on the city";
    } else {
        // his own voice, from what the copy really did last quarter and his own reason for it: no AI, no cost
        char text[FORK_VOICE_TEXT_LENGTH > 900 ? 900 : FORK_VOICE_TEXT_LENGTH];
        oldcity_plan_report_letter(&city.last, city.prev_population, city.total_built, city.why, city.name,
            city.governor, text, sizeof(text));
        post_letter(text);
        log_event("oldcity_report", 0, 0, city.last.population);
    }
    select_city(0);
    return error;
}

const char *fork_oldcity_cycle_form(int index)
{
    int i = active_index(index);
    if (i < 0) {
        return "no such city";
    }
    select_city(i);
    if (city.form == OLDCITY_FORM_DENARII && city.tribute < OLDCITY_TRIBUTE_HEAVY) {
        city.tribute++;
    } else if (city.form == OLDCITY_FORM_DENARII) {
        city.form = fork_feature_empire_goods() ? OLDCITY_FORM_GOODS : OLDCITY_FORM_NONE;
    } else if (city.form == OLDCITY_FORM_GOODS) {
        city.form = OLDCITY_FORM_NONE;
    } else {
        city.form = OLDCITY_FORM_DENARII;
        city.tribute = OLDCITY_TRIBUTE_LIGHT;
    }
    static const char *FORMS[OLDCITY_FORMS] = { "denarii", "goods", "nothing" };
    log_event("oldcity_order", "asks", city.form == OLDCITY_FORM_DENARII ? TRIBUTE_NAMES[city.tribute] :
        FORMS[city.form], 0);
    select_city(0);
    return 0;
}

const char *fork_oldcity_cycle_good(int index)
{
    int i = active_index(index);
    if (i < 0) {
        return "no such city";
    }
    select_city(i);
    int g = city.good;
    do {
        g = (g + 1) % RESOURCE_MAX; // 0: whatever its warehouses hold most of
    } while (g != 0 && (g < RESOURCE_MIN || resource_is_food(g)));
    city.good = g;
    char name[48];
    good_name(g, name, sizeof(name));
    log_event("oldcity_order", "good", g ? name : "his choice", 0);
    select_city(0);
    return 0;
}

const char *fork_oldcity_recall(int index, int candidate)
{
    int i = active_index(index);
    if (i < 0) {
        return "no such city";
    }
    select_city(i);
    const char *why = replace_governor(candidate);
    select_city(0);
    return why;
}

int fork_oldcity_goods_this_year(int index)
{
    const fork_oldcity *c = fork_oldcity_at(index);
    if (!c) {
        return 0;
    }
    int stock = c->good ? c->good_stock : c->last.best_good_loads;
    int loads = oldcity_goods_loads(c->loyalty);
    return loads < stock / 2 ? loads : stock / 2;
}

void fork_oldcity_debug_hold(int index, int resource, int loads)
{
    int i = active_index(index);
    if (i >= 0 && resource > RESOURCE_NONE && resource < RESOURCE_MAX) {
        cities[i].held_resource = resource;
        cities[i].held_goods = bound(loads, 0, OLDCITY_MAX_HELD);
    }
}

int fork_oldcity_months_to_goods(int index)
{
    int i = index < 0 ? (int) (cur - cities) : active_index(index);
    if (i < 0 || cities[i].form != OLDCITY_FORM_GOODS) {
        return -1;
    }
    int quarters_left = (4 - cities[i].quarters % 4) % 4; // goods come with every fourth report
    return quarters_left ? quarters_left * 3 : 12;
}

// ---- Debug and the self-test ----

const char *fork_oldcity_debug_keep_here(int trait)
{
    const char *why;
    if (!fork_oldcity_can_keep(&why)) {
        return why;
    }
    if (!new_slot() || !snapshot_current_city()) {
        clear_city();
        select_city(0);
        return "the city could not be saved";
    }
    char names[2][OLDCITY_GOVERNOR_LENGTH];
    int traits[2];
    fork_oldcity_candidates(names, traits);
    begin(bound(trait, 0, OLDCITY_TRAITS - 1), names[0]);
    city.active = 1;
    city.kept_month = now_month();
    log_event("oldcity_kept", "governor", city.governor, 0);
    select_city(0);
    return 0;
}

const char *fork_oldcity_debug_add(const char *path, int trait)
{
    if (!fork_feature_holdings_v3()) {
        return "old cities are not kept in this game";
    }
    int len = 0;
    uint8_t *bytes = path ? read_file(path, &len) : 0;
    if (!bytes) {
        return "that city's records cannot be read";
    }
    if (!new_slot()) {
        free(bytes);
        return "you already keep as many old cities as you can govern";
    }
    city.save = bytes;
    city.save_len = len;
    // "Syracusae 03-12-26 21-30.svx" is Syracusae
    const char *base = strrchr(path, '/');
    char name[OLDCITY_NAME_LENGTH];
    snprintf(name, sizeof(name), "%s", base ? base + 1 : path);
    for (char *c = name; *c; c++) {
        if (*c == '.' || (*c == ' ' && c[1] >= '0' && c[1] <= '9')) {
            *c = 0;
            break;
        }
    }
    name_city(name);
    char names[2][OLDCITY_GOVERNOR_LENGTH];
    int traits[2];
    fork_oldcity_candidates(names, traits);
    begin(bound(trait, 0, OLDCITY_TRAITS - 1), names[0]);
    city.active = 1;
    city.kept_month = now_month();
    city.due = 1; // its first quiet quarter, at once
    log_event("oldcity_kept", "governor", city.governor, 0);
    select_city(0);
    pump();
    return 0;
}

const char *fork_oldcity_debug_quarter(void)
{
    const char *why = "no old city";
    for (int i = 0; i < OLDCITY_MAX; i++) {
        if (cities[i].active && !cities[i].frozen) {
            cities[i].due = 1;
            why = 0;
        }
    }
    if (why) {
        return why;
    }
    pump();
    return data.busy >= 0 ? 0 : "the quarter could not start";
}

void fork_oldcity_debug_goods_now(int index, int loyalty)
{
    int i = active_index(index);
    if (i < 0) {
        return;
    }
    cities[i].form = OLDCITY_FORM_GOODS;
    cities[i].loyalty = bound(loyalty, 0, 100);
    cities[i].quarters += (3 - cities[i].quarters % 4 + 4) % 4; // the next quarter is the year's fourth
}

void fork_oldcity_debug_kill_child(void)
{
    holding_proc_debug_kill();
}

void fork_oldcity_debug_status(void)
{
    if (!fork_oldcity_count()) {
        log_info("Old city", "no old city", 0);
    }
    for (int i = 0; i < OLDCITY_MAX; i++) {
        if (!cities[i].active) {
            continue;
        }
        const fork_oldcity *c = &cities[i];
        char line[300];
        snprintf(line, sizeof(line), "%s: %d people, mood %d, treasury %d, quarters %d, in flight %d, due %d, "
            "frozen %d, restarts %d, at %d,%d", c->name, c->last.population, c->last.mood, c->last.treasury,
            c->quarters, c->in_flight, c->due, c->frozen, holding_proc_restarts(), c->home_x, c->home_y);
        log_info("Old city", line, 0);
    }
}

void fork_oldcity_debug_forget(void)
{
    holding_proc_reset();
    data.carry = data.carried = 0;
    clear_all();
}

int fork_oldcity_debug_carried(void)
{
    return data.carried;
}

int fork_oldcity_debug_busy(void)
{
    if (data.busy >= 0) {
        return 1;
    }
    for (int i = 0; i < OLDCITY_MAX; i++) {
        if (cities[i].active && cities[i].due && !cities[i].frozen) {
            return 1;
        }
    }
    return 0;
}

// ---- Answers: Reply on any of his letters ----

enum { REPLY_FUND, REPLY_REFUSE, REPLY_SEND, REPLY_LIGHTER, REPLY_HEAVIER, REPLY_REPLACE };

/** Finds the city that wrote this letter, and makes it the one the Reply answers */
int fork_oldcity_owns_letter(int custom_message_id)
{
    if (custom_message_id <= 0) {
        return 0;
    }
    for (int c = 0; c < OLDCITY_MAX; c++) {
        if (!cities[c].active) {
            continue;
        }
        for (int i = 0; i < cities[c].mail.count; i++) {
            if (cities[c].mail.ids[i] == custom_message_id) {
                data.reply_city = c;
                return 1;
            }
        }
    }
    return 0;
}

/** Selects the city being answered; 0 if there is none */
static int select_reply_city(void)
{
    if (data.reply_city < 0 || !cities[data.reply_city].active) {
        return 0;
    }
    select_city(data.reply_city);
    return 1;
}

static int reply_kinds(int *kinds)
{
    int n = 0;
    if (city.ask_amount) {
        kinds[n++] = REPLY_FUND;
        kinds[n++] = REPLY_REFUSE;
    }
    kinds[n++] = REPLY_SEND;
    if (!city.ask_amount && city.tribute > OLDCITY_TRIBUTE_LIGHT) {
        kinds[n++] = REPLY_LIGHTER;
    }
    if (!city.ask_amount && city.tribute < OLDCITY_TRIBUTE_HEAVY) {
        kinds[n++] = REPLY_HEAVIER;
    }
    kinds[n++] = REPLY_REPLACE;
    return n > 4 ? 4 : n; // the window holds four
}

int fork_oldcity_reply_count(void)
{
    int kinds[6];
    return select_reply_city() ? reply_kinds(kinds) : 0;
}

const char *fork_oldcity_reply_label(int index)
{
    static char label[96];
    int kinds[6];
    if (!select_reply_city()) {
        return "";
    }
    int n = reply_kinds(kinds);
    if (index < 0 || index >= n) {
        return "";
    }
    switch (kinds[index]) {
        case REPLY_FUND: snprintf(label, sizeof(label), "Send the %d Dn he asks for", city.ask_amount); break;
        case REPLY_REFUSE: snprintf(label, sizeof(label), "Refuse him the money"); break;
        case REPLY_SEND: snprintf(label, sizeof(label), "Send him %d Dn", OLDCITY_FUND_AMOUNT); break;
        case REPLY_LIGHTER: snprintf(label, sizeof(label), "Lower the tribute (now %s)", TRIBUTE_NAMES[city.tribute]); break;
        case REPLY_HEAVIER: snprintf(label, sizeof(label), "Raise the tribute (now %s)", TRIBUTE_NAMES[city.tribute]); break;
        default: snprintf(label, sizeof(label), "Recall him (%d Dn)...", OLDCITY_REPLACE_COST); break;
    }
    return label;
}

const char *fork_oldcity_reply(int index)
{
    int kinds[6];
    if (!select_reply_city()) {
        return "no such answer";
    }
    int n = reply_kinds(kinds);
    if (index < 0 || index >= n) {
        return "no such answer";
    }
    switch (kinds[index]) {
        case REPLY_FUND: return fork_oldcity_fund_request();
        case REPLY_REFUSE: return fork_oldcity_refuse_request();
        case REPLY_SEND: return fork_oldcity_send_money();
        case REPLY_LIGHTER:
            city.tribute--;
            log_event("oldcity_tribute_set", "tribute", TRIBUTE_NAMES[city.tribute], 0);
            return 0;
        case REPLY_HEAVIER:
            city.tribute++;
            log_event("oldcity_tribute_set", "tribute", TRIBUTE_NAMES[city.tribute], 0);
            return 0;
        default: return fork_oldcity_replace_governor();
    }
}

int fork_oldcity_reply_city_index(void)
{
    if (!select_reply_city()) {
        return -1;
    }
    int k = 0;
    for (int i = 0; i < data.reply_city; i++) {
        k += cities[i].active;
    }
    select_city(0);
    return k;
}

int fork_oldcity_reply_is_recall(int index)
{
    int kinds[6];
    if (!select_reply_city()) {
        return 0;
    }
    int n = reply_kinds(kinds);
    return index >= 0 && index < n && kinds[index] == REPLY_REPLACE;
}

const char *fork_oldcity_governor_name(void)
{
    return select_reply_city() ? city.governor : "";
}

int fork_oldcity_debug_last_letter(void)
{
    int best = 0;
    for (int c = 0; c < OLDCITY_MAX; c++) {
        if (cities[c].active && cities[c].mail.count && cities[c].mail.ids[cities[c].mail.count - 1] > best) {
            best = cities[c].mail.ids[cities[c].mail.count - 1];
        }
    }
    return best;
}
