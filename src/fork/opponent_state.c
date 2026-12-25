#include "fork/opponent_state.h"

#include "fork/save_ext.h"

#include <string.h>

fork_opponent_state fork_opponent;
fork_opponent_city_state fork_opponent_city;

void fork_opponent_state_reset(void)
{
    memset(&fork_opponent, 0, sizeof(fork_opponent));
}

static size_t size(void)
{
    return 4 * 4 + fork_opponent.count * 8 * 4;
}

static void save(buffer *buf)
{
    buffer_write_i32(buf, fork_opponent.phase);
    buffer_write_i32(buf, fork_opponent.months_left);
    buffer_write_i32(buf, fork_opponent.leaving);
    buffer_write_i32(buf, fork_opponent.count);
    for (int i = 0; i < fork_opponent.count; i++) {
        const fork_opponent_legion *legion = &fork_opponent.legions[i];
        buffer_write_i32(buf, legion->his_formation_id);
        buffer_write_i32(buf, legion->formation_id);
        buffer_write_i32(buf, legion->kind);
        buffer_write_i32(buf, legion->trained);
        buffer_write_i32(buf, legion->morale);
        buffer_write_i32(buf, legion->sent);
        buffer_write_i32(buf, legion->men);
        buffer_write_i32(buf, legion->fled);
    }
}

static void load(buffer *buf, int version)
{
    (void) version; // only version 1 so far
    fork_opponent_state_reset();
    int phase = buffer_read_i32(buf);
    int months_left = buffer_read_i32(buf);
    int leaving = buffer_read_i32(buf);
    int count = buffer_read_i32(buf);
    if (phase < FORK_OPPONENT_NONE || phase > FORK_OPPONENT_RETURNED || count < 0 || count > FORK_OPPONENT_MAX_LEGIONS) {
        return;
    }
    fork_opponent.phase = phase;
    fork_opponent.months_left = months_left;
    fork_opponent.leaving = leaving;
    fork_opponent.count = count;
    for (int i = 0; i < count; i++) {
        fork_opponent_legion *legion = &fork_opponent.legions[i];
        legion->his_formation_id = buffer_read_i32(buf);
        legion->formation_id = buffer_read_i32(buf);
        legion->kind = buffer_read_i32(buf);
        legion->trained = buffer_read_i32(buf);
        legion->morale = buffer_read_i32(buf);
        legion->sent = buffer_read_i32(buf);
        legion->men = buffer_read_i32(buf);
        legion->fled = buffer_read_i32(buf);
    }
}

void fork_opponent_city_state_reset(void)
{
    memset(&fork_opponent_city, 0, sizeof(fork_opponent_city));
}

static size_t city_size(void)
{
    return 3 * 4 + FORK_OPPONENT_CITY_FILE;
}

static void city_save(buffer *buf)
{
    buffer_write_i32(buf, fork_opponent_city.city_id);
    buffer_write_i32(buf, fork_opponent_city.months);
    buffer_write_i32(buf, fork_opponent_city.attacked);
    buffer_write_raw(buf, fork_opponent_city.file, FORK_OPPONENT_CITY_FILE);
}

static void city_load(buffer *buf, int version)
{
    (void) version; // only version 1 so far
    fork_opponent_city.city_id = buffer_read_i32(buf);
    fork_opponent_city.months = buffer_read_i32(buf);
    fork_opponent_city.attacked = buffer_read_i32(buf);
    buffer_read_raw(buf, fork_opponent_city.file, FORK_OPPONENT_CITY_FILE);
    fork_opponent_city.file[FORK_OPPONENT_CITY_FILE - 1] = 0;
    if (strchr(fork_opponent_city.file, '/')) { // only a file of the visit folder
        fork_opponent_city_state_reset();
    }
}

void fork_opponent_state_register(void)
{
    static const fork_save_section section = {
        { 'O', 'P', 'P', 'O' }, 1, size, save, load, fork_opponent_state_reset
    };
    fork_opponent_state_reset();
    fork_save_ext_register(&section);
    static const fork_save_section city_section = {
        { 'O', 'P', 'P', 'C' }, 1, city_size, city_save, city_load, fork_opponent_city_state_reset
    };
    fork_opponent_city_state_reset();
    fork_save_ext_register(&city_section);
}

int fork_opponent_state_month(void)
{
    int phase = fork_opponent.phase;
    if (phase == FORK_OPPONENT_NONE || phase == FORK_OPPONENT_RETURNED || --fork_opponent.months_left > 0) {
        return 0;
    }
    fork_opponent.months_left = 0;
    if (phase == FORK_OPPONENT_HOMEWARD) {
        fork_opponent.phase = FORK_OPPONENT_RETURNED;
    }
    return phase;
}

int fork_opponent_state_beaten(void)
{
    int sent = 0, standing = 0;
    for (int i = 0; i < fork_opponent.count; i++) {
        sent += fork_opponent.legions[i].sent;
        standing += fork_opponent.legions[i].men;
    }
    return standing * 3 <= sent;
}
