#include "fork/spy.h"

#include "building/count.h"
#include "city/finance.h"
#include "city/population.h"
#include "city/ratings.h"
#include "city/resource.h"
#include "city/warning.h"
#include "core/encoding.h"
#include "core/log.h"
#include "core/random.h"
#include "empire/trade_route.h"
#include "figure/formation.h"
#include "figure/formation_legion.h"
#include "fork/attack.h"
#include "fork/conquest.h"
#include "fork/expedition.h"
#include "fork/features.h"
#include "fork/opponent_city.h"
#include "fork/opponent_ledger.h"
#include "fork/opponent_state.h"
#include "fork/duel.h"
#include "fork/visit.h"
#include "game/resource.h"
#include "game/time.h"
#include "graphics/window.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

static int forced = -1;
static fork_spy_facts seen; // while his city is open

void fork_spy_force(int caught)
{
    forced = caught;
}

// only looks at the game's current random number, so the city's own course is the same with a spy
static int is_caught(void)
{
    return forced >= 0 ? forced : fork_opponent_spy_caught(random_byte());
}

// units sold on all routes in the last full year, or this year if there is none
static int sold(int resource)
{
    int units = 0, year = trade_route_get_history_years_stored() ? 1 : 0;
    for (int route = 1; route < trade_route_count(); route++) {
        if (trade_route_is_valid(route)) {
            int there = trade_route_history_traded(route, resource, 1, year);
            units += there > 0 ? there : 0; // -1 on a route that was closed
        }
    }
    return units;
}

void fork_spy_look(fork_spy_facts *facts)
{
    memset(facts, 0, sizeof(*facts));
    int morale = 0;
    for (int i = 1; i < formation_count(); i++) {
        const formation *m = formation_get(i);
        int men = m->in_use && m->is_legion ? formation_legion_count_alive_soldiers(i) : 0;
        if (!men) {
            continue;
        }
        if (m->in_distant_battle) {
            facts->legions_away++;
            facts->men_away += men;
        } else {
            facts->home[fork_attack_kind_of_fort(m->figure_type)] += men;
            facts->men_home += men;
            morale += men * m->morale;
        }
    }
    facts->morale = facts->men_home ? morale / facts->men_home : 0;
    facts->forts = building_count_total(BUILDING_MENU_FORT);
    facts->towers = building_count_total(BUILDING_TOWER);
    facts->gatehouses = building_count_total(BUILDING_GATEHOUSE);
    facts->treasury = city_finance_treasury();
    facts->food_months = city_resource_food_supply_months();
    facts->people = city_population();
    int most = 0, second = 0;
    for (int r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        int units = sold(r);
        if (units > most) {
            second = most;
            facts->goods[1] = facts->goods[0];
            most = units;
            facts->goods[0] = r;
        } else if (units > second) {
            second = units;
            facts->goods[1] = r;
        }
    }
}

static void add(char *text, size_t size, const char *more)
{
    size_t length = strlen(text);
    snprintf(text + length, size - length, "%s", more);
}

static void add_number(char *text, size_t size, int number, const char *one, const char *many)
{
    char more[60];
    if (number) {
        snprintf(more, sizeof(more), "%d %s", number, number == 1 ? one : many);
    } else {
        snprintf(more, sizeof(more), "no %s", many);
    }
    add(text, size, more);
}

static void good_name(int resource, char *name, int size)
{
    encoding_to_utf8(resource_get_data(resource)->text, name, size, 0);
    if (isupper((unsigned char) *name)) {
        *name = (char) tolower((unsigned char) *name);
    }
}

static int about(int number)
{
    int step = number < 1000 ? 50 : number < 10000 ? 100 : 1000;
    return (number + step / 2) / step * step;
}

static void add_goods(char *text, size_t size, const int *goods, const char *none)
{
    char first[60], second[60], more[200];
    if (!goods[0]) {
        add(text, size, none);
        return;
    }
    good_name(goods[0], first, sizeof(first));
    if (goods[1]) {
        good_name(goods[1], second, sizeof(second));
        snprintf(more, sizeof(more), "Most of what it sells is %s and %s.", first, second);
    } else {
        snprintf(more, sizeof(more), "All it sells is %s.", first);
    }
    add(text, size, more);
}

static const char *morale_words(int morale)
{
    return morale < 20 ? "They are close to running away." : morale < 40 ? "Their courage is low." :
        morale < 60 ? "Their courage is fair." : morale < 80 ? "Their courage is good." : "They fear nobody.";
}

// where: how the text calls the city; next: what stands between its parts
static void write_report(char *text, size_t size, const fork_spy_facts *f, const char *where, const char *next)
{
    static const char *names[FORK_SPY_KINDS][2] = { { "", "" }, { "legionary", "legionaries" },
        { "infantryman", "infantrymen" }, { "javelin thrower", "javelin throwers" }, { "horseman", "horsemen" },
        { "archer", "archers" } };
    char more[200];
    if (f->men_home) {
        snprintf(text, size, "In %s %s ready to fight: ", where, f->men_home == 1 ? "stands one soldier" : "stand");
        if (f->men_home > 1) {
            snprintf(text, size, "In %s stand %d soldiers ready to fight: ", where, f->men_home);
        }
        const char *comma = "";
        for (int kind = 1; kind < FORK_SPY_KINDS; kind++) {
            if (f->home[kind]) {
                add(text, size, comma);
                add_number(text, size, f->home[kind], names[kind][0], names[kind][1]);
                comma = ", ";
            }
        }
        add(text, size, ". ");
        add(text, size, morale_words(f->morale));
    } else {
        snprintf(text, size, "In %s stands not one soldier.", where);
    }
    if (f->legions_away) {
        add(text, size, " Away from the city: ");
        add_number(text, size, f->legions_away, "legion", "legions");
        add(text, size, " with ");
        add_number(text, size, f->men_away, "man.", "men.");
    } else {
        add(text, size, " No legion is away.");
    }
    add(text, size, next);
    add(text, size, "Its defences: ");
    add_number(text, size, f->forts, "fort, ", "forts, ");
    add_number(text, size, f->towers, "tower and ", "towers and ");
    add_number(text, size, f->gatehouses, "gatehouse.", "gatehouses.");
    add(text, size, next);
    snprintf(more, sizeof(more), "About %d people live there, with food in store for ", about(f->people));
    add(text, size, more);
    if (f->food_months > 0) {
        add_number(text, size, f->food_months, "month. ", "months. ");
    } else {
        add(text, size, "less than a month. ");
    }
    snprintf(more, sizeof(more), f->treasury < 0 ? "Its debts are about %d Dn. " : "Its treasury holds about %d Dn. ",
        about(f->treasury < 0 ? -f->treasury : f->treasury));
    add(text, size, more);
    add_goods(text, size, f->goods, "It sells nothing.");
}

static int is_on(void)
{
    return fork_features.opponent && fork_opponent_city_id() && !fork_visit_active();
}

int fork_spy_can_send(void)
{
    return is_on() && !fork_opponent_spy.away && !fork_conquest_over();
}

int fork_spy_send(void)
{
    if (!fork_spy_can_send()) {
        return 0;
    }
    if (city_finance_out_of_money()) {
        city_warning_show(WARNING_OUT_OF_MONEY, NEW_WARNING_SLOT);
        return 0;
    }
    city_finance_process_sundry(FORK_SPY_PRICE);
    fork_opponent_spy.away = 1;
    fork_opponent_spy.months_left = FORK_OPPONENT_SPY_MONTHS;
    return 1;
}

void fork_spy_on_month_end(void)
{
    if (fork_opponent_spy.away && fork_opponent_spy.months_left > 0) {
        fork_opponent_spy.months_left--;
    }
}

static int look(void)
{
    fork_spy_look(&seen);
    return 0; // nothing changed: his city is not saved
}

void fork_spy_on_frame(void)
{
    if (!fork_opponent_spy.away || fork_opponent_spy.months_left || !is_on() || fork_duel_rests() ||
        !window_is(WINDOW_CITY)) {
        return;
    }
    char title[150], text[1000];
    const char *name = fork_opponent_city_name();
    if (is_caught()) {
        fork_opponent_spy.caught++;
        fork_opponent_spy.caught_year = game_time_year();
        fork_opponent_spy.caught_month = game_time_month();
        fork_opponent_event_add(FORK_OPPONENT_EVENT_RIVAL_SPY_CAUGHT, 0, 0, 0, 0);
        snprintf(title, sizeof(title), "Your spy is caught");
        snprintf(text, sizeof(text), "Your spy was seized in %s and brings no report. The governor of %s knows who sent "
            "him.", name, name);
    } else {
        if (fork_visit_quietly(0, look) < 0) {
            log_error("Spy: the opponent's city could not be opened, he tries again next month", 0, 0);
            fork_opponent_spy.months_left = 1;
            return;
        }
        snprintf(title, sizeof(title), "Your spy reports from %s", name);
        write_report(text, sizeof(text), &seen, name, " @P ");
    }
    fork_opponent_spy.away = 0;
    fork_expedition_post(title, text);
}

// in his city
static int pay(void)
{
    if (city_finance_treasury() < FORK_SPY_PRICE) {
        return 0;
    }
    city_finance_process_sundry(FORK_SPY_PRICE);
    return 1;
}

int fork_spy_his_pay(int *caught)
{
    if (!is_on()) {
        return FORK_SPY_NOT_NOW;
    }
    *caught = is_caught();
    fork_opponent_ledger_cause("spy");
    int paid = fork_visit_quietly(0, pay);
    return paid > 0 ? 1 : paid < 0 ? FORK_SPY_NO_CITY : FORK_SPY_NO_MONEY;
}

int fork_spy_his_report(int caught, char *text, size_t size)
{
    *text = 0;
    if (caught) {
        char letter[300];
        snprintf(letter, sizeof(letter), "Your prefects have seized a stranger who was counting your soldiers and your "
            "granaries. He was sent by the governor of %s, who learns nothing from him.", fork_opponent_city_name());
        fork_expedition_post("A spy is caught in your city", letter);
        return 0;
    }
    fork_spy_facts facts;
    fork_spy_look(&facts);
    write_report(text, size, &facts, "the rival's city", " ");
    return 1;
}

int fork_spy_his(char *text, size_t size)
{
    *text = 0;
    int caught, paid = fork_spy_his_pay(&caught);
    return paid <= 0 ? paid : fork_spy_his_report(caught, text, size) ? 1 : FORK_SPY_CAUGHT;
}

void fork_spy_neighbour(char *text, size_t size)
{
    fork_spy_facts facts;
    fork_spy_look(&facts);
    snprintf(text, size, "The rival's city, as its neighbours know it: culture %d, prosperity %d, peace %d, the Emperor's "
        "favour %d. It has %s. ", city_rating_culture(), city_rating_prosperity(), city_rating_peace(),
        city_rating_favor(), facts.forts ? "forts, but nobody here knows how many men are in them" : "no forts");
    add_goods(text, size, facts.goods, "It sells nothing.");
}
