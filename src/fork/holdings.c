#include "fork/holdings.h"

#include "building/granary.h"
#include "building/properties.h"
#include "building/warehouse.h"
#include "city/finance.h"
#include "city/message.h"
#include "city/population.h"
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

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define SAVE_VERSION 2
#define ROLE_PLAN "governor_plan"
#define NEVER (-1000)
#define CHOICE_MONTHS 3             /**< A request or a finding waits this long for an answer */
#define AUDIT_TRUST 45              /**< Below this trust the procurator audits every skim */
#define AUDIT_AMOUNT 60             /**< Above this much skimmed he audits anyway */
#define SKIM_PERCENT 10             /**< A greedy governor's share of the tribute */
#define NUM_GOODS TOWN_GOODS

static const resource_type HOUSE_GOODS[NUM_GOODS] = { RESOURCE_POTTERY, RESOURCE_FURNITURE, RESOURCE_OIL, RESOURCE_WINE };
static const resource_type GOOD_RAW[NUM_GOODS] = { RESOURCE_CLAY, RESOURCE_TIMBER, RESOURCE_OLIVES, RESOURCE_VINES };

typedef struct {
    int city_id;                    /**< -1 if no plan is awaited */
    unsigned int sequence;          /**< In the request's state: an answer must carry the one awaited */
    char governor[FORK_GOVERNOR_NAME_LENGTH];
    town_menu menu;
} pending_plan;

static unsigned int next_sequence = 1;

static struct {
    fork_holding holdings[FORK_HOLDINGS_MAX];
    int start_month;
    int last_grant_month;
    int next_name;
} data;

static pending_plan pending[FORK_HOLDINGS_MAX];

static const char *PRAENOMINA[] = {
    "Gaius", "Lucius", "Marcus", "Publius", "Quintus", "Titus", "Gnaeus", "Aulus", "Sextus", "Decimus"
};
static const char *NOMINA[] = {
    "Sulpicius Galba", "Calpurnius Piso", "Licinius Crassus", "Aemilius Lepidus", "Fabius Maximus",
    "Caecilius Metellus", "Junius Silanus", "Sempronius Gracchus", "Valerius Flaccus", "Porcius Cato",
    "Domitius Ahenobarbus", "Cassius Longinus"
};

static int now_month(void)
{
    return game_time_total_months();
}

static int bound(int v, int lo, int hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

static const char *article(const char *word)
{
    return strchr("aeiou", word[0]) ? "an" : "a";
}

static const char *resource_name(int resource)
{
    static char name[32];
    const resource_data *info = resource >= RESOURCE_MIN && resource < RESOURCE_MAX ? resource_get_data(resource) : 0;
    snprintf(name, sizeof(name), "%s", info && info->xml_attr_name ? info->xml_attr_name : "goods");
    char *bar = strchr(name, '|'); // "timber|wood": the first name
    if (bar) {
        *bar = 0;
    }
    return name;
}

/** Adds a sentence to the month's digest */
static void addf(char *digest, int size, const char *format, ...)
{
    int used = (int) strlen(digest);
    if (used >= size - 2) {
        return;
    }
    va_list args;
    va_start(args, format);
    vsnprintf(digest + used, size - used, format, args);
    va_end(args);
    used = (int) strlen(digest);
    if (used < size - 1) {
        digest[used] = ' ';
        digest[used + 1] = 0;
    }
}

// ---- Save: HOLD v2, with v1 loaded as seeded towns ----

static void reset(void)
{
    memset(&data, 0, sizeof(data));
    data.start_month = NEVER; // set at the first month end: a new game's clock starts after reset
    data.last_grant_month = NEVER;
    for (int i = 0; i < FORK_HOLDINGS_MAX; i++) {
        pending[i].city_id = -1;
    }
}

#define TABLE_INTS ((int) (sizeof(town_tables) / sizeof(int)))
#define TOWN_INTS ((int) (sizeof(town_state) / sizeof(int)))
#define REST_INTS 16
#define HOLDING_V2_BYTES ((4 + 1 + TABLE_INTS + 1 + TOWN_INTS + 1 + REST_INTS) * 4 + FORK_HOLDING_CITY_NAME_LENGTH + \
    FORK_GOVERNOR_NAME_LENGTH + TOWN_WHY_LENGTH)

// town_tables and town_state hold only 32-bit fields, so they are saved field by field as ints
_Static_assert(sizeof(town_tables) % sizeof(int) == 0, "town_tables must be all ints");
_Static_assert(sizeof(town_state) % sizeof(int) == 0, "town_state must be all ints");
// HOLD v2's layout is these structs' field order: adding or moving a field is a new save version
_Static_assert(sizeof(town_tables) / sizeof(int) == 90, "town_tables changed: bump HOLD's version");
_Static_assert(sizeof(town_state) / sizeof(int) == 38, "town_state changed: bump HOLD's version");

static size_t size(void)
{
    return 4 * 4 + FORK_HOLDINGS_MAX * HOLDING_V2_BYTES;
}

static void write_ints(buffer *buf, const void *src, int count)
{
    const int *ints = (const int *) src;
    buffer_write_i32(buf, count);
    for (int i = 0; i < count; i++) {
        buffer_write_i32(buf, ints[i]);
    }
}

/** Reads a counted run of ints into dest: a longer run (a later version) is read past, a shorter one left zero */
static void read_ints(buffer *buf, void *dest, int capacity)
{
    int *ints = (int *) dest;
    int count = buffer_read_i32(buf);
    if (count < 0 || count > 4096) {
        buf->overflow = 1;
        return;
    }
    for (int i = 0; i < count && !buf->overflow; i++) {
        int value = buffer_read_i32(buf);
        if (i < capacity) {
            ints[i] = value;
        }
    }
}

static void save(buffer *buf)
{
    buffer_write_i32(buf, data.start_month);
    buffer_write_i32(buf, data.last_grant_month);
    buffer_write_i32(buf, data.next_name);
    buffer_write_i32(buf, FORK_HOLDINGS_MAX);
    for (int i = 0; i < FORK_HOLDINGS_MAX; i++) {
        const fork_holding *h = &data.holdings[i];
        buffer_write_i32(buf, h->active);
        buffer_write_i32(buf, h->city_id);
        buffer_write_i32(buf, h->resource);
        buffer_write_i32(buf, h->trait);
        write_ints(buf, &h->tables, TABLE_INTS);
        write_ints(buf, &h->town, TOWN_INTS);
        int rest[REST_INTS] = { h->governor_since, h->granted_month, h->plan_building, h->plan_month, h->plan_by_ai,
            h->request_building, h->request_cost, h->request_month, h->skimmed_unfound, h->finding, h->finding_month,
            h->last_arrival_month, h->last_loads, h->last_tribute, 0, 0 };
        write_ints(buf, rest, REST_INTS);
        buffer_write_raw(buf, h->city_name, FORK_HOLDING_CITY_NAME_LENGTH);
        buffer_write_raw(buf, h->governor, FORK_GOVERNOR_NAME_LENGTH);
        buffer_write_raw(buf, h->why, TOWN_WHY_LENGTH);
    }
}

static int city_valid(int city_id);
static void seed_town(fork_holding *h, int people);

/** v1 (4 December): loyalty, tax and a focus good become a town seeded around them */
static void load_v1(buffer *buf)
{
    data.start_month = buffer_read_i32(buf);
    data.last_grant_month = buffer_read_i32(buf);
    buffer_read_i32(buf); // digest month
    data.next_name = buffer_read_i32(buf);
    int count = bound(buffer_read_i32(buf), 0, FORK_HOLDINGS_MAX);
    for (int i = 0; i < count && !buf->overflow; i++) {
        fork_holding h;
        memset(&h, 0, sizeof(h));
        h.active = buffer_read_i32(buf);
        h.city_id = buffer_read_i32(buf);
        int state[12], rest[10];
        for (int k = 0; k < 12; k++) {
            state[k] = buffer_read_i32(buf);
        }
        for (int k = 0; k < 10; k++) {
            rest[k] = buffer_read_i32(buf);
        }
        buffer_read_raw(buf, h.city_name, FORK_HOLDING_CITY_NAME_LENGTH);
        buffer_read_raw(buf, h.governor, FORK_GOVERNOR_NAME_LENGTH);
        if (buf->overflow || !h.active || !city_valid(h.city_id)) {
            continue;
        }
        h.city_name[FORK_HOLDING_CITY_NAME_LENGTH - 1] = 0;
        h.governor[FORK_GOVERNOR_NAME_LENGTH - 1] = 0;
        h.trait = bound(state[2], 0, 3); // honest, greedy, ambitious, timid: the same order in both
        h.governor_since = rest[0];
        h.granted_month = rest[1];
        h.resource = state[0] >= RESOURCE_MIN && state[0] < RESOURCE_MAX ? state[0] : 0;
        seed_town(&h, 0);
        h.town.tribute = bound(state[1], 0, 2);   // low, normal, high tax: light, normal, heavy tribute
        h.town.loyalty = bound(state[3], 0, 100);
        data.holdings[i] = h;
        log_info("Holdings: a v1 holding becomes a town of", 0, town_population(&h.town));
    }
}

static void load(buffer *buf, int version)
{
    reset();
    if (version == 1) {
        load_v1(buf);
        return;
    }
    data.start_month = buffer_read_i32(buf);
    data.last_grant_month = buffer_read_i32(buf);
    data.next_name = buffer_read_i32(buf);
    int count = bound(buffer_read_i32(buf), 0, FORK_HOLDINGS_MAX);
    for (int i = 0; i < count && !buf->overflow; i++) {
        fork_holding h;
        memset(&h, 0, sizeof(h));
        h.active = buffer_read_i32(buf);
        h.city_id = buffer_read_i32(buf);
        h.resource = buffer_read_i32(buf);
        h.trait = bound(buffer_read_i32(buf), 0, TOWN_TRAITS - 1);
        read_ints(buf, &h.tables, TABLE_INTS);
        read_ints(buf, &h.town, TOWN_INTS);
        int rest[REST_INTS] = { 0 };
        read_ints(buf, rest, REST_INTS);
        buffer_read_raw(buf, h.city_name, FORK_HOLDING_CITY_NAME_LENGTH);
        buffer_read_raw(buf, h.governor, FORK_GOVERNOR_NAME_LENGTH);
        buffer_read_raw(buf, h.why, TOWN_WHY_LENGTH);
        if (buf->overflow) {
            break;
        }
        h.city_name[FORK_HOLDING_CITY_NAME_LENGTH - 1] = 0;
        h.governor[FORK_GOVERNOR_NAME_LENGTH - 1] = 0;
        h.why[TOWN_WHY_LENGTH - 1] = 0;
        h.governor_since = rest[0];
        h.granted_month = rest[1];
        h.plan_building = bound(rest[2], -1, TOWN_BUILDINGS - 1);
        h.plan_month = rest[3];
        h.plan_by_ai = rest[4];
        h.request_building = bound(rest[5], -1, TOWN_BUILDINGS - 1);
        h.request_cost = rest[6];
        h.request_month = rest[7];
        h.skimmed_unfound = rest[8];
        h.finding = rest[9];
        h.finding_month = rest[10];
        h.last_arrival_month = rest[11];
        h.last_loads = rest[12];
        h.last_tribute = rest[13];
        if (h.resource < RESOURCE_NONE || h.resource >= RESOURCE_MAX) {
            h.resource = 0;
        }
        // Numbers and indexes from the file are bounded before anything uses them
        town_tables_sanitize(&h.tables);
        h.town.project = bound(h.town.project, -1, TOWN_BUILDINGS - 1);
        h.town.export_good = bound(h.town.export_good, -1, TOWN_GOODS - 1);
        h.town.tribute = bound(h.town.tribute, 0, 2);
        h.town.shipping = bound(h.town.shipping, 0, 2);
        h.town.order = bound(h.town.order, 0, 2);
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

const char *fork_holdings_resource_name(const fork_holding *h)
{
    if (!h->resource) {
        return "nothing";
    }
    return h->town.export_good >= 0 ? town_good_name(h->town.export_good) : resource_name(h->resource);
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

// ---- Messages and the play log ----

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
    fork_playlog_line_int(&line, "people", town_population(&h->town));
    fork_playlog_line_int(&line, "mood", h->town.mood);
    fork_playlog_line_int(&line, "loyalty", h->town.loyalty);
    if (key) {
        fork_playlog_line_str(&line, key, value);
    }
    if (amount) {
        fork_playlog_line_int(&line, "amount", amount);
    }
    fork_playlog_write(&line);
}

// ---- Seeding: the game's numbers into the town's tables ----

static void tier_from_house(town_tier_needs *tier, house_level level)
{
    const model_house *m = model_get_house(level);
    if (!m) {
        return;
    }
    tier->water = m->water;
    tier->religion = m->religion;
    tier->entertainment = m->entertainment;
    tier->education = m->education || m->health || m->bathhouse ? (m->education > 1 ? 2 : 1) : 0;
    tier->food_types = m->food_types;
    tier->goods[0] = m->pottery > 0;
    tier->goods[1] = m->furniture > 0;
    tier->goods[2] = m->oil > 0;
    tier->goods[3] = m->wine > 0;
    tier->tax_multiplier = m->tax_multiplier > 0 ? m->tax_multiplier : 1;
}

static int laborers(building_type type, int fallback)
{
    const model_building *m = model_get_building(type);
    return m && m->laborers > 0 ? m->laborers : fallback;
}

static void tables_from_game(town_tables *t, int resource, int export_good)
{
    town_tables_default(t);
    tier_from_house(&t->tiers[0], HOUSE_LARGE_TENT);
    tier_from_house(&t->tiers[1], HOUSE_SMALL_CASA);
    tier_from_house(&t->tiers[2], HOUSE_MEDIUM_INSULA);
    tier_from_house(&t->tiers[3], HOUSE_SMALL_VILLA);
    t->laborers[TOWN_FARM] = laborers(BUILDING_WHEAT_FARM, 10);
    t->laborers[TOWN_FARM2] = laborers(BUILDING_VEGETABLE_FARM, 10);
    t->laborers[TOWN_FOUNTAIN] = laborers(BUILDING_FOUNTAIN, 4);
    t->laborers[TOWN_TEMPLE] = laborers(BUILDING_SMALL_TEMPLE_CERES, 2);
    t->laborers[TOWN_THEATRE] = laborers(BUILDING_THEATER, 8);
    t->laborers[TOWN_ARENA] = laborers(BUILDING_AMPHITHEATER, 25);
    t->laborers[TOWN_CIVIC] = laborers(BUILDING_SCHOOL, 10) + laborers(BUILDING_DOCTOR, 5) +
        laborers(BUILDING_BATHHOUSE, 10);
    int staple = resource_production_per_month(RESOURCE_WHEAT); // halved in a northern climate
    t->staple_per_month = staple > 0 ? staple : 160;
    int veg = resource_production_per_month(RESOURCE_VEGETABLES);
    t->food2_per_month = veg > 0 ? veg : 80;
    int raw_resource = export_good >= 0 ? GOOD_RAW[export_good] : resource;
    int raw = raw_resource ? resource_production_per_month(raw_resource) : 0;
    t->raw_per_month = raw > 0 ? raw : 80;
    if (export_good >= 0) {
        int made = resource_production_per_month(HOUSE_GOODS[export_good]);
        t->workshop_per_month = made > 0 ? made : 40;
    }
    for (int g = 0; g < NUM_GOODS; g++) {
        int price = trade_price_buy(HOUSE_GOODS[g], 1);
        t->good_price[g] = price > 0 ? price : t->good_price[g];
    }
    int sell = resource ? trade_price_sell(resource, 1) : 0;
    t->export_price = sell > 0 ? sell : 100;
}

/** What it ships: a house good it makes, else a good the capital lacks, else any it sells, else nothing */
static int best_resource(int city_id, int *export_good)
{
    *export_good = -1;
    for (int g = 0; g < NUM_GOODS; g++) {
        if (sells(city_id, HOUSE_GOODS[g])) {
            *export_good = g;
            return HOUSE_GOODS[g];
        }
    }
    int any = 0;
    for (int r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        if (sells(city_id, r)) {
            if (!empire_can_produce_resource_locally(r)) {
                return r;
            }
            any = any ? any : r;
        }
    }
    return any;
}

static void seed_town(fork_holding *h, int people)
{
    int export_good = -1;
    if (!h->resource) {
        h->resource = best_resource(h->city_id, &export_good);
    } else {
        for (int g = 0; g < NUM_GOODS; g++) {
            if (HOUSE_GOODS[g] == h->resource) {
                export_good = g;
            }
        }
    }
    if (people <= 0) {
        people = city_population() * FORK_HOLDING_SIZE_PERCENT / 100;
    }
    people = bound(people, 300, FORK_HOLDING_MAX_START);
    tables_from_game(&h->tables, h->resource, export_good);
    town_seed(&h->town, &h->tables, people, export_good, (uint32_t) (h->city_id * 7919 + now_month() + 1));
    if (!h->resource) {
        h->town.shipping = TOWN_SHIP_NOTHING; // nothing to ship: tribute only
    }
    h->plan_building = -1;
    h->request_building = -1;
    h->plan_month = NEVER;
}

// ---- Governors ----

static void new_governor(fork_holding *h)
{
    int n = data.next_name++;
    snprintf(h->governor, sizeof(h->governor), "%s %s",
        PRAENOMINA[(n * 7 + 3) % (int) (sizeof(PRAENOMINA) / sizeof(PRAENOMINA[0]))],
        NOMINA[(n * 5 + 1) % (int) (sizeof(NOMINA) / sizeof(NOMINA[0]))]);
    // Ambitious first: he asks the capital for money, so the player meets him early; then greedy
    static const int TRAIT_ORDER[TOWN_TRAITS] = { TOWN_TRAIT_AMBITIOUS, TOWN_TRAIT_GREEDY, TOWN_TRAIT_BUILDER,
        TOWN_TRAIT_HONEST, TOWN_TRAIT_MISER, TOWN_TRAIT_TIMID };
    h->trait = TRAIT_ORDER[n % TOWN_TRAITS];
    h->governor_since = now_month();
    h->skimmed_unfound = 0;
    h->finding = 0;
    h->request_building = -1;
    h->why[0] = 0;
    h->plan_building = -1;
    h->town.loyalty = 60;
}

/** Carries out a plan: starts the project, asks the capital for money, or saves */
static void apply_plan(fork_holding *h, const town_option *o, const char *why, int by_ai, char *digest, int size)
{
    h->plan_building = o->building;
    h->plan_month = now_month();
    h->plan_by_ai = by_ai;
    snprintf(h->why, sizeof(h->why), "%s", why);
    log_holding(by_ai ? "governor_plan_ai" : "governor_plan", h, "project",
        o->building >= 0 ? town_building_name(o->building) : "save", o->cost);
    if (o->building < 0) {
        return;
    }
    char name[FORK_HOLDING_CITY_NAME_LENGTH];
    fork_holdings_city_name(h, name, sizeof(name));
    if (o->needs_grant) {
        if (h->request_building < 0) {
            h->request_building = o->building;
            h->request_cost = o->cost;
            h->request_month = now_month();
            log_holding("governor_request", h, "project", town_building_name(o->building), o->cost);
            if (digest) {
                addf(digest, size, "%s asks you for %d denarii to build %s in %s: \"%s\" Fund or refuse it in the "
                    "Holdings panel. Unanswered in three months, it counts as a refusal.", h->governor, o->cost,
                    town_building_name(o->building), name, why);
            }
        }
        return;
    }
    if (town_start_project(&h->town, &h->tables, o->building, 0)) {
        log_holding("holding_building", h, "project", town_building_name(o->building), o->cost);
    }
}

static void rule_plan(fork_holding *h, const town_menu *menu, char *digest, int size)
{
    int pick = town_plan_rule_pick(&h->town, menu, h->trait);
    const town_option *o = &menu->options[pick];
    char why[TOWN_WHY_LENGTH];
    if (o->building < 0) {
        snprintf(why, sizeof(why), "I am keeping the treasury for something better.");
    } else {
        snprintf(why, sizeof(why), "The town needs %s.", town_building_name(o->building));
    }
    apply_plan(h, o, why, 0, digest, size);
}

static void on_plan(const ai_request *req, const ai_response *resp)
{
    int number = 0;
    unsigned int sequence = 0;
    if (!req->state || sscanf(req->state, "Holding #%d plan %u", &number, &sequence) != 2 || number < 1 ||
        number > FORK_HOLDINGS_MAX) {
        return;
    }
    pending_plan *p = &pending[number - 1];
    fork_holding *h = &data.holdings[number - 1];
    if (p->city_id < 0 || p->sequence != sequence) {
        // A late answer for a governor since replaced, or a town lost and regranted: the slot waits for its own
        if (h->active) {
            log_holding("governor_plan_stale", h, 0, 0, 0);
        }
        return;
    }
    p->city_id = -1;
    if (!h->active || strcmp(h->governor, p->governor) != 0) {
        return;
    }
    char why[TOWN_WHY_LENGTH];
    int pick = resp->ok ? town_plan_parse(resp->text, &p->menu, why, sizeof(why)) : -1;
    // The town moved on while he wrote: his pick stands only if today's menu still offers it
    town_menu now;
    town_plan_menu(&h->town, &h->tables, &now);
    char digest[700] = "";
    int applied = 0;
    if (pick >= 0) {
        int chosen = p->menu.options[pick].building;
        for (int i = 0; i < now.count && !applied; i++) {
            if (now.options[i].building == chosen) {
                apply_plan(h, &now.options[i], why, 1, digest, sizeof(digest));
                applied = 1;
            }
        }
    }
    if (!applied) {
        log_holding("governor_plan_fallback", h, "why", resp->ok ? "unusable answer" : resp->error, 0);
        rule_plan(h, &now, digest, sizeof(digest));
    }
    if (digest[0]) {
        post_message("News from your holdings", digest);
    }
}

static void plan_quarter(fork_holding *h, int slot, char *digest, int size)
{
    town_menu menu;
    town_plan_menu(&h->town, &h->tables, &menu);
    pending_plan *p = &pending[slot];
    if (!fork_ai_role_enabled(ROLE_PLAN) || p->city_id >= 0) {
        rule_plan(h, &menu, digest, size);
        return;
    }
    char name[FORK_HOLDING_CITY_NAME_LENGTH];
    fork_holdings_city_name(h, name, sizeof(name));
    town_report r;
    town_report_now(&h->town, &h->tables, &r);
    const town_state *t = &h->town;
    char system[1000], state[900], question[1500];
    static const char *TRAIT_LINE[TOWN_TRAITS] = {
        "You do what the town most needs and say it plainly.",
        "You favour what fills the treasury and the ships, a purse you quietly dip into; you talk of profit.",
        "Above all you want the grandest, costliest work on the menu, the one Rome will hear of, even if it empties "
            "the treasury or the capital must pay; you talk of glory.",
        "You pick the safest, cheapest thing or nothing; you hedge and fear blame.",
        "You start whatever you can build now; you talk of stone and crews.",
        "You would rather build nothing and grumble at every denarius."
    };
    snprintf(system, sizeof(system),
        "You are %s, a Roman who governs %s for the player, governor of a provincial capital, in Caesar III. Each "
        "quarter you pick one project from the game's menu. %s Weigh the standing order as your character would: "
        "the honest and timid follow it, the greedy and ambitious bend it. Never pick what is not on the menu. If "
        "you are resentful let it show; if loyal, sound eager. Your sentence is a Roman of your character reporting "
        "his choice: no greeting, no form of address, and no digits or figures at all. Reply with JSON only: {\"pick\": <number>, "
        "\"why\": \"<one sentence, under 25 words>\"}",
        h->governor, name, TRAIT_LINE[h->trait]);
    snprintf(state, sizeof(state),
        "Holding #%d plan %u: %s, %d people (%d in tents, %d in casae, %d in insulae, %d in villas), room for %d. "
        "The people are %s (mood %d of 100); you are %s to the governor (loyalty %d). Treasury %d denarii. "
        "Food for %d months; water reaches %d%%, temples %d%% (%d god%s), entertainment %d points, schools and "
        "doctors %d%%. %d%% of jobs are filled, %d%% of workers idle. It ships %s; tribute is %s; the governor's "
        "standing order is: %s.",
        slot + 1, next_sequence, name, town_population(t), t->people[0], t->people[1], t->people[2], t->people[3], r.capacity,
        t->mood >= 60 ? "content" : t->mood >= 45 ? "uneasy" : "angry", t->mood,
        t->loyalty >= 60 ? "loyal" : t->loyalty >= 30 ? "cool" : "resentful", t->loyalty, t->treasury,
        r.food_months > 98 ? 99 : r.food_months, r.water, r.religion, r.gods, r.gods == 1 ? "" : "s", r.entertainment, r.civic, r.staffed,
        r.unemployed, fork_holdings_resource_name(h), town_tribute_name(t->tribute), town_order_name(t->order));
    int n = snprintf(question, sizeof(question), "Menu:\n");
    for (int i = 0; i < menu.count && n < (int) sizeof(question); i++) {
        const town_option *o = &menu.options[i];
        if (o->building < 0) {
            n += snprintf(question + n, sizeof(question) - n, "%d. Build nothing this quarter: %s.\n", i + 1,
                o->forecast);
        } else {
            n += snprintf(question + n, sizeof(question) - n, "%d. Build %s (%d denarii%s, %d month%s): %s.\n",
                i + 1, town_building_name(o->building), o->cost, o->needs_grant ? ", more than you have: you would "
                "ask the capital to pay" : "", o->months, o->months == 1 ? "" : "s", o->forecast);
        }
    }
    if (n < (int) sizeof(question)) {
        snprintf(question + n, sizeof(question) - n, "Which do you choose, and why?");
    }
    ai_request req;
    ai_request_init(&req, AI_REQUEST_GENERATE, ROLE_PLAN);
    ai_request_set_system(&req, system);
    ai_request_set_state(&req, state);
    ai_request_set_question(&req, question);
    p->city_id = h->city_id;
    p->sequence = next_sequence++;
    snprintf(p->governor, sizeof(p->governor), "%s", h->governor);
    p->menu = menu;
    h->plan_month = now_month(); // asked: the answer arrives within the month
    if (!fork_ai_submit(&req, on_plan)) {
        p->city_id = -1;
        rule_plan(h, &menu, digest, size);
    }
    ai_request_free(&req);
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

static void arrivals(fork_holding *h, const town_month *m, char *digest, int size)
{
    char name[FORK_HOLDING_CITY_NAME_LENGTH];
    fork_holdings_city_name(h, name, sizeof(name));
    if (m->ship_loads > 0 && h->resource) {
        int sold_for;
        int stored = deliver(h->resource, m->ship_loads, &sold_for);
        h->last_loads = m->ship_loads;
        h->last_arrival_month = now_month();
        if (sold_for > 0) {
            addf(digest, size, "%s: %d load%s of %s arrived; %d stored, the rest sold for %d denarii.", name,
                m->ship_loads, m->ship_loads == 1 ? "" : "s", resource_name(h->resource), stored, sold_for);
        } else {
            addf(digest, size, "%s: %d load%s of %s arrived.", name, m->ship_loads, m->ship_loads == 1 ? "" : "s",
                resource_name(h->resource));
        }
        log_holding("holding_shipment", h, "good", resource_name(h->resource), m->ship_loads);
    }
    if (m->tribute > 0) {
        int tribute = m->tribute;
        if (h->trait == TOWN_TRAIT_GREEDY) {
            int kept = tribute * SKIM_PERCENT / 100;
            h->skimmed_unfound += kept;
            tribute -= kept;
            log_holding("governor_skimmed", h, 0, 0, kept);
        }
        city_finance_process_donation(tribute);
        h->last_tribute = tribute;
        h->last_arrival_month = now_month();
        log_holding("holding_tribute", h, 0, 0, tribute);
        addf(digest, size, "%s: %d denarii of tribute arrived.", name, tribute);
    }
    if (m->refused_everything) {
        addf(digest, size, "%s refuses to ship everything from %s: he sends only the surplus until his loyalty "
            "recovers: lighter tribute or a funded request wins him back.", h->governor, name);
        log_holding("governor_refused", h, "order", "ship everything", 0);
    }
    if (m->built >= 0) {
        addf(digest, size, "%s: %s finished.", name, town_building_name(m->built));
        log_holding("holding_built", h, "project", town_building_name(m->built), 0);
    }
    if (m->decayed >= 0) {
        addf(digest, size, "%s: its treasury is empty and %s fell into ruin.", name, town_building_name(m->decayed));
        log_holding("holding_decayed", h, "building", town_building_name(m->decayed), 0);
    }
}

// ---- Grants ----

static int candidate_score(int city_id)
{
    if (!city_valid(city_id) || fork_holdings_index_of_city(city_id) >= 0) {
        return 0;
    }
    int good;
    int resource = best_resource(city_id, &good);
    if (good >= 0) {
        return 4;
    }
    return resource ? (!empire_can_produce_resource_locally(resource) ? 3 : 2) : 1;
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
    seed_town(h, 0);
    new_governor(h);
    h->granted_month = now_month();
    data.last_grant_month = now_month();
    pending[h - data.holdings].city_id = -1;

    char city_name[FORK_HOLDING_CITY_NAME_LENGTH], fact[96], occasion[500];
    fork_holdings_city_name(h, city_name, sizeof(city_name));
    snprintf(fact, sizeof(fact), "%s is granted to you", city_name);
    snprintf(occasion, sizeof(occasion),
        "You have granted this governor the town of %s, %d people, to hold for Rome. %s, %s %s man, governs it for "
        "the governor. It pays tribute%s%s each quarter while it prospers. Write to the governor about this grant; ask "
        "nothing beyond what is stated here.", city_name, town_population(&h->town), h->governor,
        article(town_trait_name(h->trait)), town_trait_name(h->trait), h->resource ? " and sends home " : "",
        h->resource ? fork_holdings_resource_name(h) : "");
    if (!fork_emperor_write_about(fact, occasion)) {
        char text[400];
        snprintf(text, sizeof(text), "Caesar grants you the town of %s, %d people. %s governs it for you. It pays "
            "tribute%s%s each quarter while it prospers. Manage it from the Holdings button.", city_name,
            town_population(&h->town), h->governor, h->resource ? " and sends home " : "",
            h->resource ? fork_holdings_resource_name(h) : "");
        post_message("A holding granted", text);
    }
    log_holding("holding_granted", h, "ships", fork_holdings_resource_name(h), 0);
    return 0;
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
    char name[FORK_HOLDING_CITY_NAME_LENGTH], fact[96], occasion[500];
    fork_holdings_city_name(h, name, sizeof(name));
    snprintf(fact, sizeof(fact), "Your procurator's report on %s", name);
    snprintf(occasion, sizeof(occasion),
        "Your procurator audited the governor's holding of %s and found that its governor, %s, kept %d denarii "
        "of its tribute for himself. The governor must now choose: replace him, or pardon him and answer to you "
        "for it. Write to the governor about the report.", name, h->governor, h->finding);
    if (!fork_emperor_write_about(fact, occasion)) {
        char text[400];
        snprintf(text, sizeof(text), "Caesar's procurator audited %s and found that %s kept %d denarii of its "
            "tribute for himself. Replace him for 300 denarii, or pardon him and lose some of Caesar's trust, in the "
            "Holdings panel. Silence for three months counts as a pardon.", name, h->governor, h->finding);
        post_message("The procurator's report", text);
    }
    log_holding("procurator_finding", h, 0, 0, h->finding);
}

static void audits(void)
{
    if (now_month() % 3) {
        return;
    }
    int suspicious = fork_emperor_trust() < AUDIT_TRUST;
    for (int i = 0; i < FORK_HOLDINGS_MAX; i++) {
        fork_holding *h = &data.holdings[i];
        if (h->active && h->skimmed_unfound && (suspicious || h->skimmed_unfound >= AUDIT_AMOUNT)) {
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

const char *fork_holdings_cycle_tribute(int i)
{
    const char *why;
    fork_holding *h = holding_for(i, &why);
    if (h) {
        h->town.tribute = (h->town.tribute + 1) % 3;
        log_holding("holding_tribute_set", h, "tribute", town_tribute_name(h->town.tribute), 0);
    }
    return why;
}

const char *fork_holdings_cycle_shipping(int i)
{
    const char *why;
    fork_holding *h = holding_for(i, &why);
    if (!h) {
        return why;
    }
    if (!h->resource) {
        return "this town has nothing to ship: it pays tribute only";
    }
    h->town.shipping = (h->town.shipping + 1) % 3;
    log_holding("holding_shipping_set", h, "shipping", town_shipping_name(h->town.shipping), 0);
    return 0;
}

const char *fork_holdings_cycle_order(int i)
{
    const char *why;
    fork_holding *h = holding_for(i, &why);
    if (h) {
        h->town.order = (h->town.order + 1) % 3;
        log_holding("holding_order_set", h, "order", town_order_name(h->town.order), 0);
    }
    return why;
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
    int had_finding = h->finding;
    log_holding("governor_replaced", h, "old", h->governor, had_finding);
    pending[h - data.holdings].city_id = -1; // the old man's plan, if it comes, is not his successor's
    new_governor(h);
    h->town.mood = bound(h->town.mood - 5, 0, 100); // a new man unsettles the town
    if (had_finding) {
        fork_emperor_adjust_trust(2, "The governor replaced a holding's governor caught skimming.");
    }
    return 0;
}

const char *fork_holdings_fund(int i)
{
    const char *why;
    fork_holding *h = holding_for(i, &why);
    if (!h) {
        return why;
    }
    if (h->request_building < 0) {
        return "he has not asked for anything";
    }
    if (city_finance_treasury() < h->request_cost) {
        return "the treasury cannot spare it";
    }
    if (!town_start_project(&h->town, &h->tables, h->request_building, 1)) {
        return "he cannot start it now: another project is under way, or no land is left";
    }
    city_finance_process_sundry(h->request_cost);
    h->town.loyalty = bound(h->town.loyalty + 5, 0, 100);
    log_holding("request_funded", h, "project", town_building_name(h->request_building), h->request_cost);
    h->request_building = -1;
    return 0;
}

const char *fork_holdings_refuse(int i)
{
    const char *why;
    fork_holding *h = holding_for(i, &why);
    if (!h) {
        return why;
    }
    if (h->request_building < 0) {
        return "he has not asked for anything";
    }
    h->town.loyalty = bound(h->town.loyalty - 3, 0, 100);
    log_holding("request_refused", h, "project", town_building_name(h->request_building), h->request_cost);
    h->request_building = -1;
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

// ---- The month ----

static void lose(fork_holding *h, const char *why, int blame, char *digest, int size)
{
    char name[FORK_HOLDING_CITY_NAME_LENGTH];
    fork_holdings_city_name(h, name, sizeof(name));
    addf(digest, size, "%s is lost: %s.", name, why);
    log_holding("holding_lost", h, "why", why, 0);
    if (blame) {
        char text[160];
        snprintf(text, sizeof(text), "The governor lost the holding of %s: %s.", name, why);
        fork_emperor_adjust_trust(-5, text);
    }
    pending[h - data.holdings].city_id = -1;
    memset(h, 0, sizeof(*h));
}

static void expire_choices(fork_holding *h)
{
    int index = fork_holdings_index_of_city(h->city_id);
    if (h->request_building >= 0 && now_month() - h->request_month >= CHOICE_MONTHS) {
        fork_holdings_refuse(index); // no answer is a refusal
    }
    if (h->finding && now_month() - h->finding_month >= CHOICE_MONTHS) {
        fork_holdings_pardon(index); // silence is a pardon, at its cost in trust
    }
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
        if (now_month() - h->plan_month >= 3) {
            plan_quarter(h, i, digest, sizeof(digest));
        }
        town_month month;
        town_month_tick(&h->town, &h->tables, &month);
        arrivals(h, &month, digest, sizeof(digest));
        if (month.lost) {
            lose(h, "its people rose against your governor", 1, digest, sizeof(digest));
            continue;
        }
        if (h->town.mood < 20) {
            char name[FORK_HOLDING_CITY_NAME_LENGTH];
            fork_holdings_city_name(h, name, sizeof(name));
            addf(digest, sizeof(digest), "%s is close to revolt: it will be lost in %d month%s unless its people "
                "are calmed (lighter tribute, or what they lack).", name, 3 - h->town.months_unrest,
                3 - h->town.months_unrest == 1 ? "" : "s");
        }
    }
    audits();
    int candidates;
    int city = best_candidate(&candidates);
    if (city >= 0 && fork_holdings_count() < FORK_HOLDINGS_GRANT_CAP &&
        now_month() - data.start_month >= FORK_HOLDING_FIRST_GRANT_MONTH &&
        fork_emperor_trust() >= FORK_HOLDING_FIRST_GRANT_TRUST) {
        grant(city);
    }
    if (digest[0]) {
        post_message("News from your holdings", digest);
    }
}

// ---- Debug ----

const char *fork_holdings_debug_grant(void)
{
    int candidates;
    int city = best_candidate(&candidates);
    if (city < 0) {
        return "no city on the map can be granted";
    }
    return grant(city);
}

int fork_holdings_debug_loyalty(int i, int loyalty)
{
    fork_holding *h = nth(i);
    if (!h) {
        return 0;
    }
    h->town.loyalty = bound(loyalty, 0, 100);
    return 1;
}

int fork_holdings_debug_mood(int i, int mood)
{
    fork_holding *h = nth(i);
    if (!h) {
        return 0;
    }
    h->town.mood = bound(mood, 0, 100);
    return 1;
}

void fork_holdings_debug_plan(int i)
{
    fork_holding *h = nth(i);
    if (h) {
        char digest[700] = "";
        plan_quarter(h, (int) (h - data.holdings), digest, sizeof(digest));
        if (digest[0]) {
            post_message("News from your holdings", digest);
        }
    }
}

void fork_holdings_debug_audit(void)
{
    for (int i = 0; i < FORK_HOLDINGS_MAX; i++) {
        if (data.holdings[i].active) {
            audit(&data.holdings[i]);
        }
    }
}

void fork_holdings_debug_load(const uint8_t *bytes, int length, int version)
{
    buffer buf;
    buffer_init(&buf, (uint8_t *) bytes, length);
    load(&buf, version);
}

int fork_holdings_planning(int i)
{
    fork_holding *h = nth(i);
    return h && pending[h - data.holdings].city_id == h->city_id;
}

town_state *fork_holdings_debug_town(int i)
{
    fork_holding *h = nth(i);
    return h ? &h->town : 0;
}
