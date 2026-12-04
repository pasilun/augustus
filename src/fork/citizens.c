#include "fork/citizens.h"

#include "building/building.h"
#include "city/data_private.h"
#include "city/finance.h"
#include "city/festival.h"
#include "city/gods.h"
#include "city/labor.h"
#include "city/message.h"
#include "city/population.h"
#include "city/resource.h"
#include "city/sentiment.h"
#include "core/calc.h"
#include "core/log.h"
#include "empire/trade_prices.h"
#include "fork/ai.h"
#include "fork/citizens_rules.h"
#include "fork/citizen_finder_rules.h"
#include "fork/playlog.h"
#include "fork/save_ext.h"
#include "fork/text.h"
#include "fork/voice.h"
#include "game/resource.h"
#include "game/time.h"
#include "map/grid.h"
#include "scenario/custom_messages.h"
#include "scenario/message_media_text_blob.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ROLE "citizen"
#define SAVE_VERSION 1
#define NEVER (-1000)
#define PROMPT_LENGTH 1024

static const char *GODS[] = { "Ceres", "Neptune", "Mercury", "Mars", "Venus" };

static const char *PRAENOMINA[] = {
    "Gaius", "Lucius", "Marcus", "Publius", "Quintus", "Titus", "Aulus", "Gnaeus", "Decimus", "Sextus"
};
static const char *WOMEN[] = {
    "Julia", "Livia", "Cornelia", "Valeria", "Aurelia", "Claudia", "Flavia", "Octavia", "Tullia", "Domitia"
};
static const char *NOMINA[] = {
    "Calvus", "Rufus", "Varro", "Crispus", "Naso", "Longinus", "Balbus", "Celer", "Galba", "Piso",
    "Cotta", "Dento", "Scaurus", "Silo"
};
#define COUNT(a) ((int) (sizeof(a) / sizeof(a[0])))

static struct {
    fork_citizen citizens[FORK_CITIZENS_MAX];
    int next_serial;
    int vacancy_until;
    int digest_month;               /**< Last month whose minor deeds went into a digest */
    int num_deeds;
    fork_citizen_deed_entry deeds[FORK_CITIZEN_DEEDS];
    fork_citizens_stats stats;      /**< Not saved: for the self-test */
    int quiet;                  /**< Debug, not saved: no AI decisions */
} data;

typedef struct {
    int serial;
    int num_deeds;
    fork_citizen_deed deeds[FORK_DEED_NUM];
} pending_decision;

static pending_decision pending[FORK_CITIZENS_MAX];

// ---- Save section ----

static void reset(void)
{
    memset(&data, 0, sizeof(data));
    memset(pending, 0, sizeof(pending));
    data.next_serial = 1;
    data.digest_month = NEVER;
}

static size_t size(void)
{
    return 4 * 4 + FORK_CITIZENS_MAX * FORK_CITIZEN_RECORD_SIZE + FORK_CITIZEN_DEEDS * FORK_CITIZEN_DEED_RECORD_SIZE;
}

static void save(buffer *buf)
{
    buffer_write_i32(buf, data.next_serial);
    buffer_write_i32(buf, data.vacancy_until);
    buffer_write_i32(buf, data.digest_month);
    buffer_write_i32(buf, data.num_deeds);
    for (int i = 0; i < FORK_CITIZENS_MAX; i++) {
        fork_citizen_write(buf, &data.citizens[i]);
    }
    for (int i = 0; i < FORK_CITIZEN_DEEDS; i++) {
        fork_citizen_deed_write(buf, &data.deeds[i]);
    }
}

static void load(buffer *buf, int version)
{
    (void) version;
    reset();
    data.next_serial = buffer_read_i32(buf);
    data.vacancy_until = buffer_read_i32(buf);
    data.digest_month = buffer_read_i32(buf);
    data.num_deeds = calc_bound(buffer_read_i32(buf), 0, FORK_CITIZEN_DEEDS);
    for (int i = 0; i < FORK_CITIZENS_MAX; i++) {
        fork_citizen *c = &data.citizens[i];
        if (!fork_citizen_read(buf, c) || c->god >= COUNT(GODS)) {
            c->active = 0;
        }
    }
    for (int i = 0; i < FORK_CITIZEN_DEEDS; i++) {
        fork_citizen_deed_read(buf, &data.deeds[i]);
    }
}

void fork_citizens_register(void)
{
    static const fork_save_section section = { { 'C', 'T', 'Z', 'N' }, SAVE_VERSION, size, save, load, reset };
    reset();
    fork_save_ext_register(&section);
}

// ---- Queries ----

int fork_citizens_count(void)
{
    int count = 0;
    for (int i = 0; i < FORK_CITIZENS_MAX; i++) {
        count += data.citizens[i].active != 0;
    }
    return count;
}

const fork_citizen *fork_citizens_get(int index)
{
    for (int i = 0; i < FORK_CITIZENS_MAX; i++) {
        if (data.citizens[i].active && index-- == 0) {
            return &data.citizens[i];
        }
    }
    return 0;
}

int fork_citizens_deed_count(void)
{
    return data.num_deeds;
}

const fork_citizen_deed_entry *fork_citizens_deed(int index)
{
    return index >= 0 && index < data.num_deeds ? &data.deeds[index] : 0;
}

void fork_citizens_recent_deeds_text(char *out, size_t size, int max_deeds)
{
    out[0] = 0;
    int n = 0;
    int first = data.num_deeds - max_deeds;
    for (int i = first < 0 ? 0 : first; i < data.num_deeds && n < (int) size - 1; i++) {
        n += snprintf(out + n, size - n, "%s%s", n ? " " : "", data.deeds[i].text);
    }
}

const fork_citizens_stats *fork_citizens_get_stats(void)
{
    return &data.stats;
}

// ---- Helpers ----

static int now_month(void)
{
    return game_time_total_months();
}

static const char *resource_name(int resource)
{
    if (resource < RESOURCE_MIN || resource >= RESOURCE_MAX) {
        return "goods";
    }
    const resource_data *info = resource_get_data(resource);
    return info && info->xml_attr_name ? info->xml_attr_name : "goods";
}

static unsigned int mix(unsigned int x)
{
    // Names come from a hash, never from the game's random generator, so walkers stay deterministic
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

static void add_deed(const fork_citizen *c, const char *what, int minor)
{
    if (data.num_deeds == FORK_CITIZEN_DEEDS) {
        memmove(&data.deeds[0], &data.deeds[1], sizeof(fork_citizen_deed_entry) * (FORK_CITIZEN_DEEDS - 1));
        data.num_deeds--;
    }
    fork_citizen_deed_entry *d = &data.deeds[data.num_deeds++];
    d->month = now_month();
    d->minor = minor;
    snprintf(d->text, sizeof(d->text), "%s %s.", c ? c->name : "", what);
    fork_text_clean(d->text);
}

static void log_citizen(const char *event, const fork_citizen *c, const char *key, const char *value)
{
    fork_playlog_line line;
    fork_playlog_begin(&line, event);
    fork_playlog_line_str(&line, "name", c->name);
    fork_playlog_line_str(&line, "kind", fork_citizen_kind_name(c->kind));
    fork_playlog_line_int(&line, "mood", c->mood);
    fork_playlog_line_str(&line, "mood_word", fork_finder_mood_word(c->mood));
    if (key) {
        fork_playlog_line_str(&line, key, value);
    }
    fork_playlog_write(&line);
}

static void post_message(const char *title, const char *text)
{
    custom_message_t *message = custom_messages_create_blank();
    if (!message) {
        log_error("Citizens: unable to create a message", title, 0);
        return;
    }
    char rich[FORK_VOICE_TEXT_LENGTH];
    snprintf(rich, sizeof(rich), "%s", text);
    fork_text_clean(rich);
    fork_voice_to_rich_text(rich, sizeof(rich));
    char clean_title[FORK_CITIZEN_NAME_LENGTH + 40];
    snprintf(clean_title, sizeof(clean_title), "%s", title);
    fork_text_clean(clean_title);
    message->title = message_media_text_blob_add_encoded(clean_title);
    message->display_text = message_media_text_blob_add_encoded(rich);
    // Not a pop-up: citizens should not interrupt play the way the Emperor does
    city_message_post(0, MESSAGE_CUSTOM_MESSAGE, message->id, 0);
}

static int building_valid(const fork_citizen *c)
{
    building *b = building_get(c->building_id);
    return b && b->state == BUILDING_STATE_IN_USE && (int) b->type == c->building_type;
}

static int temple_god(building_type type)
{
    return (type - BUILDING_SMALL_TEMPLE_CERES) % 5;
}

static int building_taken(int building_id)
{
    for (int i = 0; i < FORK_CITIZENS_MAX; i++) {
        if (data.citizens[i].active && data.citizens[i].building_id == building_id) {
            return 1;
        }
    }
    return 0;
}

static int kind_count(int kind)
{
    int count = 0;
    for (int i = 0; i < FORK_CITIZENS_MAX; i++) {
        count += data.citizens[i].active && data.citizens[i].kind == kind;
    }
    return count;
}

static int most_stocked(int food)
{
    int best = 0, best_amount = 0;
    for (int r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        if (resource_is_food(r) != food) {
            continue;
        }
        int amount = city_resource_get_total_amount(r, 0);
        if (amount > best_amount) {
            best = r;
            best_amount = amount;
        }
    }
    return best;
}

/** First free building of a kind, or 0. Fills the good or god it brings. */
static building *find_building(int kind, int *resource, int *god)
{
    *resource = 0;
    *god = 0;
    switch (kind) {
        case FORK_CITIZEN_MERCHANT: {
            static const building_type types[] = { BUILDING_MARKET, BUILDING_WAREHOUSE };
            for (int t = 0; t < 2; t++) {
                for (building *b = building_first_of_type(types[t]); b; b = b->next_of_type) {
                    if (b->state == BUILDING_STATE_IN_USE && !building_taken(b->id)) {
                        *resource = most_stocked(types[t] == BUILDING_MARKET);
                        return b;
                    }
                }
            }
            return 0;
        }
        case FORK_CITIZEN_PRIEST:
            // Large temples first: their priests carry more weight
            for (int type = BUILDING_LARGE_TEMPLE_VENUS; type >= BUILDING_SMALL_TEMPLE_CERES; type--) {
                for (building *b = building_first_of_type(type); b; b = b->next_of_type) {
                    if (b->state == BUILDING_STATE_IN_USE && !building_taken(b->id)) {
                        *god = temple_god(type);
                        return b;
                    }
                }
            }
            return 0;
        case FORK_CITIZEN_GUILD:
            for (int r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
                building_type type = resource_get_data(r)->industry;
                if (type == BUILDING_NONE) {
                    continue;
                }
                for (building *b = building_first_of_type(type); b; b = b->next_of_type) {
                    if (b->state == BUILDING_STATE_IN_USE && !building_taken(b->id)) {
                        *resource = r;
                        return b;
                    }
                }
            }
            return 0;
        case FORK_CITIZEN_PATRICIAN:
            for (building_type type = BUILDING_HOUSE_LUXURY_PALACE; type >= BUILDING_HOUSE_SMALL_VILLA; type--) {
                for (building *b = building_first_of_type(type); b; b = b->next_of_type) {
                    if (b->state == BUILDING_STATE_IN_USE && !building_taken(b->id)) {
                        return b;
                    }
                }
            }
            return 0;
        default:
            return 0;
    }
}

static int target_count(void)
{
    int target = FORK_CITIZENS_MIN_TARGET + city_population() / 3000;
    return target > FORK_CITIZENS_MAX ? FORK_CITIZENS_MAX : target;
}

static const char *article(const char *word)
{
    return word && strchr("aeiouAEIOU", word[0]) && word[0] ? "an" : "a";
}

void fork_citizens_describe(const fork_citizen *c, char *out, size_t size)
{
    const char *trait = fork_citizen_trait_name(c->trait);
    switch (c->kind) {
        case FORK_CITIZEN_MERCHANT:
            snprintf(out, size, "%s %s merchant who trades %s", article(trait), fork_citizen_trait_name(c->trait),
                c->resource ? resource_name(c->resource) : "whatever sells");
            break;
        case FORK_CITIZEN_PRIEST:
            snprintf(out, size, "%s %s %s of %s", article(trait), fork_citizen_trait_name(c->trait),
                c->female ? "priestess" : "priest", GODS[c->god]);
            break;
        case FORK_CITIZEN_GUILD:
            snprintf(out, size, "the %s head of the %s guild", fork_citizen_trait_name(c->trait),
                resource_name(c->resource));
            break;
        default:
            snprintf(out, size, "%s %s patrician of a rich villa", article(trait), fork_citizen_trait_name(c->trait));
            break;
    }
}

static void fill_vacancies(void)
{
    if (now_month() < data.vacancy_until) {
        return;
    }
    int target = target_count();
    // Spread the kinds: each new citizen is of the kind there are fewest of, if a building allows
    while (fork_citizens_count() < target) {
        int slot = -1;
        for (int i = 0; i < FORK_CITIZENS_MAX && slot < 0; i++) {
            if (!data.citizens[i].active) {
                slot = i;
            }
        }
        if (slot < 0) {
            return;
        }
        int best_kind = -1, resource = 0, god = 0;
        building *best = 0;
        for (int fewest = 0; fewest <= FORK_CITIZENS_MAX && !best; fewest++) {
            for (int kind = 0; kind < FORK_CITIZEN_NUM_KINDS && !best; kind++) {
                if (kind_count(kind) == fewest) {
                    best = find_building(kind, &resource, &god);
                    best_kind = kind;
                }
            }
        }
        if (!best) {
            return;
        }
        fork_citizen *c = &data.citizens[slot];
        memset(c, 0, sizeof(*c));
        c->serial = data.next_serial++;
        unsigned int h = mix((unsigned int) c->serial * 2654435761U ^ (unsigned int) best->id);
        c->active = 1;
        c->kind = best_kind;
        c->trait = (int) (h % FORK_TRAIT_NUM);
        c->female = best_kind == FORK_CITIZEN_PRIEST ? (god == 4 || god == 0) : ((h >> 8) % 4 == 0);
        snprintf(c->name, sizeof(c->name), "%s %s",
            c->female ? WOMEN[(h >> 12) % COUNT(WOMEN)] : PRAENOMINA[(h >> 12) % COUNT(PRAENOMINA)],
            NOMINA[(h >> 20) % COUNT(NOMINA)]);
        c->building_id = best->id;
        c->building_type = best->type;
        c->resource = resource;
        c->god = god;
        c->mood = 50;
        c->purse = 50;
        c->last_petition_month = NEVER;
        c->last_strike_month = NEVER;
        c->arrival_month = now_month();
        c->last_deed = FORK_DEED_NOTHING;
        c->last_deed_month = NEVER;
        char who[120], text[300];
        fork_citizens_describe(c, who, sizeof(who));
        snprintf(text, sizeof(text), "%s, %s, is now a voice to be reckoned with in the city.", c->name, who);
        post_message("A notable citizen", text);
        add_deed(c, "rose to note in the city", 0);
        log_citizen("citizen_arrived", c, "who", who);
    }
}

static void gather_facts(const fork_citizen *c, fork_citizen_facts *f)
{
    memset(f, 0, sizeof(*f));
    f->sentiment = city_sentiment();
    f->tax_percentage = city_finance_tax_percentage();
    f->unemployment_percentage = city_labor_unemployment_percentage();
    f->food_supply_months = city_resource_food_supply_months();
    f->has_food_production = city_resource_food_stored() > 0 || city_resource_food_supply_months() > 0;
    f->months_since_festival = city_festival_months_since_last();
    f->god_happiness = c && c->kind == FORK_CITIZEN_PRIEST ? city_god_happiness(c->god) : 100;
}

static void to_state(const fork_citizen *c, fork_citizen_state *s)
{
    memset(s, 0, sizeof(*s));
    s->kind = c->kind;
    s->trait = c->trait;
    s->has_good = c->resource >= RESOURCE_MIN && c->resource < RESOURCE_MAX &&
        (c->kind == FORK_CITIZEN_MERCHANT || c->kind == FORK_CITIZEN_GUILD);
    s->has_workplace = c->kind == FORK_CITIZEN_GUILD && building_valid(c);
    s->mood = c->mood;
    s->months_unhappy = c->months_unhappy;
    s->purse = c->purse;
    s->price_steps = c->price_steps;
    s->months_since_petition = now_month() - c->last_petition_month;
    s->months_since_strike = now_month() - c->last_strike_month;
    s->grievance = c->grievance;
}

void fork_citizens_explain(const fork_citizen *c, fork_finder_row *row)
{
    fork_citizen_facts facts;
    fork_citizen_state state;
    gather_facts(c, &facts);
    to_state(c, &state);
    int months_left = 0;
    if (c->petition_grievance) {
        months_left = FORK_CITIZEN_PETITION_WAIT_MONTHS - (now_month() - c->last_petition_month);
    }
    fork_finder_explain(&state, &facts, months_left,
        c->kind == FORK_CITIZEN_PRIEST && c->god >= 0 && c->god < 5 ? GODS[c->god] : "", row);
}

static void leave(fork_citizen *c, const char *why)
{
    char text[300];
    snprintf(text, sizeof(text), "%s has left the city%s.", c->name, why);
    post_message("A citizen leaves", text);
    add_deed(c, "left the city", 0);
    const char *reason = why;
    while (*reason == ',' || *reason == ' ') {
        reason++;
    }
    log_citizen("citizen_left", c, "why", reason);
    c->active = 0;
    data.vacancy_until = now_month() + FORK_CITIZEN_VACANCY_MONTHS;
}

// ---- Deeds ----

static void deed_option_text(const fork_citizen *c, fork_citizen_deed deed, char *out, size_t size)
{
    const char *good = resource_name(c->resource);
    switch (deed) {
        case FORK_DEED_HOARD: snprintf(out, size, "Hoard %s so its price rises.", good); break;
        case FORK_DEED_SELL: snprintf(out, size, "Sell off %s so its price falls.", good); break;
        case FORK_DEED_PETITION:
            snprintf(out, size, "Petition the governor for %s.", fork_citizen_grievance_wish(c->grievance));
            break;
        case FORK_DEED_PRAISE: snprintf(out, size, "Speak well of the governor in the neighbourhood."); break;
        case FORK_DEED_DECRY: snprintf(out, size, "Complain loudly in the neighbourhood that %s.",
            fork_citizen_grievance_text(c->grievance)); break;
        case FORK_DEED_STRIKE: snprintf(out, size, "Call the workshop out on strike."); break;
        case FORK_DEED_DONATE: snprintf(out, size, "Give %d denarii from their own purse to the city.",
            FORK_CITIZEN_DONATION); break;
        case FORK_DEED_LEAVE: snprintf(out, size, "Give up on the city and move away."); break;
        default: snprintf(out, size, "Go about their business; do nothing notable."); break;
    }
}

static void change_sentiment_near(const fork_citizen *c, int amount)
{
    building *home = building_get(c->building_id);
    if (!home || home->state != BUILDING_STATE_IN_USE) {
        return;
    }
    int x = map_grid_offset_to_x(home->grid_offset);
    int y = map_grid_offset_to_y(home->grid_offset);
    for (building_type type = BUILDING_HOUSE_SMALL_TENT; type <= BUILDING_HOUSE_LUXURY_PALACE; type++) {
        for (building *b = building_first_of_type(type); b; b = b->next_of_type) {
            if (b->state != BUILDING_STATE_IN_USE || !b->house_size) {
                continue;
            }
            int dx = abs(map_grid_offset_to_x(b->grid_offset) - x);
            int dy = abs(map_grid_offset_to_y(b->grid_offset) - y);
            if (dx <= FORK_CITIZEN_SENTIMENT_RADIUS && dy <= FORK_CITIZEN_SENTIMENT_RADIUS) {
                b->sentiment.house_happiness = calc_bound(b->sentiment.house_happiness + amount, 0, 100);
            }
        }
    }
    int magnitude = abs(amount);
    if (magnitude > data.stats.max_sentiment_change) {
        data.stats.max_sentiment_change = magnitude;
    }
}

static void apply_deed(fork_citizen *c, fork_citizen_deed deed)
{
    char what[FORK_CITIZEN_DEED_LENGTH], text[400];
    const char *good = resource_name(c->resource);
    int minor = 1;
    switch (deed) {
        case FORK_DEED_HOARD:
        case FORK_DEED_SELL: {
            int step = fork_citizen_rules_price_step(trade_price_base_buy(c->resource));
            if (!trade_price_change(c->resource, deed == FORK_DEED_HOARD ? step : -step)) {
                return;
            }
            c->price_steps += deed == FORK_DEED_HOARD ? 1 : -1;
            if (step > data.stats.max_price_step) {
                data.stats.max_price_step = step;
            }
            snprintf(what, sizeof(what), "%s %s; its price %s by %d", deed == FORK_DEED_HOARD ? "hoarded" : "sold off",
                good, deed == FORK_DEED_HOARD ? "rose" : "fell", step);
            break;
        }
        case FORK_DEED_PETITION:
            c->last_petition_month = now_month();
            c->petition_grievance = c->grievance;
            snprintf(what, sizeof(what), "petitioned the governor for %s", fork_citizen_grievance_wish(c->grievance));
            snprintf(text, sizeof(text), "%s writes: the people say %s. %s asks the governor for %s.",
                c->name, fork_citizen_grievance_text(c->grievance), c->female ? "She" : "He",
                fork_citizen_grievance_wish(c->grievance));
            post_message("A petition", text);
            minor = 0;
            break;
        case FORK_DEED_PRAISE:
            change_sentiment_near(c, FORK_CITIZEN_SENTIMENT);
            snprintf(what, sizeof(what), "spoke well of the governor in the neighbourhood");
            break;
        case FORK_DEED_DECRY:
            change_sentiment_near(c, -FORK_CITIZEN_SENTIMENT);
            snprintf(what, sizeof(what), "complained in the streets that %s", fork_citizen_grievance_text(c->grievance));
            break;
        case FORK_DEED_STRIKE: {
            building *b = building_get(c->building_id);
            if (!b || b->strike_duration_days > 0) {
                return;
            }
            // Counted like the game's own strikes (building/industry.c), or the tally drops below zero when
            // it ends and later strikes are undercounted. 16 days, like its 48, is a multiple of 4.
            city_data.building.num_striking_industries++;
            b->strike_duration_days = FORK_CITIZEN_STRIKE_DAYS;
            c->last_strike_month = now_month();
            if (FORK_CITIZEN_STRIKE_DAYS > data.stats.max_strike_days) {
                data.stats.max_strike_days = FORK_CITIZEN_STRIKE_DAYS;
            }
            snprintf(what, sizeof(what), "called the %s workshop out on strike", good);
            snprintf(text, sizeof(text), "%s has called the %s workers out on strike: %s.",
                c->name, good, fork_citizen_grievance_text(c->grievance));
            post_message("A strike", text);
            minor = 0;
            break;
        }
        case FORK_DEED_DONATE:
            c->purse -= FORK_CITIZEN_DONATION;
            city_finance_process_donation(FORK_CITIZEN_DONATION);
            if (FORK_CITIZEN_DONATION > data.stats.max_donation) {
                data.stats.max_donation = FORK_CITIZEN_DONATION;
            }
            snprintf(what, sizeof(what), "gave %d denarii to the city", FORK_CITIZEN_DONATION);
            snprintf(text, sizeof(text), "%s has given %d denarii from %s own purse to the city treasury.",
                c->name, FORK_CITIZEN_DONATION, c->female ? "her" : "his");
            post_message("A gift to the city", text);
            minor = 0;
            break;
        case FORK_DEED_LEAVE:
            leave(c, ", tired of waiting for things to change");
            data.stats.deeds_applied++;
            return;
        default:
            return;
    }
    c->last_deed = deed;
    c->last_deed_month = now_month();
    data.stats.deeds_applied++;
    add_deed(c, what, minor);
    log_citizen("citizen_deed", c, "deed", fork_citizen_deed_name(deed));
}

static fork_citizen *find_by_serial(int serial)
{
    for (int i = 0; i < FORK_CITIZENS_MAX; i++) {
        if (data.citizens[i].active && data.citizens[i].serial == serial) {
            return &data.citizens[i];
        }
    }
    return 0;
}

static void on_decision(const ai_request *req, const ai_response *resp)
{
    // The citizen's serial is the first thing in the state text; the menu is stored by slot
    int serial = 0;
    if (!req->state || sscanf(req->state, "Citizen #%d", &serial) != 1) {
        return;
    }
    pending_decision *p = 0;
    for (int i = 0; i < FORK_CITIZENS_MAX && !p; i++) {
        if (pending[i].serial == serial && serial) {
            p = &pending[i];
        }
    }
    if (!p) {
        return;
    }
    fork_citizen *c = find_by_serial(serial);
    // Jev decision rule: below the role's min_confidence (or no confidence) the citizen does nothing
    const ai_role *role = fork_ai_role(ROLE);
    float min_confidence = role ? role->min_confidence : FORK_CITIZEN_MIN_CONFIDENCE;
    if (!resp->ok) {
        p->serial = 0;
        return;
    }
    if (!ai_response_confident(resp, min_confidence)) {
        static int warned;
        if (resp->confidence < 0.0f && !warned) {
            // Only Jev (and the mock) report a confidence: with another provider every citizen stays idle
            log_info("Citizens: the answer has no confidence, so the citizen does nothing; "
                "use the jev provider for the citizen role", 0, 0);
            warned = 1;
        }
        data.stats.decisions_skipped++;
        p->serial = 0;
        return;
    }
    data.stats.decisions_acted++;
    int choice = resp->choice;
    fork_citizen_deed deed = choice >= 0 && choice < p->num_deeds ? p->deeds[choice] : FORK_DEED_NOTHING;
    p->serial = 0;
    if (!c || deed == FORK_DEED_NOTHING) {
        return;
    }
    // Check again: the city may have changed while Jev was deciding
    fork_citizen_facts facts;
    fork_citizen_state state;
    gather_facts(c, &facts);
    to_state(c, &state);
    if (fork_citizen_rules_deed_legal(deed, &state, &facts)) {
        apply_deed(c, deed);
    }
}

static void ask(fork_citizen *c, int slot, const fork_citizen_facts *facts)
{
    fork_citizen_state state;
    to_state(c, &state);
    pending_decision *p = &pending[slot];
    if (p->serial) {
        return; // last month's answer has not arrived yet
    }
    p->num_deeds = fork_citizen_rules_menu(&state, facts, p->deeds);
    if (p->num_deeds <= 1) {
        return; // only "nothing": no call needed
    }
    char who[160], prompt[PROMPT_LENGTH], option[200];
    fork_citizens_describe(c, who, sizeof(who));
    ai_request req;
    ai_request_init(&req, AI_REQUEST_DECIDE, ROLE);
    snprintf(prompt, sizeof(prompt),
        "Citizen #%d: %s, %s, in a Roman provincial city.\n"
        "Mood %d of 100 (%s). %s. Own purse %d denarii.\n"
        "City: happiness %d of 100, taxes %d%%, unemployment %d%%, food for %d months, "
        "%d months since the last festival.%s%s",
        c->serial, c->name, who, c->mood, c->mood < 30 ? "angry" : c->mood < 60 ? "uneasy" : "content",
        c->grievance ? fork_citizen_grievance_text(c->grievance) : "Nothing in particular troubles them",
        c->purse, facts->sentiment, facts->tax_percentage, facts->unemployment_percentage,
        facts->food_supply_months, facts->months_since_festival,
        c->petition_grievance ? " They petitioned the governor and are still waiting." : "",
        c->last_deed != FORK_DEED_NOTHING && now_month() - c->last_deed_month <= 2 ?
            " They acted recently and are unlikely to repeat themselves." : "");
    ai_request_set_state(&req, prompt);
    snprintf(prompt, sizeof(prompt), "What does %s do this month? Choose what this person would really do, "
        "given their character and mood.", c->name);
    ai_request_set_question(&req, prompt);
    for (int i = 0; i < p->num_deeds; i++) {
        deed_option_text(c, p->deeds[i], option, sizeof(option));
        ai_request_add_option(&req, option);
    }
    p->serial = c->serial;
    if (fork_ai_submit(&req, on_decision)) {
        data.stats.decisions_requested++;
    } else {
        p->serial = 0;
    }
    ai_request_free(&req);
}

static void post_digest(void)
{
    int month = now_month() - 1;
    if (data.digest_month >= month) {
        return;
    }
    char text[FORK_VOICE_TEXT_LENGTH] = "";
    int n = 0, any = 0;
    for (int i = 0; i < data.num_deeds; i++) {
        const fork_citizen_deed_entry *d = &data.deeds[i];
        if (d->minor && d->month > data.digest_month && d->month <= month && n < (int) sizeof(text) - 140) {
            n += snprintf(text + n, sizeof(text) - n, "%s%s", any ? " " : "", d->text);
            any = 1;
        }
    }
    data.digest_month = month;
    if (any) {
        post_message("Talk of the forum", text);
    }
}

void fork_citizens_month_end(void)
{
    if (!fork_ai_role_enabled(ROLE)) {
        return;
    }
    post_digest();
    for (int i = 0; i < FORK_CITIZENS_MAX; i++) {
        fork_citizen *c = &data.citizens[i];
        if (!c->active) {
            continue;
        }
        if (!building_valid(c)) {
            leave(c, " now that the building they lived and worked in is gone");
            continue;
        }
        fork_citizen_facts facts;
        gather_facts(c, &facts);
        c->grievance = fork_citizen_rules_grievance(c->kind, &facts);
        // A petition answered within the year: the governor listened
        if (c->petition_grievance && c->grievance != c->petition_grievance) {
            if (now_month() - c->last_petition_month <= FORK_CITIZEN_PETITION_WAIT_MONTHS) {
                char what[FORK_CITIZEN_DEED_LENGTH];
                snprintf(what, sizeof(what), "thanked the governor for %s",
                    fork_citizen_grievance_wish(c->petition_grievance));
                add_deed(c, what, 1);
                c->mood = calc_bound(c->mood + FORK_CITIZEN_GRANTED_MOOD, 0, 100);
                log_citizen("petition_granted", c, "wish", fork_citizen_grievance_wish(c->petition_grievance));
            }
            c->petition_grievance = 0;
        } else if (c->petition_grievance &&
            now_month() - c->last_petition_month > FORK_CITIZEN_PETITION_WAIT_MONTHS) {
            log_citizen("petition_expired", c, "wish", fork_citizen_grievance_wish(c->petition_grievance));
            c->petition_grievance = 0; // forgotten, but not forgiven: mood already reflects it
        }
        const char *word_before = fork_finder_mood_word(c->mood);
        c->mood = fork_citizen_rules_mood(c->mood, c->trait, &facts, c->grievance != FORK_GRIEVANCE_NONE);
        if (strcmp(word_before, fork_finder_mood_word(c->mood)) != 0) {
            fork_finder_row row;
            fork_citizens_explain(c, &row);
            log_citizen("citizen_mood", c, "grievance", row.grievance);
        }
        c->months_unhappy = c->mood < FORK_CITIZEN_LEAVE_MOOD ? c->months_unhappy + 1 : 0;
        c->purse += fork_citizen_rules_income(c->kind);
        if (c->resource && c->kind == FORK_CITIZEN_MERCHANT && building_valid(c)) {
            building *b = building_get(c->building_id);
            int food = b->type == BUILDING_MARKET;
            int current = most_stocked(food);
            if (current && c->price_steps == 0) {
                c->resource = current; // a trader follows the market while they hold no position
            }
        }
        if (!data.quiet) {
            ask(c, i, &facts);
        }
    }
    fill_vacancies();
}

// ---- Debug (fork/debug.c) ----

static fork_citizen *active_citizen(int index)
{
    for (int i = 0; i < FORK_CITIZENS_MAX; i++) {
        if (data.citizens[i].active && index-- == 0) {
            return &data.citizens[i];
        }
    }
    return 0;
}

int fork_citizens_debug_mood(int index, int mood, int months_unhappy)
{
    fork_citizen *c = active_citizen(index);
    if (!c) {
        return 0;
    }
    c->mood = calc_bound(mood, 0, 100);
    if (months_unhappy >= 0) {
        c->months_unhappy = months_unhappy;
    }
    return 1;
}

const char *fork_citizens_debug_deed(int index, const char *name)
{
    fork_citizen *c = active_citizen(index);
    if (!c) {
        return "no such citizen";
    }
    fork_citizen_deed deed = FORK_DEED_NUM;
    for (int d = FORK_DEED_HOARD; d < FORK_DEED_NUM; d++) {
        if (strcmp(name, fork_citizen_deed_name((fork_citizen_deed) d)) == 0) {
            deed = (fork_citizen_deed) d;
        }
    }
    if (deed == FORK_DEED_NUM) {
        return "no such deed: hoard, sell, petition, praise, decry, strike, donate or leave";
    }
    fork_citizen_facts facts;
    fork_citizen_state state;
    gather_facts(c, &facts);
    c->grievance = fork_citizen_rules_grievance(c->kind, &facts);
    to_state(c, &state);
    if (!fork_citizen_rules_deed_legal(deed, &state, &facts)) {
        return "the legal menu does not offer that deed now (mood, grievance, workplace or pace)";
    }
    int applied = data.stats.deeds_applied;
    apply_deed(c, deed);
    return data.stats.deeds_applied > applied ? 0 : "the game could not carry it out (workshop busy, price capped)";
}

void fork_citizens_debug_quiet(int quiet)
{
    data.quiet = quiet;
}

void fork_citizens_debug_list(void)
{
    for (int i = 0; i < fork_citizens_count(); i++) {
        const fork_citizen *c = fork_citizens_get(i);
        fork_finder_row row;
        fork_citizens_explain(c, &row);
        char text[300];
        snprintf(text, sizeof(text), "%d. %s: mood %d (%s), %d months unhappy; %s; %s", i + 1, c->name, c->mood,
            fork_finder_mood_word(c->mood), c->months_unhappy, row.grievance, row.risk[0] ? row.risk : "calm");
        log_info("Citizen", text, 0);
    }
}
