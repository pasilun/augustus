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

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define ROLE_PLAN "governor_plan"
#define SAVE_VERSION 1
#define MAX_STATE_JSON 32768

static const int TRIBUTE_PERCENT[OLDCITY_TRIBUTES] = { 20, 40, 70 };
static const char *TRIBUTE_NAMES[OLDCITY_TRIBUTES] = { "light", "normal", "heavy" };

static const char *PRAENOMINA[] = { "Quintus", "Gaius", "Lucius", "Aulus", "Titus", "Servius", "Decimus", "Publius" };
static const char *NOMINA[] = { "Fabius Rufus", "Licinius Crassus", "Valerius Flaccus", "Sempronius Gracchus",
    "Aemilius Lepidus", "Junius Brutus", "Cassius Longinus", "Domitius Ahenobarbus" };

static fork_oldcity city;

#define MAX_LETTERS 12

static struct {
    int ids[MAX_LETTERS];      /**< his letters in the message list, newest last: each has a Reply */
    int count;
    int last_quarter;          /**< quarter of his last letter */
} letters;


static struct {
    int carry;                 /**< keep the old city across the next new game */
    int carried;               /**< attached to a new game, which must not turn out to be a load */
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
    memset(&letters, 0, sizeof(letters));
    city.kept_month = -1;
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
    I(seen_risks) I(acted_on)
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
    I(seen_risks) I(acted_on)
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
        snprintf(text, sizeof(text), "The treasury of %s runs low, and I must ask you for %d denarii. \"%s\" "
            "Answer me with Reply. If I hear nothing in three months, I will take it as a refusal. %s, governor.",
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

    if (!make_paths() || !write_file(data.in_path, city.save, city.save_len)) {
        log_error("Old city: cannot write its save for the background copy", data.in_path, 0);
        return;
    }
    snprintf(c.in, sizeof(c.in), "%s", data.in_path);
    snprintf(c.out, sizeof(c.out), "%s", data.out_path);
    c.seq = (int) (++data.seq & 0x3fffffff);
    c.months = 3;
    c.invasions = fork_feature_v3_invasions();
    c.cmd = HOLDING_CMD_QUARTER;
    if (holding_proc_send(&c)) {
        city.in_flight = 1;
        city.fund_pending = 0;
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
    int picks[OLDCITY_MAX_PICKS];
    int n = oldcity_plan_rule(m, &city.last, city.trait, picks);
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
    snprintf(text, sizeof(text), "All is in order in %s. \"%s\" %s%s The city has %d people, against %d when you "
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
    clear_city();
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
            { 1, "He left the streets no prefect walks unguarded, and fire came.",
                "He left the streets no prefect walks unguarded; no fire came this time.",
                "He guarded the streets no prefect walked, and no fire came.",
                "He guarded the streets, but fire came all the same." },
            { 4, "He let the angry god wait, and the god struck.", "He let the angry god wait; no wrath came yet.",
                "He held a festival, and the god was quiet.", "He held a festival, but the god struck anyway." },
            { 2, "He left the houses without a doctor, and sickness came.",
                "He left the houses without a doctor; they stayed well this time.",
                "He built a clinic where none reached, and the houses stayed well.",
                "He built a clinic, but sickness came all the same." },
            { 8, "He kept back Caesar's request, and Caesar is angry.",
                "He kept back Caesar's request; Caesar has not noticed yet.", "He sent Caesar his request.",
                "He sent Caesar his request." },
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
        city.total_skimmed += r->tribute - home;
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
    int wrote = 0;
    // disasters come at once
    if (r->burned >= 6 || (before > 0 && r->population < before * 85 / 100)) {
        char text[500];
        char events[300];
        oldcity_plan_events(r, events, sizeof(events));
        snprintf(text, sizeof(text), "I write with bad news. %s %d buildings are lost, and the people have fallen from "
            "%d to %d. %s%s\"%s\" %s, governor.", events, r->burned, before, r->population, city.outcome,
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
            "Send money, or a governor who can do better, with Reply. %s, governor.", city.name,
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
            "Should you wish to change the tribute, send money, or replace me, answer any of my letters with Reply. "
            "%s, governor.", city.name, r->population, r->treasury, city.governor);
        post_letter(text);
        wrote = 1;
    }
    // a bet clearly lost: he left a worry and it struck (at most every other quarter)
    int struck = r->ev_fires || r->ev_god_wrath || r->ev_sickness || r->ev_caesar_wrath;
    if (!wrote && struck && city.outcome[0] && city.quarters - letters.last_quarter >= 2) {
        char text[600];
        snprintf(text, sizeof(text), "News from %s. %s \"%s\" %s, governor.", city.name, city.outcome, city.why,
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
        snprintf(text, sizeof(text), "No messenger has come from %s for many months. (The background copy of the city "
            "failed three times; the city waits, unchanged, until you load this save again.)", city.name);
        post_message("Silence from a city", text);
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
    return city.active && (city.ask_amount || city.danger_quarters || city.frozen);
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

// ---- Answers: Reply on any of his letters ----

enum { REPLY_FUND, REPLY_REFUSE, REPLY_SEND, REPLY_LIGHTER, REPLY_HEAVIER, REPLY_REPLACE };

int fork_oldcity_owns_letter(int custom_message_id)
{
    if (!city.active || custom_message_id <= 0) {
        return 0;
    }
    for (int i = 0; i < letters.count; i++) {
        if (letters.ids[i] == custom_message_id) {
            return 1;
        }
    }
    return 0;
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
    return city.active ? reply_kinds(kinds) : 0;
}

const char *fork_oldcity_reply_label(int index)
{
    static char label[96];
    int kinds[6];
    int n = reply_kinds(kinds);
    if (index < 0 || index >= n) {
        return "";
    }
    switch (kinds[index]) {
        case REPLY_FUND: snprintf(label, sizeof(label), "Send the %d denarii he asks for", city.ask_amount); break;
        case REPLY_REFUSE: snprintf(label, sizeof(label), "Refuse him the money"); break;
        case REPLY_SEND: snprintf(label, sizeof(label), "Send him %d denarii", OLDCITY_FUND_AMOUNT); break;
        case REPLY_LIGHTER: snprintf(label, sizeof(label), "Ask a lighter tribute (now %s)", TRIBUTE_NAMES[city.tribute]); break;
        case REPLY_HEAVIER: snprintf(label, sizeof(label), "Ask a heavier tribute (now %s)", TRIBUTE_NAMES[city.tribute]); break;
        default: snprintf(label, sizeof(label), "Replace him (%d denarii)", OLDCITY_REPLACE_COST); break;
    }
    return label;
}

const char *fork_oldcity_reply(int index)
{
    int kinds[6];
    int n = reply_kinds(kinds);
    if (!city.active || index < 0 || index >= n) {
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

const char *fork_oldcity_governor_name(void)
{
    return city.active ? city.governor : "";
}

int fork_oldcity_debug_last_letter(void)
{
    return letters.count ? letters.ids[letters.count - 1] : 0;
}
