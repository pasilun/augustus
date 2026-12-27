#include "fork/conquest.h"

#include "building/building.h"
#include "city/victory.h"
#include "core/calc.h"
#include "core/log.h"
#include "figure/figure.h"
#include "figure/formation.h"
#include "figure/formation_legion.h"
#include "fork/attack.h"
#include "fork/battlebench.h"
#include "fork/conquest_state.h"
#include "fork/defence.h"
#include "fork/expedition.h"
#include "fork/features.h"
#include "fork/opponent.h"
#include "fork/opponent_city.h"
#include "fork/opponent_state.h"
#include "fork/raid.h"
#include "fork/visit.h"
#include "game/time.h"
#include "map/grid.h"

#include <stdio.h>

#define NEAR 3 // tiles from the senate
#define AROUND 12 // a soldier of the city this near to the senate, or to a group, can fight for it
#define DAYS_IN_MONTH 16

typedef enum {
    PLACE_NONE,
    PLACE_SENATE,
    PLACE_FORUM,
    PLACE_HOUSES
} fork_conquest_place;

static int led; // his groups have orders from here

static int is_fighting(void) // is there an attack that may take the open city?
{
    return !fork_raid_is_raid() && (fork_visit_active() || (fork_opponent.phase == FORK_OPPONENT_HERE && !fork_opponent.leaving));
}

int fork_conquest_is_attacker(const figure *f)
{
    return f->state == FIGURE_STATE_ALIVE && !figure_is_dead(f) && !f->is_ghost && (fork_visit_active() ?
        f->type == FIGURE_ENEMY_CAESAR_LEGIONARY && fork_attack_get_kind(f->formation_id) : fork_opponent_is_his(f));
}

// Fit soldiers of the city within AROUND tiles of the group, or of the held place if there is none. Those in far forts and
// on far lines don't count, nor do towers.
static int count_defenders(const formation *group)
{
    int men = 0;
    for (unsigned int i = 1; i < figure_count(); i++) {
        const figure *f = figure_get(i);
        if (f->state != FIGURE_STATE_ALIVE || !figure_is_legion(f) || figure_is_dead(f) || f->is_ghost ||
            !fork_defence_is_fit(formation_get(f->formation_id))) {
            continue;
        }
        int distance = group ? calc_maximum_distance(f->x, f->y, group->x_home, group->y_home) :
            fork_conquest_state_distance(f->x, f->y);
        men += distance <= AROUND;
    }
    return men;
}

static void find_place(void)
{
    int x = 0, y = 0, nearest = 0;
    fork_conquest.place = fork_defence_middle_of_city(&x, &y) ? PLACE_HOUSES : PLACE_NONE;
    fork_conquest.x = x;
    fork_conquest.y = y;
    fork_conquest.size = 1;
    for (int i = 1; i < building_count(); i++) {
        const building *b = building_get(i);
        int place = b->type == BUILDING_SENATE ? PLACE_SENATE : b->type == BUILDING_FORUM ? PLACE_FORUM : PLACE_NONE;
        if (!place || b->state != BUILDING_STATE_IN_USE || fork_conquest.place == PLACE_SENATE) {
            continue;
        }
        int distance = calc_maximum_distance(b->x, b->y, x, y); // of several forums the one in the middle
        if (place == PLACE_SENATE || fork_conquest.place != PLACE_FORUM || distance < nearest) {
            nearest = distance;
            fork_conquest.place = place;
            fork_conquest.x = b->x;
            fork_conquest.y = b->y;
            fork_conquest.size = b->size;
        }
    }
}

static int count_there(void)
{
    int men = 0;
    for (unsigned int i = 1; fork_conquest.place && i < figure_count(); i++) {
        const figure *f = figure_get(i);
        men += fork_conquest_is_attacker(f) && fork_conquest_state_distance(f->x, f->y) <= NEAR;
    }
    return men;
}

int fork_conquest_tiles_between(int x, int y, int place_x, int place_y, int size)
{
    int dx = x < place_x ? place_x - x : x >= place_x + size ? x - (place_x + size - 1) : 0;
    int dy = y < place_y ? place_y - y : y >= place_y + size ? y - (place_y + size - 1) : 0;
    return dx > dy ? dx : dy;
}

int fork_conquest_order_near(int formation_id, int place_x, int place_y, int size, int *x, int *y)
{
    int old_x, old_y, had = fork_attack_get_order(formation_id, &old_x, &old_y);
    if (had && fork_conquest_tiles_between(old_x, old_y, place_x, place_y, size) <= NEAR) {
        return 1;
    }
    for (int side = *x ? 0 : 1; side <= NEAR; side++) { // 0: the tile that is tried first
        int last = side ? size - 1 + side : 0;
        for (int dy = -side; dy <= last; dy++) {
            for (int dx = -side; dx <= last; dx += !side || dy == -side || dy == last ? 1 : last + side) {
                int to_x, to_y;
                if (fork_attack_order(formation_id, side ? place_x + dx : *x, side ? place_y + dy : *y) &&
                    fork_attack_get_order(formation_id, &to_x, &to_y) &&
                    fork_conquest_tiles_between(to_x, to_y, place_x, place_y, size) <= NEAR) {
                    *x = to_x; // room for the others as well
                    *y = to_y;
                    return 1;
                }
            }
        }
    }
    fork_attack_clear_order(formation_id);
    if (had) {
        fork_attack_order(formation_id, old_x, old_y);
    }
    return 0;
}

static void order_there(int formation_id, int *x, int *y)
{
    if (!fork_conquest_order_near(formation_id, fork_conquest.x, fork_conquest.y, fork_conquest.size, x, y)) {
        fork_attack_clear_order(formation_id); // no room yet: they burn and fight on as the game's attackers do
    }
}

void fork_conquest_lead(void)
{
    if (!fork_features.opponent || fork_raid_lead() || !is_fighting()) {
        return;
    }
    if (!fork_conquest.days) {
        find_place();
    }
    int x = 0, y = 0;
    for (int i = 1; fork_conquest.place && i < formation_count(); i++) {
        const formation *m = formation_get(i);
        if (!m->in_use || m->is_legion || m->num_figures <= 0 || !fork_attack_get_kind(i) || fork_battlebench_war_leads(i)) {
            continue;
        }
        if (fork_conquest_state_too_few(m->num_figures, count_defenders(m))) {
            order_there(i, &x, &y);
        } else {
            fork_attack_clear_order(i); // they fight as the game's attackers do
        }
    }
}

static void stop_leading_his(void)
{
    if (led) {
        led = 0;
        for (int i = 0; i < fork_opponent.count; i++) {
            fork_attack_clear_order(fork_opponent.legions[i].formation_id);
        }
    }
}

static void tell_held(void)
{
    if (fork_conquest.told_month == game_time_total_months()) {
        return;
    }
    fork_conquest.told_month = game_time_total_months();
    static const char *his[] = { "", "at your senate", "at your forum", "in the middle of your city" };
    static const char *ours[] = { "", "at your rival's senate", "at your rival's forum", "in the middle of your rival's city" };
    char text[400];
    int left = FORK_CONQUEST_DAYS - fork_conquest.days;
    if (fork_visit_active()) {
        snprintf(text, sizeof(text), "Your men stand %s, and too few soldiers of the city are near to drive them off. If "
            "they hold the place for %d more days, the city is yours.", ours[fork_conquest.place], left);
        fork_expedition_post("Your men hold the city", text);
    } else {
        snprintf(text, sizeof(text), "The men of the governor of %s stand %s, and you have too few soldiers fit to "
            "fight near them. If nobody drives them off within %d days, the city is lost.", fork_opponent_city_name(),
            his[fork_conquest.place], left);
        fork_expedition_post("The enemy holds your city", text);
    }
}

static void lose(void)
{
    fork_conquest.taken = FORK_CONQUEST_BY_OPPONENT;
    char title[120], text[400];
    snprintf(title, sizeof(title), "%s has taken your city", fork_opponent_city_name());
    snprintf(text, sizeof(text), "For %d days the men of the governor of %s have held your city, and nobody has driven "
        "them off. The citizens have opened their doors to him and sworn him loyalty. You are governor no more.",
        FORK_CONQUEST_DAYS, fork_opponent_city_name());
    fork_expedition_post(title, text);
    log_info("Conquest: the opponent has taken the player's city", 0, game_time_total_months());
}

void fork_conquest_update(void)
{
    int today = game_time_total_months() * DAYS_IN_MONTH + game_time_day();
    if (!fork_features.opponent || fork_conquest.last_day == today) {
        return;
    }
    fork_conquest.last_day = today;
    if (!fork_visit_active() && fork_conquest.taken == FORK_CONQUEST_BY_OPPONENT) {
        city_victory_lose_city(); // the day after the letter, so that it is read first
        return;
    }
    fork_raid_update();
    if (!is_fighting() || fork_conquest_won()) {
        fork_conquest.days = fork_conquest_won() ? fork_conquest.days : 0;
        if (!fork_visit_active()) {
            stop_leading_his();
        }
        return;
    }
    if (!fork_conquest.days) {
        find_place();
    }
    int result = fork_conquest_state_day(count_there(), count_defenders(0));
    if (!fork_visit_active()) {
        led = 1;
        fork_conquest_lead();
    }
    if (result == 1) {
        tell_held();
    } else if (result == 2 && !fork_visit_active()) {
        lose();
    }
}

int fork_conquest_holds(void)
{
    return fork_conquest.days > 0 && count_there() >= FORK_CONQUEST_MEN;
}

int fork_conquest_won(void)
{
    return fork_visit_active() && fork_conquest.days >= FORK_CONQUEST_DAYS;
}

int fork_conquest_over(void)
{
    return !fork_visit_active() && fork_conquest.taken == FORK_CONQUEST_BY_PLAYER;
}

int fork_conquest_end_visit(void)
{
    int won = fork_conquest_won();
    fork_conquest_state_let_go(); // his file is written next
    return won;
}

void fork_conquest_set_taken(void)
{
    fork_conquest.taken = FORK_CONQUEST_BY_PLAYER;
    fork_opponent_trade.kind = FORK_OPPONENT_TRADE_NONE;
    fork_opponent_mind.n.waiting = 0;
    fork_opponent_mind.n.spy_months = 0;
    fork_opponent_give_up();
    log_info("Conquest: the player has taken the opponent's city", 0, game_time_total_months());
}

void fork_conquest_tell_taken(void)
{
    char title[120], text[400];
    snprintf(title, sizeof(title), "%s is yours", fork_opponent_city_name());
    snprintf(text, sizeof(text), "For %d days your men have held %s, and nobody has driven them off. Its governor has fled, "
        "and its citizens have sworn you loyalty. From there you have nothing more to fear. No garrison is needed: "
        "all your men come home.", FORK_CONQUEST_DAYS, fork_opponent_city_name());
    fork_expedition_post(title, text);
}
