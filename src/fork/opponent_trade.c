#include "fork/conquest.h"
#include "fork/opponent_trade.h"

#include "fork/opponent_ledger.h"

#include "city/finance.h"
#include "city/warning.h"
#include "core/encoding.h"
#include "empire/city.h"
#include "empire/trade_prices.h"
#include "empire/trade_route.h"
#include "fork/expedition.h"
#include "fork/features.h"
#include "fork/duel.h"
#include "fork/opponent_city.h"
#include "fork/opponent_mind.h"
#include "fork/simulate.h"
#include "fork/visit.h"
#include "game/time.h"
#include "graphics/window.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

// @return the plain price, or 0 if there is nothing to withhold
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
    return !sum ? 0 : price < MIN_PRICE ? MIN_PRICE : price;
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
    int price = city ? price_of(kind, city, resource) * fork_opponent_trade_price_factor() : 0;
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

// on the open routes of the city in memory, at so many times the plain price
static int list_options(fork_opponent_trade_option *options, int max, int factor)
{
    int count = 0;
    for (int route_id = 1; route_id < trade_route_count(); route_id++) {
        const empire_city *city = city_of(route_id);
        if (!city) {
            continue;
        }
        for (int r = RESOURCE_NONE; r < RESOURCE_MAX; r++) { // the blockade first
            int kind = r == RESOURCE_NONE ? FORK_OPPONENT_TRADE_BLOCKADE : FORK_OPPONENT_TRADE_SQUEEZE;
            int price = price_of(kind, city, r) * factor;
            if (price && count < max) {
                options[count++] = (fork_opponent_trade_option) { kind, route_id, r, price };
            }
        }
    }
    return count;
}

int fork_opponent_trade_options(fork_opponent_trade_option *options, int max)
{
    return may_move() ? list_options(options, max, fork_opponent_trade_price_factor()) : 0;
}

// what the city sold there last year, in Dn; this year if there is no last one
static int earned_with(const empire_city *city, int resource)
{
    int year = trade_route_get_history_years_stored() ? 1 : 0;
    return city->buys_resource[resource] && trade_route_was_open(city->route_id, year) ?
        trade_route_history_traded(city->route_id, resource, 1, year) * trade_price_sell(resource, !city->is_sea_trade) : 0;
}

int fork_opponent_trade_best_export(int *route_id, int *resource)
{
    int most = 0;
    for (int route = 1; route < trade_route_count(); route++) {
        const empire_city *city = city_of(route);
        for (int r = RESOURCE_MIN; city && r < RESOURCE_MAX; r++) {
            int earned = earned_with(city, r);
            if (earned > most) {
                most = earned;
                *route_id = route;
                *resource = r;
            }
        }
    }
    return most;
}

// ---- the player's own moves ----

static fork_trade_mark mark_to_set;

// in his city
static int set_mark(void)
{
    fork_trade_marked = mark_to_set;
    return 1;
}

// his city follows the player's move as soon as it can be opened; if it is in use, again next month
static void carry_mark(void)
{
    static int tried = -1;
    int holds = fork_player_trade_holds();
    if (!fork_opponent_city_id() || fork_player_trade.applied == holds || fork_visit_active() || fork_duel_rests() ||
        !window_is(WINDOW_CITY) || tried == game_time_total_months()) {
        return;
    }
    memset(&mark_to_set, 0, sizeof(mark_to_set));
    if (holds) {
        mark_to_set.kind = fork_player_trade.move.kind;
        mark_to_set.route_id = fork_player_trade.move.route_id;
        mark_to_set.resource = fork_player_trade.move.resource;
    }
    tried = game_time_total_months();
    fork_opponent_ledger_cause(holds ? "his trade is hurt" : "his trade is free");
    if (fork_visit_quietly(0, set_mark) > 0) { // the player's city is read again with it, as it was
        fork_player_trade.applied = holds;
        tried = -1;
    }
}

void fork_player_trade_forget_mark(void)
{
    fork_player_trade.applied = -1;
}

int fork_player_trade_can_move(void)
{
    return !fork_conquest_over() && fork_features.opponent && fork_opponent_city_id() && !fork_visit_active() && !fork_player_trade.move.kind &&
        !fork_player_trade.applied;
}

int fork_player_trade_months_left(void)
{
    return fork_player_trade.move.kind ? fork_player_trade.move.notice + fork_player_trade.move.months_left : 0;
}

typedef struct {
    fork_opponent_trade_option move;
    int earned; // with this good there last year; 0 for a blockade
} known_option;

static int more_worth(const void *a, const void *b)
{
    const known_option *one = a, *other = b;
    const fork_opponent_trade_option *first = &one->move, *second = &other->move;
    int by_earned = other->earned - one->earned, by_price = second->price - first->price;
    return by_earned ? by_earned : by_price ? by_price : first->route_id != second->route_id ? first->route_id - second->route_id :
        first->resource - second->resource;
}

static void small_letters(char *text)
{
    if (isupper((unsigned char) *text)) {
        *text = (char) tolower((unsigned char) *text);
    }
}

void fork_player_trade_write_known(cJSON *root)
{
    static fork_opponent_trade_option found[200];
    static known_option options[200];
    int all = list_options(found, 200, 1), count = 0, blockades = 0, left[3] = { 0 }, route, resource;
    int sells = fork_opponent_trade_best_export(&route, &resource) > 0;
    for (int i = 0; i < all; i++) {
        int blockade = found[i].kind == FORK_OPPONENT_TRADE_BLOCKADE;
        int earned = blockade ? 0 : earned_with(city_of(found[i].route_id), found[i].resource);
        if (blockade || earned > 0 || !sells) { // half of a good he doesn't sell hurts nobody
            options[count++] = (known_option) { found[i], earned };
            blockades += blockade;
        }
    }
    qsort(options, count, sizeof(options[0]), more_worth);
    // the four goods he earns most with and the two dearest routes, or more of one if there are fewer of the other
    left[FORK_OPPONENT_TRADE_BLOCKADE] = blockades < 2 ? blockades : 2;
    left[FORK_OPPONENT_TRADE_SQUEEZE] = FORK_PLAYER_TRADE_CHOICES - left[FORK_OPPONENT_TRADE_BLOCKADE];
    if (count - blockades < left[FORK_OPPONENT_TRADE_SQUEEZE]) {
        left[FORK_OPPONENT_TRADE_BLOCKADE] = FORK_PLAYER_TRADE_CHOICES - (count - blockades);
    }
    cJSON *trades = cJSON_AddArrayToObject(root, "trades"), *routes = cJSON_AddArrayToObject(root, "routes");
    for (int kind = FORK_OPPONENT_TRADE_SQUEEZE; kind <= FORK_OPPONENT_TRADE_BLOCKADE; kind++) {
        for (int i = 0; i < count; i++) {
            if (options[i].move.kind != kind || left[kind]-- <= 0) {
                continue;
            }
            char good[FORK_TRADE_NAME] = "";
            if (kind == FORK_OPPONENT_TRADE_SQUEEZE) {
                encoding_to_utf8(resource_get_data(options[i].move.resource)->text, good, sizeof(good), 0);
                small_letters(good);
            }
            cJSON *trade = cJSON_CreateObject();
            cJSON_AddNumberToObject(trade, "kind", kind);
            cJSON_AddNumberToObject(trade, "route", options[i].move.route_id);
            cJSON_AddNumberToObject(trade, "resource", options[i].move.resource);
            cJSON_AddNumberToObject(trade, "price", options[i].move.price);
            cJSON_AddStringToObject(trade, "good", good);
            cJSON_AddItemToArray(trades, trade);
        }
    }
    for (int route_id = 1; route_id < trade_route_count(); route_id++) {
        const empire_city *city = city_of(route_id);
        if (city) {
            char name[FORK_TRADE_NAME];
            city_name(name, sizeof(name), city);
            cJSON *route = cJSON_CreateObject();
            cJSON_AddNumberToObject(route, "route", route_id);
            cJSON_AddStringToObject(route, "city", name);
            cJSON_AddItemToArray(routes, route);
        }
    }
}

static int number_in(const cJSON *object, const char *key)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, key);
    return cJSON_IsNumber(item) ? item->valueint : 0;
}

static void text_in(const cJSON *object, const char *key, char *text, int size)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, key);
    snprintf(text, size, "%s", cJSON_IsString(item) ? item->valuestring : "");
}

static void route_city(const cJSON *known, int route_id, char *name, int size)
{
    const cJSON *route;
    *name = 0;
    cJSON_ArrayForEach(route, cJSON_GetObjectItemCaseSensitive(known, "routes")) {
        if (number_in(route, "route") == route_id) {
            text_in(route, "city", name, size);
        }
    }
}

void fork_player_trade_route_city(int route_id, char *name, int size)
{
    cJSON *known = fork_opponent_mind_read_means();
    route_city(known, route_id, name, size);
    cJSON_Delete(known);
    if (!*name && route_id == fork_player_trade.move.route_id) {
        snprintf(name, size, "%s", fork_player_trade.city);
    }
}

int fork_player_trade_choices(fork_player_trade_choice *choices)
{
    if (!fork_player_trade_can_move()) {
        return 0;
    }
    int count = 0, factor = fork_trade_price_factor(&fork_player_trade.move);
    cJSON *known = fork_opponent_mind_read_means();
    const cJSON *trade;
    cJSON_ArrayForEach(trade, cJSON_GetObjectItemCaseSensitive(known, "trades")) {
        if (count == FORK_PLAYER_TRADE_CHOICES) {
            break;
        }
        fork_player_trade_choice *choice = &choices[count++];
        choice->move = (fork_opponent_trade_option) { number_in(trade, "kind"), number_in(trade, "route"),
            number_in(trade, "resource"), number_in(trade, "price") * factor };
        text_in(trade, "good", choice->good, sizeof(choice->good));
        route_city(known, choice->move.route_id, choice->city, sizeof(choice->city));
    }
    cJSON_Delete(known);
    return count;
}

int fork_player_trade_order(int kind, int route_id, int resource)
{
    fork_player_trade_choice choices[FORK_PLAYER_TRADE_CHOICES];
    int count = fork_player_trade_choices(choices), chosen = -1;
    for (int i = 0; i < count; i++) {
        const fork_opponent_trade_option *move = &choices[i].move;
        chosen = move->kind == kind && move->route_id == route_id && move->resource == resource ? i : chosen;
    }
    if (chosen < 0) {
        return 0;
    }
    if (city_finance_out_of_money()) {
        city_warning_show(WARNING_OUT_OF_MONEY, NEW_WARNING_SLOT);
        return 0;
    }
    city_finance_process_sundry(choices[chosen].move.price);
    fork_trade_begin(&fork_player_trade.move, kind, route_id, resource);
    memcpy(fork_player_trade.city, choices[chosen].city, FORK_TRADE_NAME);
    memcpy(fork_player_trade.good, choices[chosen].good, FORK_TRADE_NAME);
    fork_opponent_event_add(FORK_OPPONENT_EVENT_TRADE_HURT, kind, route_id, resource,
        game_time_total_months() + FORK_OPPONENT_TRADE_NOTICE_MONTHS);
    return choices[chosen].move.price;
}

static void player_month_end(void)
{
    if (!fork_player_trade_month()) {
        return;
    }
    const fork_opponent_trade_state *move = &fork_player_trade.move;
    char title[150], text[400];
    fork_opponent_event_add(FORK_OPPONENT_EVENT_TRADE_FREE, move->kind, move->route_id, move->resource, 0);
    snprintf(title, sizeof(title), "Your gold in %s is spent", fork_player_trade.city);
    if (move->kind == FORK_OPPONENT_TRADE_SQUEEZE) {
        snprintf(text, sizeof(text), "The merchants of %s again trade the full amount of one good with the governor of "
            "%s: %s.", fork_player_trade.city, fork_opponent_city_name(), fork_player_trade.good);
    } else {
        snprintf(text, sizeof(text), "The merchants of %s again trade with the governor of %s.", fork_player_trade.city,
            fork_opponent_city_name());
    }
    fork_expedition_post(title, text);
    fork_player_trade.move.kind = FORK_OPPONENT_TRADE_NONE;
}

void fork_opponent_trade_on_frame(void)
{
    if (fork_features.opponent) {
        carry_mark();
    }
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
    player_month_end();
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
