#include "fork/opponent.h"

#include "core/log.h"
#include "figure/formation.h"
#include "fork/attack.h"
#include "fork/conquest.h"
#include "fork/conquest_state.h"
#include "fork/expedition.h"
#include "fork/expedition_state.h"
#include "fork/opponent_city.h"
#include "fork/opponent_ledger.h"
#include "fork/opponent_state.h"
#include "fork/raid.h"
#include "fork/spy.h"
#include "fork/visit.h"
#include "graphics/window.h"

#include <stdio.h>
#include <string.h>

#define HIS_SOLDIER 1 // in collecting_item_id, which is saved and otherwise unused in a soldier

// While his city is open, its own save sections are the ones in memory: what goes between the cities is kept here
static struct {
    int wanted; // the fittest, or 0: these
    int count;
    int ids[FORK_OPPONENT_MAX_LEGIONS];
    fork_opponent_state state;
    int goods[RESOURCE_MAX]; // that come home with them, and what finds no room there
    int lost[RESOURCE_MAX];
} moving;

static int count_men(void)
{
    int men = 0;
    for (int i = 0; i < fork_opponent.count; i++) {
        men += fork_opponent.legions[i].men;
    }
    return men;
}

int fork_opponent_away(void)
{
    return fork_opponent.phase != FORK_OPPONENT_NONE;
}

// in his city
static int send_off(void)
{
    int sent = moving.wanted ? fork_expedition_send_fittest(moving.wanted) :
        fork_expedition_send_named(moving.ids, moving.count);
    memset(&moving.state, 0, sizeof(moving.state));
    for (int i = 0; i < fork_expedition.count && i < FORK_OPPONENT_MAX_LEGIONS; i++) {
        fork_visit_group group;
        fork_expedition_group(i, &group);
        fork_opponent_legion *legion = &moving.state.legions[moving.state.count++];
        legion->his_formation_id = fork_expedition.legions[i].formation_id;
        legion->kind = group.kind;
        legion->trained = group.trained;
        legion->morale = group.morale;
        legion->sent = legion->men = group.soldiers;
    }
    return sent;
}

static int attack(const char *his_save, int raiding)
{
    if (fork_opponent.phase || fork_visit_active() || fork_conquest_over()) {
        return FORK_OPPONENT_NOT_NOW;
    }
    fork_opponent_ledger_cause(raiding ? "raid" : "attack");
    int sent = fork_visit_quietly(his_save, send_off);
    if (sent == FORK_VISIT_BUSY) {
        return FORK_OPPONENT_NOT_NOW;
    }
    if (sent <= 0) {
        return sent < 0 ? FORK_OPPONENT_NO_CITY : FORK_OPPONENT_NO_LEGIONS;
    }
    fork_opponent = moving.state;
    fork_raid_state_send(FORK_RAID_OPPONENT, raiding);
    fork_opponent.phase = FORK_OPPONENT_OUT;
    fork_opponent.months_left = FORK_OPPONENT_MARCH_MONTHS;
    fork_expedition.his_save[0] = 0; // the player's legions, if on their way, find his city as it is now
    char text[300];
    snprintf(text, sizeof(text), "The governor of %s has sent an army against you: %d soldiers in %d %s. Expect "
        "them before your city in %d months.", fork_opponent_city_name(), sent, fork_opponent.count,
        fork_opponent.count == 1 ? "legion" : "legions", FORK_OPPONENT_MARCH_MONTHS);
    fork_expedition_post("An army marches on your city", text);
    return sent;
}

int fork_opponent_attack(const char *his_save, int legions)
{
    moving.wanted = legions;
    return legions > 0 ? attack(his_save, 0) : FORK_OPPONENT_NOT_NOW;
}

int fork_opponent_raid(const char *his_save, int legions)
{
    moving.wanted = legions;
    return legions > 0 ? attack(his_save, 1) : FORK_OPPONENT_NOT_NOW;
}

int fork_opponent_attack_with(const int *ids, int count, int raiding)
{
    moving.wanted = 0;
    moving.count = count < FORK_OPPONENT_MAX_LEGIONS ? count : FORK_OPPONENT_MAX_LEGIONS;
    memcpy(moving.ids, ids, moving.count * sizeof(int));
    return count > 0 ? attack(0, raiding) : FORK_OPPONENT_NO_LEGIONS;
}

static void march_home(void)
{
    if (count_men() <= 0) { // his city must still learn that they are dead
        fork_opponent.phase = FORK_OPPONENT_RETURNED;
        fork_opponent.months_left = 0;
        return;
    }
    fork_opponent.phase = FORK_OPPONENT_HOMEWARD;
    fork_opponent.months_left = FORK_OPPONENT_MARCH_MONTHS;
}

static int count_rival_men(void)
{
    fork_spy_facts facts;
    fork_spy_look(&facts);
    return facts.men_home;
}

static void arrive(void)
{
    fork_visit_group groups[FORK_OPPONENT_MAX_LEGIONS] = { 0 };
    int ids[FORK_OPPONENT_MAX_LEGIONS] = { 0 };
    for (int i = 0; i < fork_opponent.count; i++) {
        groups[i].kind = fork_opponent.legions[i].kind;
        groups[i].soldiers = fork_opponent.legions[i].men;
        groups[i].trained = fork_opponent.legions[i].trained;
        groups[i].morale = fork_opponent.legions[i].morale;
    }
    fork_visit_send_groups(groups, fork_opponent.count, ids);
    int came = 0;
    for (int i = 0; i < fork_opponent.count; i++) {
        fork_opponent.legions[i].formation_id = ids[i];
        came += ids[i] != 0;
    }
    if (!came) {
        log_error("Opponent: his legions found no way into the city", 0, 0);
        char turned[300];
        snprintf(turned, sizeof(turned), "The legions of the governor of %s found no way to your city and march home "
            "again.", fork_opponent_city_name());
        fork_expedition_post("The army turns back", turned);
        march_home();
        return;
    }
    for (unsigned int i = 1; i < figure_count(); i++) {
        figure *f = figure_get(i);
        for (int n = 0; n < fork_opponent.count; n++) {
            if (f->state == FIGURE_STATE_ALIVE && f->type == FIGURE_ENEMY_CAESAR_LEGIONARY && ids[n] &&
                f->formation_id == ids[n]) {
                f->collecting_item_id = HIS_SOLDIER;
            }
        }
    }
    fork_opponent.phase = FORK_OPPONENT_HERE;
    fork_conquest_state_let_go();
    fork_raid_state_let_go();
    fork_opponent_mind.n.rival_men = count_rival_men();
    fork_opponent.months_left = FORK_OPPONENT_STAY_MONTHS;
    char text[300];
    snprintf(text, sizeof(text), "The legions of the governor of %s have reached your city, %d soldiers in all. "
        "They have come to burn and plunder. Send out your legions!", fork_opponent_city_name(), count_men());
    char title[120];
    snprintf(title, sizeof(title), "%s attacks", fork_opponent_city_name());
    fork_expedition_post(title, text);
}

static void leave(void)
{
    fork_opponent.leaving = 1;
    fork_opponent.months_left = FORK_OPPONENT_LEAVE_MONTHS;
    char text[700];
    snprintf(text, sizeof(text), "The governor of %s calls his soldiers back. %d of them are still standing, and "
        "they are leaving your city.", fork_opponent_city_name(), count_men());
    char title[120];
    snprintf(title, sizeof(title), "%s withdraws", fork_opponent_city_name());
    if (fork_raid_is_raid()) {
        for (int i = 0; i < fork_opponent.count; i++) {
            fork_attack_clear_order(fork_opponent.legions[i].formation_id);
        }
    }
    if (fork_raid_over() == FORK_RAID_LOADED) {
        char goods[300];
        fork_raid_goods_text(fork_raid.armies[FORK_RAID_OPPONENT].goods, goods, sizeof(goods));
        snprintf(title, sizeof(title), "Your stores are robbed");
        snprintf(text, sizeof(text), "For %d days the men of the governor of %s have held one of your warehouses. They have loaded "
            "%s, and are leaving your city.", FORK_RAID_DAYS, fork_opponent_city_name(), goods);
    } else if (fork_raid_over()) {
        snprintf(text, sizeof(text), "The men of the governor of %s find nothing in your warehouses to carry off, and are leaving "
            "your city.", fork_opponent_city_name());
    }
    fork_expedition_post(title, text);
}

void fork_opponent_give_up(void)
{
    if (fork_opponent.phase == FORK_OPPONENT_OUT) {
        march_home();
    } else if (fork_opponent.phase == FORK_OPPONENT_HERE && !fork_opponent.leaving) {
        leave();
    }
}

int fork_opponent_is_his(const figure *f)
{
    return !fork_visit_active() && f->type == FIGURE_ENEMY_CAESAR_LEGIONARY && f->collecting_item_id == HIS_SOLDIER;
}

static fork_opponent_legion *legion_of(const figure *f)
{
    for (int i = 0; fork_opponent_is_his(f) && i < fork_opponent.count; i++) {
        if (fork_opponent.legions[i].formation_id && fork_opponent.legions[i].formation_id == f->formation_id) {
            return &fork_opponent.legions[i];
        }
    }
    return 0;
}

void fork_opponent_on_fled(const figure *f)
{
    fork_opponent_legion *legion = legion_of(f);
    if (fork_opponent.phase == FORK_OPPONENT_HERE && legion) {
        legion->fled++;
    }
}

static void count_standing(void)
{
    for (int i = 0; i < fork_opponent.count; i++) {
        fork_opponent.legions[i].men = 0;
    }
    for (unsigned int i = 1; i < figure_count(); i++) {
        const figure *f = figure_get(i);
        fork_opponent_legion *legion = f->state == FIGURE_STATE_ALIVE && !figure_is_dead(f) ? legion_of(f) : 0;
        if (legion) {
            legion->men++;
            legion->morale = formation_get(f->formation_id)->morale;
        }
    }
}

static void battle_over(void)
{
    int sent = 0;
    for (int i = 0; i < fork_opponent.count; i++) {
        fork_opponent_legion *legion = &fork_opponent.legions[i];
        legion->men += legion->fled;
        legion->fled = legion->formation_id = 0;
        sent += legion->sent;
    }
    int men = count_men();
    char text[300];
    if (men) {
        snprintf(text, sizeof(text), "The last soldiers of the governor of %s have left your city. Of the %d who "
            "came, %d march home.", fork_opponent_city_name(), sent, men);
    } else {
        snprintf(text, sizeof(text), "All %d soldiers the governor of %s sent against your city have fallen.", sent,
            fork_opponent_city_name());
    }
    fork_expedition_post("The attack is over", text);
    int fallen = fork_opponent_mind.n.rival_men - count_rival_men();
    fork_raid_his_way_home(men);
    fork_opponent_event_add(FORK_OPPONENT_EVENT_BATTLE_AWAY, men * 3 > sent, sent - men, men,
        !men ? -1 : fallen > 0 ? fallen : 0); // nobody came home to tell
    march_home();
}

void fork_opponent_update(void)
{
    if (fork_opponent.phase != FORK_OPPONENT_HERE || fork_visit_active()) {
        return;
    }
    count_standing();
    if (!count_men()) {
        battle_over();
        return;
    }
    if (!fork_opponent.leaving && (fork_raid_over() || (fork_opponent_state_beaten() && !fork_conquest_holds()))) {
        leave();
    }
    for (int i = 0; fork_opponent.leaving && i < fork_opponent.count; i++) {
        if (fork_opponent.legions[i].men) {
            formation_retreat(formation_get(fork_opponent.legions[i].formation_id));
        }
    }
}

void fork_opponent_on_month_end(void)
{
    switch (fork_opponent_state_month()) {
        case FORK_OPPONENT_OUT:
            arrive();
            break;
        case FORK_OPPONENT_HERE:
            count_standing();
            if (!fork_opponent.leaving && fork_conquest_holds()) {
                fork_opponent.months_left = 1; // they stay for it: asked again next month
                break;
            }
            if (!fork_opponent.leaving) {
                leave();
                break;
            }
            log_info("Opponent: taken off the map, as they could not leave:", 0, count_men());
            for (unsigned int i = 1; i < figure_count(); i++) { // something holds them up: they are let go
                figure *f = figure_get(i);
                if (f->state == FIGURE_STATE_ALIVE && !figure_is_dead(f) && legion_of(f)) {
                    fork_visit_remove_soldier(f);
                }
            }
            battle_over(); // who stood until now is in men
            break;
    }
}

void fork_opponent_on_loaded(void)
{
    if (fork_opponent.phase != FORK_OPPONENT_HERE || fork_visit_active()) {
        return;
    }
    for (int i = 0; i < fork_opponent.count; i++) {
        int id = fork_opponent.legions[i].formation_id;
        if (id > 0 && id < formation_count() && formation_get(id)->in_use &&
            formation_get(id)->figure_type == FIGURE_ENEMY_CAESAR_LEGIONARY) {
            fork_attack_restore_kind(id, fork_opponent.legions[i].kind);
        }
    }
}

// in his city
static int take_back(void)
{
    for (int i = 0; i < moving.state.count; i++) {
        const fork_opponent_legion *legion = &moving.state.legions[i];
        fork_expedition_take_back(legion->his_formation_id, legion->men, legion->morale);
    }
    fork_expedition_take_back_rest();
    fork_raid_unload(moving.goods, moving.lost);
    return 1;
}

void fork_opponent_on_frame(void)
{
    if (fork_opponent.phase != FORK_OPPONENT_RETURNED || fork_visit_active() || !window_is(WINDOW_CITY)) {
        return;
    }
    moving.state = fork_opponent;
    memcpy(moving.goods, fork_raid.armies[FORK_RAID_OPPONENT].goods, sizeof(moving.goods));
    fork_opponent_ledger_cause("army home");
    int taken = fork_visit_quietly(0, take_back);
    if (taken == FORK_VISIT_BUSY) {
        return; // they wait before their own city until next month
    }
    if (taken <= 0) {
        log_error("Opponent: his city could not take back its legions", 0, 0);
    }
    if (!fork_visit_active()) {
        fork_raid_came_home(FORK_RAID_OPPONENT, taken > 0 ? moving.lost : moving.goods);
        fork_opponent_state_reset();
    }
}
