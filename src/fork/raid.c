#include "fork/raid.h"

#include "building/building.h"
#include "building/warehouse.h"
#include "core/calc.h"
#include "core/encoding.h"
#include "core/log.h"
#include "empire/trade_prices.h"
#include "figure/figure.h"
#include "figure/formation.h"
#include "figure/formation_layout.h"
#include "fork/attack.h"
#include "fork/conquest.h"
#include "fork/defence.h"
#include "fork/expedition.h"
#include "fork/features.h"
#include "fork/opponent_city.h"
#include "fork/opponent_state.h"
#include "fork/visit.h"
#include "map/grid.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#define NEAR 6 // tiles from the warehouse: a group of 16 is four wide, and there is seldom room for three of them closer
#define AROUND 12 // raiders this near to it are answered
#define FAR_FROM_FORTS 40 // farther makes no difference to the raiders

static int led; // during a visit: no human commands the men
static fork_raid_army visited; // what they did, while the cities change places

static int side_here(void)
{
    return fork_visit_active() ? FORK_RAID_PLAYER : FORK_RAID_OPPONENT;
}

static int is_fighting(void)
{
    return fork_features.opponent &&
        (fork_visit_active() || (fork_opponent.phase == FORK_OPPONENT_HERE && !fork_opponent.leaving));
}

static const int *prices(void)
{
    static int all[RESOURCE_MAX];
    for (int r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        all[r] = trade_price_base_sell(r);
    }
    return all;
}

int fork_raid_is_raid(void)
{
    return fork_raid.armies[side_here()].raiding;
}

int fork_raid_over(void)
{
    return fork_raid.over;
}

// @return the loads in it; 0 if it is no warehouse that can be robbed
static int look_into(building *b, int *goods)
{
    memset(goods, 0, RESOURCE_MAX * sizeof(int));
    if (b->type != BUILDING_WAREHOUSE || b->state != BUILDING_STATE_IN_USE || b->has_plague) {
        return 0;
    }
    for (int r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        goods[r] = building_warehouse_get_amount(b, r);
    }
    return fork_raid_state_sum(goods);
}

static int distance_to(building *store, int x, int y)
{
    int offset = building_warehouse_get_main_grid_offset(store);
    return fork_conquest_tiles_between(x, y, map_grid_offset_to_x(offset), map_grid_offset_to_y(offset), 3);
}

// who still waits at the edge of the map counts too
static int count_all(void)
{
    int men = 0;
    for (int i = 1; i < formation_count(); i++) {
        const formation *m = formation_get(i);
        men += m->in_use && !m->is_legion && fork_attack_get_kind(i) ? m->num_figures : 0;
    }
    return men;
}

static int count_men(building *store, int tiles)
{
    int men = 0;
    for (unsigned int i = 1; i < figure_count(); i++) {
        const figure *f = figure_get(i);
        men += fork_conquest_is_attacker(f) && distance_to(store, f->x, f->y) <= tiles;
    }
    return men;
}

static int is_group(const formation *m)
{
    return m->in_use && !m->is_legion && m->num_figures > 0 && fork_attack_get_kind(m->id) && (m->x_home || m->y_home); // it has come
}

static int score(building *store, const int *goods, int men)
{
    int picked[RESOURCE_MAX], worth = 0, far = FAR_FROM_FORTS;
    fork_raid_state_pick(goods, prices(), men / FORK_RAID_MEN_A_LOAD, picked);
    for (int r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        worth += picked[r] * prices()[r];
    }
    for (int i = 1; i < formation_count(); i++) {
        const formation *m = formation_get(i);
        int distance = m->in_use && m->is_legion ? distance_to(store, m->x, m->y) : far;
        far = distance < far ? distance : far;
    }
    return (worth + 1) * (far + 1);
}

// how many of the group would stand near enough to the warehouse if it were ordered there
static int men_in_reach(const formation *m, building *store, int x, int y)
{
    int men = 0;
    for (int n = 0; n < m->num_figures; n++) {
        men += distance_to(store, x + formation_layout_position_x(m->layout, n), y + formation_layout_position_y(m->layout, n)) <= NEAR;
    }
    return men;
}

// A group needs open ground for all its men, and at least half of them must stand near enough. If there is no such place
// it keeps the order it has
static int order_to(int formation_id, building *store)
{
    const formation *m = formation_get(formation_id);
    int old_x = 0, old_y = 0, x, y, had = fork_attack_get_order(formation_id, &old_x, &old_y);
    if (had && men_in_reach(m, store, old_x, old_y) * 2 >= m->num_figures) {
        return 1;
    }
    int offset = building_warehouse_get_main_grid_offset(store), best = 0, best_x = 0, best_y = 0;
    int middle_x = map_grid_offset_to_x(offset) + 1, middle_y = map_grid_offset_to_y(offset) + 1;
    for (int dy = -8; dy <= 8; dy += 2) {
        for (int dx = -8; dx <= 8; dx += 2) {
            int men = fork_attack_order(formation_id, middle_x + dx, middle_y + dy) && fork_attack_get_order(formation_id, &x, &y) ?
                men_in_reach(m, store, x, y) : 0;
            if (men * 2 >= m->num_figures && men > best) {
                best = men;
                best_x = x;
                best_y = y;
            }
        }
    }
    fork_attack_clear_order(formation_id);
    if (best) {
        return fork_attack_order(formation_id, best_x, best_y);
    }
    if (had) {
        fork_attack_order(formation_id, old_x, old_y);
    }
    return 0;
}

// the best one that a group finds a way to; if none does today, they ask again tomorrow
static void choose_store(int group)
{
    static unsigned char tried[20000];
    int goods[RESOURCE_MAX], men = count_all(), any = 0;
    memset(tried, 0, sizeof(tried));
    fork_raid.store = 0;
    while (1) {
        int best = 0, most = 0;
        for (int i = 1; i < building_count() && i < (int) sizeof(tried); i++) {
            building *b = building_get(i);
            int points = !tried[i] && look_into(b, goods) ? score(b, goods, men) : 0;
            if (points > most) {
                most = points;
                best = i;
            }
        }
        if (!best) {
            break;
        }
        any = tried[best] = 1;
        if (order_to(group, building_get(best))) {
            fork_raid.store = best;
            log_info("Raid: they go for the warehouse", 0, best);
            return;
        }
        log_info("Raid: no way or no room at the warehouse", 0, best);
    }
    if (!any) {
        fork_raid.over = FORK_RAID_NOTHING_THERE;
        log_info("Raid: there is nothing to take", 0, 0);
    }
}

int fork_raid_lead(void)
{
    if (fork_visit_active()) {
        led = 1;
    }
    if (!fork_raid_is_raid()) {
        return 0;
    }
    if (!is_fighting() || fork_raid.over) {
        return 1;
    }
    int goods[RESOURCE_MAX];
    for (int i = 1; i < formation_count() && !fork_raid.over; i++) {
        if (!is_group(formation_get(i))) {
            continue;
        }
        if (!fork_raid.store || !look_into(building_get(fork_raid.store), goods)) { // it fell, or somebody emptied it
            if (fork_raid.store) {
                log_info("Raid: that warehouse is lost to them, state:", 0, building_get(fork_raid.store)->state);
            }
            choose_store(i);
        }
        if (fork_raid.store) {
            order_to(i, building_get(fork_raid.store)); // who finds no room keeps the order he has
        }
    }
    return 1;
}

static void tell_loaded(const int *picked)
{
    if (!fork_visit_active() || led) {
        return; // the opponent's men: told as they leave (opponent.c)
    }
    char goods[300], text[600];
    fork_raid_goods_text(picked, goods, sizeof(goods));
    snprintf(text, sizeof(text), "For %d days your men have held one of your rival's warehouses. They have loaded %s, and carry it "
        "until you call them home.", FORK_RAID_DAYS, goods);
    fork_expedition_post("Your men rob a warehouse", text);
}

static void tell_held(int store)
{
    if (fork_visit_active() || fork_raid.told == store) {
        return;
    }
    fork_raid.told = store;
    char text[400];
    snprintf(text, sizeof(text), "The men of the governor of %s stand at one of your warehouses. If nobody drives them off within "
        "%d days, they will carry off what they can.", fork_opponent_city_name(), FORK_RAID_DAYS - 1);
    fork_expedition_post("The enemy is at your stores", text);
}

static void (*watch)(int before_loading); // for checks

static void load_up(building *store, const int *goods, int men_there)
{
    fork_raid_army *army = &fork_raid.armies[side_here()];
    int picked[RESOURCE_MAX], loads = fork_raid_state_loads(men_there, count_all(), fork_raid_state_sum(army->goods));
    if (!fork_raid_state_pick(goods, prices(), loads, picked)) {
        return; // they carry all they can
    }
    if (watch) {
        watch(1);
    }
    for (int r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        picked[r] = building_warehouse_try_remove_resource(store, r, picked[r]);
        army->goods[r] += picked[r];
    }
    if (watch) {
        watch(0);
    }
    building_warehouse_recount_resources(store);
    army->taken += fork_raid_state_sum(picked);
    log_info("Raid: loads taken from a warehouse:", 0, fork_raid_state_sum(picked));
    if (!fork_visit_active() || led) {
        fork_raid.over = FORK_RAID_LOADED;
    }
    tell_loaded(picked);
}

void fork_raid_update(void)
{
    if (!is_fighting() || fork_raid.over) {
        return;
    }
    if (!fork_visit_active()) {
        fork_raid_lead();
    }
    int by_hand = fork_visit_active() && !led;
    if (!by_hand && !fork_raid_is_raid()) {
        return;
    }
    for (int i = 1; i < building_count() && !fork_raid.over; i++) {
        building *b = building_get(i);
        int goods[RESOURCE_MAX];
        if (b->type != BUILDING_WAREHOUSE || (!by_hand && i != fork_raid.store)) {
            continue;
        }
        int there = look_into(b, goods) ? count_men(b, NEAR) : 0;
        int day = fork_raid_state_day(i, there);
        if (day == 1) {
            tell_held(i);
        } else if (day == 2) {
            load_up(b, goods, there);
        }
    }
}

int fork_raid_spares(building *b)
{
    if ((b->type != BUILDING_WAREHOUSE && b->type != BUILDING_WAREHOUSE_SPACE) || !is_fighting()) {
        return 0;
    }
    return fork_visit_active() && !led ? 1 : fork_raid_is_raid() && (int) building_main(b)->id == fork_raid.store;
}

static int strength_at(building *store)
{
    int sum = 0;
    for (int i = 1; i < formation_count(); i++) {
        const formation *m = formation_get(i);
        sum += is_group(m) && distance_to(store, m->x_home, m->y_home) <= AROUND ? fork_defence_strength(m) : 0;
    }
    return sum;
}

// the raiders nearest to a legion that can go for them
static int nearest_group(void)
{
    int best = 0, nearest = 0;
    for (int i = 1; i < formation_count(); i++) {
        const formation *raiders = formation_get(i);
        for (int n = 1; is_group(raiders) && n < formation_count(); n++) {
            const formation *m = formation_get(n);
            int distance = fork_defence_is_fit(m) ? calc_maximum_distance(m->x_home, m->y_home, raiders->x_home, raiders->y_home) : 0;
            if (fork_defence_is_fit(m) && (!best || distance < nearest)) {
                best = i;
                nearest = distance;
            }
        }
    }
    return best;
}

int fork_raid_seen_at(int *x, int *y)
{
    static int answered, followed;
    int store = 0, least = 0, group = 0, nearest = 0;
    if (!is_fighting() || fork_raid.over) {
        followed = answered = 0;
        return 0;
    }
    for (int i = 0; i < fork_raid.hold_count; i++) { // several in a battle by hand: the weakest first, and that one until it is free
        building *b = building_get(fork_raid.holds[i].store);
        int strong = count_men(b, NEAR) ? strength_at(b) : 0;
        if (strong && (!store || strong < least || (int) b->id == answered)) {
            store = b->id;
            least = store == answered ? 0 : strong;
        }
    }
    answered = store;
    for (int i = 1; store && i < formation_count(); i++) {
        const formation *m = formation_get(i);
        int distance = is_group(m) ? distance_to(building_get(store), m->x_home, m->y_home) : 0;
        if (is_group(m) && (!group || distance < nearest)) {
            group = i;
            nearest = distance;
        }
    }
    if (!group && fork_raid_is_raid()) { // on the way: the city doesn't know where they want to go
        group = followed && is_group(formation_get(followed)) ? followed : nearest_group();
        followed = group;
    }
    if (!group) {
        return 0;
    }
    *x = formation_get(group)->x_home;
    *y = formation_get(group)->y_home;
    return 1;
}

void fork_raid_watch(void (*callback)(int before_loading))
{
    watch = callback;
}

int fork_raid_leaving_home(void)
{
    return fork_raid.armies[FORK_RAID_PLAYER].raiding;
}

void fork_raid_begin_visit(int raiding)
{
    fork_raid_state_reset(); // of his own city's file
    fork_raid_state_send(FORK_RAID_PLAYER, raiding);
    led = 0;
}

void fork_raid_end_visit(void)
{
    visited = fork_raid.armies[FORK_RAID_PLAYER];
    fork_raid_state_reset(); // his file is written next
}

// up to eight goods in the four numbers of an event, the most valuable first
static void tell_him(int kind, const int *goods)
{
    int values[FORK_OPPONENT_EVENT_VALUES] = { 0 }, left[RESOURCE_MAX];
    memcpy(left, goods, sizeof(left));
    for (int n = 0; n < 2 * FORK_OPPONENT_EVENT_VALUES; n++) {
        int best = 0;
        for (int r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
            best = left[r] > 0 && (!best || prices()[r] > prices()[best]) ? r : best;
        }
        if (best) {
            values[n / 2] |= (best << 8 | (left[best] < 255 ? left[best] : 255)) << (n % 2 ? 16 : 0);
            left[best] = 0;
        }
    }
    fork_opponent_event_add(kind, values[0], values[1], values[2], values[3]);
}

void fork_raid_after_visit(int survivors)
{
    fork_raid_army *army = &fork_raid.armies[FORK_RAID_PLAYER];
    if (visited.taken) {
        tell_him(FORK_OPPONENT_EVENT_RAIDED, visited.goods);
    }
    army->taken += visited.taken;
    memcpy(army->goods, visited.goods, sizeof(army->goods));
    fork_raid_state_keep(army->goods, prices(), survivors);
    memset(&visited, 0, sizeof(visited));
}

void fork_raid_his_way_home(int men)
{
    fork_raid_army *army = &fork_raid.armies[FORK_RAID_OPPONENT];
    fork_raid_state_keep(army->goods, prices(), men);
    if (army->raiding && men) { // else nobody came home to tell
        tell_him(FORK_OPPONENT_EVENT_RAID_TOOK, army->goods);
    }
}

void fork_raid_unload(const int *goods, int *lost)
{
    memset(lost, 0, RESOURCE_MAX * sizeof(int));
    for (int r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        lost[r] = building_warehouses_add_resource(r, goods[r], 1);
        lost[r] = building_warehouses_add_resource(r, lost[r], 0); // where it isn't wanted, but has room
    }
}

void fork_raid_came_home(fork_raid_side side, const int *lost)
{
    fork_raid_army *army = &fork_raid.armies[side];
    int stored[RESOURCE_MAX], home = fork_raid_state_sum(army->goods), spilled = fork_raid_state_sum(lost);
    for (int r = 0; r < RESOURCE_MAX; r++) {
        stored[r] = army->goods[r] - lost[r];
    }
    army->home += home;
    army->stored += home - spilled;
    if (side == FORK_RAID_OPPONENT && home) {
        tell_him(FORK_OPPONENT_EVENT_RAID_STORED, stored);
        if (spilled) {
            tell_him(FORK_OPPONENT_EVENT_RAID_NO_ROOM, lost);
        }
    }
    memset(army->goods, 0, sizeof(army->goods));
}

void fork_raid_goods_text(const int *goods, char *text, size_t size)
{
    int kinds = 0, written = 0;
    for (int r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        kinds += goods[r] > 0;
    }
    snprintf(text, size, "nothing");
    for (int r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        if (goods[r] <= 0) {
            continue;
        }
        char name[60];
        encoding_to_utf8(resource_get_data(r)->text, name, sizeof(name), 0);
        *name = (char) tolower((unsigned char) *name);
        size_t length = written ? strlen(text) : 0;
        snprintf(text + length, size - length, "%s%d %s of %s", !written ? "" : written == kinds - 1 ? " and " : ", ", goods[r],
            goods[r] == 1 ? "load" : "loads", name);
        written++;
    }
}
