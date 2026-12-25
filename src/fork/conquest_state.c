#include "fork/conquest_state.h"

#include "fork/save_ext.h"

#include <string.h>

fork_conquest_state fork_conquest;

static void reset(void)
{
    memset(&fork_conquest, 0, sizeof(fork_conquest));
    fork_conquest.last_day = fork_conquest.told_month = -1;
}

static size_t size(void)
{
    return 8 * 4;
}

static void save(buffer *buf)
{
    buffer_write_i32(buf, fork_conquest.taken);
    buffer_write_i32(buf, fork_conquest.days);
    buffer_write_i32(buf, fork_conquest.last_day);
    buffer_write_i32(buf, fork_conquest.told_month);
    buffer_write_i32(buf, fork_conquest.x);
    buffer_write_i32(buf, fork_conquest.y);
    buffer_write_i32(buf, fork_conquest.size);
    buffer_write_i32(buf, fork_conquest.place);
}

static void load(buffer *buf, int version)
{
    (void) version; // only version 1 so far
    fork_conquest.taken = buffer_read_i32(buf);
    fork_conquest.days = buffer_read_i32(buf);
    fork_conquest.last_day = buffer_read_i32(buf);
    fork_conquest.told_month = buffer_read_i32(buf);
    fork_conquest.x = buffer_read_i32(buf);
    fork_conquest.y = buffer_read_i32(buf);
    fork_conquest.size = buffer_read_i32(buf);
    fork_conquest.place = buffer_read_i32(buf);
    if (fork_conquest.taken < FORK_CONQUEST_NONE || fork_conquest.taken > FORK_CONQUEST_BY_OPPONENT ||
        fork_conquest.days < 0 || fork_conquest.days > FORK_CONQUEST_DAYS) {
        reset();
    }
}

void fork_conquest_state_register(void)
{
    static const fork_save_section section = {
        { 'C', 'O', 'N', 'Q' }, 1, size, save, load, reset
    };
    reset();
    fork_save_ext_register(&section);
}

void fork_conquest_state_let_go(void)
{
    fork_conquest.days = 0;
    fork_conquest.told_month = -1;
}

int fork_conquest_state_too_few(int attackers, int defenders)
{
    return defenders * 4 < attackers;
}

int fork_conquest_state_day(int attackers_there, int defenders_near)
{
    if (attackers_there < FORK_CONQUEST_MEN || !fork_conquest_state_too_few(attackers_there, defenders_near)) {
        fork_conquest.days = defenders_near >= attackers_there ? 0 : fork_conquest.days;
        return 0;
    }
    fork_conquest.days++;
    return fork_conquest.days >= FORK_CONQUEST_DAYS ? 2 : fork_conquest.days == 1;
}

static int outside(int tile, int start)
{
    int end = start + fork_conquest.size - 1;
    return tile < start ? start - tile : tile > end ? tile - end : 0;
}

int fork_conquest_state_distance(int x, int y)
{
    int dx = outside(x, fork_conquest.x), dy = outside(y, fork_conquest.y);
    return dx > dy ? dx : dy;
}
