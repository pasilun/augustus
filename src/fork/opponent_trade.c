#include "fork/opponent_trade.h"

#include "fork/opponent_ledger.h"

#include "city/finance.h"
#include "core/encoding.h"
#include "empire/city.h"
#include "empire/trade_prices.h"
#include "empire/trade_route.h"
#include "fork/expedition.h"
#include "fork/features.h"
#include "fork/opponent_city.h"
#include "fork/simulate.h"
#include "fork/visit.h"
#include "graphics/window.h"

#include <stdio.h>

#define MIN_PRICE 500

static int price_to_pay;

static const empire_city *city_of(int route_id)
{
    int id = route_id > 0 && trade_route_is_valid(route_id) ? empire_city_get_for_trade_route(route_id) : 0;
    const empire_city *city = id ? empire_city_get(id) : 0;
    return city && city->in_use && city->type == EMPIRE_CITY_TRADE && city->is_open ? city : 0;
}

static int trades(const empire_city *city, int resource, int buying)
{
    return buying ? city->buys_resource[resource] : city->sells_resource[resource];
}

// what the withheld goods of one kind are worth: half a year's amount, for a squeeze (half of twelve months) as for a
// blockade (all of six)
static int worth(const empire_city *city, int resource)
{
    int sum = 0;
    for (int buying = 0; buying < 2; buying++) {
        if (trades(city, resource, buying)) {
            int limit = trade_route_limit(city->route_id, resource, buying);
            int price = buying ? trade_price_sell(resource, !city->is_sea_trade) :
                trade_price_buy(resource, !city->is_sea_trade);
            sum += (limit - limit / 2) * price;
        }
    }
    return sum;
}

// @return the price, or 0 if there is nothing to withhold
static int price_of(int kind, const empire_city *city, int resource)
{
    int sum = 0;
    if (kind == FORK_OPPONENT_TRADE_SQUEEZE) {
        sum = resource >= RESOURCE_MIN && resource < RESOURCE_MAX ? worth(city, resource) : 0;
    } else if (kind == FORK_OPPONENT_TRADE_BLOCKADE) {
        for (int r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
            sum += worth(city, r);
        }
    }
    int price = (sum / 4 + 50) / 100 * 100;
    return !sum ? 0 : (price < MIN_PRICE ? MIN_PRICE : price) * fork_opponent_trade_price_factor();
}

static int may_move(void)
{
    return fork_features.opponent && fork_opponent_city_id() && !fork_visit_active() &&
        !fork_opponent_trade.kind;
}

// in his city
static int pay(void)
{
    if (city_finance_treasury() < price_to_pay) {
        return 0;
    }
    city_finance_process_sundry(price_to_pay);
    return price_to_pay;
}

static void city_name(char *name, int size, const empire_city *city)
{
    encoding_to_utf8(empire_city_get_name(city), name, size, 0);
}

static void post(int over)
{
    const empire_city *city = city_of(fork_opponent_trade.route_id);
    if (!city) {
        return; // the route is gone meanwhile
    }
    char name[100], good[100] = "", title[150], text[500];
    city_name(name, sizeof(name), city);
    int squeeze = fork_opponent_trade.kind == FORK_OPPONENT_TRADE_SQUEEZE, r = fork_opponent_trade.resource;
    if (squeeze) {
        encoding_to_utf8(resource_get_data(r)->text, good, sizeof(good), 0);
    }
    if (over) {
        snprintf(title, sizeof(title), "%s trades freely again", name);
        if (squeeze) {
            snprintf(text, sizeof(text), "The gold of the governor of %s is spent. The merchants of %s again trade "
                "the full amount with you: %s.", fork_opponent_city_name(), name, good);
        } else {
            snprintf(text, sizeof(text), "The gold of the governor of %s is spent. The road to %s is open, and its "
                "merchants come to you as before.", fork_opponent_city_name(), name);
        }
    } else {
        if (squeeze) {
            snprintf(title, sizeof(title), "%s turns from you", name);
            snprintf(text, sizeof(text), "The governor of %s has bribed the merchants of %s. Starting in %d "
                "months, for %d months, they will trade only half as much of one good with you: %s.", fork_opponent_city_name(),
                name, FORK_OPPONENT_TRADE_NOTICE_MONTHS, FORK_OPPONENT_TRADE_SQUEEZE_MONTHS, good);
        } else {
            snprintf(title, sizeof(title), "The way to %s closes", name);
            snprintf(text, sizeof(text), "The governor of %s has bribed the merchants of %s. In %d months they will "
                "stop all trade with you, for %d months. Your trade route remains yours.", fork_opponent_city_name(),
                name, FORK_OPPONENT_TRADE_NOTICE_MONTHS, FORK_OPPONENT_TRADE_BLOCKADE_MONTHS);
        }
    }
    fork_expedition_post(title, text);
}

int fork_opponent_trade_move(int kind, int route_id, int resource)
{
    if (!may_move()) {
        return FORK_OPPONENT_TRADE_NOT_NOW;
    }
    const empire_city *city = city_of(route_id);
    int price = city ? price_of(kind, city, resource) : 0;
    if (!price) {
        return FORK_OPPONENT_TRADE_NO_TRADE;
    }
    price_to_pay = price;
    fork_opponent_ledger_cause(kind == FORK_OPPONENT_TRADE_SQUEEZE ? "squeeze" : "blockade");
    int paid = fork_visit_quietly(0, pay);
    if (paid <= 0) {
        return paid < 0 ? FORK_OPPONENT_TRADE_NO_CITY : FORK_OPPONENT_TRADE_NO_MONEY;
    }
    fork_opponent_trade_begin(kind, route_id, kind == FORK_OPPONENT_TRADE_SQUEEZE ? resource : RESOURCE_NONE);
    post(0);
    return price;
}

int fork_opponent_trade_options(fork_opponent_trade_option *options, int max)
{
    int count = 0;
    for (int route_id = 1; may_move() && route_id < trade_route_count(); route_id++) {
        const empire_city *city = city_of(route_id);
        if (!city) {
            continue;
        }
        for (int r = RESOURCE_NONE; r < RESOURCE_MAX; r++) { // the blockade first
            int kind = r == RESOURCE_NONE ? FORK_OPPONENT_TRADE_BLOCKADE : FORK_OPPONENT_TRADE_SQUEEZE;
            int price = price_of(kind, city, r);
            if (price && count < max) {
                options[count++] = (fork_opponent_trade_option) { kind, route_id, r, price };
            }
        }
    }
    return count;
}

int fork_opponent_trade_best_export(int *route_id, int *resource)
{
    int most = 0, year = trade_route_get_history_years_stored() ? 1 : 0;
    for (int route = 1; route < trade_route_count(); route++) {
        const empire_city *city = city_of(route);
        if (!city || !trade_route_was_open(route, year)) {
            continue;
        }
        for (int r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
            int earned = city->buys_resource[r] ? trade_route_history_traded(route, r, 1, year) *
                trade_price_sell(r, !city->is_sea_trade) : 0;
            if (earned > most) {
                most = earned;
                *route_id = route;
                *resource = r;
            }
        }
    }
    return most;
}

void fork_opponent_trade_on_frame(void)
{
    int after = fork_features.opponent_trade_after_months;
    if (!after || !may_move() || fork_opponent_trade.tried || fork_opponent_trade.clock < after ||
        fork_simulate_requested() || !window_is(WINDOW_CITY)) {
        return;
    }
    int route_id, resource;
    int paid = fork_opponent_trade_best_export(&route_id, &resource) ?
        fork_opponent_trade_move(FORK_OPPONENT_TRADE_SQUEEZE, route_id, resource) : FORK_OPPONENT_TRADE_NO_TRADE;
    fork_opponent_trade.tried = 1;
    if (paid <= 0) {
        fork_opponent_trade.tried = 0;
        fork_opponent_trade.clock--; // again next month
    }
}

void fork_opponent_trade_on_month_end(void)
{
    if (!fork_features.opponent || !fork_opponent_city_id()) {
        return;
    }
    int notice = fork_opponent_trade.notice, over = fork_opponent_trade_month();
    if (over || (fork_opponent_trade.kind && notice && !fork_opponent_trade.notice)) {
        fork_opponent_event_add(over ? FORK_OPPONENT_EVENT_TRADE_ENDED : FORK_OPPONENT_EVENT_TRADE_BEGUN,
            fork_opponent_trade.kind, fork_opponent_trade.route_id, fork_opponent_trade.resource, 0);
    }
    if (over) {
        post(1);
        fork_opponent_trade.kind = FORK_OPPONENT_TRADE_NONE;
    }
}
