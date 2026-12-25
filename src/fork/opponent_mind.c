#include "fork/opponent_mind.h"

#include "city/finance.h"
#include "cJSON/cJSON.h"
#include "core/encoding.h"
#include "core/file.h"
#include "core/log.h"
#include "empire/city.h"
#include "figure/formation.h"
#include "figure/formation_legion.h"
#include "fork/attack.h"
#include "fork/conquest.h"
#include "fork/duel.h"
#include "fork/expedition.h"
#include "fork/features.h"
#include "fork/opponent.h"
#include "fork/opponent_city.h"
#include "fork/opponent_kept.h"
#include "fork/opponent_state.h"
#include "fork/opponent_trade.h"
#include "fork/spy.h"
#include "fork/visit.h"
#include "game/resource.h"
#include "game/time.h"
#include "graphics/window.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_TRIES 3 // months in which his city could not be opened
#define FRAMES_BETWEEN_LOOKS 20
#define MAX_OPTIONS 200

static const char *KINDS[] = { "", "attack", "squeeze", "blockade", "spy", "raid" };

static int is_on(void)
{
    return fork_features.opponent && fork_features.opponent_decides && *fork_opponent_city.file &&
        !fork_visit_active() && !fork_duel_rests();
}

static int write_json(const char *path, const cJSON *root)
{
    char temporary[FILE_NAME_MAX + 5];
    char *text = cJSON_PrintUnformatted(root);
    snprintf(temporary, sizeof(temporary), "%s.new", path);
    FILE *fp = text ? fopen(temporary, "w") : 0;
    int ok = fp && fprintf(fp, "%s\n", text) > 0;
    if (fp) {
        ok = fclose(fp) == 0 && ok;
    }
    free(text);
    return ok && rename(temporary, path) == 0;
}

static cJSON *read_json(const char *path)
{
    static char text[20000];
    FILE *fp = fopen(path, "r");
    if (!fp) {
        return 0;
    }
    size_t length = fread(text, 1, sizeof(text) - 1, fp);
    fclose(fp);
    text[length] = 0;
    return cJSON_Parse(text);
}

cJSON *fork_opponent_mind_read_means(void)
{
    char name[FORK_OPPONENT_CITY_FILE + 10], path[FILE_NAME_MAX];
    snprintf(name, sizeof(name), "%s.legions", fork_opponent_city.file);
    return read_json(fork_visit_path(name, path));
}

static int number_of(const cJSON *object, const char *name)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, name);
    return cJSON_IsNumber(item) ? item->valueint : 0;
}

static const char *text_of(const cJSON *object, const char *name)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, name);
    return cJSON_IsString(item) ? item->valuestring : "";
}

void fork_opponent_mind_write_means(const char *save)
{
    static const char *names[FORK_SPY_KINDS] = { "soldiers", "legionaries", "infantry", "javelin throwers", "horsemen",
        "archers" };
    char path[FILE_NAME_MAX + 10];
    cJSON *root = cJSON_CreateObject();
    cJSON_AddNumberToObject(root, "treasury", city_finance_treasury());
    cJSON *legions = cJSON_AddArrayToObject(root, "legions");
    for (int i = 1; i < formation_count(); i++) {
        if (fork_expedition_can_send(i) && cJSON_GetArraySize(legions) < FORK_OPPONENT_MAX_LEGIONS) {
            cJSON *legion = cJSON_CreateObject();
            cJSON_AddNumberToObject(legion, "id", i);
            cJSON_AddStringToObject(legion, "kind", names[fork_attack_kind_of_fort(formation_get(i)->figure_type)]);
            cJSON_AddNumberToObject(legion, "men", formation_legion_count_alive_soldiers(i));
            cJSON_AddItemToArray(legions, legion);
        }
    }
    fork_player_trade_write_known(root);
    snprintf(path, sizeof(path), "%s.legions", save);
    if (!write_json(path, root)) {
        log_error("Opponent: unable to write", path, 0);
    }
    cJSON_Delete(root);
}

static void add_trade_names(cJSON *object, int route_id, int resource)
{
    char name[100] = "";
    int city_id = empire_city_get_for_trade_route(route_id);
    if (city_id) {
        encoding_to_utf8(empire_city_get_name(empire_city_get(city_id)), name, sizeof(name), 0);
    }
    cJSON_AddStringToObject(object, "city", name);
    if (resource > RESOURCE_NONE && resource < RESOURCE_MAX) {
        encoding_to_utf8(resource_get_data(resource)->text, name, sizeof(name), 0);
        cJSON_AddStringToObject(object, "good", name);
    }
}

static const char *MONTHS[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };

// what the player does to his trade: the route is on his own map, not on the one in memory
static void add_hurt(cJSON *json, const int *v)
{
    char name[100];
    int squeeze = v[0] == FORK_OPPONENT_TRADE_SQUEEZE, begins = v[3] - game_time_total_months() + game_time_month();
    cJSON_AddStringToObject(json, "what", squeeze ? "squeeze" : "blockade");
    fork_player_trade_route_city(v[1], name, sizeof(name));
    cJSON_AddStringToObject(json, "city", name);
    if (squeeze && v[2] > RESOURCE_NONE && v[2] < RESOURCE_MAX) {
        encoding_to_utf8(resource_get_data(v[2])->text, name, sizeof(name), 0);
        cJSON_AddStringToObject(json, "good", name);
    }
    if (v[3]) {
        int year = game_time_year();
        for (; begins > 11; begins -= 12) {
            year++;
        }
        for (; begins < 0; begins += 12) {
            year--;
        }
        snprintf(name, sizeof(name), "%s %d %s", MONTHS[begins], year < 0 ? -year : year, year < 0 ? "BC" : "AD");
        cJSON_AddStringToObject(json, "from", name);
        cJSON_AddNumberToObject(json, "months", squeeze ? FORK_OPPONENT_TRADE_SQUEEZE_MONTHS : FORK_OPPONENT_TRADE_BLOCKADE_MONTHS);
    }
}

static void add_goods(cJSON *json, const int *v)
{
    cJSON *goods = cJSON_AddArrayToObject(json, "goods");
    for (int n = 0; n < 2 * FORK_OPPONENT_EVENT_VALUES; n++) {
        int part = v[n / 2] >> (n % 2 ? 16 : 0) & 0xffff, resource = part >> 8;
        if (resource > RESOURCE_NONE && resource < RESOURCE_MAX) {
            char name[100];
            encoding_to_utf8(resource_get_data(resource)->text, name, sizeof(name), 0);
            cJSON *good = cJSON_CreateObject();
            cJSON_AddStringToObject(good, "good", name);
            cJSON_AddNumberToObject(good, "loads", part & 0xff);
            cJSON_AddItemToArray(goods, good);
        }
    }
}

static cJSON *event_json(const fork_opponent_event *event)
{
    const int *v = event->values;
    int home = event->kind == FORK_OPPONENT_EVENT_BATTLE_HOME, begun = event->kind == FORK_OPPONENT_EVENT_TRADE_BEGUN;
    const char *kind = 0;
    cJSON *json = cJSON_CreateObject();
    cJSON_AddNumberToObject(json, "n", event->number);
    switch (event->kind) {
        case FORK_OPPONENT_EVENT_ARMY_SEEN:
            kind = "army_seen";
            cJSON_AddNumberToObject(json, "men", v[0]);
            break;
        case FORK_OPPONENT_EVENT_BATTLE_HOME:
        case FORK_OPPONENT_EVENT_BATTLE_AWAY:
            kind = "battle_over";
            cJSON_AddStringToObject(json, "where", home ? "home" : "away");
            cJSON_AddBoolToObject(json, "won", v[0]);
            cJSON_AddNumberToObject(json, "lost", v[1]);
            cJSON_AddNumberToObject(json, "left", v[2]);
            if (v[3] >= 0) {
                cJSON_AddNumberToObject(json, "rival_lost", v[3]);
            }
            break;
        case FORK_OPPONENT_EVENT_OWN_SPY_CAUGHT:
        case FORK_OPPONENT_EVENT_RIVAL_SPY_CAUGHT:
            kind = "spy_caught";
            cJSON_AddStringToObject(json, "whose", event->kind == FORK_OPPONENT_EVENT_OWN_SPY_CAUGHT ? "own" : "rival");
            break;
        case FORK_OPPONENT_EVENT_TRADE_BEGUN:
        case FORK_OPPONENT_EVENT_TRADE_ENDED:
            kind = begun ? "trade_begun" : "trade_ended";
            cJSON_AddStringToObject(json, "what", v[0] == FORK_OPPONENT_TRADE_BLOCKADE ? "blockade" : "squeeze");
            add_trade_names(json, v[1], v[2]);
            break;
        case FORK_OPPONENT_EVENT_TRADE_HURT:
        case FORK_OPPONENT_EVENT_TRADE_FREE:
            kind = event->kind == FORK_OPPONENT_EVENT_TRADE_HURT ? "trade_hurt" : "trade_free";
            add_hurt(json, v);
            break;
        case FORK_OPPONENT_EVENT_RAIDED:
        case FORK_OPPONENT_EVENT_RAID_TOOK:
        case FORK_OPPONENT_EVENT_RAID_STORED:
        case FORK_OPPONENT_EVENT_RAID_NO_ROOM:
            kind = event->kind == FORK_OPPONENT_EVENT_RAIDED ? "raided" : event->kind == FORK_OPPONENT_EVENT_RAID_TOOK ? "raid_took" :
                event->kind == FORK_OPPONENT_EVENT_RAID_STORED ? "raid_stored" : "raid_no_room";
            add_goods(json, v);
            break;
        case FORK_OPPONENT_EVENT_SPY_REPORT:
            kind = "spy_report";
            cJSON_AddStringToObject(json, "text", fork_opponent_mind.report);
            break;
    }
    cJSON_AddStringToObject(json, "kind", kind ? kind : "none");
    return json;
}

static void add_events(cJSON *root)
{
    cJSON *events = cJSON_AddArrayToObject(root, "events");
    int last_report = 0;
    for (int i = 0; i < fork_opponent_mind.n.event_count; i++) {
        const fork_opponent_event *event = &fork_opponent_mind.n.events[i];
        last_report = event->kind == FORK_OPPONENT_EVENT_SPY_REPORT ? event->number : last_report;
    }
    for (int i = 0; i < fork_opponent_mind.n.event_count; i++) {
        const fork_opponent_event *event = &fork_opponent_mind.n.events[i];
        if (event->kind != FORK_OPPONENT_EVENT_SPY_REPORT || event->number == last_report) { // only its text is kept
            cJSON_AddItemToArray(events, event_json(event));
        }
    }
}

static cJSON *add_move(cJSON *moves, int kind, int price)
{
    cJSON *move = cJSON_CreateObject();
    cJSON_AddNumberToObject(move, "n", cJSON_GetArraySize(moves) + 1);
    cJSON_AddStringToObject(move, "kind", KINDS[kind]);
    if (price) {
        cJSON_AddNumberToObject(move, "price", price);
    }
    cJSON_AddItemToArray(moves, move);
    return move;
}

// what he could do now and can pay for, as far as his own books of the last month tell
static void add_moves(cJSON *root)
{
    cJSON *moves = cJSON_AddArrayToObject(root, "moves");
    if (fork_conquest_over()) {
        return;
    }
    cJSON *means = fork_opponent_mind_read_means();
    int treasury = number_of(means, "treasury");
    if (cJSON_GetArraySize(cJSON_GetObjectItemCaseSensitive(means, "legions")) && !fork_opponent_away()) {
        for (int raid = 0; raid <= 1; raid++) {
            cJSON *move = add_move(moves, raid ? FORK_OPPONENT_MOVE_RAID : FORK_OPPONENT_MOVE_ATTACK, 0);
            cJSON_AddNumberToObject(move, "months", FORK_OPPONENT_MARCH_MONTHS);
            cJSON_AddItemToObject(move, "legions", cJSON_Duplicate(cJSON_GetObjectItemCaseSensitive(means, "legions"), 1));
        }
    }
    static fork_opponent_trade_option options[MAX_OPTIONS];
    int count = fork_opponent_trade_options(options, MAX_OPTIONS);
    for (int i = 0; i < count; i++) {
        if (options[i].price > treasury) {
            continue;
        }
        int squeeze = options[i].kind == FORK_OPPONENT_TRADE_SQUEEZE;
        cJSON *move = add_move(moves, squeeze ? FORK_OPPONENT_MOVE_SQUEEZE : FORK_OPPONENT_MOVE_BLOCKADE, options[i].price);
        add_trade_names(move, options[i].route_id, options[i].resource);
        cJSON_AddNumberToObject(move, "route", options[i].route_id);
        if (squeeze) {
            cJSON_AddNumberToObject(move, "resource", options[i].resource);
        }
    }
    if (!fork_opponent_mind.n.spy_months && treasury >= FORK_SPY_PRICE) {
        add_move(moves, FORK_OPPONENT_MOVE_SPY, FORK_SPY_PRICE);
    }
    cJSON_Delete(means);
}

static cJSON *make_view(void)
{
    char text[1000];
    int year = game_time_year();
    cJSON *root = cJSON_CreateObject();
    cJSON_AddNumberToObject(root, "month", fork_opponent_city.months - fork_opponent_city.lived); // as the clock
    cJSON_AddStringToObject(root, "turn", fork_opponent_turn());
    snprintf(text, sizeof(text), "%s %d %s", MONTHS[game_time_month()], year < 0 ? -year : year, year < 0 ? "BC" : "AD");
    cJSON_AddStringToObject(root, "date", text);
    if (fork_conquest_over()) { // the rival has taken his city
        cJSON_AddBoolToObject(root, "ended", 1);
    }
    fork_spy_neighbour(text, sizeof(text));
    cJSON_AddStringToObject(root, "neighbour", text);
    add_events(root);
    add_moves(root);
    if (fork_opponent_mind.n.answered) {
        cJSON *answer = cJSON_AddObjectToObject(root, "answer");
        cJSON_AddNumberToObject(answer, "order", fork_opponent_mind.n.answered);
        cJSON_AddBoolToObject(answer, "ok", fork_opponent_mind.n.done);
        cJSON_AddStringToObject(answer, "text", fork_opponent_mind.answer);
    } else {
        cJSON_AddNullToObject(root, "answer");
    }
    return root;
}

char *fork_opponent_mind_view_text(void)
{
    cJSON *root = make_view();
    char *text = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    return text;
}

void fork_opponent_mind_write_view(void)
{
    if (!is_on()) {
        return;
    }
    char path[FILE_NAME_MAX];
    cJSON *root = make_view();
    if (!write_json(fork_visit_path("view", path), root)) {
        log_error("Opponent: unable to write", path, 0);
    }
    cJSON_Delete(root);
}

int fork_opponent_mind_read_orders(void)
{
    if (!is_on() || fork_conquest_over()) {
        return 0;
    }
    if (fork_opponent_mind.n.waiting) {
        return 1;
    }
    char path[FILE_NAME_MAX];
    cJSON *root = read_json(fork_visit_path("orders", path));
    int order = number_of(root, "order"), move = 0;
    for (int i = 1; i <= FORK_OPPONENT_MOVE_RAID; i++) {
        move = strcmp(text_of(root, "kind"), KINDS[i]) ? move : i;
    }
    // one from before a game was loaded, or for another game's opponent, is none
    if (order > 0 && order != fork_opponent_mind.n.order && !strcmp(text_of(root, "turn"), fork_opponent_turn()) &&
        !strcmp(text_of(root, "save"), fork_opponent_city.file)) {
        fork_opponent_mind.n.order = order;
        fork_opponent_mind.n.waiting = 1;
        fork_opponent_mind.n.tries = 0;
        fork_opponent_mind.n.tried_month = -1;
        fork_opponent_mind.n.move = move;
        fork_opponent_mind.n.route_id = number_of(root, "route");
        fork_opponent_mind.n.resource = number_of(root, "resource");
        fork_opponent_mind.n.price = number_of(root, "price");
        const cJSON *legions = cJSON_GetObjectItemCaseSensitive(root, "legions");
        int count = 0;
        for (int i = 0; i < cJSON_GetArraySize(legions) && count < FORK_OPPONENT_MAX_LEGIONS; i++) {
            const cJSON *id = cJSON_GetArrayItem(legions, i);
            if (cJSON_IsNumber(id)) {
                fork_opponent_mind.n.legions[count++] = id->valueint;
            }
        }
        fork_opponent_mind.n.legion_count = count;
    }
    cJSON_Delete(root);
    return fork_opponent_mind.n.waiting;
}

static void answer(int done, const char *text)
{
    fork_opponent_mind.n.answered = fork_opponent_mind.n.order;
    fork_opponent_mind.n.waiting = 0;
    fork_opponent_mind.n.done = done;
    snprintf(fork_opponent_mind.answer, sizeof(fork_opponent_mind.answer), "%s", text);
    log_info(done ? "Opponent: his order is carried out:" : "Opponent: his order is refused:", text,
        fork_opponent_mind.n.order);
}

static int attack(int raiding, char *text, size_t size)
{
    if (fork_opponent_away()) {
        snprintf(text, size, "Your last army is not home yet.");
        return 0;
    }
    int sent = fork_opponent_attack_with(fork_opponent_mind.n.legions, fork_opponent_mind.n.legion_count, raiding);
    if (sent == FORK_OPPONENT_NO_LEGIONS) {
        snprintf(text, size, "None of these legions is in its fort with men in it.");
    } else if (sent > 0) {
        snprintf(text, size, "%d men in %d of the %d legions you named are on the march.", sent, fork_opponent.count,
            fork_opponent_mind.n.legion_count);
    }
    return sent > 0 ? 1 : sent == FORK_OPPONENT_NO_LEGIONS ? 0 : -1;
}

static int hurt_trade(int kind, char *text, size_t size)
{
    int route_id = fork_opponent_mind.n.route_id;
    int resource = kind == FORK_OPPONENT_TRADE_SQUEEZE ? fork_opponent_mind.n.resource : RESOURCE_NONE;
    if (fork_opponent_trade.kind) {
        snprintf(text, size, "Your last move against his trade is not over yet.");
        return 0;
    }
    static fork_opponent_trade_option options[MAX_OPTIONS];
    int price = 0;
    for (int i = fork_opponent_trade_options(options, MAX_OPTIONS) - 1; i >= 0; i--) {
        if (options[i].kind == kind && options[i].route_id == route_id && options[i].resource == resource) {
            price = options[i].price;
        }
    }
    if (price > fork_opponent_mind.n.price) {
        snprintf(text, size, "The merchants now ask %d Dn.", price);
        return 0;
    }
    int paid = price ? fork_opponent_trade_move(kind, route_id, resource) : FORK_OPPONENT_TRADE_NO_TRADE;
    if (paid == FORK_OPPONENT_TRADE_NO_TRADE) {
        snprintf(text, size, "The rival no longer trades there.");
    } else if (paid == FORK_OPPONENT_TRADE_NO_MONEY) {
        snprintf(text, size, "Your treasury does not hold the %d Dn.", price);
    } else if (paid > 0) {
        snprintf(text, size, "%d Dn paid. It begins in %d months.", paid, FORK_OPPONENT_TRADE_NOTICE_MONTHS);
    }
    return paid > 0 ? 1 : paid == FORK_OPPONENT_TRADE_NO_CITY ? -1 : 0;
}

static int send_spy(char *text, size_t size)
{
    if (fork_opponent_mind.n.spy_months) {
        snprintf(text, size, "Your last spy is not back yet.");
        return 0;
    }
    int caught, paid = fork_spy_his_pay(&caught);
    if (paid > 0) {
        fork_opponent_mind.n.spy_months = FORK_OPPONENT_SPY_MONTHS;
        fork_opponent_mind.n.spy_caught = caught;
        snprintf(text, size, "%d Dn paid. He reports in %d months.", FORK_SPY_PRICE, FORK_OPPONENT_SPY_MONTHS);
    } else if (paid == FORK_SPY_NO_MONEY) {
        snprintf(text, size, "Your treasury does not hold the %d Dn.", FORK_SPY_PRICE);
    }
    return paid > 0 ? 1 : paid == FORK_SPY_NO_MONEY ? 0 : -1;
}

void fork_opponent_mind_on_frame(void)
{
    static int frame;
    if (!window_is(WINDOW_CITY) || !is_on() || (!fork_opponent_mind.n.waiting && frame++ % FRAMES_BETWEEN_LOOKS && !fork_duel_on()) ||
        !fork_opponent_mind_read_orders() || fork_opponent_mind.n.tried_month == game_time_total_months()) {
        return;
    }
    char text[200] = "This can't be done.";
    int done = 0; // -1: his city can't be opened
    switch (fork_opponent_mind.n.move) {
        case FORK_OPPONENT_MOVE_ATTACK:
            done = attack(0, text, sizeof(text));
            break;
        case FORK_OPPONENT_MOVE_RAID:
            done = attack(1, text, sizeof(text));
            break;
        case FORK_OPPONENT_MOVE_SQUEEZE:
            done = hurt_trade(FORK_OPPONENT_TRADE_SQUEEZE, text, sizeof(text));
            break;
        case FORK_OPPONENT_MOVE_BLOCKADE:
            done = hurt_trade(FORK_OPPONENT_TRADE_BLOCKADE, text, sizeof(text));
            break;
        case FORK_OPPONENT_MOVE_SPY:
            done = send_spy(text, sizeof(text));
            break;
    }
    if (done < 0) {
        fork_opponent_mind.n.tried_month = game_time_total_months();
        if (++fork_opponent_mind.n.tries < MAX_TRIES) {
            return; // again next month
        }
        snprintf(text, sizeof(text), "For %d months nobody in your city could carry it out.", MAX_TRIES);
    }
    answer(done > 0, text);
    fork_opponent_mind_write_view();
}

void fork_opponent_mind_on_month_end(void)
{
    if (!fork_features.opponent || !*fork_opponent_city.file) {
        return;
    }
    if (fork_opponent_mind.n.spy_months && !--fork_opponent_mind.n.spy_months) {
        char report[sizeof(fork_opponent_mind.report)];
        int told = fork_spy_his_report(fork_opponent_mind.n.spy_caught, report, sizeof(report));
        if (told) { // a spy who is caught doesn't take the last one's report away: its event is still in the view
            memcpy(fork_opponent_mind.report, report, sizeof(report));
        }
        fork_opponent_event_add(told ? FORK_OPPONENT_EVENT_SPY_REPORT : FORK_OPPONENT_EVENT_OWN_SPY_CAUGHT, 0, 0, 0, 0);
    }
    fork_visit_write_clock(); // and the view before it
}
