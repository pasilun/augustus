#include "fork/screens.h"

#include "fork/holding_advisors.h"
#include "fork/holding_play.h"
#include "fork/holding_sim.h"
#include "fork/holding_vanilla.h"
#include "fork/controls.h"
#include "fork/duty.h"

#include "building/building.h"
#include "building/industry.h"
#include "building/properties.h"
#include "building/storage.h"
#include "building/type.h"
#include "city/constants.h"
#include "city/culture.h"
#include "city/emperor.h"
#include "city/finance.h"
#include "city/labor.h"
#include "city/message.h"
#include "city/migration.h"
#include "city/military.h"
#include "city/population.h"
#include "city/ratings.h"
#include "city/resource.h"
#include "city/sentiment.h"
#include "core/lang.h"
#include "empire/city.h"
#include "empire/trade_prices.h"
#include "empire/trade_route.h"
#include "empire/type.h"
#include "game/resource.h"
#include "game/time.h"
#include "map/building.h"
#include "map/desirability.h"
#include "map/grid.h"
#include "map/terrain.h"
#include "map/road_access.h"
#include "scenario/criteria.h"
#include "scenario/custom_messages.h"
#include "scenario/request.h"

#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#define MAX_MESSAGES 12

static void append(char *buf, size_t size, const char *format, ...)
{
    size_t used = strlen(buf);
    if (used + 1 >= size) {
        return;
    }
    va_list args;
    va_start(args, format);
    vsnprintf(buf + used, size - used, format, args);
    va_end(args);
}

static const char *say(int group, int id)
{
    const uint8_t *text = lang_get_string(group, id);
    return text ? (const char *) text : "";
}

static const char *good_name(resource_type r)
{
    const resource_data *d = resource_get_data(r);
    return d && d->text ? (const char *) d->text : "?";
}

static const char *building_name(building_type type)
{
    const uint8_t *text = lang_get_building_type_string(type);
    return text && text[0] ? (const char *) text : "building";
}

static void say_year(char *out, size_t size, int year)
{
    if (year < 0) {
        snprintf(out, size, "%d BC", -year);
    } else {
        snprintf(out, size, "%d AD", year);
    }
}

int screens_game_month(void)
{
    return game_time_year() * 12 + game_time_month();
}

// ---- The top bar ----

static void target(char *buf, size_t size, const char *name, int value, int enabled, int goal)
{
    if (enabled) {
        append(buf, size, " %s %d/%d%s;", name, value, goal, value >= goal ? " (met)" : "");
    } else {
        append(buf, size, " %s %d (no target);", name, value);
    }
}

// The messages the player has not seen at his last turn: by the message's sequence number; on the first turn
// (*seen < 0), the last three months'.
static int is_new(const city_message *m, int seen, int since_month)
{
    return m && (seen >= 0 ? m->sequence > seen : m->year * 12 + m->month >= since_month);
}

static void messages(char *buf, size_t size, int *seen)
{
    int shown = 0, total = 0, newest = *seen;
    int since_month = screens_game_month() - 3;
    int count = city_message_count();
    for (int i = 0; i < count; i++) {
        const city_message *m = city_message_get(i);
        total += is_new(m, *seen, since_month);
        if (m && m->sequence > newest) {
            newest = m->sequence;
        }
    }
    append(buf, size, "Messages since your last turn: %s", total ? "" : "none.\n");
    if (total) {
        append(buf, size, "\n");
    }
    for (int i = 0; i < count && shown < MAX_MESSAGES; i++) {
        const city_message *m = city_message_get(i);
        if (!is_new(m, *seen, since_month)) {
            continue;
        }
        const char *title = "";
        if (m->message_type == MESSAGE_CUSTOM_MESSAGE) {
            custom_message_t *c = custom_messages_get(m->param1);
            const uint8_t *t = c ? custom_messages_get_title(c) : 0;
            title = t ? (const char *) t : "a letter";
        } else {
            const lang_message *lm = lang_get_message(city_message_get_text_id(m->message_type));
            title = lm && lm->title.text ? (const char *) lm->title.text : "";
        }
        char year[16];
        say_year(year, sizeof(year), m->year);
        append(buf, size, "- %s %s: %s\n", say(25, m->month), year, title);
        shown++;
    }
    if (total > shown) {
        append(buf, size, "- and %d more.\n", total - shown);
    }
    *seen = newest < 0 ? 0 : newest;
}

void screens_top_bar(char *buf, size_t size, int *messages_seen)
{
    char year[16];
    say_year(year, sizeof(year), game_time_year());
    append(buf, size, "TOP BAR. %s %s. Treasury %d Dn. People %d. Tax %d%%, wages %d (Rome pays %d).\n",
        say(25, game_time_month()), year, city_finance_treasury(), city_population(),
        city_finance_tax_percentage(), city_labor_wages(), city_labor_wages_rome());
    append(buf, size, "Win conditions:");
    target(buf, size, "people", city_population(), scenario_criteria_population_enabled(),
        scenario_criteria_population());
    target(buf, size, "culture", city_rating_culture(), scenario_criteria_culture_enabled(),
        scenario_criteria_culture());
    target(buf, size, "prosperity", city_rating_prosperity(), scenario_criteria_prosperity_enabled(),
        scenario_criteria_prosperity());
    target(buf, size, "peace", city_rating_peace(), scenario_criteria_peace_enabled(), scenario_criteria_peace());
    target(buf, size, "favour", city_rating_favor(), scenario_criteria_favor_enabled(), scenario_criteria_favor());
    if (scenario_criteria_time_limit_enabled()) {
        append(buf, size, " time limit: %d years;", scenario_criteria_time_limit_years());
    } else if (scenario_criteria_survival_enabled()) {
        append(buf, size, " survive %d years;", scenario_criteria_survival_years());
    }
    append(buf, size, "\n");
    int x0, y0, x1, y1;
    holding_vanilla_city_window(&x0, &y0, &x1, &y1);
    append(buf, size, "The city lies within x %d-%d, y %d-%d (the map is %dx%d tiles).\n", x0, x1, y0, y1,
        map_grid_width(), map_grid_height());
    if (messages_seen) {
        messages(buf, size, messages_seen);
    }
}

// ---- Advisors ----

static void ratings(char *buf, size_t size)
{
    city_ratings_update_explanations();
    append(buf, size, "Ratings advisor (rating now / the scenario's target, and the advisor's reason):\n");
    struct { const char *name; int value; int enabled; int goal; int base; int top; selected_rating r; } R[] = {
        { "Culture", city_rating_culture(), scenario_criteria_culture_enabled(), scenario_criteria_culture(), 9,
            50, SELECTED_RATING_CULTURE },
        { "Prosperity", city_rating_prosperity(), scenario_criteria_prosperity_enabled(),
            scenario_criteria_prosperity(), 16, 51, SELECTED_RATING_PROSPERITY },
        { "Peace", city_rating_peace(), scenario_criteria_peace_enabled(), scenario_criteria_peace(), 41, 52,
            SELECTED_RATING_PEACE },
        { "Favour", city_rating_favor(), scenario_criteria_favor_enabled(), scenario_criteria_favor(), 27, 53,
            SELECTED_RATING_FAVOR },
    };
    for (int i = 0; i < 4; i++) {
        const char *why = R[i].value <= 90 ? say(53, R[i].base + city_rating_explanation_for(R[i].r)) :
            say(53, R[i].top);
        if (R[i].enabled) {
            append(buf, size, "- %s %d/%d: %s\n", R[i].name, R[i].value, R[i].goal, why);
        } else {
            append(buf, size, "- %s %d (no target): %s\n", R[i].name, R[i].value, why);
        }
    }
    append(buf, size, "- The highest prosperity the city's houses allow now: %d.\n", city_ratings_prosperity_max());
    if (scenario_criteria_population_enabled()) {
        append(buf, size, "- Population %d/%d.\n", city_population(), scenario_criteria_population());
    }
}

static void finance(char *buf, size_t size)
{
    append(buf, size, "Finance advisor: treasury %d Dn, tax %d%% (%d%% of people registered for tax), "
        "estimated tax income this year %d Dn, estimated wages %d Dn.\n", city_finance_treasury(),
        city_finance_tax_percentage(), city_finance_percentage_taxed_people(), city_finance_estimated_tax_income(),
        city_finance_estimated_wages());
    city_finance_calculate_totals(); // the game only sums the books when an advisor window opens
    const finance_overview *years[2] = { city_finance_overview_last_year(), city_finance_overview_this_year() };
    const char *names[2] = { "Last year", "This year so far" };
    for (int i = 0; i < 2; i++) {
        const finance_overview *f = years[i];
        append(buf, size, "- %s: income taxes %d, exports %d, donated %d = %d; spending imports %d, wages %d, "
            "construction %d, interest %d, salary %d, sundries %d, tribute %d = %d; net %+d; balance %d.\n",
            names[i], f->income.taxes, f->income.exports, f->income.donated, f->income.total, f->expenses.imports,
            f->expenses.wages, f->expenses.construction, f->expenses.interest, f->expenses.salary,
            f->expenses.sundries, f->expenses.tribute, f->expenses.total, f->net_in_out, f->balance);
    }
    // The money line: last year's books are the whole year, so read the run-rate from them
    const finance_overview *l = years[0];
    if (l->expenses.total > 0) {
        const char *names_e[] = { "imports", "wages", "construction", "interest", "salary", "sundries", "tribute" };
        int vals[] = { l->expenses.imports, l->expenses.wages, l->expenses.construction, l->expenses.interest,
            l->expenses.salary, l->expenses.sundries, l->expenses.tribute };
        int big = 0;
        for (int i = 1; i < 7; i++) {
            big = vals[i] > vals[big] ? i : big;
        }
        append(buf, size, "Money: last year income %d, spending %d (biggest line: %s %d), net %+d. One year's spending is "
            "%d Dn; the treasury holds %.1f years of it.", l->income.total, l->expenses.total, names_e[big], vals[big],
            l->net_in_out, l->expenses.total, (double) city_finance_treasury() / l->expenses.total);
        if (l->net_in_out < 0) {
            append(buf, size, " At that net the treasury lasts %d more quarters.",
                (int) ((double) city_finance_treasury() / (-l->net_in_out / 4.0)));
        }
        append(buf, size, "\n");
    }
    // The trade line: what the city earns from exports and spends on imports, and which goods are set to trade
    const finance_overview *t = years[1];
    append(buf, size, "Trade: exports last year %d Dn, this year so far %d; imports last year %d, this year so far %d.",
        l->income.exports, t->income.exports, l->expenses.imports, t->expenses.imports);
    for (int buying = 0; buying < 2; buying++) {
        int any = 0;
        for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
            resource_trade_status st = city_resource_trade_status(r);
            if (st != (buying ? TRADE_STATUS_IMPORT : TRADE_STATUS_EXPORT)) {
                continue;
            }
            append(buf, size, "%s %s", any ? "," : buying ? " Set to import:" : " Set to export:", good_name(r));
            any = 1;
        }
    }
    if (l->income.exports > 0 && t->income.exports == 0 && game_time_month() >= 3) {
        append(buf, size, " EXPORTS HAVE STOPPED: last year they earned %d Dn and this year nothing. Look at the chain of "
            "each good set to export (look supply; look chain <good>): a damaged or unstaffed producer or workshop, "
            "an empty warehouse, or a closed route.", l->income.exports);
    }
    append(buf, size, "\n");
}

static const char *trade_setting(resource_type r)
{
    switch (city_resource_trade_status(r)) {
        case TRADE_STATUS_IMPORT: return "import";
        case TRADE_STATUS_EXPORT: return "export";
        default: return "no trade";
    }
}

static void trade(char *buf, size_t size)
{
    append(buf, size, "Trade advisor (each good the city can make, store or trade: in the warehouses / granaries, "
        "made and used this year, the trade setting, whether a route can buy or sell it):\n");
    for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        int warehouse = city_resource_count_warehouses_amount(r);
        int granary = resource_is_food(r) ? city_resource_count_food_on_granaries(r) / 100 : 0;
        int can_import = empire_can_import_resource(r);
        int can_export = empire_can_export_resource(r);
        int potential = empire_can_produce_resource(r);
        if (!warehouse && !granary && !can_import && !can_export && !potential) {
            continue;
        }
        append(buf, size, "- %s: %d in warehouses", good_name(r), warehouse);
        if (resource_is_food(r)) {
            append(buf, size, ", %d in granaries", granary);
        }
        append(buf, size, "; made %d, used %d; %s", city_finance_trade_ledger_get_produced(r, 0),
            city_finance_trade_ledger_get_consumed(r, 0), trade_setting(r));
        if (city_resource_trade_status(r) == TRADE_STATUS_EXPORT) {
            append(buf, size, " above %d", city_resource_export_over(r));
        } else if (city_resource_trade_status(r) == TRADE_STATUS_IMPORT) {
            append(buf, size, " up to %d", city_resource_import_over(r));
        }
        append(buf, size, "%s%s%s%s\n", can_import ? "; a route sells it" : "", can_export ? "; a route buys it" : "",
            city_resource_is_mothballed(r) ? "; industry mothballed" : "",
            city_resource_is_stockpiled(r) ? "; stockpiled" : "");
    }
}

static void population(char *buf, size_t size)
{
    holding_status s;
    holding_sim_status(&s);
    append(buf, size, "Population advisor: %d people in %d houses: tents and shacks %d, casae %d, insulae %d, "
        "villas %d, palaces %d. Housing for %d, room for %d more. Migration %d%%%s. Births %d and deaths %d last "
        "year. %d%% of working age; school age %d.\n", s.population, s.houses, s.people[0], s.people[1], s.people[2],
        s.people[3], s.people[4], city_population_total_housing_capacity(), city_population_open_housing_capacity(),
        city_migration_percentage(), city_migration_no_room_for_immigrants() ? ", no room for newcomers" : "",
        city_population_yearly_births(), city_population_yearly_deaths(), city_population_percent_in_workforce(),
        city_population_school_age());
    int text_id = 0;
    if (city_migration_newcomers() < 5 && !city_migration_no_room_for_immigrants() && city_migration_percentage() < 80) {
        switch (city_migration_no_immigration_cause()) {
            case NO_IMMIGRATION_LOW_WAGES: text_id = 20; break;
            case NO_IMMIGRATION_NO_JOBS: text_id = 21; break;
            case NO_IMMIGRATION_NO_FOOD: text_id = 22; break;
            case NO_IMMIGRATION_HIGH_TAXES: text_id = 23; break;
            case NO_IMMIGRATION_MANY_TENTS: text_id = 31; break;
            case NO_IMMIGRATION_LOW_MOOD: text_id = 32; break;
            default: break;
        }
    }
    append(buf, size, "- Newcomers: %d.%s%s\n", city_migration_newcomers(), text_id ? " " : "",
        text_id ? say(55, text_id) : "");
    append(buf, size, "- Mood %d/100.\n", city_sentiment());
}

static void military(char *buf, size_t size)
{
    int forts = 0, towers = 0;
    for (int i = 1; i < building_count(); i++) {
        building *b = building_get(i);
        if (b->state != BUILDING_STATE_IN_USE) {
            continue;
        }
        forts += building_is_fort(b->type);
        towers += b->type == BUILDING_TOWER;
    }
    append(buf, size, "Military advisor: %d legions, %d soldiers (%d in the city), %d forts, %d towers. Peace "
        "rating %d.%s%s\n", city_military_total_legions(), city_military_total_soldiers(),
        city_military_total_soldiers_in_city(), forts, towers, city_rating_peace(),
        city_military_has_distant_battle() ? " Caesar asks for troops for a distant battle." : "",
        city_military_is_native_attack_active() ? " Natives are attacking." : "");
}

static void imperial(char *buf, size_t size)
{
    append(buf, size, "Imperial advisor: favour %d. Rank %d, salary %d Dn a month (the rank pays %d). Personal "
        "savings %d Dn. %d months since a gift to Caesar.\n", city_rating_favor(), city_emperor_rank(),
        city_emperor_salary_amount(), city_emperor_salary_for_rank(city_emperor_rank()),
        city_emperor_personal_savings(), city_emperor_months_since_gift());
    // Every request Caesar has made: open ones with their deadline, and what became of the recent ones
    static const char *STATES[] = { "open", "OVERDUE", "sent", "sent late", "IGNORED", "received" };
    int shown = 0;
    for (unsigned int id = 0; id < scenario_request_count_total(); id++) {
        const scenario_request *r = scenario_request_get((int) id);
        if (!r || !r->resource || r->state > REQUEST_STATE_RECEIVED) {
            continue;
        }
        int open = r->state <= REQUEST_STATE_OVERDUE && r->visible;
        int recent = r->state >= REQUEST_STATE_DISPATCHED && r->year >= game_time_year() - 2;
        if (!open && !recent) {
            continue;
        }
        append(buf, size, "- Caesar asked for %u %s: %s", r->amount.requested,
            good_name((resource_type) r->resource), STATES[r->state]);
        if (open) {
            append(buf, size, ", %d months left%s", r->months_to_comply,
                scenario_request_can_comply((int) r->id) ? "; we can send it now" : "; we do not have it yet");
        }
        append(buf, size, ".\n");
        shown++;
    }
    if (!shown) {
        append(buf, size, "- Caesar has asked nothing in the last two years.\n");
    }
}

// ---- The housing screen: what holds the houses back, grouped, with the cheapest fix the game's tables price ----

typedef struct {
    int id, houses, people, declining, x[3], y[3];
    long sx, sy;
    building_type fix_type;
    resource_type good;
    char text[200];
    char fix[160];
    int cost, workers;
    long ent_have, ent_need;                              // entertainment points the houses have, and need to evolve
    int theater, amph, glad, tavern;                      // houses each venue reaches
    char detail[360];                                     // what exactly is short, read from the houses and stores
} house_group;

static int cost_of(building_type t)
{
    return model_get_building(t)->cost;
}

static int workers_of(building_type t)
{
    return model_get_building(t)->laborers;
}

static int has_building(building_type t)
{
    for (building *b = building_first_of_type(t); b; b = b->next_of_type) {
        if (b->state == BUILDING_STATE_IN_USE) {
            return 1;
        }
    }
    return 0;
}

static void price(const char *what, building_type a, building_type b, building_type c, house_group *g)
{
    building_type t[3] = { a, b, c };
    g->fix_type = a;
    g->cost = 0;
    g->workers = 0;
    for (int i = 0; i < 3; i++) {
        if (t[i] != BUILDING_NONE) {
            g->cost += cost_of(t[i]);
            g->workers += workers_of(t[i]);
        }
    }
    snprintf(g->fix, sizeof(g->fix), "%s", what);
}

// A good the houses lack: make it (raw material, workshop, a warehouse if none) or, if a route sells it, import it
static void price_good(resource_type good, building_type raw, building_type workshop, house_group *g)
{
    g->good = good;
    char what[160];
    if (has_building(workshop)) {
        snprintf(what, sizeof(what), "the city makes %s: keep its workshop supplied and a market stocking it",
            good_name(good));
        price(what, BUILDING_NONE, BUILDING_NONE, BUILDING_NONE, g);
    } else if (empire_can_import_resource(good)) {
        snprintf(what, sizeof(what), "import %s on an open route (trade order), a warehouse to receive it",
            good_name(good));
        price(what, has_building(BUILDING_WAREHOUSE) ? BUILDING_NONE : BUILDING_WAREHOUSE, BUILDING_NONE,
            BUILDING_NONE, g);
    } else {
        snprintf(what, sizeof(what), "make %s: its raw material, a workshop%s (or open a route that sells it)",
            good_name(good), has_building(BUILDING_WAREHOUSE) ? "" : ", a warehouse");
        price(what, raw, workshop, has_building(BUILDING_WAREHOUSE) ? BUILDING_NONE : BUILDING_WAREHOUSE, g);
    }
}

static void lower(const char *in, char *out, size_t size)
{
    size_t i = 0;
    for (; in[i] && i + 1 < size; i++) {
        out[i] = (char) ((in[i] >= 'A' && in[i] <= 'Z') ? in[i] + 32 : in[i]);
    }
    out[i] = 0;
}

// Entertainment: the points these houses have and need, which venues reach them, and the venue that closes the gap
static void entertainment_fix(house_group *g)
{
    int n = g->houses ? g->houses : 1;
    int have = (int) (g->ent_have / n), need = (int) (g->ent_need / n);
    snprintf(g->detail, sizeof(g->detail), "These houses have %d entertainment points on average and need %d. Reached by: "
        "theater %d of %d houses (10 points), amphitheater %d (10, or 15 with gladiators: %d), tavern %d (10-15, needs wine)",
        have, need, g->theater, g->houses, g->amph, g->glad, g->tavern);
    if (g->theater * 2 < g->houses) {
        price("a theater on a road through these houses (its actor serves houses within 2 tiles of its walk)",
            BUILDING_THEATER, BUILDING_NONE, BUILDING_NONE, g);
    } else if (g->amph * 2 < g->houses) {
        price("an amphitheater on a road through these houses (+10 points); a second theater adds nothing",
            BUILDING_AMPHITHEATER, BUILDING_NONE, BUILDING_NONE, g);
    } else if (g->glad * 2 < g->houses) {
        price("a gladiator school on the roads (+5 points at the amphitheater); more theaters add nothing",
            BUILDING_GLADIATOR_SCHOOL, BUILDING_NONE, BUILDING_NONE, g);
    } else {
        price("a tavern with wine in reach (+10, +15 with meat or fish), or an arena", BUILDING_TAVERN, BUILDING_NONE,
            BUILDING_NONE, g);
    }
}

// A good the houses lack: where the chain stops (workshops, warehouse stock, markets holding it)
static void goods_detail(house_group *g)
{
    if (!g->good) {
        return;
    }
    int markets = 0, holding = 0, shops = 0, staffed = 0;
    for (building *b = building_first_of_type(BUILDING_MARKET); b; b = b->next_of_type) {
        if (b->state == BUILDING_STATE_IN_USE) {
            markets++;
            holding += b->resources[g->good] > 0;
        }
    }
    building_type ws = g->good == RESOURCE_POTTERY ? BUILDING_POTTERY_WORKSHOP : g->good == RESOURCE_FURNITURE ?
        BUILDING_FURNITURE_WORKSHOP : g->good == RESOURCE_OIL ? BUILDING_OIL_WORKSHOP : BUILDING_WINE_WORKSHOP;
    for (building *b = building_first_of_type(ws); b; b = b->next_of_type) {
        if (b->state == BUILDING_STATE_IN_USE) {
            shops++;
            staffed += b->num_workers > 0;
        }
    }
    snprintf(g->detail, sizeof(g->detail), "%s: %d workshops (%d with workers), %d loads in warehouses, %d of %d markets "
        "hold it. The chain stops at the first zero: workshop, then warehouse stock, then a market on the same roads as "
        "that warehouse", good_name(g->good), shops, staffed, city_resource_count_warehouses_amount(g->good), holding,
        markets);
}

static void fix_for(house_group *g)
{
    char t[200];
    lower(g->text, t, sizeof(t));
    if (strstr(t, "pottery")) {
        price_good(RESOURCE_POTTERY, BUILDING_CLAY_PIT, BUILDING_POTTERY_WORKSHOP, g);
    } else if (strstr(t, "furniture")) {
        price_good(RESOURCE_FURNITURE, BUILDING_TIMBER_YARD, BUILDING_FURNITURE_WORKSHOP, g);
    } else if (strstr(t, "oil")) {
        price_good(RESOURCE_OIL, BUILDING_OLIVE_FARM, BUILDING_OIL_WORKSHOP, g);
    } else if (strstr(t, "wine")) {
        price_good(RESOURCE_WINE, BUILDING_VINES_FARM, BUILDING_WINE_WORKSHOP, g);
    } else if (strstr(t, "desirab") || strstr(t, "garden")) {
        price("gardens and plazas around the houses (about 10 tiles); no workshops or farms beside them",
            BUILDING_GARDENS, BUILDING_NONE, BUILDING_NONE, g);
        g->cost *= 10;
    } else if (strstr(t, "relig") || strstr(t, "temple") || strstr(t, "god")) {
        price("a temple to a god whose temple does not yet reach them", BUILDING_SMALL_TEMPLE_CERES, BUILDING_NONE,
            BUILDING_NONE, g);
    } else if (strstr(t, "bath")) {
        price("a bathhouse in reach", BUILDING_BATHHOUSE, BUILDING_NONE, BUILDING_NONE, g);
    } else if (strstr(t, "barber")) {
        price("a barber in reach", BUILDING_BARBER, BUILDING_NONE, BUILDING_NONE, g);
    } else if (strstr(t, "hospital")) {
        price("a hospital in reach", BUILDING_HOSPITAL, BUILDING_NONE, BUILDING_NONE, g);
    } else if (strstr(t, "doctor") || strstr(t, "clinic") || strstr(t, "medic")) {
        price("a doctor in reach", BUILDING_DOCTOR, BUILDING_NONE, BUILDING_NONE, g);
    } else if (strstr(t, "academ")) {
        price("an academy in reach", BUILDING_ACADEMY, BUILDING_NONE, BUILDING_NONE, g);
    } else if (strstr(t, "librar")) {
        price("a library in reach", BUILDING_LIBRARY, BUILDING_NONE, BUILDING_NONE, g);
    } else if (strstr(t, "school") || strstr(t, "educat")) {
        price("a school in reach", BUILDING_SCHOOL, BUILDING_NONE, BUILDING_NONE, g);
    } else if (strstr(t, "entertain") || strstr(t, "theat") || strstr(t, "amphith")) {
        entertainment_fix(g);
    } else if (strstr(t, "fountain")) {
        price("a fountain on land in a reservoir's range near them", BUILDING_FOUNTAIN, BUILDING_NONE, BUILDING_NONE,
            g);
    } else if (strstr(t, "water") || strstr(t, "well")) {
        price("a well (tents) or a fountain near them", BUILDING_WELL, BUILDING_NONE, BUILDING_NONE, g);
    } else if (strstr(t, "food") || strstr(t, "market")) {
        price("a market in reach, stocked from a granary", BUILDING_MARKET, BUILDING_NONE, BUILDING_NONE, g);
    } else {
        price("(open a house's panel to see)", BUILDING_NONE, BUILDING_NONE, BUILDING_NONE, g);
        g->cost = 99999;
    }
}

static house_group *last_groups;
static int last_n;

// One line on food: months in store, granary stock by type, farms and their workers, food types the houses get, imports
static void food_line(char *buf, size_t size)
{
    static const building_type farms[] = { BUILDING_WHEAT_FARM, BUILDING_VEGETABLE_FARM, BUILDING_FRUIT_FARM,
        BUILDING_PIG_FARM, BUILDING_WHARF };
    int nfarms = 0, staffed = 0, houses = 0, two = 0;
    for (int k = 0; k < 5; k++) {
        for (building *b = building_first_of_type(farms[k]); b; b = b->next_of_type) {
            if (b->state == BUILDING_STATE_IN_USE) {
                nfarms++;
                staffed += b->num_workers >= model_get_building(farms[k])->laborers;
            }
        }
    }
    for (int i = 1; i < building_count(); i++) {
        building *b = building_get(i);
        if (b->state == BUILDING_STATE_IN_USE && b->house_size && b->house_population > 0) {
            houses++;
            two += b->data.house.num_foods >= 2;
        }
    }
    append(buf, size, "Food: %d months in store; granaries hold", city_resource_food_supply_months());
    int any = 0;
    for (int r = RESOURCE_MIN_FOOD; r < RESOURCE_MAX_FOOD; r++) {
        int n = city_resource_count_food_on_granaries((resource_type) r);
        if (n) {
            append(buf, size, "%s %s %d", any ? "," : "", good_name((resource_type) r), n);
            any = 1;
        }
    }
    append(buf, size, "%s; %d farms or wharves (%d fully staffed); %d of %d houses get 2 or more food types (grand insula "
        "needs 2; each extra type adds mood).", any ? "" : " nothing", nfarms, staffed, two, houses);
    any = 0;
    for (int r = RESOURCE_MIN_FOOD; r < RESOURCE_MAX_FOOD; r++) {
        if (empire_can_import_resource(r) || empire_can_import_resource_potentially(r)) {
            append(buf, size, "%s %s (%s)", any ? "," : " A route sells:", good_name((resource_type) r),
                empire_can_import_resource(r) ? "route open: set an import" : "route closed: open it first");
            any = 1;
        }
    }
    append(buf, size, any ? ".\n" : " No route sells food.\n");
}

static void housing(char *buf, size_t size)
{
    static house_group groups[80];
    int n = 0, houses = 0, people = 0;
    long level_people = 0;
    for (int i = 1; i < building_count(); i++) {
        building *b = building_get(i);
        if (b->state != BUILDING_STATE_IN_USE || !b->house_size || b->house_population <= 0) {
            continue;
        }
        houses++;
        people += b->house_population;
        level_people += (long) b->subtype.house_level * b->house_population;
        int id = holding_play_house_reason(b);
        int k = 0;
        while (k < n && groups[k].id != id) {
            k++;
        }
        if (k == n) {
            if (n == 80) {
                continue;
            }
            memset(&groups[n], 0, sizeof(groups[n]));
            groups[n].id = id;
            const uint8_t *text = id >= 0 && id < 62 ? lang_get_string(127, 40 + id) : 0;
            snprintf(groups[n].text, sizeof(groups[n].text), "%s", text && text[0] ? (const char *) text : "?");
            groups[n].declining = id < 30;
            n++;
        }
        house_group *g = &groups[k];
        if (g->houses < 3) {
            g->x[g->houses] = b->x;
            g->y[g->houses] = b->y;
        }
        g->houses++;
        g->people += b->house_population;
        int next = b->subtype.house_level < HOUSE_MAX ? b->subtype.house_level + 1 : HOUSE_MAX;
        g->ent_have += b->data.house.entertainment;
        g->ent_need += model_get_house(g->declining ? b->subtype.house_level : next)->entertainment;
        g->theater += b->data.house.theater > 0;
        g->amph += b->data.house.amphitheater_actor > 0;
        g->glad += b->data.house.amphitheater_gladiator > 0;
        g->tavern += b->house_tavern_wine_access > 0;
        g->sx += b->x;
        g->sy += b->y;
    }
    for (int k = 0; k < n; k++) {
        fix_for(&groups[k]);
        goods_detail(&groups[k]);
    }
    last_groups = groups;
    last_n = n;
    // Declining houses first; then the cheapest fix (money, plus 20 Dn for each worker it takes), then most people
    for (int a = 0; a < n; a++) {
        for (int b = a + 1; b < n; b++) {
            house_group *x = &groups[a], *y = &groups[b];
            long cx = x->cost + 20L * x->workers, cy = y->cost + 20L * y->workers;
            int swap = y->declining > x->declining || (y->declining == x->declining &&
                (cy < cx || (cy == cx && y->people > x->people)));
            if (swap) {
                house_group t = *x;
                *x = *y;
                *y = t;
            }
        }
    }
    append(buf, size, "Housing (from each house's info panel): %d houses, %d people; a citizen's average house level %.2f "
        "(0 small tent ... 19 luxury palace). Groups by what the houses need next, those that will decline first, then "
        "the cheapest fix:\n", houses, people, people ? (double) level_people / people : 0.0);
    food_line(buf, size);
    for (int k = 0; k < n && k < 12; k++) {
        house_group *g = &groups[k];
        append(buf, size, "- %s%d houses, %d people: %s\n  Fix: %s", g->declining ? "WILL DECLINE: " : "", g->houses,
            g->people, g->text, g->fix);
        if (g->cost < 99999 && (g->cost || g->workers)) {
            append(buf, size, " (about %d Dn, %d workers)", g->cost, g->workers);
        }
        if (g->detail[0]) {
            append(buf, size, ".\n  Detail: %s", g->detail);
        }
        append(buf, size, ". Houses at");
        for (int i = 0; i < g->houses && i < 3; i++) {
            append(buf, size, " (%d,%d)", g->x[i], g->y[i]);
        }
        append(buf, size, g->houses > 3 ? " and more.\n" : ".\n");
    }
}


int screens_house_needs(screens_house_need *out, int max)
{
    static char scratch[16384];
    scratch[0] = 0;
    housing(scratch, sizeof(scratch)); // groups, prices and sorts (declining first, then the cheapest fix)
    int n = 0;
    for (int k = 0; k < last_n && n < max; k++) {
        house_group *g = &last_groups[k];
        if (strstr(g->fix, "gardens")) {
            g->fix_type = BUILDING_GARDENS;
        }
        screens_house_need *o = &out[n++];
        o->reason = g->id;
        o->houses = g->houses;
        o->people = g->people;
        o->declining = g->declining;
        o->cx = g->houses ? (int) (g->sx / g->houses) : 0;
        o->cy = g->houses ? (int) (g->sy / g->houses) : 0;
        o->fix_type = g->good ? 0 : (int) g->fix_type;
        o->good = g->good;
        o->cost = g->cost;
        o->workers = g->workers;
        snprintf(o->text, sizeof(o->text), "%s", g->text);
    }
    return n;
}

// ---- The risk screen: buildings whose fire risk or damage is building up, the urgent ones first ----

#define FIRE_URGENT 70
#define DAMAGE_URGENT 140

static void risk_kind(char *buf, size_t size, int damage)
{
    static unsigned char used[8192];
    memset(used, 0, sizeof(used));
    building_type guard = damage ? BUILDING_ENGINEERS_POST : BUILDING_PREFECTURE;
    int count = 0, urgent = 0;
    for (int i = 1; i < building_count(); i++) {
        building *b = building_get(i);
        if (b->state != BUILDING_STATE_IN_USE) {
            continue;
        }
        int risk = damage ? b->damage_risk : b->fire_risk;
        count += damage ? holding_vanilla_collapse_watch(b) : holding_vanilla_fire_watch(b);
        urgent += risk >= (damage ? DAMAGE_URGENT : FIRE_URGENT);
    }
    append(buf, size, "%s: %d buildings building up, %d URGENT (%s at %d). Fix: %s on a road among them (%d Dn, %d "
        "workers; its walker resets the risk of what it passes)%s.\n", damage ? "Damage" : "Fire risk", count, urgent,
        damage ? "collapse at 200, urgent" : "fire at 100, urgent", damage ? DAMAGE_URGENT : FIRE_URGENT,
        damage ? "an engineers_post" : "a prefecture", cost_of(guard), workers_of(guard),
        has_building(guard) ? "" : "; THE CITY HAS NONE");
    for (int k = 0; k < 10 && k < count; k++) {
        int best = 0, worst = -1;
        for (int i = 1; i < building_count() && i < 8192; i++) {
            building *b = building_get(i);
            int risk = damage ? b->damage_risk : b->fire_risk;
            if (!used[i] && (damage ? holding_vanilla_collapse_watch(b) : holding_vanilla_fire_watch(b)) &&
                risk > worst) {
                best = i;
                worst = risk;
            }
        }
        if (!best) {
            break;
        }
        used[best] = 1;
        building *b = building_get(best);
        append(buf, size, "- %s%s at (%d,%d): %d\n", worst >= (damage ? DAMAGE_URGENT : FIRE_URGENT) ? "URGENT " : "",
            b->house_size ? "house" : building_name(b->type), b->x, b->y, worst);
    }
}

static void risk(char *buf, size_t size)
{
    append(buf, size, "Risks (what the fire and damage overlays show, worst first):\n");
    risk_kind(buf, size, 0);
    risk_kind(buf, size, 1);
}


// ---- The ruins screen: every building that burnt or collapsed and whose rubble still lies there, as it stood ----

#define RUINS_MAX 400

static void ruins(char *buf, size_t size)
{
    static int seen[RUINS_MAX];
    int count = 0;
    append(buf, size, "Ruins (what stood there; clear the rubble, then build it again):\n");
    for (int i = 1; i < building_count() && count < RUINS_MAX; i++) {
        building *b = building_get(i);
        if (b->state != BUILDING_STATE_RUBBLE || !b->grid_offset) {
            continue;
        }
        building_type type = b->data.rubble.og_type ? b->data.rubble.og_type : b->type;
        int offset = b->data.rubble.og_grid_offset ? b->data.rubble.og_grid_offset : b->grid_offset;
        int side = b->data.rubble.og_size ? b->data.rubble.og_size : b->size;
        int house = building_is_house(type);
        const char *name = controls_type_name(house ? BUILDING_HOUSE_VACANT_LOT : type);
        int known = !name || !name[0] || strcmp(name, "?") == 0; // not something the player can build here
        for (int k = 0; k < count && !known; k++) {
            known = seen[k] == offset; // a burnt building leaves a ruin on each of its tiles
        }
        if (known) {
            continue;
        }
        seen[count++] = offset;
        side = side > 0 ? side : 1;
        append(buf, size, "- %s at (%d,%d), %dx%d: %d Dn, %d workers\n", name, map_grid_offset_to_x(offset),
            map_grid_offset_to_y(offset), side, side,
            cost_of(house ? BUILDING_HOUSE_VACANT_LOT : type) * (house ? side * side : 1), house ? 0 : workers_of(type));
    }
}

// ---- The supply screen: each good the city makes or its houses use, from raw material to market ----

static int count_type(building_type t, int *staffed)
{
    int n = 0;
    for (building *b = building_first_of_type(t); b; b = b->next_of_type) {
        if (b->state == BUILDING_STATE_IN_USE) {
            n++;
            if (staffed) {
                *staffed += b->num_workers;
            }
        }
    }
    return n;
}

static void supply(char *buf, size_t size)
{
    int markets = count_type(BUILDING_MARKET, 0);
    append(buf, size, "Supply chains (each good: raw material and its producers, workshops and how many sit idle "
        "for lack of it, stock, made and used this year, markets that have it of %d, trade):\n", markets);
    int shown = 0;
    for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        if (resource_is_food(r)) {
            continue;
        }
        resource_supply_chain chain[4];
        int links = resource_get_supply_chain_for_good(chain, r);
        building_type workshop = resource_get_data(r)->industry;
        int staffed = 0, workshops = workshop ? count_type(workshop, &staffed) : 0;
        int stock = city_resource_count_warehouses_amount(r);
        int used_by_houses = r == RESOURCE_POTTERY || r == RESOURCE_FURNITURE || r == RESOURCE_OIL ||
            r == RESOURCE_WINE;
        if (!links || resource_is_raw_material(r)) {
            continue; // a raw material: shown under the good it makes
        }
        if (!workshops && !stock && !used_by_houses && !empire_can_import_resource(r) &&
            !empire_can_export_resource(r)) {
            continue; // nothing made, stored, used or traded
        }
        append(buf, size, "- %s:", good_name(r));
        for (int i = 0; i < links; i++) {
            resource_type raw = chain[i].raw_material;
            building_type raw_industry = resource_get_data(raw)->industry;
            int producers = raw_industry ? count_type(raw_industry, 0) : 0;
            append(buf, size, " raw %s (%d producers, %d in warehouses%s%s);", good_name(raw), producers,
                city_resource_count_warehouses_amount(raw), empire_can_produce_resource(raw) ? "" :
                ", the land has none", empire_can_import_resource(raw) ? ", a route sells it" : "");
        }
        int idle = 0;
        for (building *b = workshop ? building_first_of_type(workshop) : 0; b; b = b->next_of_type) {
            if (b->state != BUILDING_STATE_IN_USE) {
                continue;
            }
            for (int i = 0; i < links; i++) {
                if (b->resources[chain[i].raw_material] < chain[i].raw_amount) {
                    idle++;
                    break;
                }
            }
        }
        int stocked = 0;
        for (building *m = building_first_of_type(BUILDING_MARKET); m; m = m->next_of_type) {
            stocked += m->state == BUILDING_STATE_IN_USE && m->resources[r] > 0;
        }
        append(buf, size, " %d workshops (%d idle for lack of raw material, %d workers); %d in warehouses; made %d, "
            "used %d; %d markets have it; %s%s%s%s.\n", workshops, idle, staffed, stock,
            city_finance_trade_ledger_get_produced(r, 0), city_finance_trade_ledger_get_consumed(r, 0), stocked,
            trade_setting(r), empire_can_import_resource(r) ? ", a route sells it" : "",
            empire_can_export_resource(r) ? ", a route buys it" : "", used_by_houses ? ", HOUSES USE IT" : "");
        shown++;
    }
    if (!shown) {
        append(buf, size, "- no goods are made or stored.\n");
    }
    if (city_resource_food_supply_months() < 2) { // food is short: which route could sell some
        int any = 0;
        for (int i = 0; i < empire_city_get_array_size(); i++) {
            empire_city *c = empire_city_get(i);
            if (!c || !c->in_use || c->type != EMPIRE_CITY_TRADE || !c->is_open) {
                continue;
            }
            for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
                if (resource_is_food(r) && c->sells_resource[r]) {
                    const uint8_t *name = empire_city_get_name(c);
                    append(buf, size, "%s%s sells %s at %d Dn a load by %s (up to %d a year, %d so far)", any ? "; " :
                        "FOOD IS SHORT (under 2 months): the open route to ", name ? (const char *) name : "a city",
                        good_name(r), trade_price_buy(r, !c->is_sea_trade), c->is_sea_trade ? "sea" : "land",
                        trade_route_limit(c->route_id, r, 0), trade_route_traded(c->route_id, r, 0));
                    any = 1;
                }
            }
        }
        append(buf, size, any ? ". Set its trade to import (a trade order).\n" :
            "FOOD IS SHORT (under 2 months): no open route sells any food; open one that does (look routes) or "
            "build farms.\n");
    }
}


// ---- A chain's status, step by step: why a good is or is not reaching the markets ----

void screens_chain_status(int good_type, char *buf, size_t size)
{
    resource_type good = (resource_type) good_type;
    resource_supply_chain chain[2];
    int links = resource_get_supply_chain_for_good(chain, good);
    building_type workshop = resource_get_data(good)->industry;
    map_point road;
    append(buf, size, "%s chain: made %d this year, %d last year.\n", good_name(good),
        city_finance_trade_ledger_get_produced(good, 0), city_finance_trade_ledger_get_produced(good, 1));
    for (int i = 0; i < links; i++) {
        resource_type raw = chain[i].raw_material;
        building_type producer = resource_get_data(raw)->industry;
        int n = 0;
        for (building *b = producer ? building_first_of_type(producer) : 0; b; b = b->next_of_type) {
            if (b->state != BUILDING_STATE_IN_USE && b->state != BUILDING_STATE_MOTHBALLED) {
                continue;
            }
            n++;
            int s = b->size ? b->size : 1;
            append(buf, size, "- %s producer at (%d,%d): workers %d/%d, %s%s; made %d %s this year.\n",
                good_name(raw), b->x, b->y, b->num_workers, workers_of(b->type),
                map_has_road_access(b->x, b->y, s, &road) ? "on a road" : "NO ROAD", b->state ==
                BUILDING_STATE_MOTHBALLED ? ", SWITCHED OFF" : "", city_finance_trade_ledger_get_produced(raw, 0),
                good_name(raw));
        }
        if (!n) {
            append(buf, size, "- no %s producer.\n", good_name(raw));
        }
        int accept = 0, stored = city_resource_count_warehouses_amount(raw);
        for (building *w = building_first_of_type(BUILDING_WAREHOUSE); w; w = w->next_of_type) {
            accept += w->state == BUILDING_STATE_IN_USE &&
                building_storage_get_state(w, raw, 0) != BUILDING_STORAGE_STATE_NOT_ACCEPTING;
        }
        append(buf, size, "- warehouses accepting %s: %d; %d stored.\n", good_name(raw), accept, stored);
    }
    int n = 0;
    for (building *b = workshop ? building_first_of_type(workshop) : 0; b; b = b->next_of_type) {
        if (b->state != BUILDING_STATE_IN_USE && b->state != BUILDING_STATE_MOTHBALLED) {
            continue;
        }
        n++;
        int s = b->size ? b->size : 1;
        int same_network = 0;
        for (building *w = building_first_of_type(BUILDING_WAREHOUSE); w; w = w->next_of_type) {
            same_network += w->state == BUILDING_STATE_IN_USE && w->road_network_id == b->road_network_id &&
                building_storage_get_state(w, good, 0) != BUILDING_STORAGE_STATE_NOT_ACCEPTING;
        }
        append(buf, size, "- %s workshop at (%d,%d): workers %d/%d, %s%s; production %d%%%s%s; warehouses taking %s "
            "on its road network: %d%s", good_name(good), b->x, b->y, b->num_workers, workers_of(b->type),
            map_has_road_access(b->x, b->y, s, &road) ? "on a road" : "NO ROAD",
            b->state == BUILDING_STATE_MOTHBALLED ? ", SWITCHED OFF" : "",
            100 * b->data.industry.progress / (building_industry_get_max_progress(b) ? building_industry_get_max_progress(b) : 1),
            b->data.industry.is_stockpiling ? ", STOCKPILING (keeps what it makes)" : "",
            b->houses_covered <= 0 ? ", NO LABOUR REACHES IT" : "", good_name(good), same_network,
            same_network ? "" : " (ITS GOODS CANNOT BE DELIVERED)");
        for (int i = 0; i < links; i++) {
            append(buf, size, "; holds %d %s (needs %d a batch)", b->resources[chain[i].raw_material],
                good_name(chain[i].raw_material), chain[i].raw_amount);
        }
        append(buf, size, ".\n");
    }
    if (!n) {
        append(buf, size, "- no %s workshop.\n", good_name(good));
    }
    int accept = 0, markets = 0, stocked = 0;
    for (building *w = building_first_of_type(BUILDING_WAREHOUSE); w; w = w->next_of_type) {
        accept += w->state == BUILDING_STATE_IN_USE &&
            building_storage_get_state(w, good, 0) != BUILDING_STORAGE_STATE_NOT_ACCEPTING;
    }
    for (building *m = building_first_of_type(BUILDING_MARKET); m; m = m->next_of_type) {
        if (m->state == BUILDING_STATE_IN_USE) {
            markets++;
            stocked += m->resources[good] > 0;
        }
    }
    append(buf, size, "- warehouses accepting %s: %d; %d stored; markets that have it: %d of %d; trade: %s.\n",
        good_name(good), accept, city_resource_count_warehouses_amount(good), stocked, markets, trade_setting(good));
}

// ---- The messages of a period, grouped by their title, for the year in review ----

void screens_messages_summary(char *buf, size_t size, int *seen)
{
    char titles[24][96];
    int counts[24], n = 0, newest = *seen;
    for (int i = 0; i < city_message_count(); i++) {
        const city_message *m = city_message_get(i);
        if (!m || m->sequence <= *seen) {
            continue;
        }
        if (m->sequence > newest) {
            newest = m->sequence;
        }
        const char *title = "";
        if (m->message_type == MESSAGE_CUSTOM_MESSAGE) {
            custom_message_t *c = custom_messages_get(m->param1);
            const uint8_t *t = c ? custom_messages_get_title(c) : 0;
            title = t ? (const char *) t : "a letter";
        } else {
            const lang_message *lm = lang_get_message(city_message_get_text_id(m->message_type));
            title = lm && lm->title.text ? (const char *) lm->title.text : "";
        }
        int k = 0;
        while (k < n && strcmp(titles[k], title) != 0) {
            k++;
        }
        if (k == n && n < 24) {
            snprintf(titles[n], sizeof(titles[n]), "%s", title);
            counts[n++] = 0;
        }
        if (k < n) {
            counts[k]++;
        }
    }
    append(buf, size, "Messages of the period:");
    for (int k = 0; k < n; k++) {
        append(buf, size, " %s x%d;", titles[k], counts[k]);
    }
    append(buf, size, n ? "\n" : " none.\n");
    *seen = newest;
}

static int advisor(const char *name, char *buf, size_t size)
{
    if (holding_advisors_screen(name, buf, size)) {
        return 1;
    }
    if (strcmp(name, "housing") == 0) {
        housing(buf, size);
    } else if (strcmp(name, "risk") == 0) {
        risk(buf, size);
    } else if (strcmp(name, "ruins") == 0) {
        ruins(buf, size);
    } else if (strcmp(name, "supply") == 0) {
        supply(buf, size);
    } else if (strcmp(name, "ratings") == 0) {
        ratings(buf, size);
    } else if (strcmp(name, "finance") == 0) {
        finance(buf, size);
    } else if (strcmp(name, "trade") == 0) {
        trade(buf, size);
    } else if (strcmp(name, "population") == 0) {
        population(buf, size);
    } else if (strcmp(name, "military") == 0) {
        military(buf, size);
    } else if (strcmp(name, "imperial") == 0) {
        imperial(buf, size);
    } else {
        return 0;
    }
    return 1;
}

// ---- Overlays and the map, over a rectangle ----

static void default_rect(screen_look *look)
{
    if (look->has_rect) {
        return;
    }
    int x0, y0, x1, y1;
    holding_vanilla_city_window(&x0, &y0, &x1, &y1);
    if (look->has_tile) { // centred on the tile given
        x0 = look->x0 - SCREENS_RECT_MAX / 2;
        y0 = look->y0 - SCREENS_RECT_MAX / 2;
    } else {
        int cx = (x0 + x1) / 2, cy = (y0 + y1) / 2;
        if (x1 - x0 + 1 > SCREENS_RECT_MAX) x0 = cx - SCREENS_RECT_MAX / 2;
        if (y1 - y0 + 1 > SCREENS_RECT_MAX) y0 = cy - SCREENS_RECT_MAX / 2;
    }
    look->x0 = x0 < 0 ? 0 : x0;
    look->y0 = y0 < 0 ? 0 : y0;
    look->x1 = look->x0 + SCREENS_RECT_MAX - 1;
    look->y1 = look->y0 + SCREENS_RECT_MAX - 1;
    look->has_rect = 1;
}

static int digit(int value, int step)
{
    int d = value / step;
    return '0' + (d < 0 ? 0 : d > 9 ? 9 : d);
}

static int house_service(const building *b, const char *name)
{
    static const struct { const char *name; size_t offset; } F[] = {
#define FIELD(n, f) { n, offsetof(building, data.house.f) }
        FIELD("theater", theater), FIELD("amphitheater", amphitheater_actor), FIELD("colosseum", colosseum_gladiator),
        FIELD("hippodrome", hippodrome), FIELD("school", school), FIELD("library", library),
        FIELD("academy", academy), FIELD("barber", barber), FIELD("doctor", clinic), FIELD("bathhouse", bathhouse),
        FIELD("hospital", hospital), FIELD("temple_ceres", temple_ceres), FIELD("temple_neptune", temple_neptune),
        FIELD("temple_mercury", temple_mercury), FIELD("temple_mars", temple_mars),
        FIELD("temple_venus", temple_venus),
#undef FIELD
    };
    for (size_t i = 0; i < sizeof(F) / sizeof(F[0]); i++) {
        if (strcmp(name, F[i].name) == 0) {
            return *((const unsigned char *) b + F[i].offset);
        }
    }
    return -1;
}

static const char *overlay_legend(const char *name)
{
    if (strcmp(name, "water") == 0) {
        return "on houses: W fountain or reservoir water, w a well only, 0 no water. Elsewhere: + land a fountain "
            "waters, , land in a reservoir's range, F fountain, R reservoir, V well, a aqueduct";
    } else if (strcmp(name, "fire") == 0) {
        return "each building's fire risk in tens (0-9; it burns at 100, a passing prefect resets it)";
    } else if (strcmp(name, "damage") == 0) {
        return "each building's damage in twenties (0-9; it collapses at 200, a passing engineer resets it)";
    } else if (strcmp(name, "crime") == 0) {
        return "on houses: crime risk in tens, from how unhappy the house is (0 content, 5 and up criminals appear)";
    } else if (strcmp(name, "desirability") == 0) {
        return "every tile's desirability in fives (0-9, 9 = 45 and up; - below zero). Villas and palaces need "
            "high desirability";
    } else if (strcmp(name, "tax") == 0) {
        return "on houses: T a tax collector has passed recently, 0 none (no tax from that house)";
    } else if (strcmp(name, "problems") == 0) {
        return "! a building with a problem (no workers, no goods, no road), else the map letters";
    } else if (strcmp(name, "market") == 0) {
        return "on houses: how many kinds of food it has (0-4), from a market's buyer";
    } else if (strcmp(name, "religion") == 0) {
        return "on houses: how many gods' temples reach it (0-5)";
    } else if (strcmp(name, "entertainment") == 0 || strcmp(name, "education") == 0 || strcmp(name, "health") == 0) {
        return "on houses: its level of that service (higher is better; 0 none)";
    } else if (strcmp(name, "roads") == 0) {
        return "= road of the city's network, # highway or stairs of it (carts pass), - road that does not join it, "
            ": highway or stairs that do not, + a new road can go here, t it can once the trees are cleared";
    }
    return "on houses: access to that service in tens (0-9; 0 none: no walker has passed lately)";
}

static char overlay_char(const char *name, int x, int y)
{
    if (strcmp(name, "roads") == 0) {
        return duty_road_char(x, y);
    }
    int offset = map_grid_offset(x, y);
    char letter = holding_vanilla_tile_char(x, y);
    if (strcmp(name, "desirability") == 0) {
        if (letter == '~' || letter == '^') {
            return letter;
        }
        int d = map_desirability_get(offset);
        return d < 0 ? '-' : (char) digit(d, 5);
    }
    int id = map_building_at(offset);
    building *b = id ? building_main(building_get(id)) : 0;
    if (!b || b->state != BUILDING_STATE_IN_USE) {
        if (strcmp(name, "water") == 0 && (letter == '.' || letter == 'm')) {
            if (map_terrain_is(offset, TERRAIN_FOUNTAIN_RANGE)) {
                return '+';
            }
        }
        return letter == 'h' || letter == 'H' || letter == 'g' ? '.' : letter;
    }
    if (strcmp(name, "fire") == 0) {
        return (char) digit(b->fire_risk, 10);
    }
    if (strcmp(name, "damage") == 0) {
        return (char) digit(b->damage_risk, 20);
    }
    if (strcmp(name, "problems") == 0) {
        return b->has_problem ? '!' : letter;
    }
    if (strcmp(name, "water") == 0) {
        if (b->house_size) {
            return b->has_water_access ? 'W' : b->has_well_access ? 'w' : '0';
        }
        return b->type == BUILDING_FOUNTAIN ? 'F' : b->type == BUILDING_RESERVOIR ? 'R' :
            b->type == BUILDING_WELL ? 'V' : 'b';
    }
    if (!b->house_size) {
        return letter == 'h' || letter == 'H' || letter == 'g' ? 'b' : letter;
    }
    if (b->house_population <= 0) {
        return 'v'; // a vacant lot
    }
    if (strcmp(name, "crime") == 0) {
        return (char) digit(100 - b->sentiment.house_happiness, 10);
    } else if (strcmp(name, "tax") == 0) {
        return b->house_tax_coverage ? 'T' : '0';
    } else if (strcmp(name, "market") == 0) {
        return (char) digit(b->data.house.num_foods, 1);
    } else if (strcmp(name, "religion") == 0) {
        return (char) digit(b->data.house.num_gods, 1);
    } else if (strcmp(name, "entertainment") == 0) {
        return (char) digit(b->data.house.entertainment, 10);
    } else if (strcmp(name, "education") == 0) {
        return (char) digit(b->data.house.education, 1);
    } else if (strcmp(name, "health") == 0) {
        return (char) digit(b->data.house.health, 1);
    }
    int access = house_service(b, name);
    return access < 0 ? '?' : (char) digit(access, 10);
}

static void grid_header(char *buf, size_t size, const screen_look *l)
{
    append(buf, size, "     ");
    for (int x = l->x0; x <= l->x1; x++) {
        append(buf, size, "%d", (x / 10) % 10);
    }
    append(buf, size, "\n     ");
    for (int x = l->x0; x <= l->x1; x++) {
        append(buf, size, "%d", x % 10);
    }
    append(buf, size, "\n");
}

static void grid(char *buf, size_t size, const screen_look *l, const char *overlay)
{
    int fit = overlay && strncmp(overlay, "fit_", 4) == 0 ? controls_type_named(overlay + 4) : 0;
    if (overlay && strcmp(overlay, "roads") == 0) {
        duty_roads_begin();
    }
    grid_header(buf, size, l);
    for (int y = l->y0; y <= l->y1; y++) {
        append(buf, size, "y%3d ", y);
        for (int x = l->x0; x <= l->x1; x++) {
            append(buf, size, "%c", fit ? controls_plot_char(fit, x, y) : overlay ? overlay_char(overlay, x, y) : holding_vanilla_tile_char(x, y));
        }
        append(buf, size, "\n");
    }
}

static const char *MAP_LEGEND =
    ". clear land, , clear land in a reservoir's range, m meadow, = road, # highway (not clear land), k marsh or beach, a aqueduct, / stairs up a cliff, ~ water, ^ rock, t trees, "
    "x ruin, h house, H house that will decline for lack of water, g house that needs better water to grow, W well, "
    "F fountain, R reservoir, P prefecture, E engineer, M market, G granary, S warehouse, D health, T temple, "
    "X forum/senate, f farm, I industry, b other building";

// ---- A building's info panel ----

static void house_panel(building *b, char *buf, size_t size)
{
    char reason[256];
    int id = holding_play_house_reason(b);
    const uint8_t *text = id >= 0 && id < 62 ? lang_get_string(127, 40 + id) : 0;
    snprintf(reason, sizeof(reason), "%s", text && text[0] ? (const char *) text : "");
    append(buf, size, "%s at (%d,%d), %dx%d: %d people (room for %d more). %s\n",
        say(29, b->subtype.house_level), b->x, b->y, b->house_size, b->house_size, b->house_population,
        b->house_population_room, reason);
    append(buf, size, "- Water: %s. Food kinds: %d. Tax collector: %s. Desirability here %d. Happiness %d.\n",
        b->has_water_access ? "fountain or reservoir" : b->has_well_access ? "a well only" : "none",
        b->data.house.num_foods, b->house_tax_coverage ? "yes" : "no", map_desirability_get(b->grid_offset),
        b->sentiment.house_happiness);
    static const char *SERVICES[] = { "temple_ceres", "temple_neptune", "temple_mercury", "temple_mars",
        "temple_venus", "theater", "amphitheater", "colosseum", "hippodrome", "school", "library", "academy",
        "barber", "bathhouse", "doctor", "hospital" };
    append(buf, size, "- Services that reach it (access 0-100):");
    int any = 0;
    for (size_t i = 0; i < sizeof(SERVICES) / sizeof(SERVICES[0]); i++) {
        int access = house_service(b, SERVICES[i]);
        if (access > 0) {
            append(buf, size, " %s %d;", SERVICES[i], access);
            any = 1;
        }
    }
    append(buf, size, any ? "\n" : " none\n");
    append(buf, size, "- Goods in the house:");
    any = 0;
    for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        if (b->resources[r] > 0) {
            append(buf, size, " %s %d;", good_name(r), b->resources[r]);
            any = 1;
        }
    }
    append(buf, size, any ? "\n" : " none\n");
}

static void stores_one(building *b, char *buf, size_t size);

static int building_panel(const screen_look *l, char *buf, size_t size)
{
    if (!map_grid_is_inside(l->x0, l->y0, 1)) {
        append(buf, size, "(%d,%d) is off the map.\n", l->x0, l->y0);
        return 1;
    }
    int offset = map_grid_offset(l->x0, l->y0);
    int id = map_building_at(offset);
    building *b = id ? building_main(building_get(id)) : 0;
    if (!b || b->state == BUILDING_STATE_UNUSED) {
        append(buf, size, "Tile (%d,%d): no building; the map shows '%c'. Desirability %d.\n", l->x0, l->y0,
            holding_vanilla_tile_char(l->x0, l->y0), map_desirability_get(offset));
        return 1;
    }
    if (b->state == BUILDING_STATE_RUBBLE) {
        append(buf, size, "Tile (%d,%d): the ruins of a building.\n", l->x0, l->y0);
        return 1;
    }
    if (b->house_size) {
        house_panel(b, buf, size);
        return 1;
    }
    if (b->type == BUILDING_WAREHOUSE || b->type == BUILDING_GRANARY) {
        stores_one(b, buf, size);
        return 1;
    }
    const model_building *m = model_get_building(b->type);
    int s = b->size ? b->size : 1;
    append(buf, size, "%s at (%d,%d), %dx%d: workers %d/%d, fire risk %d, damage %d, %s%s.\n",
        building_name(b->type), b->x, b->y, s, s, b->num_workers, m ? m->laborers : 0, b->fire_risk,
        b->damage_risk, b->has_road_access ? "on a road" : "NO ROAD ACCESS", b->has_problem ? ", has a problem" : "");
    int any = 0;
    for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        if (b->resources[r] > 0) {
            append(buf, size, "%s %s %d", any ? ";" : "- Holds:", good_name(r), b->resources[r]);
            any = 1;
        }
    }
    if (any) {
        append(buf, size, "\n");
    }
    return 1;
}

// ---- Stores ----

static const char *STATE_NAMES[] = { "refuses", "accepts", "gets", "keeps" };

static void stores_one(building *b, char *buf, size_t size)
{
    const model_building *m = model_get_building(b->type);
    append(buf, size, "%s %d at (%d,%d), workers %d/%d. Holds:", b->type == BUILDING_GRANARY ? "Granary" :
        "Warehouse", b->storage_id, b->x, b->y, b->num_workers, m ? m->laborers : 0);
    int any = 0;
    for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        int amount = building_storage_get_amount(b, r);
        if (amount > 0) {
            append(buf, size, " %s %d;", good_name(r), amount);
            any = 1;
        }
    }
    append(buf, size, any ? "\n" : " nothing\n");
    // Orders: the goods whose setting is not the usual "accepts"
    append(buf, size, "- Orders:");
    any = 0;
    for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        if (b->type == BUILDING_GRANARY && !resource_is_food(r)) {
            continue;
        }
        building_storage_state state = building_storage_get_state(b, r, 0);
        if (state != BUILDING_STORAGE_STATE_ACCEPTING && (int) state >= 0 &&
            state < BUILDING_STORAGE_STATE_MAX) {
            append(buf, size, " %s %s;", STATE_NAMES[state], good_name(r));
            any = 1;
        }
    }
    append(buf, size, any ? " accepts everything else\n" : " accepts everything\n");
}

static int stores(const screen_look *l, char *buf, size_t size)
{
    if (l->has_tile) {
        int id = map_grid_is_inside(l->x0, l->y0, 1) ? map_building_at(map_grid_offset(l->x0, l->y0)) : 0;
        building *b = id ? building_main(building_get(id)) : 0;
        if (!b || (b->type != BUILDING_WAREHOUSE && b->type != BUILDING_GRANARY)) {
            append(buf, size, "No warehouse or granary at (%d,%d).\n", l->x0, l->y0);
            return 1;
        }
        stores_one(b, buf, size);
        return 1;
    }
    int n = 0;
    for (int i = 1; i < building_count(); i++) {
        building *b = building_get(i);
        if (b->state == BUILDING_STATE_IN_USE && (b->type == BUILDING_WAREHOUSE || b->type == BUILDING_GRANARY)) {
            stores_one(b, buf, size);
            n++;
        }
    }
    if (!n) {
        append(buf, size, "The city has no warehouse or granary.\n");
    }
    return 1;
}

// ---- The empire map's trade routes ----

static int routes(char *buf, size_t size)
{
    append(buf, size, "Empire map, trade cities (open or not; what each buys and sells: traded so far this "
        "year / the most it will a year):\n");
    int n = 0;
    for (int i = 0; i < empire_city_get_array_size(); i++) {
        empire_city *c = empire_city_get(i);
        if (!c || !c->in_use || (c->type != EMPIRE_CITY_TRADE && c->type != EMPIRE_CITY_FUTURE_TRADE)) {
            continue;
        }
        n++;
        const uint8_t *name = empire_city_get_name(c);
        append(buf, size, "- %s (%s route): %s.", name ? (const char *) name : "a city",
            c->is_sea_trade ? "sea" : "land", c->type == EMPIRE_CITY_FUTURE_TRADE ? "not yet open to trade" :
            c->is_open ? "open" : "closed");
        if (c->type == EMPIRE_CITY_TRADE && !c->is_open) {
            append(buf, size, " Opening it costs %u Dn.", c->cost_to_open);
        }
        for (int buying = 0; buying < 2; buying++) {
            int any = 0;
            for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
                if (!(buying ? c->buys_resource[r] : c->sells_resource[r])) {
                    continue;
                }
                append(buf, size, "%s %s %d/%d", any ? "," : buying ? " Buys:" : " Sells:", good_name(r),
                    trade_route_traded(c->route_id, r, buying), trade_route_limit(c->route_id, r, buying));
                any = 1;
            }
            if (any) {
                append(buf, size, ".");
            }
        }
        append(buf, size, "\n");
    }
    if (!n) {
        append(buf, size, "- No trade cities on this empire map.\n");
        return 1;
    }
    append(buf, size, "Prices (Rome's, by land: we pay to import / we get for an export):");
    for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        if (empire_can_import_resource_potentially(r) || empire_can_export_resource_potentially(r)) {
            append(buf, size, " %s %d/%d;", good_name(r), trade_price_buy(r, 1), trade_price_sell(r, 1));
        }
    }
    append(buf, size, "\n");
    return 1;
}

// ---- One look ----

int screens_render(const screen_look *in, char *buf, size_t size)
{
    size_t before = strlen(buf);
    screen_look l = *in;
    switch (l.kind) {
        case SCREEN_ADVISOR:
            if (!advisor(l.name, buf, size)) {
                return 0;
            }
            break;
        case SCREEN_OVERLAY:
        case SCREEN_MAP:
            default_rect(&l);
            screens_clamp_rect(&l, map_grid_width(), map_grid_height());
            if (l.kind == SCREEN_MAP) {
                append(buf, size, "Map, x %d-%d, y %d-%d (rows start with y; the header gives x, tens then units). "
                    "Legend: %s.\n", l.x0, l.x1, l.y0, l.y1, MAP_LEGEND);
                grid(buf, size, &l, 0);
            } else if (strncmp(l.name, "fit_", 4) == 0) {
                int type = controls_type_named(l.name + 4);
                if (!type) {
                    append(buf, size, "The game offers no building called '%s' here.\n", l.name + 4);
                    break;
                }
                append(buf, size, "Plots for %s (%dx%d, %d Dn, %d workers, desirability %d within %d tiles), x %d-%d, y %d-%d. Legend, for its "
                    "north corner: 0 fits, 1-9 fits after clearing that many tiles of trees (9 or more), . does not fit.\n", l.name + 4,
                    holding_vanilla_size(type), holding_vanilla_size(type), model_get_building(type)->cost, model_get_building(type)->laborers,
                    model_get_building(type)->desirability_value, model_get_building(type)->desirability_range, l.x0, l.x1, l.y0, l.y1);
                grid(buf, size, &l, l.name);
            } else {
                append(buf, size, "Overlay %s, x %d-%d, y %d-%d. Legend: %s; other tiles as on the map (= road, "
                    "b building, v vacant lot, ~ water, t trees, . clear).\n", l.name, l.x0, l.x1, l.y0, l.y1,
                    overlay_legend(l.name));
                grid(buf, size, &l, l.name);
            }
            break;
        case SCREEN_BUILDING:
            building_panel(&l, buf, size);
            break;
        case SCREEN_STORES:
            stores(&l, buf, size);
            break;
        case SCREEN_ROUTES:
            routes(buf, size);
            break;
        case SCREEN_SITES:
            if (strcmp(l.name, "why") == 0) {
                duty_why(l.what, l.x0, l.y0, buf, size);
            } else if (strcmp(l.name, "idle") == 0) {
                duty_idle(buf, size);
            } else if (strcmp(l.name, "chain") == 0) {
                resource_type good = RESOURCE_NONE;
                for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX && good == RESOURCE_NONE; r++) {
                    char low[32];
                    lower(good_name(r), low, sizeof(low));
                    good = strcmp(low, l.what) == 0 ? r : RESOURCE_NONE;
                }
                if (good == RESOURCE_NONE) {
                    append(buf, size, "No good called '%s'.\n", l.what);
                } else {
                    screens_chain_status(good, buf, size);
                }
            } else {
                controls_sites(l.what, l.has_tile, l.x0, l.y0, buf, size);
            }
            break;
        default:
            return 0;
    }
    return (int) (strlen(buf) - before);
}
