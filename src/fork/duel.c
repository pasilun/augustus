#include "fork/duel.h"

#include "building/building.h"
#include "cJSON/cJSON.h"
#include "city/finance.h"
#include "city/message.h"
#include "city/victory.h"
#include "core/calc.h"
#include "core/encoding.h"
#include "figure/formation.h"
#include "figure/formation_legion.h"
#include "fork/attack.h"
#include "fork/conquest.h"
#include "fork/conquest_state.h"
#include "fork/expedition.h"
#include "fork/expedition_state.h"
#include "fork/opponent.h"
#include "fork/opponent_city.h"
#include "fork/opponent_kept.h"
#include "fork/opponent_lock.h"
#include "fork/opponent_mind.h"
#include "fork/opponent_state.h"
#include "fork/opponent_trade.h"
#include "fork/simulate.h"
#include "fork/spy.h"
#include "fork/visit.h"
#include "game/time.h"
#include "graphics/window.h"
#include "scenario/custom_messages.h"
#include "window/city.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BATTLE_MONTHS 4 // then the men go home, as the opponent's do (FORK_OPPONENT_STAY_MONTHS)
#define NEAR 6 // here the order ends, and the group burns and fights as the game's attackers do
#define LETTERS 40

static int speaking; // the tool is at work: view, clock and orders are real

static struct {
    int came; // 0: no battle
    int month;
    int day;
} battle;

int fork_duel_on(void)
{
    static int on = -1;
    if (on < 0) {
        const char *value = getenv("FORK_DUEL");
        on = value && *value && fork_simulate_requested();
    }
    return on;
}

int fork_duel_nobody_there(void)
{
    return fork_simulate_requested() && !fork_duel_on();
}

int fork_duel_rests(void)
{
    return fork_simulate_requested() && !(fork_duel_on() && speaking);
}

int fork_duel_pid(void)
{
    return fork_duel_on() ? atoi(getenv("FORK_DUEL")) : 0;
}

// ---- the player's men in his city: to the nearest fort or senate, and home at a third left ----

static int nearest_goal(const formation *m, int *x, int *y)
{
    int best = 0;
    for (int i = 1; i < building_count(); i++) {
        const building *b = building_get(i);
        if (b->state != BUILDING_STATE_IN_USE || (b->type != BUILDING_SENATE && !building_is_fort(b->type))) {
            continue;
        }
        int distance = calc_maximum_distance(m->x_home, m->y_home, b->x, b->y) + 1;
        if (!best || distance < best) {
            best = distance;
            *x = b->x;
            *y = b->y;
        }
    }
    return best;
}

static void lead(void)
{
    if (fork_conquest_lead()) {
        return;
    }
    for (int i = 1; i < formation_count(); i++) {
        const formation *m = formation_get(i);
        int x, y, to_x, to_y;
        if (!m->in_use || m->num_figures <= 0 || !fork_attack_get_kind(i)) {
            continue;
        }
        int distance = nearest_goal(m, &x, &y);
        if (distance <= NEAR) {
            fork_attack_clear_order(i);
        } else if (!fork_attack_get_order(i, &to_x, &to_y) || calc_maximum_distance(to_x, to_y, x, y) > NEAR) {
            for (int side = 0; side < 9 && !fork_attack_order(i, x + (side % 3) * 4 - 4, y + (side / 3) * 4 - 4); side++) {
            }
        }
    }
}

// A month of the battle, or less if it ends. @return 1 if it is over
static int fight(void)
{
    int month = game_time_total_months();
    while (fork_visit_active() && game_time_total_months() == month) {
        int men = fork_visit_soldiers();
        if (fork_conquest_won() || (!fork_conquest_holds() &&
            (men * 3 <= battle.came || game_time_total_months() - battle.month >= BATTLE_MONTHS))) {
            fork_visit_home();
            break;
        }
        if (battle.day != game_time_day()) {
            battle.day = game_time_day();
            lead();
        }
        fork_background_tick();
    }
    window_city_show();
    return !fork_visit_active();
}

// ---- what the frames of a game do between two months ----

static void frame(void)
{
    static void (*const steps[])(void) = { fork_opponent_city_on_frame, fork_opponent_trade_on_frame,
        fork_opponent_mind_on_frame, fork_opponent_on_frame, fork_spy_on_frame, fork_expedition_on_frame };
    for (unsigned int i = 0; i < sizeof(steps) / sizeof(steps[0]) && !fork_visit_active(); i++) {
        window_city_show(); // a letter may have opened its window
        steps[i]();
    }
    if (fork_visit_active() && !battle.came) {
        battle.came = fork_visit_soldiers();
        battle.month = game_time_total_months();
        battle.day = -1;
    }
}

// ---- what the player sees ----

static void add_trade_moves(cJSON *root)
{
    fork_player_trade_choice choices[FORK_PLAYER_TRADE_CHOICES];
    int count = city_finance_out_of_money() ? 0 : fork_player_trade_choices(choices);
    cJSON *moves = cJSON_AddArrayToObject(root, "trade_moves");
    for (int i = 0; i < count; i++) {
        int squeeze = choices[i].move.kind == FORK_OPPONENT_TRADE_SQUEEZE;
        cJSON *move = cJSON_CreateObject();
        cJSON_AddStringToObject(move, "kind", squeeze ? "squeeze" : "blockade");
        cJSON_AddStringToObject(move, "city", choices[i].city);
        if (squeeze) {
            cJSON_AddStringToObject(move, "good", choices[i].good);
            cJSON_AddNumberToObject(move, "resource", choices[i].move.resource);
        }
        cJSON_AddNumberToObject(move, "route", choices[i].move.route_id);
        cJSON_AddNumberToObject(move, "price", choices[i].move.price);
        cJSON_AddItemToArray(moves, move);
    }
}

static void add_letters(cJSON *root)
{
    cJSON *letters = cJSON_AddArrayToObject(root, "letters");
    for (int i = 0; i < city_message_count() && cJSON_GetArraySize(letters) < LETTERS; i++) {
        const city_message *m = city_message_get(i);
        custom_message_t *c = m->message_type == MESSAGE_CUSTOM_MESSAGE ? custom_messages_get(m->param1) : 0;
        if (!c || !custom_messages_get_title(c) || !custom_messages_get_text(c)) {
            continue;
        }
        static char text[3000];
        cJSON *letter = cJSON_CreateObject();
        cJSON_AddNumberToObject(letter, "id", m->param1);
        cJSON_AddNumberToObject(letter, "year", m->year);
        cJSON_AddNumberToObject(letter, "month", m->month);
        encoding_to_utf8(custom_messages_get_title(c), text, sizeof(text), 0);
        cJSON_AddStringToObject(letter, "title", text);
        encoding_to_utf8(custom_messages_get_text(c), text, sizeof(text), 0);
        cJSON_AddStringToObject(letter, "text", text);
        cJSON_AddItemToArray(letters, letter);
    }
}

static void add_legions(cJSON *root)
{
    static const char *names[] = { "soldiers", "legionaries", "infantry", "javelin throwers", "horsemen", "archers" };
    int home = 0, away = 0;
    cJSON *legions = cJSON_AddArrayToObject(root, "legions");
    for (int i = 1; i < formation_count(); i++) {
        const formation *m = formation_get(i);
        int men = m->in_use && m->is_legion ? formation_legion_count_alive_soldiers(i) : 0;
        home += m->in_distant_battle ? 0 : men;
        away += m->in_distant_battle ? men : 0;
        if (fork_expedition_can_send(i)) {
            cJSON *legion = cJSON_CreateObject();
            cJSON_AddNumberToObject(legion, "id", i);
            cJSON_AddStringToObject(legion, "kind", names[fork_attack_kind_of_fort(m->figure_type)]);
            cJSON_AddNumberToObject(legion, "men", men);
            cJSON_AddItemToArray(legions, legion);
        }
    }
    cJSON_AddNumberToObject(root, "men_home", home);
    cJSON_AddNumberToObject(root, "men_away", away);
}

// "his" is for the duel's own books only and is never shown to the player's model
static void add_his(cJSON *root)
{
    cJSON *his = cJSON_AddObjectToObject(root, "his");
    int men = 0, sent = 0;
    for (int i = 0; i < fork_opponent.count; i++) {
        men += fork_opponent.legions[i].men;
        sent += fork_opponent.legions[i].sent;
    }
    cJSON_AddNumberToObject(his, "phase", fork_opponent.phase);
    cJSON_AddNumberToObject(his, "sent", sent);
    cJSON_AddNumberToObject(his, "men", men);
    cJSON_AddNumberToObject(his, "clock", fork_opponent_city.months - fork_opponent_city.lived);
    cJSON_AddNumberToObject(his, "months", fork_opponent_city.months);
    cJSON_AddStringToObject(his, "file", fork_opponent_city.file);
    cJSON_AddNumberToObject(his, "trade", fork_opponent_trade.kind);
}

static void report(char *out, size_t size, int result)
{
    int men = 0, sent = 0;
    cJSON *root = cJSON_CreateObject();
    cJSON_AddNumberToObject(root, "result", result);
    cJSON_AddBoolToObject(root, "battle", fork_visit_active());
    if (fork_visit_active()) { // the city on the screen is his
        cJSON_AddNumberToObject(root, "came", battle.came);
        cJSON_AddNumberToObject(root, "standing", fork_visit_soldiers());
        cJSON_AddNumberToObject(root, "fought_months", game_time_total_months() - battle.month);
    } else {
        cJSON_AddNumberToObject(root, "year", game_time_year());
        cJSON_AddNumberToObject(root, "month", game_time_month());
        cJSON_AddNumberToObject(root, "treasury", city_finance_treasury());
        cJSON_AddNumberToObject(root, "mission", city_victory_state()); // 0 goes on, 1 won, -1 lost
        cJSON_AddNumberToObject(root, "taken", fork_conquest.taken); // 1 by the player, 2 by the opponent
        cJSON_AddStringToObject(root, "rival_city", fork_opponent_city_name());
        for (int i = 0; i < fork_expedition.count; i++) {
            men += fork_expedition.legions[i].men;
            sent += fork_expedition.legions[i].sent;
        }
        cJSON *expedition = cJSON_AddObjectToObject(root, "expedition");
        cJSON_AddNumberToObject(expedition, "phase", fork_expedition.phase);
        cJSON_AddNumberToObject(expedition, "months_left", fork_expedition.months_left);
        cJSON_AddNumberToObject(expedition, "men", men);
        cJSON_AddNumberToObject(expedition, "sent", sent);
        cJSON_AddBoolToObject(root, "spy_open", fork_spy_can_send() && !city_finance_out_of_money());
        cJSON_AddNumberToObject(root, "spy_months", fork_opponent_spy.away ? fork_opponent_spy.months_left : -1);
        add_trade_moves(root);
        add_legions(root);
        add_letters(root);
        add_his(root);
    }
    char *json = cJSON_PrintUnformatted(root);
    snprintf(out, size, "%s\n", json ? json : "{}");
    cJSON_free(json);
    cJSON_Delete(root);
}

// the marks at the military advisor are set for this order and then put back, as Caesar's requests go by them too
static int send(const char *ids)
{
    int marked[1000] = { 0 }, asked = 0, count = formation_count() < 1000 ? formation_count() : 1000;
    if (fork_expedition.phase) {
        return 0;
    }
    for (int i = 1; i < count; i++) {
        marked[i] = formation_get(i)->empire_service;
        formation_get(i)->empire_service = 0;
    }
    for (char *end; *ids; ids = end) {
        long id = strtol(ids, &end, 10);
        if (end == ids) {
            break;
        }
        if (id > 0 && id < count && fork_expedition_can_send((int) id)) {
            formation_get((int) id)->empire_service = 1;
            asked++;
        }
    }
    int sent = asked ? fork_expedition_start(0) : 0;
    for (int i = 1; i < count; i++) {
        formation_get(i)->empire_service = marked[i];
    }
    return sent;
}

void fork_duel_tool(const char *arg, char *out, size_t size)
{
    if (!fork_duel_on()) {
        snprintf(out, size, "ERROR: not a duel\n");
        return;
    }
    int result = 0;
    speaking = 1;
    fork_opponent_clock_watch(fork_duel_pid());
    fork_opponent_turn_set("duel"); // no game is ever loaded in it: one course from beginning to end
    if (!strcmp(arg, "frame")) {
        frame();
        fork_opponent_turn_set("duel"); // he has just come
    } else if (!strcmp(arg, "battle")) {
        result = fight();
    } else if (!strcmp(arg, "home")) {
        result = fork_visit_active() ? fork_visit_home() : -1;
    } else if (!strcmp(arg, "spy")) {
        result = fork_spy_send();
    } else if (!strncmp(arg, "trade ", 6)) { // kind, route and good as in the report
        int route = 0, resource = 0;
        char kind[20] = "";
        sscanf(arg + 6, "%19s %d %d", kind, &route, &resource);
        result = fork_player_trade_order(strcmp(kind, "squeeze") ? FORK_OPPONENT_TRADE_BLOCKADE : FORK_OPPONENT_TRADE_SQUEEZE,
            route, resource);
    } else if (!strncmp(arg, "send ", 5)) {
        result = send(arg + 5);
    }
    if (!fork_visit_active()) {
        battle.came = 0;
        window_city_show();
        fork_visit_write_clock();
        fork_opponent_mind_write_view();
    }
    report(out, size, result);
    speaking = 0;
}
