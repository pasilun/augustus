#include "fork/expedition.h"

#include "city/map.h"
#include "city/message.h"
#include "core/log.h"
#include "figure/figure.h"
#include "figure/formation.h"
#include "figure/formation_legion.h"
#include "figure/route.h"
#include "fork/conquest.h"
#include "fork/duel.h"
#include "fork/features.h"
#include "fork/expedition_state.h"
#include "fork/opponent_state.h"
#include "fork/raid.h"
#include "game/time.h"
#include "graphics/window.h"
#include "map/figure.h"
#include "map/grid.h"
#include "scenario/custom_messages.h"
#include "scenario/message_media_text_blob.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#define BUSY_SECONDS 10 // while his city is in use the legions ask for it in every frame, then once a month

void fork_expedition_post(const char *title, const char *text)
{
    custom_message_t *message = custom_messages_create_blank();
    if (!message) {
        log_error("Expedition: unable to create the message", 0, 0);
        return;
    }
    message->title = message_media_text_blob_add_encoded(title);
    message->display_text = message_media_text_blob_add_encoded(text);
    city_message_post(1, MESSAGE_CUSTOM_MESSAGE, message->id, 0);
}

// the legion, or 0 if its fort is gone since it left
static formation *legion_at(int index)
{
    int id = fork_expedition.legions[index].formation_id;
    formation *m = id > 0 && id < formation_count() ? formation_get(id) : 0;
    return m && m->in_use && m->is_legion && m->in_distant_battle ? m : 0;
}

static void kill_men(const formation *m, int fallen)
{
    for (int n = 0; n < MAX_FORMATION_FIGURES && fallen > 0; n++) {
        figure *f = figure_get(m->figures[n]);
        if (m->figures[n] && !figure_is_dead(f)) {
            f->state = FIGURE_STATE_DEAD;
            fallen--;
        }
    }
}

static int is_at_home(const formation *m)
{
    return m->in_use && m->is_legion && m->is_at_fort && !m->in_distant_battle && !m->cursed_by_mars;
}

// adds the legion to the expedition. @return the number of its soldiers
static int send_legion(formation *m)
{
    int men = formation_legion_count_alive_soldiers(m->id);
    if (men > 0) {
        fork_expedition_legion *legion = &fork_expedition.legions[fork_expedition.count++];
        legion->formation_id = m->id;
        legion->sent = legion->men = men;
        formation_legion_dispatch_soldiers(m);
    }
    return men;
}

static int count_men(void)
{
    int men = 0;
    for (int i = 0; i < fork_expedition.count; i++) {
        men += fork_expedition.legions[i].men;
    }
    return men;
}

int fork_expedition_has(int formation_id)
{
    return fork_expedition_state_has(formation_id);
}

int fork_expedition_marked_soldiers(void)
{
    int men = 0, legions = 0;
    for (int i = 1; i < formation_count() && legions < FORK_EXPEDITION_MAX_LEGIONS; i++) {
        const formation *m = formation_get(i);
        int soldiers = is_at_home(m) && m->empire_service ? formation_legion_count_alive_soldiers(i) : 0;
        men += soldiers;
        legions += soldiers > 0;
    }
    return men;
}

static int start(const char *his_save, int raiding)
{
    if (fork_expedition.phase || fork_visit_active() || fork_conquest_over() || (his_save && strlen(his_save) >= FORK_EXPEDITION_PATH)) {
        return 0;
    }
    fork_expedition_state_reset();
    int sent = 0;
    for (int i = 1; i < formation_count() && fork_expedition.count < FORK_EXPEDITION_MAX_LEGIONS; i++) {
        formation *m = formation_get(i);
        if (is_at_home(m) && m->empire_service) {
            sent += send_legion(m);
        }
    }
    if (!sent) {
        return 0;
    }
    if (his_save) {
        snprintf(fork_expedition.his_save, FORK_EXPEDITION_PATH, "%s", his_save);
    }
    fork_raid_state_send(FORK_RAID_PLAYER, raiding);
    fork_expedition.phase = FORK_EXPEDITION_OUT;
    fork_expedition.months_left = FORK_EXPEDITION_MARCH_MONTHS;
    char text[300];
    snprintf(text, sizeof(text), "%d of your soldiers have left their forts and march on your rival's %s. They "
        "will stand before his city in %d months. Until they return, your own city must do without them.", sent,
        raiding ? "warehouses" : "city",
        FORK_EXPEDITION_MARCH_MONTHS);
    fork_expedition_post("Your legions march", text);
    fork_opponent_event_add(FORK_OPPONENT_EVENT_ARMY_SEEN, sent, 0, 0, 0);
    return sent;
}

int fork_expedition_start(const char *his_save)
{
    return start(his_save, 0);
}

int fork_expedition_start_raid(const char *his_save)
{
    return fork_features.opponent ? start(his_save, 1) : 0;
}

static void march_home(void)
{
    if (count_men() <= 0) {
        fork_expedition_state_reset();
        return;
    }
    fork_expedition.phase = FORK_EXPEDITION_HOMEWARD;
    fork_expedition.months_left = FORK_EXPEDITION_MARCH_MONTHS;
}

static void come_home(void)
{
    int men = 0, sent = 0;
    for (int i = 0; i < fork_expedition.count; i++) {
        formation *m = legion_at(i);
        sent += fork_expedition.legions[i].sent;
        if (m) {
            men += formation_legion_count_alive_soldiers(m->id);
            formation_legion_return_soldiers(m);
        }
    }
    fork_expedition_state_reset();
    int lost[RESOURCE_MAX];
    const fork_raid_army *army = &fork_raid.armies[FORK_RAID_PLAYER];
    int loads = fork_raid_state_sum(army->goods);
    char goods[300], text[1000];
    fork_raid_goods_text(army->goods, goods, sizeof(goods));
    fork_raid_unload(army->goods, lost);
    fork_raid_came_home(FORK_RAID_PLAYER, lost);
    snprintf(text, sizeof(text), "Of the %d soldiers you sent against your rival's city, %d have come home and are on "
        "their way to their forts.", sent, men);
    if (loads) {
        size_t length = strlen(text);
        snprintf(text + length, sizeof(text) - length, " They have brought %s from your rival's warehouses.", goods);
        if (fork_raid_state_sum(lost)) {
            fork_raid_goods_text(lost, goods, sizeof(goods));
            length = strlen(text);
            snprintf(text + length, sizeof(text) - length, " Your own have no room for %s: that is lost.", goods);
        }
    }
    fork_expedition_post("Your legions return", text);
}

// a soldier is at once at a place on the map, or away from it
static void put(figure *f, int x, int y, int away)
{
    map_figure_delete(f);
    figure_route_remove(f);
    f->x = f->previous_tile_x = f->destination_x = x;
    f->y = f->previous_tile_y = f->destination_y = y;
    f->grid_offset = map_grid_offset(x, y);
    f->progress_on_tile = 15;
    map_figure_add(f);
    f->is_ghost = away;
    f->formation_at_rest = 1;
    f->action_state = away ? FIGURE_ACTION_89_SOLDIER_AT_DISTANT_BATTLE : FIGURE_ACTION_81_SOLDIER_GOING_TO_FORT;
}

// no time passes in the opponent's city, so nobody can walk
static void place(const formation *m, int x, int y, int away)
{
    for (int n = 0; n < MAX_FORMATION_FIGURES; n++) {
        figure *f = figure_get(m->figures[n]);
        if (m->figures[n] && !figure_is_dead(f)) {
            put(f, x, y, away);
        }
    }
}

// Who still walks to the edge of the map goes on if something held him up; when the march is over he is gone from the
// city, wherever he was: the way through it is part of the three months
static void walk_out(int arrived)
{
    for (int i = 0; i < fork_expedition.count; i++) {
        const formation *m = legion_at(i);
        for (int n = 0; m && n < MAX_FORMATION_FIGURES; n++) {
            figure *f = figure_get(m->figures[n]);
            if (!m->figures[n] || figure_is_dead(f) || f->action_state == FIGURE_ACTION_89_SOLDIER_AT_DISTANT_BATTLE) {
                continue;
            }
            if (arrived) {
                fork_visit_let_go(f);
                f->opponent_id = f->attacker_id1 = f->attacker_id2 = 0;
                f->num_attackers = 0;
                put(f, city_map_exit_point()->x, city_map_exit_point()->y, 1);
            } else if (f->action_state != FIGURE_ACTION_150_ATTACK) {
                f->action_state = FIGURE_ACTION_87_SOLDIER_GOING_TO_DISTANT_BATTLE;
            }
        }
    }
}

void fork_expedition_on_month_end(void)
{
    if (fork_duel_nobody_there()) {
        return; // the opponent's city, played beside the game: his file must not get the player's letters
    }
    if (fork_expedition.phase == FORK_EXPEDITION_OUT) {
        walk_out(fork_expedition.months_left <= 1);
    }
    switch (fork_expedition_state_month()) {
        case FORK_EXPEDITION_OUT:
            fork_expedition_post("Your legions have arrived", "Your legions stand before your rival's city and await "
                "your orders. To call them home, select that city on the empire map.");
            break;
        case FORK_EXPEDITION_HOMEWARD:
            come_home();
            break;
    }
}

void fork_expedition_group(int index, fork_visit_group *group)
{
    memset(group, 0, sizeof(*group));
    const formation *m = legion_at(index);
    if (m) {
        group->kind = fork_attack_kind_of_fort(m->figure_type);
        group->soldiers = fork_expedition.legions[index].men;
        group->trained = m->has_military_training;
        group->morale = m->morale;
        group->legion_id = m->legion_id;
    }
}

void fork_expedition_on_frame(void)
{
    if (fork_expedition.phase != FORK_EXPEDITION_ARRIVED || fork_visit_active() || !window_is(WINDOW_CITY)) {
        return;
    }
    static time_t asked_since;
    static int asked_month = -1;
    int month = game_time_total_months();
    if (asked_month == month && time(0) - asked_since >= BUSY_SECONDS) {
        return;
    }
    fork_visit_group groups[FORK_EXPEDITION_MAX_LEGIONS] = { 0 };
    for (int i = 0; i < fork_expedition.count; i++) {
        const formation *m = legion_at(i);
        fork_expedition.legions[i].men = m ? formation_legion_count_alive_soldiers(m->id) : 0;
        if (m) {
            fork_expedition_group(i, &groups[i]);
        }
    }
    if (count_men() <= 0) {
        fork_expedition_state_reset(); // all were lost on the way, or their forts are gone
        return;
    }
    char path[FORK_EXPEDITION_PATH];
    snprintf(path, sizeof(path), "%s", fork_expedition.his_save); // his city's save has its own expedition section
    if (!fork_visit_go_groups(*path ? path : 0, groups, fork_expedition.count)) {
        if (fork_visit_was_busy()) {
            if (asked_month != month) {
                asked_month = month;
                asked_since = time(0);
            }
            return;
        }
        log_error("Expedition: the opponent's city could not be opened", path, 0);
        fork_expedition_post("Your legions turn back", "Your legions found no way to your rival's city and march home again.");
        march_home();
    }
}

void fork_expedition_on_battle_over(const fork_visit_group *groups, int count)
{
    if (fork_expedition.phase != FORK_EXPEDITION_ARRIVED || count != fork_expedition.count) {
        return;
    }
    int arrived = count_men();
    for (int i = 0; i < count; i++) {
        formation *m = legion_at(i);
        int fallen = fork_expedition.legions[i].men - groups[i].soldiers;
        fork_expedition.legions[i].men = m ? groups[i].soldiers : 0;
        if (!m) {
            continue;
        }
        kill_men(m, fallen);
        if (groups[i].soldiers > 0) {
            formation_change_morale(m, groups[i].morale - m->morale);
        } else { // as after a lost battle of Caesar's: the fort is empty and takes recruits
            formation_change_morale(m, -75);
            m->in_distant_battle = 0;
            m->is_at_fort = 1;
        }
    }
    formation_calculate_figures();
    int men = count_men();
    const fork_raid_army *army = &fork_raid.armies[FORK_RAID_PLAYER];
    char text[700];
    if (men > 0) {
        snprintf(text, sizeof(text), "The battle in your rival's city is over. %d of your soldiers fell, and %d march "
            "home. Expect them in %d months.", arrived - men, men, FORK_EXPEDITION_MARCH_MONTHS);
        if (army->raiding || fork_raid_state_sum(army->goods)) {
            char goods[300];
            size_t length = strlen(text);
            fork_raid_goods_text(army->goods, goods, sizeof(goods));
            snprintf(text + length, sizeof(text) - length, " From his warehouses they carry %s.", goods);
        }
    } else {
        snprintf(text, sizeof(text), "All %d soldiers you sent against your rival's city have fallen. Their forts stand "
            "empty.", arrived);
    }
    fork_expedition_post(men > 0 ? "Your legions march home" : "Your legions are lost", text);
    march_home();
}

int fork_expedition_send_fittest(int legions)
{
    fork_expedition_take_back_rest(); // of an attack that the player's game knows nothing of, as it was loaded again
    int sent = 0;
    while (fork_expedition.count < legions && fork_expedition.count < FORK_EXPEDITION_MAX_LEGIONS) {
        formation *best = 0;
        int most = 0;
        for (int i = 1; i < formation_count(); i++) {
            formation *m = formation_get(i);
            int fitness = is_at_home(m) ? formation_legion_count_alive_soldiers(i) * (m->morale + 1) : 0;
            if (fitness > most) {
                best = m;
                most = fitness;
            }
        }
        if (!best) {
            break;
        }
        sent += send_legion(best);
        place(best, city_map_exit_point()->x, city_map_exit_point()->y, 1);
    }
    fork_expedition.phase = sent ? FORK_EXPEDITION_OUT : FORK_EXPEDITION_NONE;
    return sent;
}

int fork_expedition_can_send(int formation_id)
{
    return formation_id > 0 && formation_id < formation_count() && is_at_home(formation_get(formation_id)) &&
        formation_legion_count_alive_soldiers(formation_id) > 0;
}

int fork_expedition_send_named(const int *ids, int count)
{
    fork_expedition_take_back_rest(); // as above
    int sent = 0;
    for (int i = 0; i < count && fork_expedition.count < FORK_EXPEDITION_MAX_LEGIONS; i++) {
        if (fork_expedition_can_send(ids[i]) && !fork_expedition_state_has(ids[i])) {
            sent += send_legion(formation_get(ids[i]));
            place(formation_get(ids[i]), city_map_exit_point()->x, city_map_exit_point()->y, 1);
        }
    }
    fork_expedition.phase = sent ? FORK_EXPEDITION_OUT : FORK_EXPEDITION_NONE;
    return sent;
}

void fork_expedition_take_back(int formation_id, int men, int morale)
{
    for (int i = 0; fork_expedition.phase && i < fork_expedition.count; i++) {
        formation *m = legion_at(i);
        if (!m || m->id != formation_id) {
            continue;
        }
        kill_men(m, formation_legion_count_alive_soldiers(m->id) - men);
        formation_change_morale(m, men > 0 ? morale - m->morale : -75);
        m->in_distant_battle = 0;
        m->is_at_fort = 1;
        place(m, m->x, m->y, 0);
        formation_calculate_figures();
    }
}

void fork_expedition_take_back_rest(void)
{
    for (int i = 0; fork_expedition.phase && i < fork_expedition.count; i++) {
        const formation *m = legion_at(i);
        if (m) {
            fork_expedition_take_back(m->id, formation_legion_count_alive_soldiers(m->id), m->morale);
        }
    }
    fork_expedition_state_reset();
}
