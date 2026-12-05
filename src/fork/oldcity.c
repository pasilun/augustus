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
#include "fork/save_ext.h"
#include "fork/text.h"
#include "fork/voice.h"
#include "game/file.h"
#include "game/time.h"
#include "scenario/custom_messages.h"
#include "scenario/message_media_text_blob.h"
#include "scenario/property.h"
#include "window/cck_selection.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define ROLE_PLAN "governor_plan"
#define SAVE_VERSION 1
#define MAX_STATE_JSON 32768

enum { THREAT_NONE = 0, THREAT_FIRE = 1, THREAT_SICKNESS = 2, THREAT_LEVY = 3 };

static const int TRIBUTE_PERCENT[OLDCITY_TRIBUTES] = { 20, 40, 70 };
static const char *TRIBUTE_NAMES[OLDCITY_TRIBUTES] = { "light", "normal", "heavy" };

static const char *PRAENOMINA[] = { "Quintus", "Gaius", "Lucius", "Aulus", "Titus", "Servius", "Decimus", "Publius" };
static const char *NOMINA[] = { "Fabius Rufus", "Licinius Crassus", "Valerius Flaccus", "Sempronius Gracchus",
    "Aemilius Lepidus", "Junius Brutus", "Cassius Longinus", "Domitius Ahenobarbus" };

static fork_oldcity city;

static struct {
    int carry;                 /**< keep the old city across the next new game */
    int carried;               /**< attached to a new game, which must not turn out to be a load */
    int threat_starting;       /**< the quarter in flight starts Rome's next threat */
    int next_name;
    unsigned int seq;
    unsigned int plan_seq;
    oldcity_menu plan_menu;    /**< the menu the governor was asked about */
    char in_path[512];
    char out_path[512];
} data;

static int now_month(void)
{
    return game_time_total_months();
}

static int bound(int v, int lo, int hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

const fork_oldcity *fork_oldcity_get(void)
{
    return city.active ? &city : 0;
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
}

// ---- Messages and the play log ----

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
    I(active) I(trait) I(loyalty) I(kept_month) I(quarters) I(frozen) I(tribute) I(threat_kind) I(threat_severity)
    I(threat_months_left) I(next_kind) I(next_severity) I(next_month) I(announced) I(prepared_for_next)
    I(ask_amount) I(ask_month) I(fund_pending) I(danger_quarters) I(year_people) I(year_built) I(year_spent)
    I(year_repaired) I(year_burned) I(year_tribute) I(year_threats)
    S(name) S(governor) S(why) S(last_did) S(year_why)
#undef I
#undef S
    char report[HOLDING_PROTO_MAX_LINE];
    if (holding_proto_write_report(&city.last, report, sizeof(report))) {
        cJSON_AddStringToObject(o, "last", report);
    }
    cJSON_AddNumberToObject(o, "next_name", data.next_name);
    return o;
}

static void state_from_json(const cJSON *o)
{
#define I(field) { const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, #field); \
    if (cJSON_IsNumber(v)) city.field = (int) v->valuedouble; }
#define S(field) { const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, #field); \
    if (cJSON_IsString(v) && v->valuestring) snprintf(city.field, sizeof(city.field), "%s", v->valuestring); }
    I(active) I(trait) I(loyalty) I(kept_month) I(quarters) I(frozen) I(tribute) I(threat_kind) I(threat_severity)
    I(threat_months_left) I(next_kind) I(next_severity) I(next_month) I(announced) I(prepared_for_next)
    I(ask_amount) I(ask_month) I(fund_pending) I(danger_quarters) I(year_people) I(year_built) I(year_spent)
    I(year_repaired) I(year_burned) I(year_tribute) I(year_threats)
    S(name) S(governor) S(why) S(last_did) S(year_why)
#undef I
#undef S
    const cJSON *last = cJSON_GetObjectItemCaseSensitive(o, "last");
    if (cJSON_IsString(last) && last->valuestring) {
        holding_proto_parse_report(last->valuestring, &city.last);
    }
    const cJSON *n = cJSON_GetObjectItemCaseSensitive(o, "next_name");
    if (cJSON_IsNumber(n)) {
        data.next_name = (int) n->valuedouble;
    }
    // bound everything a file could have changed
    city.trait = bound(city.trait, 0, OLDCITY_TRAITS - 1);
    city.loyalty = bound(city.loyalty, 0, 100);
    city.tribute = bound(city.tribute, 0, OLDCITY_TRIBUTES - 1);
    city.threat_kind = bound(city.threat_kind, 0, 3);
    city.next_kind = bound(city.next_kind, 0, 3);
    city.threat_severity = bound(city.threat_severity, 1, 3);
    city.next_severity = bound(city.next_severity, 1, 3);
    city.threat_months_left = bound(city.threat_months_left, 0, 12);
    city.ask_amount = bound(city.ask_amount, 0, 100000);
    city.fund_pending = bound(city.fund_pending, 0, 1000000);
}

static char *state_text(void)
{
    cJSON *o = state_to_json();
    char *text = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    return text;
}

static size_t section_size(void)
{
    if (!city.active) {
        return 4;
    }
    char *text = state_text();
    size_t n = 4 + 4 + (text ? strlen(text) : 0) + 4 + (size_t) city.save_len;
    free(text);
    return n;
}

static void section_save(buffer *buf)
{
    if (!city.active) {
        buffer_write_i32(buf, 0);
        return;
    }
    buffer_write_i32(buf, 1);
    char *text = state_text();
    int len = text ? (int) strlen(text) : 0;
    buffer_write_i32(buf, len);
    buffer_write_raw(buf, text ? text : "", len);
    free(text);
    buffer_write_i32(buf, city.save_len);
    buffer_write_raw(buf, city.save, city.save_len);
}

static void cancel_keep(const char *why)
{
    log_event("oldcity_keep_cancelled", "why", why, 0);
    data.carry = 0;
    data.carried = 0;
    clear_city();
}

static void section_reset(void)
{
    if (data.carry) {
        return; // a new game's reset: fork_oldcity_on_new_game() attaches the kept city right after
    }
    if (data.carried) {
        cancel_keep("a save was loaded instead of a new city"); // a save without OLDC, after the new-game reset
        return;
    }
    clear_city();
}

void fork_oldcity_on_new_game(void)
{
    if (!data.carry) {
        return;
    }
    // "found a new city": the old one comes along, and starts with the new city's first month. If this
    // new-game reset is really the start of a load, the save's trailer cancels it (section_load or _reset).
    data.carry = 0;
    data.carried = 1;
    city.active = 1;
    city.kept_month = -1;
}

static void section_load(buffer *buf, int version)
{
    (void) version;
    if (data.carry || data.carried) {
        cancel_keep("a save was loaded instead of a new city");
    }
    holding_proc_reset(); // a quarter of the city that was open is abandoned
    clear_city();
    if (buffer_read_i32(buf) != 1) {
        return;
    }
    int len = buffer_read_i32(buf);
    if (len <= 0 || len > MAX_STATE_JSON) {
        return;
    }
    char *text = malloc(len + 1);
    if (!text) {
        return;
    }
    buffer_read_raw(buf, text, len);
    text[len] = 0;
    cJSON *o = cJSON_Parse(text);
    free(text);
    if (!cJSON_IsObject(o)) {
        cJSON_Delete(o);
        return;
    }
    state_from_json(o);
    cJSON_Delete(o);
    int save_len = buffer_read_i32(buf);
    if (save_len <= 0 || save_len > OLDCITY_MAX_SAVE) {
        clear_city(); // an old city without its save cannot play on
        return;
    }
    city.save = malloc(save_len);
    if (!city.save) {
        clear_city();
        return;
    }
    if ((int) buffer_read_raw(buf, city.save, save_len) != save_len) {
        clear_city();
        return;
    }
    city.save_len = save_len;
    city.active = 1;
    city.in_flight = 0;  // a quarter that was playing when the game was saved is played again
    city.planning = 0;
}

void fork_oldcity_register(void)
{
    clear_city();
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
    data.next_name += 2;
}

// ---- Threats ----

/** Rome's next threat: the first about six months in, then about one a year */
static void schedule_threat(void)
{
    if (!fork_feature_v3_threats()) {
        city.next_kind = THREAT_NONE;
        return;
    }
    unsigned int h = 2166136261u;
    for (const char *c = city.name; *c; c++) {
        h = (h ^ (unsigned char) *c) * 16777619u;
    }
    h ^= (unsigned int) (city.quarters * 2654435761u) ^ (unsigned int) city.year_threats * 40503u;
    int first = city.next_month == 0 && city.year_threats == 0 && city.quarters < 2;
    city.next_kind = 1 + (int) ((h >> 3) % 3);
    int roll = (int) ((h >> 9) % 10);
    city.next_severity = roll < 3 ? 1 : roll < 8 ? 2 : 3; // serious most often
    int base = city.kept_month >= 0 ? now_month() : 0;
    city.next_month = base + (first ? 6 : 9 + (int) ((h >> 15) % 7));
    city.announced = 0;
    city.prepared_for_next = 0;
}

static const char *severity_word(int severity)
{
    return severity >= 3 ? "severe" : severity == 2 ? "serious" : "mild";
}

void fork_oldcity_threat_line(char *out, int size)
{
    out[0] = 0;
    if (!city.active) {
        return;
    }
    if (city.threat_kind && city.threat_months_left > 0) {
        snprintf(out, size, "Now: %s (%s), %d month%s left.", oldcity_threat_words(city.threat_kind),
            severity_word(city.threat_severity), city.threat_months_left, city.threat_months_left == 1 ? "" : "s");
    } else if (city.next_kind && city.announced) {
        int months = city.next_month - now_month();
        snprintf(out, size, "Rome warns: %s (%s) %s.", oldcity_threat_words(city.next_kind),
            severity_word(city.next_severity), months <= 0 ? "now" : months <= 3 ? "next quarter" : "this year");
    } else {
        snprintf(out, size, "No warning from Rome.");
    }
}

static void announce(void)
{
    city.announced = 1;
    char text[700];
    const char *reaction;
    switch (city.trait) {
        case OLDCITY_TRAIT_CAUTIOUS:
            reaction = "means to prepare at once, if the treasury allows.";
            break;
        case OLDCITY_TRAIT_GREEDY:
            reaction = city.next_severity >= 3 ? "writes that ruins pay no tax: he will prepare." :
                "shrugs: he will spend on it only if it turns severe.";
            break;
        default:
            reaction = city.next_severity >= 3 ? "will prepare, grumbling at the cost to his building." :
                "would rather keep building, and will prepare only if Rome calls it severe.";
            break;
    }
    snprintf(text, sizeof(text), "Rome warns that a %s %s will strike %s next quarter. %s, your governor there, %s "
        "Send him %d denarii from the Old city window, or trust him.", severity_word(city.next_severity),
        oldcity_threat_words(city.next_kind) + 2, city.name, city.governor, reaction, OLDCITY_FUND_AMOUNT);
    post_message("A warning for your old city", text);
    log_event("oldcity_threat_announced", "threat", oldcity_threat_words(city.next_kind), city.next_severity);
}

// ---- The quarter ----

static void forecast_now(oldcity_forecast *f)
{
    memset(f, 0, sizeof(*f));
    if (city.threat_kind && city.threat_months_left > 0) {
        f->kind = city.threat_kind;
        f->severity = city.threat_severity;
        f->in_progress = 1;
    } else if (city.next_kind && city.announced) {
        f->kind = city.next_kind;
        f->severity = city.next_severity;
    }
}

static void build_menu(oldcity_menu *m)
{
    oldcity_forecast f;
    forecast_now(&f);
    holding_report r = city.last;
    if (!fork_feature_v3_growth()) {
        r.n_growth = 0;
    }
    oldcity_plan_menu(&r, &f, m);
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
                snprintf(buf, sizeof(buf), "prepared for %s", oldcity_threat_words(o->threat));
                what = buf;
                break;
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
    tribute.arg = TRIBUTE_PERCENT[city.tribute];
    if (c.n_actions < HOLDING_PROTO_MAX_ACTIONS) {
        c.actions[c.n_actions++] = tribute;
    } else {
        c.actions[HOLDING_PROTO_MAX_ACTIONS - 1] = tribute; // tribute is never skipped
    }
    if (ask && !city.ask_amount) {
        city.ask_amount = ask;
        city.ask_month = now_month();
        char text[600];
        snprintf(text, sizeof(text), "%s writes from %s: \"%s\" He asks the capital for %d denarii. Fund or refuse it "
            "in the Old city window; unanswered in three months, it counts as a refusal.", city.governor, city.name,
            why, ask);
        post_message("Your old city asks for money", text);
        log_event("oldcity_request", "why", why, ask);
    }
    snprintf(city.why, sizeof(city.why), "%s", why);
    describe(m, picks, n);
    log_event(by_ai ? "oldcity_plan_ai" : "oldcity_plan", "did", city.last_did, 0);

    // Rome's threat: one in progress carries on; a new one starts in the month it was announced for
    c.threat.start_at = -1;
    c.threat.kind = city.threat_kind;
    c.threat.severity = city.threat_severity ? city.threat_severity : 1;
    c.threat.months_left = city.threat_months_left;
    if (city.next_kind && fork_feature_v3_threats()) {
        int in = city.next_month - now_month();
        if (in < 3) {
            c.threat.kind = city.next_kind;
            c.threat.severity = city.next_severity;
            c.threat.start_at = in < 0 ? 0 : in;
        }
    }
    int starting = c.threat.start_at >= 0;
    if (!make_paths() || !write_file(data.in_path, city.save, city.save_len)) {
        log_error("Old city: cannot write its save for the background copy", data.in_path, 0);
        return;
    }
    snprintf(c.in, sizeof(c.in), "%s", data.in_path);
    snprintf(c.out, sizeof(c.out), "%s", data.out_path);
    c.seq = (int) (++data.seq & 0x3fffffff);
    c.months = 3;
    c.cmd = HOLDING_CMD_QUARTER;
    if (holding_proc_send(&c)) {
        city.in_flight = 1;
        city.fund_pending = 0;
        data.threat_starting = starting;
    } else {
        log_event("oldcity_quarter_failed", "error", holding_proc_status() == HOLDING_PROC_BUSY ?
            "the background copy was busy" : "the background copy could not start", 0);
        if (holding_proc_status() == HOLDING_PROC_FAILED) {
            city.frozen = 1;
        }
    }
}

static void plan_by_rule(const oldcity_menu *m)
{
    oldcity_forecast f;
    forecast_now(&f);
    int picks[OLDCITY_MAX_PICKS];
    int n = oldcity_plan_rule(m, &city.last, &f, city.trait, picks);
    char why[OLDCITY_WHY];
    oldcity_plan_rule_why(m, picks, n, city.trait, why, sizeof(why));
    dispatch(m, picks, n, why, 0);
}

static void on_plan(const ai_request *req, const ai_response *resp)
{
    unsigned int seq = 0;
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
        "holds. If you are resentful let it show; if loyal, sound eager. Speak as yourself about the one pick you care "
        "most about, with feeling, not a list. Do not repeat Rome's warning. No greeting, no numbers or percentages "
        "in any form. Reply with JSON only: {\"picks\": [<numbers>], \"why\": \"<one sentence, under 15 words>\"}",
        city.governor, city.name, oldcity_trait_line(city.trait));
    char threat[160];
    fork_oldcity_threat_line(threat, sizeof(threat));
    snprintf(state, sizeof(state),
        "Old city plan %u: %s, %d people (%d in tents, %d in casae, %d in insulae, %d in villas). The people are "
        "%s (mood %d of 100), health %d of 100. %d%% of workers idle. Food for %d months. Treasury %d denarii, "
        "tax %d%%. %d ruins. You are %s to the player (loyalty %d). Tribute is %s. %s",
        data.plan_seq + 1, city.name, r->population, r->people[0], r->people[1], r->people[2], r->people[3],
        r->mood >= 60 ? "content" : r->mood >= 45 ? "uneasy" : "angry", r->mood, r->health, r->unemployed_pct,
        r->food_months, r->treasury, r->tax, r->ruins,
        city.loyalty >= 60 ? "loyal" : city.loyalty >= 30 ? "cool" : "resentful", city.loyalty,
        TRIBUTE_NAMES[city.tribute], threat);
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
    if (!fork_ai_submit(&req, on_plan)) {
        city.planning = 0;
        plan_by_rule(&m);
    }
    ai_request_free(&req);
}

static void start_quarter(void)
{
    if (city.in_flight || city.planning || city.frozen || !city.save) {
        return;
    }
    if (!city.last.seq && !city.last.population) {
        // never played yet: one quiet quarter first, so the governor has a report to plan from
        oldcity_menu none;
        memset(&none, 0, sizeof(none));
        dispatch(&none, 0, 0, "I am taking stock of the city.", 0);
        return;
    }
    plan_quarter();
}

// ---- A quarter's report ----

static void digest(void)
{
    char text[900];
    const holding_report *r = &city.last;
    int change = r->population - city.year_people;
    snprintf(text, sizeof(text), "%s writes from %s: \"%s\" A year of his care: %d people (%s%d), %d new building%s, "
        "%d ruins rebuilt, %d buildings lost, %d denarii spent. Tribute sent home: %d denarii. The people are %s, "
        "%d%% of workers idle.%s%s", city.governor, city.name, city.year_why[0] ? city.year_why : city.why,
        r->population, change >= 0 ? "+" : "", change, city.year_built, city.year_built == 1 ? "" : "s",
        city.year_repaired, city.year_burned, city.year_spent, city.year_tribute,
        r->mood >= 60 ? "content" : r->mood >= 45 ? "uneasy" : "angry", r->unemployed_pct,
        city.ask_amount ? " He still waits for your answer on money." : "",
        city.danger_quarters ? " The city is in danger: see the Old city window." : "");
    post_message("A year in your old city", text);
    log_event("oldcity_digest", 0, 0, r->population);
    city.year_people = r->population;
    city.year_built = city.year_spent = city.year_repaired = city.year_burned = city.year_tribute = 0;
    city.year_why[0] = 0;
}

static void lose(const char *why)
{
    char text[500];
    snprintf(text, sizeof(text), "%s is lost to you: %s. %s goes home in disgrace.", city.name, why, city.governor);
    post_message("Your old city is lost", text);
    log_event("oldcity_lost", "why", why, 0);
    clear_city();
}

static void on_report(const holding_report *r)
{
    city.in_flight = 0;
    int threat_started = data.threat_starting;
    data.threat_starting = 0;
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
    city.last = *r;
    city.quarters++;
    if (first) {
        city.year_people = r->population;
    }
    // a threat that started this quarter
    if (threat_started && city.next_kind) {
        city.year_threats++;
        int kind = city.next_kind;
        log_event("oldcity_threat_struck", "threat", oldcity_threat_words(kind), r->took);
        city.next_kind = THREAT_NONE;
        schedule_threat();
    }
    city.threat_kind = r->threat.months_left > 0 ? r->threat.kind : THREAT_NONE;
    city.threat_severity = r->threat.severity;
    city.threat_months_left = r->threat.months_left;
    if (r->tribute > 0) {
        int home = city.trait == OLDCITY_TRAIT_GREEDY ? r->tribute * 9 / 10 : r->tribute; // a tenth stays with him
        city_finance_process_donation(home);
        city.year_tribute += home;
        log_event("oldcity_tribute", 0, 0, home);
    }
    if (r->built_type) {
        city.year_built++;
    }
    city.year_spent += r->spent;
    city.year_repaired += r->repaired;
    city.year_burned += r->burned;
    if (!city.year_why[0] || r->burned) {
        snprintf(city.year_why, sizeof(city.year_why), "%s", city.why);
    }
    log_event("oldcity_quarter", "did", city.last_did, r->population);
    // disasters come at once
    if (r->burned >= 6 || (before > 0 && r->population < before * 85 / 100)) {
        char text[500];
        snprintf(text, sizeof(text), "Bad news from %s: %d buildings lost this quarter, and its people fell from %d to "
            "%d. %s writes: \"%s\"", city.name, r->burned, before, r->population, city.governor, city.why);
        post_message("Disaster in your old city", text);
    }
    // in danger: revolt, hunger or an empty chest
    int danger = r->mood < 20 || (r->food_months == 0 && r->population < before * 90 / 100) || r->treasury < -1000 ||
        r->population < 50;
    city.danger_quarters = danger ? city.danger_quarters + 1 : 0;
    if (city.danger_quarters == 1) {
        char text[400];
        snprintf(text, sizeof(text), "%s is in danger: %s. If nothing changes in two quarters it is lost. Send money or "
            "a new governor from the Old city window.", city.name, r->mood < 20 ? "its people are close to revolt" :
            r->treasury < -1000 ? "its treasury is deep in debt" : "it is starving and emptying");
        post_message("Your old city is in danger", text);
        log_event("oldcity_danger", 0, 0, city.danger_quarters);
    } else if (city.danger_quarters >= 3) {
        lose(r->mood < 20 ? "its people rose against the governor" : r->treasury < -1000 ? "it went bankrupt" :
            "it starved and emptied");
        return;
    }
    if (city.quarters % 4 == 0) {
        digest();
    }
}

void fork_oldcity_on_frame(void)
{
    if (!city.active || !city.in_flight) {
        return;
    }
    holding_report r;
    if (holding_proc_poll(&r)) {
        on_report(&r);
    } else if (holding_proc_status() == HOLDING_PROC_FAILED) {
        city.in_flight = 0;
        city.frozen = 1;
        char text[400];
        snprintf(text, sizeof(text), "The messengers from %s have stopped coming: the background copy of the city failed "
            "three times. The city waits, unchanged, until you load this save again.", city.name);
        post_message("Your old city is silent", text);
        log_event("oldcity_frozen", 0, 0, holding_proc_restarts());
    }
}

void fork_oldcity_month_end(void)
{
    if (data.carry && !city.active) {
        cancel_keep("the player stayed in the same city");
        return;
    }
    data.carried = 0; // a month has passed in the new city: it was a real new game
    if (!city.active || !fork_feature_holdings_v3()) {
        return;
    }
    if (city.kept_month < 0) {
        city.kept_month = now_month();
        city.next_month = 0;
        schedule_threat();
        log_event("oldcity_begins", 0, 0, 0);
        start_quarter(); // the first quiet quarter
        return;
    }
    if (city.frozen) {
        return;
    }
    if (city.planning) {
        // no answer within the month: his trait decides
        city.planning = 0;
        log_event("oldcity_plan_fallback", "why", "no answer in time", 0);
        plan_by_rule(&data.plan_menu);
    }
    if (city.next_kind && !city.announced && city.next_month - now_month() <= 3 && fork_feature_v3_threats()) {
        announce();
    }
    if (city.ask_amount && now_month() - city.ask_month >= 3) {
        fork_oldcity_refuse_request();
    }
    int since = now_month() - city.kept_month;
    if (since > 0 && since % 3 == 0) {
        start_quarter();
    }
}

void fork_oldcity_shutdown(void)
{
    holding_proc_shutdown();
    if (data.in_path[0]) {
        remove(data.in_path);
        remove(data.out_path);
        data.in_path[0] = data.out_path[0] = 0;
    }
}

// ---- The player ----

int fork_oldcity_can_keep(const char **why)
{
    const char *reason = 0;
    if (!fork_feature_holdings_v3()) {
        reason = "old cities are switched off (holdings_v3 in features.json)";
    } else if (city.active) {
        reason = "you already keep an old city";
    }
    if (why) {
        *why = reason;
    }
    return reason == 0;
}

static int snapshot_current_city(void)
{
    if (!make_paths() || !game_file_write_saved_game(data.in_path)) {
        return 0;
    }
    int len = 0;
    uint8_t *bytes = read_file(data.in_path, &len);
    if (!bytes) {
        return 0;
    }
    free(city.save);
    city.save = bytes;
    city.save_len = len;
    char name[OLDCITY_NAME_LENGTH * 2];
    encoding_to_utf8(scenario_name(), name, sizeof(name), 0);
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
    return 1;
}

static void begin(int trait, const char *governor)
{
    city.tribute = OLDCITY_TRIBUTE_NORMAL;
    appoint(governor, trait);
    memset(&city.last, 0, sizeof(city.last));
    city.quarters = 0;
    city.frozen = 0;
    holding_proc_reset();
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
    if (!snapshot_current_city()) {
        return "the city could not be saved for its governor";
    }
    begin(traits[c], names[c]);
    city.active = 0;  // it becomes a holding when the new city starts
    city.kept_month = -1;
    data.carry = 1;
    log_event("oldcity_kept", "governor", names[c], 0);
    window_cck_selection_show();
    return 0;
}

const char *fork_oldcity_cycle_tribute(void)
{
    if (!city.active) {
        return "no old city";
    }
    city.tribute = (city.tribute + 1) % OLDCITY_TRIBUTES;
    log_event("oldcity_tribute_set", "tribute", TRIBUTE_NAMES[city.tribute], 0);
    return 0;
}

const char *fork_oldcity_send_money(void)
{
    if (!city.active) {
        return "no old city";
    }
    if (city_finance_treasury() < OLDCITY_FUND_AMOUNT) {
        return "the treasury cannot spare it";
    }
    city_finance_process_sundry(OLDCITY_FUND_AMOUNT);
    city.fund_pending += OLDCITY_FUND_AMOUNT;
    city.loyalty = bound(city.loyalty + 3, 0, 100);
    if (city.announced) {
        city.prepared_for_next = 1;
    }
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

const char *fork_oldcity_replace_governor(void)
{
    if (!city.active) {
        return "no old city";
    }
    if (city_finance_treasury() < OLDCITY_REPLACE_COST) {
        return "the treasury cannot spare it";
    }
    char names[2][OLDCITY_GOVERNOR_LENGTH];
    int traits[2];
    fork_oldcity_candidates(names, traits);
    int c = traits[0] != city.trait ? 0 : 1; // someone of another kind
    city_finance_process_sundry(OLDCITY_REPLACE_COST);
    char old[OLDCITY_GOVERNOR_LENGTH];
    snprintf(old, sizeof(old), "%s", city.governor);
    appoint(names[c], traits[c]);
    log_event("oldcity_governor_replaced", "previous", old, OLDCITY_REPLACE_COST);
    return 0;
}

int fork_oldcity_needs_attention(void)
{
    return city.active && (city.ask_amount || city.danger_quarters || city.frozen ||
        (city.announced && city.next_kind && !city.prepared_for_next));
}

// ---- Debug and the self-test ----

const char *fork_oldcity_debug_keep_here(int trait)
{
    const char *why;
    if (!fork_oldcity_can_keep(&why)) {
        return why;
    }
    if (!snapshot_current_city()) {
        return "the city could not be saved";
    }
    char names[2][OLDCITY_GOVERNOR_LENGTH];
    int traits[2];
    fork_oldcity_candidates(names, traits);
    begin(bound(trait, 0, OLDCITY_TRAITS - 1), names[0]);
    city.active = 1;
    city.kept_month = now_month();
    city.next_month = 0;
    schedule_threat();
    log_event("oldcity_kept", "governor", city.governor, 0);
    return 0;
}

const char *fork_oldcity_debug_quarter(void)
{
    if (!city.active) {
        return "no old city";
    }
    if (city.in_flight || city.planning) {
        return "a quarter is already under way";
    }
    if (city.frozen) {
        return "the old city is frozen";
    }
    start_quarter();
    return city.in_flight || city.planning ? 0 : "the quarter could not start";
}

const char *fork_oldcity_debug_threat(int kind, int severity)
{
    if (!city.active) {
        return "no old city";
    }
    if (kind < 1 || kind > 3) {
        return "no such threat";
    }
    city.next_kind = kind;
    city.next_severity = bound(severity, 1, 3);
    city.next_month = now_month() + 1;
    city.prepared_for_next = 0;
    announce();
    return 0;
}

void fork_oldcity_debug_kill_child(void)
{
    holding_proc_debug_kill();
}

void fork_oldcity_debug_status(void)
{
    char line[300];
    snprintf(line, sizeof(line), "%s: %d people, mood %d, treasury %d, quarters %d, in flight %d, frozen %d, restarts %d",
        city.active ? city.name : "no old city", city.last.population, city.last.mood, city.last.treasury,
        city.quarters, city.in_flight, city.frozen, holding_proc_restarts());
    log_info("Old city", line, 0);
}

void fork_oldcity_debug_forget(void)
{
    holding_proc_reset();
    data.carry = data.carried = 0;
    clear_city();
}

int fork_oldcity_debug_carried(void)
{
    return data.carried;
}

int fork_oldcity_debug_busy(void)
{
    return city.in_flight || city.planning;
}
