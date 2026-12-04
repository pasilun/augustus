#include "fork/meta.h"

#include "fork/playlog.h"

#include "fork/save_ext.h"
#include "fork/version.h"

#include <string.h>

#define VERSION_LENGTH 32

static struct {
    char created_with[VERSION_LENGTH];
    int save_count;
} data;

static void reset(void)
{
    memset(&data, 0, sizeof(data));
    strncpy(data.created_with, FORK_VERSION, VERSION_LENGTH - 1);
}

static size_t size(void)
{
    return VERSION_LENGTH + 4;
}

static void save(buffer *buf)
{
    data.save_count++;
    buffer_write_raw(buf, data.created_with, VERSION_LENGTH);
    buffer_write_i32(buf, data.save_count);
    fork_playlog_note("game_saved", 0, 0);
}

static void load(buffer *buf, int version)
{
    (void) version;
    buffer_read_raw(buf, data.created_with, VERSION_LENGTH);
    data.created_with[VERSION_LENGTH - 1] = 0;
    data.save_count = buffer_read_i32(buf);
    fork_playlog_note("game_loaded", 0, 0);
}

void fork_meta_register(void)
{
    static const fork_save_section section = { { 'M', 'E', 'T', 'A' }, 1, size, save, load, reset };
    reset();
    fork_save_ext_register(&section);
}

const char *fork_meta_created_with(void)
{
    return data.created_with;
}

int fork_meta_save_count(void)
{
    return data.save_count;
}
