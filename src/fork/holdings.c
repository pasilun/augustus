#include "fork/holdings.h"

#include "building/granary.h"
#include "building/warehouse.h"
#include "city/finance.h"
#include "city/message.h"
#include "core/buffer.h"
#include "core/log.h"
#include "core/string.h"
#include "empire/city.h"
#include "empire/object.h"
#include "empire/trade_prices.h"
#include "empire/type.h"
#include "fork/ai.h"
#include "fork/emperor.h"
#include "fork/features.h"
#include "fork/playlog.h"
#include "fork/save_ext.h"
#include "fork/text.h"
#include "fork/voice.h"
#include "game/resource.h"
#include "game/time.h"
#include "scenario/custom_messages.h"
#include "scenario/message_media_text_blob.h"

#include <stdio.h>
#include <string.h>

#define SAVE_VERSION 1
#define ROLE "governor"
#define NEVER (-1000)
#define CHOICE_MONTHS 3             /**< A finding or a request for help waits this long for an answer */
#define AUDIT_TRUST 45              /**< Below this trust the procurator audits every skim */

typedef struct {
    int city_id;                    /**< The holding a pending decision is for, -1 if none */
    int num_deeds;
    fork_governor_deed deeds[FORK_GOV_DEED_NUM];
} pending_decision;

static struct {
    fork_holding holdings[FORK_HOLDINGS_MAX];
    int start_month;                /**< When this game (or its holdings record) began */
    int last_grant_month;
    int digest_month;
    int next_name;
} data;

static pending_decision pending[FORK_HOLDINGS_MAX];

static const char *PRAENOMINA[] = {
    "Gaius", "Lucius", "Marcus", "Publius", "Quintus", "Titus", "Gnaeus", "Aulus", "Sextus", "Decimus"
};
static const char *NOMINA[] = {
    "Sulpicius Galba", "Calpurnius Piso", "Licinius Crassus", "Aemilius Lepidus", "Fabius Maximus",
    "Caecilius Metellus", "Junius Silanus", "Sempronius Gracchus", "Valerius Flaccus", "Porcius Cato",
    "Domitius Ahenobarbus", "Cassius Longinus"
};

/** "a greedy", "an ambitious" */
static const char *article(const char *word)
{
    return strchr("aeiou", word[0]) ? "an" : "a";
}

static int now_month(void)
{
    return game_time_total_months();
}

static int bound(int v, int lo, int hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

static const char *resource_name(int resource)
{
    if (resource < RESOURCE_MIN || resource >= RESOURCE_MAX) {
        return "goods";
    }
    const resource_data *info = resource_get_data(resource);
    return info && info->xml_attr_name ? info->xml_attr_name : "goods";
}

// ---- Save ----

static void reset(void)
{
    memset(&data, 0, sizeof(data));
    data.start_month = NEVER; // set at the first month end: a new game's clock starts after reset
    data.last_grant_month = NEVER;
    data.digest_month = now_month();
    for (int i = 0; i < FORK_HOLDINGS_MAX; i++) {
        pending[i].city_id = -1;
    }
}

#define STATE_INTS 12
#define HOLDING_INTS (2 + STATE_INTS + 10)
#define HOLDING_BYTES (HOLDING_INTS * 4 + FORK_HOLDING_CITY_NAME_LENGTH + FORK_GOVERNOR_NAME_LENGTH)

static size_t size(void)
{
    return 4 * 4 + 4 + FORK_HOLDINGS_MAX * HOLDING_BYTES;
}

static void save(buffer *buf)
{
    buffer_write_i32(buf, data.start_month);
    buffer_write_i32(buf, data.last_grant_month);
    buffer_write_i32(buf, data.digest_month);
    buffer_write_i32(buf, data.next_name);
    buffer_write_i32(buf, FORK_HOLDINGS_MAX);
    for (int i = 0; i < FORK_HOLDINGS_MAX; i++) {
        const fork_holding *h = &data.holdings[i];
        const fork_holding_state *s = &h->s;
        buffer_write_i32(buf, h->active);
        buffer_write_i32(buf, h->city_id);
        int state[STATE_INTS] = { s->focus_good, s->tax, s->trait, s->loyalty, s->months_disloyal,
            s->months_to_shipment, s->skim_next, s->invest_next, s->crack_down_months, s->help_asked,
            s->months_since_help, s->months_since_deed };
        for (int k = 0; k < STATE_INTS; k++) {
            buffer_write_i32(buf, state[k]);
        }
        int rest[10] = { h->governor_since, h->granted_month, h->last_deed, h->last_deed_month,
            h->skimmed_unfound, h->finding, h->finding_month, h->help_month, h->last_arrival_month,
            h->last_arrival };
        for (int k = 0; k < 10; k++) {
            buffer_write_i32(buf, rest[k]);
        }
        buffer_write_raw(buf, h->city_name, FORK_HOLDING_CITY_NAME_LENGTH);
        buffer_write_raw(buf, h->governor, FORK_GOVERNOR_NAME_LENGTH);
    }
}

static void load(buffer *buf, int version)
{
    (void) version;
    reset();
    data.start_month = buffer_read_i32(buf);
    data.last_grant_month = buffer_read_i32(buf);
    data.digest_month = buffer_read_i32(buf);
    data.next_name = buffer_read_i32(buf);
    int count = bound(buffer_read_i32(buf), 0, FORK_HOLDINGS_MAX);
    for (int i = 0; i < count && !buf->overflow; i++) {
        fork_holding h;
        memset(&h, 0, sizeof(h));
        fork_holding_state *s = &h.s;
        h.active = buffer_read_i32(buf);
        h.city_id = buffer_read_i32(buf);
        int state[STATE_INTS], rest[10];
        for (int k = 0; k < STATE_INTS; k++) {
            state[k] = buffer_read_i32(buf);
        }
        for (int k = 0; k < 10; k++) {
            rest[k] = buffer_read_i32(buf);
        }
        buffer_read_raw(buf, h.city_name, FORK_HOLDING_CITY_NAME_LENGTH);
        buffer_read_raw(buf, h.governor, FORK_GOVERNOR_NAME_LENGTH);
        h.city_name[FORK_HOLDING_CITY_NAME_LENGTH - 1] = 0;
        h.governor[FORK_GOVERNOR_NAME_LENGTH - 1] = 0;
        s->focus_good = state[0] >= RESOURCE_MIN && state[0] < RESOURCE_MAX ? state[0] : 0;
        s->tax = bound(state[1], 0, 2);
        s->trait = bound(state[2], 0, FORK_GOV_TRAITS - 1);
        s->loyalty = bound(state[3], 0, 100);
        s->months_disloyal = state[4];
        s->months_to_shipment = bound(state[5], 1, FORK_HOLDING_SHIP_MONTHS);
        s->skim_next = state[6];
        s->invest_next = state[7];
        s->crack_down_months = state[8];
        s->help_asked = state[9];
        s->months_since_help = state[10];
        s->months_since_deed = state[11];
        h.governor_since = rest[0];
        h.granted_month = rest[1];
        h.last_deed = rest[2];
        h.last_deed_month = rest[3];
        h.skimmed_unfound = rest[4];
        h.finding = rest[5];
        h.finding_month = rest[6];
        h.help_month = rest[7];
        h.last_arrival_month = rest[8];
        h.last_arrival = rest[9];
        if (buf->overflow) {
            break;
        }
        if (h.active && h.city_id >= 0 && h.city_id < empire_city_get_array_size()) {
            data.holdings[i] = h;
        }
    }
}

void fork_holdings_register(void)
{
    static const fork_save_section section = { { 'H', 'O', 'L', 'D' }, SAVE_VERSION, size, save, load, reset };
    reset();
    fork_save_ext_register(&section);
}

// ---- Queries ----

int fork_holdings_count(void)
{
    int n = 0;
    for (int i = 0; i < FORK_HOLDINGS_MAX; i++) {
        n += data.holdings[i].active;
    }
    return n;
}

static fork_holding *nth(int index)
{
    for (int i = 0; i < FORK_HOLDINGS_MAX; i++) {
        if (data.holdings[i].active && index-- == 0) {
            return &data.holdings[i];
        }
    }
    return 0;
}

const fork_holding *fork_holdings_get(int i)
{
    return nth(i);
}

int fork_holdings_index_of_city(int city_id)
{
    int n = 0;
    for (int i = 0; i < FORK_HOLDINGS_MAX; i++) {
        if (data.holdings[i].active) {
            if (data.holdings[i].city_id == city_id) {
                return n;
            }
            n++;
        }
    }
    return -1;
}

void fork_holdings_city_name(const fork_holding *h, char *out, int size_out)
{
    // Game encoding to ASCII for prompts and logs; letters outside ASCII become '?'
    int n = 0;
    for (int i = 0; i < FORK_HOLDING_CITY_NAME_LENGTH && h->city_name[i] && n < size_out - 1; i++) {
        uint8_t c = h->city_name[i];
        out[n++] = c >= 32 && c < 127 ? (char) c : '?';
    }
    out[n] = 0;
    if (!n) {
        snprintf(out, size_out, "the holding");
    }
}

/** What arrives, for prompts and messages: "wine" or "denarii from its trade" */
static const char *sends_what(const fork_holding *h)
{
    return h->s.focus_good ? fork_holdings_focus_name(h) : "denarii from its trade";
}

const char *fork_holdings_focus_name(const fork_holding *h)
{
    return h->s.focus_good ? resource_name(h->s.focus_good) : "trade (denarii)";
}

/** Rome itself is never anyone's holding: by its capital icon, or by name in maps without one */
static int is_rome(const empire_city *city)
{
    const empire_object *obj = empire_object_get(city->empire_object_id);
    if (obj && obj->empire_city_icon == EMPIRE_CITY_ICON_ROMAN_CAPITAL) {
        return 1;
    }
    const uint8_t *name = empire_city_get_name(city);
    return name && (strcmp((const char *) name, "Roma") == 0 || strcmp((const char *) name, "Rome") == 0);
}

static int city_valid(int city_id)
{
    const empire_city *city = empire_city_get(city_id);
    if (!city || !city->in_use || is_rome(city)) {
        return 0;
    }
    return city->type == EMPIRE_CITY_TRADE || city->type == EMPIRE_CITY_DISTANT_ROMAN ||
        city->type == EMPIRE_CITY_VULNERABLE_ROMAN;
}

static int sells(int city_id, int resource)
{
    const empire_city *city = empire_city_get(city_id);
    return city && city->type == EMPIRE_CITY_TRADE && empire_city_sells_resource(city_id, resource);
}

int fork_holdings_next_focus(const fork_holding *h)
{
    // Goods in resource order after the current one, then trade, then the first good again
    for (int r = h->s.focus_good ? h->s.focus_good + 1 : RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        if (sells(h->city_id, r)) {
            return r;
        }
    }
    if (h->s.focus_good) {
        return 0;
    }
    for (int r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        if (sells(h->city_id, r)) {
            return r;
        }
    }
    return 0;
}

// ---- Messages ----

static void post_message(const char *title, const char *text)
{
    custom_message_t *message = custom_messages_create_blank();
    if (!message) {
        log_error("Holdings: unable to create a message", title, 0);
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

static void log_holding(const char *event, const fork_holding *h, const char *key, const char *value, int amount)
{
    char name[FORK_HOLDING_CITY_NAME_LENGTH];
    fork_holdings_city_name(h, name, sizeof(name));
    fork_playlog_line line;
    fork_playlog_begin(&line, event);
    fork_playlog_line_str(&line, "holding", name);
    fork_playlog_line_str(&line, "governor", h->governor);
    fork_playlog_line_int(&line, "loyalty", h->s.loyalty);
    if (key) {
        fork_playlog_line_str(&line, key, value);
    }
    if (amount) {
        fork_playlog_line_int(&line, "amount", amount);
    }
    fork_playlog_write(&line);
}

// ---- Grants ----

static void new_governor(fork_holding *h)
{
    int n = data.next_name++;
    snprintf(h->governor, sizeof(h->governor), "%s %s",
        PRAENOMINA[(n * 7 + 3) % (int) (sizeof(PRAENOMINA) / sizeof(PRAENOMINA[0]))],
        NOMINA[(n * 5 + 1) % (int) (sizeof(NOMINA) / sizeof(NOMINA[0]))]);
    h->s.trait = (n * 3 + 1) % FORK_GOV_TRAITS; // greedy first: the procurator has something to find
    h->governor_since = now_month();
    h->last_deed = FORK_GOV_DEED_NOTHING;
    h->last_deed_month = NEVER;
    h->skimmed_unfound = 0;
    h->finding = 0;
    h->s.skim_next = 0;
    h->s.help_asked = 0;
}

/** A good the city sells that the capital cannot make, else any it sells, else trade */
static int best_focus(int city_id)
{
    int any = 0;
    for (int r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        if (sells(city_id, r)) {
            if (!empire_can_produce_resource_locally(r)) {
                return r;
            }
            if (!any) {
                any = r;
            }
        }
    }
    return any;
}

static int candidate_score(int city_id)
{
    if (!city_valid(city_id) || fork_holdings_index_of_city(city_id) >= 0) {
        return 0;
    }
    int focus = best_focus(city_id);
    if (focus && !empire_can_produce_resource_locally(focus)) {
        return 3; // brings something the capital lacks
    }
    return focus ? 2 : 1;
}

static int best_candidate(int *count)
{
    int best = -1, best_score = 0;
    *count = 0;
    for (int id = 0; id < empire_city_get_array_size(); id++) {
        int score = candidate_score(id);
        if (score > 0) {
            (*count)++;
            if (score > best_score) {
                best_score = score;
                best = id;
            }
        }
    }
    return best;
}

static const char *grant(int city_id)
{
    fork_holding *h = 0;
    for (int i = 0; i < FORK_HOLDINGS_MAX; i++) {
        if (!data.holdings[i].active) {
            h = &data.holdings[i];
            break;
        }
    }
    if (!h) {
        return "no room for another holding";
    }
    const empire_city *city = empire_city_get(city_id);
    if (!city || !city_valid(city_id)) {
        return "no city on the map can be granted";
    }
    memset(h, 0, sizeof(*h));
    h->active = 1;
    h->city_id = city_id;
    const uint8_t *name = empire_city_get_name(city);
    if (name) {
        string_copy(name, h->city_name, FORK_HOLDING_CITY_NAME_LENGTH);
    }
    fork_holding_rules_init(&h->s, best_focus(city_id), 0);
    new_governor(h);
    h->granted_month = now_month();
    data.last_grant_month = now_month();

    char city_name[FORK_HOLDING_CITY_NAME_LENGTH], fact[96], occasion[400];
    fork_holdings_city_name(h, city_name, sizeof(city_name));
    snprintf(fact, sizeof(fact), "%s is granted to you", city_name);
    snprintf(occasion, sizeof(occasion),
        "You have granted this governor the town of %s to hold for Rome. %s, %s %s man, governs it for the governor. "
        "It will send %s home every three months while it stays loyal. Write to the governor about this grant; "
        "ask nothing beyond what is stated here.",
        city_name, h->governor, article(fork_governor_trait_name(h->s.trait)), fork_governor_trait_name(h->s.trait),
        sends_what(h));
    if (!fork_emperor_write_about(fact, occasion)) {
        char text[400];
        snprintf(text, sizeof(text), "Caesar grants you the town of %s. %s governs it for you. It will send %s "
            "home every three months while it stays loyal. Manage it from the Holdings button.",
            city_name, h->governor, sends_what(h));
        post_message("A holding granted", text);
    }
    log_holding("holding_granted", h, "focus", fork_holdings_focus_name(h), 0);
    return 0;
}

// ---- Arrivals ----

/** Puts loads into granaries (food) or warehouses; sells what does not fit. Returns loads stored. */
static int deliver(int resource, int loads, int *sold_for)
{
    int left = loads;
    if (resource_is_food(resource)) {
        left = building_granaries_add_resource(resource, left, 1);
    }
    left = building_warehouses_add_resource(resource, left, 1);
    *sold_for = 0;
    if (left > 0) {
        *sold_for = left * trade_price_sell(resource, 0) / 2; // a hurried sale at the dock
        city_finance_process_donation(*sold_for);
    }
    return loads - left;
}

static void arrival(fork_holding *h, const fork_holding_month *m, char *digest, int size_digest)
{
    char name[FORK_HOLDING_CITY_NAME_LENGTH];
    fork_holdings_city_name(h, name, sizeof(name));
    int n = (int) strlen(digest);
    if (m->ship_loads > 0) {
        int sold_for;
        int stored = deliver(h->s.focus_good, m->ship_loads, &sold_for);
        h->last_arrival = m->ship_loads;
        h->last_arrival_month = now_month();
        if (sold_for > 0) {
            snprintf(digest + n, size_digest - n, "%s: %d loads of %s arrived; %d stored, the rest sold for %d "
                "denarii as your stores were full. ", name, m->ship_loads, resource_name(h->s.focus_good),
                stored, sold_for);
        } else {
            snprintf(digest + n, size_digest - n, "%s: %d loads of %s arrived. ", name, m->ship_loads,
                resource_name(h->s.focus_good));
        }
        log_holding("holding_shipment", h, "good", resource_name(h->s.focus_good), m->ship_loads);
    } else if (m->pay_denarii > 0) {
        city_finance_process_donation(m->pay_denarii);
        h->last_arrival = m->pay_denarii;
        h->last_arrival_month = now_month();
        snprintf(digest + n, size_digest - n, "%s: %d denarii arrived from trade. ", name, m->pay_denarii);
        log_holding("holding_payment", h, 0, 0, m->pay_denarii);
    } else if (h->s.months_to_shipment == FORK_HOLDING_SHIP_MONTHS) {
        snprintf(digest + n, size_digest - n, "%s sent nothing this quarter: its people are too disloyal. ", name);
    }
    if (m->skimmed > 0) {
        h->skimmed_unfound += m->skimmed;
        log_holding("governor_skimmed", h, 0, 0, m->skimmed);
    }
}

// ---- Governors ----

static void deed_text(const fork_holding *h, fork_governor_deed deed, char *out, int size_out)
{
    switch (deed) {
        case FORK_GOV_DEED_INVEST:
            snprintf(out, size_out, "Invest this quarter's surplus in the town: a smaller next %s, "
                "the people grateful.", h->s.focus_good ? "shipment" : "payment");
            break;
        case FORK_GOV_DEED_SKIM:
            snprintf(out, size_out, "Quietly keep a share of the next %s for yourself.",
                h->s.focus_good ? "shipment" : "payment");
            break;
        case FORK_GOV_DEED_CRACK_DOWN:
            snprintf(out, size_out, "Put down the unrest by force: order returns, but work slows for "
                "three months.");
            break;
        case FORK_GOV_DEED_FEAST:
            snprintf(out, size_out, "Feed the town at your own cost to win back some goodwill.");
            break;
        case FORK_GOV_DEED_ASK_HELP:
            snprintf(out, size_out, "Write to the governor in the capital asking for %d denarii for the town.",
                FORK_HOLDING_HELP_COST);
            break;
        default:
            snprintf(out, size_out, "Govern as usual this month.");
            break;
    }
}

static void apply_deed(fork_holding *h, fork_governor_deed deed, char *digest, int size_digest)
{
    if (!fork_holding_rules_deed_legal(deed, &h->s) || deed == FORK_GOV_DEED_NOTHING) {
        return;
    }
    fork_holding_rules_apply_deed(deed, &h->s);
    h->last_deed = deed;
    h->last_deed_month = now_month();
    log_holding("governor_deed", h, "deed", fork_governor_deed_name(deed), 0);
    if (deed == FORK_GOV_DEED_ASK_HELP) {
        h->help_month = now_month();
    }
    if (!digest) {
        return;
    }
    // Skimming is secret: only the procurator finds it
    char name[FORK_HOLDING_CITY_NAME_LENGTH];
    fork_holdings_city_name(h, name, sizeof(name));
    int n = (int) strlen(digest);
    switch (deed) {
        case FORK_GOV_DEED_INVEST:
            snprintf(digest + n, size_digest - n, "%s invested in %s: the next arrival is smaller, the people "
                "are pleased. ", h->governor, name);
            break;
        case FORK_GOV_DEED_CRACK_DOWN:
            snprintf(digest + n, size_digest - n, "%s put down unrest in %s by force; work there slows for three "
                "months. ", h->governor, name);
            break;
        case FORK_GOV_DEED_FEAST:
            snprintf(digest + n, size_digest - n, "%s fed the people of %s at his own cost. ", h->governor, name);
            break;
        case FORK_GOV_DEED_ASK_HELP:
            snprintf(digest + n, size_digest - n, "%s asks you for %d denarii for %s, in the Holdings panel: "
                "giving costs %d denarii and wins the town's loyalty; refusing, or no answer in three months, "
                "costs it. ", h->governor, FORK_HOLDING_HELP_COST, name, FORK_HOLDING_HELP_COST);
            break;
        default:
            break;
    }
}

static fork_holding *holding_of_city(int city_id)
{
    int index = fork_holdings_index_of_city(city_id);
    return index >= 0 ? nth(index) : 0;
}

static void on_decision(const ai_request *req, const ai_response *resp)
{
    // The slot is the first thing in the state text: "Holding #<slot + 1>"
    int number = 0;
    if (!req->state || sscanf(req->state, "Holding #%d", &number) != 1 || number < 1 || number > FORK_HOLDINGS_MAX) {
        return;
    }
    pending_decision *p = &pending[number - 1];
    if (p->city_id < 0) {
        return;
    }
    fork_holding *h = holding_of_city(p->city_id);
    int city_id = p->city_id;
    // A late answer for a town lost and regranted, or a governor replaced: the menu is not his
    if (h && (req->num_options != p->num_deeds || !strstr(req->state, h->governor))) {
        return;
    }
    p->city_id = -1;
    const ai_role *role = fork_ai_role(ROLE);
    float min_confidence = role ? role->min_confidence : 0.5f;
    if (!h || h->city_id != city_id || !resp->ok || !ai_response_confident(resp, min_confidence)) {
        return; // the Jev decision rule: unsure means he does nothing this month
    }
    int choice = resp->choice;
    fork_governor_deed deed = choice >= 0 && choice < p->num_deeds ? p->deeds[choice] : FORK_GOV_DEED_NOTHING;
    char digest[400] = "";
    apply_deed(h, deed, digest, sizeof(digest));
    if (digest[0] && deed != FORK_GOV_DEED_NOTHING) {
        post_message("News from your holdings", digest);
    }
}

static void ask_governor(fork_holding *h, int slot, char *digest, int size_digest)
{
    pending_decision *p = &pending[slot];
    if (!fork_ai_role_enabled(ROLE)) {
        apply_deed(h, fork_holding_rules_default_deed(&h->s, now_month()), digest, size_digest);
        return;
    }
    if (p->city_id >= 0) {
        return; // last month's answer has not arrived
    }
    p->num_deeds = fork_holding_rules_menu(&h->s, p->deeds);
    if (p->num_deeds <= 1) {
        return;
    }
    char name[FORK_HOLDING_CITY_NAME_LENGTH], state[700], option[200], question[200];
    fork_holdings_city_name(h, name, sizeof(name));
    ai_request req;
    ai_request_init(&req, AI_REQUEST_DECIDE, ROLE);
    snprintf(state, sizeof(state),
        "Holding #%d: %s, %s %s man, governs the Roman town of %s for the governor of a provincial capital.\n"
        "The town sends %s home every three months. Loyalty %d of 100 (%s), taxes %s. %s%s%s",
        slot + 1, h->governor, article(fork_governor_trait_name(h->s.trait)), fork_governor_trait_name(h->s.trait), name, sends_what(h),
        h->s.loyalty, h->s.loyalty < 25 ? "near revolt" : h->s.loyalty < 50 ? "restless" : "loyal",
        fork_holding_tax_name(h->s.tax),
        h->skimmed_unfound ? "He has kept some of the town's goods for himself, unnoticed so far. " : "",
        h->finding ? "The Emperor's procurator has found his skimming. " : "",
        h->last_deed != FORK_GOV_DEED_NOTHING && now_month() - h->last_deed_month <= 2 ?
            "He acted recently and is unlikely to repeat himself." : "");
    ai_request_set_state(&req, state);
    snprintf(question, sizeof(question), "What does %s do this month? Choose what %s %s governor would really do.",
        h->governor, article(fork_governor_trait_name(h->s.trait)), fork_governor_trait_name(h->s.trait));
    ai_request_set_question(&req, question);
    for (int i = 0; i < p->num_deeds; i++) {
        deed_text(h, p->deeds[i], option, sizeof(option));
        ai_request_add_option(&req, option);
    }
    p->city_id = h->city_id;
    if (!fork_ai_submit(&req, on_decision)) {
        p->city_id = -1;
    }
    ai_request_free(&req);
}

// ---- The procurator ----

static void audit(fork_holding *h)
{
    if (!h->skimmed_unfound || h->finding) {
        return;
    }
    h->finding = h->skimmed_unfound;
    h->finding_month = now_month();
    h->skimmed_unfound = 0;
    char name[FORK_HOLDING_CITY_NAME_LENGTH], what[64], fact[96], occasion[500];
    fork_holdings_city_name(h, name, sizeof(name));
    if (h->s.focus_good) {
        snprintf(what, sizeof(what), "%d loads of %s", h->finding, resource_name(h->s.focus_good));
    } else {
        snprintf(what, sizeof(what), "%d denarii", h->finding);
    }
    snprintf(fact, sizeof(fact), "Your procurator's report on %s", name);
    snprintf(occasion, sizeof(occasion),
        "Your procurator audited the governor's holding of %s and found that its governor, %s, kept %s for "
        "himself. The governor must now choose: replace him, or pardon him and answer to you for it. Write to "
        "the governor about the report.", name, h->governor, what);
    if (!fork_emperor_write_about(fact, occasion)) {
        char text[400];
        snprintf(text, sizeof(text), "Caesar's procurator audited %s and found that %s kept %s for himself. "
            "Replace him for 300 denarii, or pardon him and lose some of Caesar's trust, in the Holdings panel. "
            "Silence for three months counts as a pardon.",
            name, h->governor, what);
        post_message("The procurator's report", text);
    }
    log_holding("procurator_finding", h, "what", what, h->finding);
}

static void audits(void)
{
    if (now_month() % 3) {
        return; // quarterly
    }
    int suspicious = fork_emperor_trust() < AUDIT_TRUST;
    for (int i = 0; i < FORK_HOLDINGS_MAX; i++) {
        fork_holding *h = &data.holdings[i];
        // He always audits when he distrusts the governor; otherwise once a skim has happened twice over
        if (h->active && (suspicious || h->skimmed_unfound >= 2 || (!h->s.focus_good && h->skimmed_unfound))) {
            audit(h);
        }
    }
}

// ---- Player actions ----

static fork_holding *holding_for(int i, const char **why)
{
    fork_holding *h = nth(i);
    *why = h ? 0 : "no such holding";
    return h;
}

const char *fork_holdings_cycle_focus(int i)
{
    const char *why;
    fork_holding *h = holding_for(i, &why);
    if (!h) {
        return why;
    }
    int next = fork_holdings_next_focus(h);
    if (next == h->s.focus_good) {
        return "this town sells nothing else: trade is its only focus";
    }
    h->s.focus_good = next;
    log_holding("holding_focus", h, "focus", fork_holdings_focus_name(h), 0);
    return 0;
}

const char *fork_holdings_cycle_tax(int i)
{
    const char *why;
    fork_holding *h = holding_for(i, &why);
    if (!h) {
        return why;
    }
    h->s.tax = (h->s.tax + 1) % 3;
    log_holding("holding_tax", h, "tax", fork_holding_tax_name(h->s.tax), 0);
    return 0;
}

const char *fork_holdings_replace_governor(int i)
{
    const char *why;
    fork_holding *h = holding_for(i, &why);
    if (!h) {
        return why;
    }
    if (city_finance_treasury() < FORK_HOLDING_REPLACE_COST) {
        return "a new governor costs 300 denarii from the treasury";
    }
    city_finance_process_sundry(FORK_HOLDING_REPLACE_COST);
    char old[FORK_GOVERNOR_NAME_LENGTH];
    snprintf(old, sizeof(old), "%s", h->governor);
    int had_finding = h->finding;
    log_holding("governor_replaced", h, "old", old, had_finding);
    new_governor(h);
    pending[h - data.holdings].city_id = -1; // the old man's answer, if it comes, is not his successor's
    h->s.loyalty = bound(h->s.loyalty - 5, 0, 100); // a new man unsettles the town
    if (had_finding) {
        fork_emperor_adjust_trust(2, "The governor replaced a holding's governor caught skimming.");
    }
    return 0;
}

const char *fork_holdings_pardon(int i)
{
    const char *why;
    fork_holding *h = holding_for(i, &why);
    if (!h) {
        return why;
    }
    if (!h->finding) {
        return "there is nothing to pardon";
    }
    log_holding("governor_pardoned", h, 0, 0, h->finding);
    h->finding = 0;
    fork_emperor_adjust_trust(-3, "The governor pardoned a holding's governor caught skimming.");
    return 0;
}

const char *fork_holdings_give_help(int i)
{
    const char *why;
    fork_holding *h = holding_for(i, &why);
    if (!h) {
        return why;
    }
    if (!h->s.help_asked) {
        return "he has not asked for anything";
    }
    if (city_finance_treasury() < FORK_HOLDING_HELP_COST) {
        return "the treasury cannot spare 150 denarii";
    }
    city_finance_process_sundry(FORK_HOLDING_HELP_COST);
    h->s.help_asked = 0;
    h->s.loyalty = bound(h->s.loyalty + 5, 0, 100);
    log_holding("help_given", h, 0, 0, FORK_HOLDING_HELP_COST);
    return 0;
}

const char *fork_holdings_refuse_help(int i)
{
    const char *why;
    fork_holding *h = holding_for(i, &why);
    if (!h) {
        return why;
    }
    if (!h->s.help_asked) {
        return "he has not asked for anything";
    }
    fork_holding_rules_refuse_help(&h->s);
    log_holding("help_refused", h, 0, 0, 0);
    return 0;
}

// ---- The month ----

static void lose(fork_holding *h, const char *why, int blame, char *digest, int size_digest)
{
    char name[FORK_HOLDING_CITY_NAME_LENGTH];
    fork_holdings_city_name(h, name, sizeof(name));
    int n = (int) strlen(digest);
    snprintf(digest + n, size_digest - n, "%s is lost: %s. ", name, why);
    log_holding("holding_lost", h, "why", why, 0);
    if (blame) {
        char text[160];
        snprintf(text, sizeof(text), "The governor lost the holding of %s: %s.", name, why);
        fork_emperor_adjust_trust(-5, text);
    }
    int slot = (int) (h - data.holdings);
    pending[slot].city_id = -1;
    memset(h, 0, sizeof(*h));
}

static void expire_choices(fork_holding *h)
{
    int slot = (int) (h - data.holdings);
    if (h->s.help_asked && now_month() - h->help_month >= CHOICE_MONTHS) {
        fork_holdings_refuse_help(fork_holdings_index_of_city(h->city_id)); // no answer is a refusal
    }
    if (h->finding && now_month() - h->finding_month >= CHOICE_MONTHS) {
        fork_holdings_pardon(fork_holdings_index_of_city(h->city_id)); // silence is a pardon, at its cost in trust
    }
    (void) slot;
}

void fork_holdings_month_end(void)
{
    if (!fork_feature_holdings()) {
        return;
    }
    if (data.start_month == NEVER) {
        data.start_month = now_month() - 1;
    }
    char digest[FORK_VOICE_TEXT_LENGTH] = "";
    for (int i = 0; i < FORK_HOLDINGS_MAX; i++) {
        fork_holding *h = &data.holdings[i];
        if (!h->active) {
            continue;
        }
        if (!city_valid(h->city_id)) {
            lose(h, "Rome no longer holds the town", 0, digest, sizeof(digest));
            continue;
        }
        expire_choices(h);
        ask_governor(h, i, digest, sizeof(digest));
        fork_holding_month month;
        fork_holding_rules_month(&h->s, &month);
        arrival(h, &month, digest, sizeof(digest));
        if (month.lost) {
            lose(h, "its people rose against your governor", 1, digest, sizeof(digest));
        } else if (h->s.loyalty < FORK_HOLDING_LOST_LOYALTY) {
            char name[FORK_HOLDING_CITY_NAME_LENGTH];
            fork_holdings_city_name(h, name, sizeof(name));
            int n = (int) strlen(digest);
            snprintf(digest + n, sizeof(digest) - n, "%s is close to revolt: it will be lost in %d months "
                "unless loyalty rises. ", name, FORK_HOLDING_LOST_MONTHS - h->s.months_disloyal);
        }
    }
    audits();
    int candidates;
    int city = best_candidate(&candidates);
    if (fork_holding_rules_grant_legal(fork_holdings_count(), now_month() - data.start_month,
        now_month() - data.last_grant_month, fork_emperor_trust(), candidates)) {
        grant(city);
    }
    if (digest[0]) {
        post_message("News from your holdings", digest);
    }
    data.digest_month = now_month();
}

// ---- Debug ----

const char *fork_holdings_debug_grant(void)
{
    int candidates;
    int city = best_candidate(&candidates);
    if (city < 0) {
        return "no city on the map can be granted";
    }
    if (fork_holdings_count() >= FORK_HOLDINGS_MAX) {
        return "no room for another holding";
    }
    return grant(city);
}

int fork_holdings_debug_loyalty(int i, int loyalty)
{
    fork_holding *h = nth(i);
    if (!h) {
        return 0;
    }
    h->s.loyalty = bound(loyalty, 0, 100);
    return 1;
}

const char *fork_holdings_debug_deed(int i, const char *name)
{
    fork_holding *h = nth(i);
    if (!h) {
        return "no such holding";
    }
    for (int d = 0; d < FORK_GOV_DEED_NUM; d++) {
        if (strcmp(name, fork_governor_deed_name((fork_governor_deed) d)) == 0) {
            if (!fork_holding_rules_deed_legal((fork_governor_deed) d, &h->s)) {
                return "the legal menu does not offer that deed now (trait, loyalty or pace)";
            }
            apply_deed(h, (fork_governor_deed) d, 0, 0);
            return 0;
        }
    }
    return "no such deed: invest, skim, crack_down, feast, ask_help";
}

void fork_holdings_debug_audit(void)
{
    for (int i = 0; i < FORK_HOLDINGS_MAX; i++) {
        if (data.holdings[i].active) {
            audit(&data.holdings[i]);
        }
    }
}
