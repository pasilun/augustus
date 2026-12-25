#include "fork/expedition_state.h"

#include "fork/save_ext.h"

#include <string.h>

fork_expedition_state fork_expedition;

void fork_expedition_state_reset(void)
{
    memset(&fork_expedition, 0, sizeof(fork_expedition));
}

static size_t size(void)
{
    return 3 * 4 + fork_expedition.count * 3 * 4 + FORK_EXPEDITION_PATH;
}

static void save(buffer *buf)
{
    buffer_write_i32(buf, fork_expedition.phase);
    buffer_write_i32(buf, fork_expedition.months_left);
    buffer_write_i32(buf, fork_expedition.count);
    for (int i = 0; i < fork_expedition.count; i++) {
        buffer_write_i32(buf, fork_expedition.legions[i].formation_id);
        buffer_write_i32(buf, fork_expedition.legions[i].sent);
        buffer_write_i32(buf, fork_expedition.legions[i].men);
    }
    buffer_write_raw(buf, fork_expedition.his_save, FORK_EXPEDITION_PATH);
}

static void load(buffer *buf, int version)
{
    (void) version; // only version 1 so far
    fork_expedition_state_reset();
    int phase = buffer_read_i32(buf);
    int months_left = buffer_read_i32(buf);
    int count = buffer_read_i32(buf);
    if (phase < FORK_EXPEDITION_NONE || phase > FORK_EXPEDITION_HOMEWARD ||
        count < 0 || count > FORK_EXPEDITION_MAX_LEGIONS) {
        return;
    }
    fork_expedition.phase = phase;
    fork_expedition.months_left = months_left;
    fork_expedition.count = count;
    for (int i = 0; i < count; i++) {
        fork_expedition.legions[i].formation_id = buffer_read_i32(buf);
        fork_expedition.legions[i].sent = buffer_read_i32(buf);
        fork_expedition.legions[i].men = buffer_read_i32(buf);
    }
    buffer_read_raw(buf, fork_expedition.his_save, FORK_EXPEDITION_PATH);
    fork_expedition.his_save[FORK_EXPEDITION_PATH - 1] = 0;
}

void fork_expedition_state_register(void)
{
    static const fork_save_section section = {
        { 'E', 'X', 'P', 'D' }, 1, size, save, load, fork_expedition_state_reset
    };
    fork_expedition_state_reset();
    fork_save_ext_register(&section);
}

int fork_expedition_state_has(int formation_id)
{
    for (int i = 0; fork_expedition.phase && i < fork_expedition.count; i++) {
        if (fork_expedition.legions[i].formation_id == formation_id) {
            return 1;
        }
    }
    return 0;
}

int fork_expedition_state_month(void)
{
    int phase = fork_expedition.phase;
    if ((phase != FORK_EXPEDITION_OUT && phase != FORK_EXPEDITION_HOMEWARD) || --fork_expedition.months_left > 0) {
        return 0;
    }
    fork_expedition.months_left = 0;
    if (phase == FORK_EXPEDITION_OUT) {
        fork_expedition.phase = FORK_EXPEDITION_ARRIVED;
    }
    return phase; // the way home ends when the legions have been sent to their forts
}
