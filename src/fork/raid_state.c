#include "fork/raid_state.h"

#include "fork/save_ext.h"

#include <string.h>

fork_raid_state fork_raid;

void fork_raid_state_reset(void)
{
    memset(&fork_raid, 0, sizeof(fork_raid));
}

static size_t size(void)
{
    return (1 + FORK_RAID_SIDES * (4 + RESOURCE_MAX) + 4 + 2 * fork_raid.hold_count) * 4;
}

static void save(buffer *buf)
{
    buffer_write_i32(buf, RESOURCE_MAX);
    for (int side = 0; side < FORK_RAID_SIDES; side++) {
        const fork_raid_army *army = &fork_raid.armies[side];
        buffer_write_i32(buf, army->raiding);
        buffer_write_i32(buf, army->taken);
        buffer_write_i32(buf, army->home);
        buffer_write_i32(buf, army->stored);
        for (int r = 0; r < RESOURCE_MAX; r++) {
            buffer_write_i32(buf, army->goods[r]);
        }
    }
    buffer_write_i32(buf, fork_raid.store);
    buffer_write_i32(buf, fork_raid.over);
    buffer_write_i32(buf, fork_raid.told);
    buffer_write_i32(buf, fork_raid.hold_count);
    for (int i = 0; i < fork_raid.hold_count; i++) {
        buffer_write_i32(buf, fork_raid.holds[i].store);
        buffer_write_i32(buf, fork_raid.holds[i].days);
    }
}

static void load(buffer *buf, int version)
{
    (void) version; // only version 1 so far
    fork_raid_state_reset();
    int resources = buffer_read_i32(buf);
    if (resources < 0 || resources > 1000) {
        return;
    }
    for (int side = 0; side < FORK_RAID_SIDES; side++) {
        fork_raid_army *army = &fork_raid.armies[side];
        army->raiding = buffer_read_i32(buf);
        army->taken = buffer_read_i32(buf);
        army->home = buffer_read_i32(buf);
        army->stored = buffer_read_i32(buf);
        for (int r = 0; r < resources; r++) {
            int loads = buffer_read_i32(buf);
            if (r < RESOURCE_MAX) {
                army->goods[r] = loads > 0 ? loads : 0;
            }
        }
    }
    fork_raid.store = buffer_read_i32(buf);
    fork_raid.over = buffer_read_i32(buf);
    fork_raid.told = buffer_read_i32(buf);
    int count = buffer_read_i32(buf);
    if (count < 0 || count > FORK_RAID_HOLDS) {
        fork_raid_state_reset();
        return;
    }
    fork_raid.hold_count = count;
    for (int i = 0; i < count; i++) {
        fork_raid.holds[i].store = buffer_read_i32(buf);
        fork_raid.holds[i].days = buffer_read_i32(buf);
    }
}

void fork_raid_state_register(void)
{
    static const fork_save_section section = {
        { 'R', 'A', 'I', 'D' }, 1, size, save, load, fork_raid_state_reset
    };
    fork_raid_state_reset();
    fork_save_ext_register(&section);
}

void fork_raid_state_let_go(void)
{
    fork_raid.store = fork_raid.over = fork_raid.told = fork_raid.hold_count = 0;
}

void fork_raid_state_send(fork_raid_side side, int raiding)
{
    fork_raid.armies[side].raiding = raiding;
    memset(fork_raid.armies[side].goods, 0, sizeof(fork_raid.armies[side].goods));
}

static int hold_of(int store)
{
    for (int i = 0; i < fork_raid.hold_count; i++) {
        if (fork_raid.holds[i].store == store) {
            return i;
        }
    }
    return -1;
}

int fork_raid_state_days(int store)
{
    int i = hold_of(store);
    return i < 0 ? 0 : fork_raid.holds[i].days;
}

int fork_raid_state_day(int store, int men_there)
{
    int i = hold_of(store);
    if (men_there >= FORK_RAID_MEN && i < 0 && fork_raid.hold_count < FORK_RAID_HOLDS) {
        i = fork_raid.hold_count++;
        fork_raid.holds[i].store = store;
        fork_raid.holds[i].days = 0;
    }
    if (i < 0) {
        return 0;
    }
    if (men_there >= FORK_RAID_MEN && ++fork_raid.holds[i].days < FORK_RAID_DAYS) {
        return fork_raid.holds[i].days == 1;
    }
    if (men_there > 0 && men_there < FORK_RAID_MEN) {
        return 0;
    }
    fork_raid.holds[i] = fork_raid.holds[--fork_raid.hold_count];
    return men_there > 0 ? 2 : 0;
}

int fork_raid_state_loads(int men_there, int men_in_all, int carried)
{
    int loads = men_there / FORK_RAID_MEN_A_LOAD, room = men_in_all / FORK_RAID_MEN_A_LOAD - carried;
    loads = loads < room ? loads : room;
    return loads > 0 ? loads : 0;
}

int fork_raid_state_pick(const int *there, const int *prices, int loads, int *picked)
{
    int left = loads;
    memset(picked, 0, RESOURCE_MAX * sizeof(int));
    while (left > 0) {
        int best = 0;
        for (int r = 1; r < RESOURCE_MAX; r++) {
            if (there[r] > picked[r] && (!best || prices[r] > prices[best])) {
                best = r;
            }
        }
        if (!best) {
            break;
        }
        picked[best] = there[best] < left ? there[best] : left;
        left -= picked[best];
    }
    return loads > 0 ? loads - left : 0;
}

int fork_raid_state_sum(const int *goods)
{
    int loads = 0;
    for (int r = 0; r < RESOURCE_MAX; r++) {
        loads += goods[r];
    }
    return loads;
}

void fork_raid_state_keep(int *goods, const int *prices, int men)
{
    int kept[RESOURCE_MAX];
    fork_raid_state_pick(goods, prices, men / FORK_RAID_MEN_A_LOAD, kept);
    memcpy(goods, kept, sizeof(kept));
}
