#include "fork/debug.h"

#include "core/log.h"
#include "fork/emperor.h"
#include "fork/features.h"
#include "core/dir.h"
#include "fork/empire_mode.h"
#include "fork/oldcity.h"
#include "fork/playlog.h"

#include <stdio.h>

static int refused(const char *line, const char *why)
{
    log_info("Fork debug refused:", line, 0);
    log_info("  because", why, 0);
    printf("[fork debug] refused: %s (%s)\n", line, why);
    return -1;
}

int fork_debug_command(const char *line)
{
    fork_debug_command_t cmd;
    const char *why = 0;
    switch (fork_debug_parse(line, &cmd)) {
        case FORK_DEBUG_NOT_FORK:
            return 0;
        case FORK_DEBUG_INVALID:
            return refused(line, "unknown command or bad number; see src/fork/debug.h");
        case FORK_DEBUG_EMPEROR_TRUST:
            fork_emperor_debug_trust(cmd.value);
            break;
        case FORK_DEBUG_EMPEROR_WRITE:
            why = fork_emperor_debug_write(cmd.word);
            break;
        case FORK_DEBUG_EMPEROR_FAIL:
            fork_emperor_debug_fail_next();
            break;
        case FORK_DEBUG_OLDCITY_SWITCH:
            fork_features_set_holdings_v3(cmd.value);
            break;
        case FORK_DEBUG_OLDCITY_KEEP:
            why = fork_oldcity_debug_keep_here(cmd.value);
            break;
        case FORK_DEBUG_OLDCITY_QUARTER:
            why = fork_oldcity_debug_quarter();
            break;
        case FORK_DEBUG_OLDCITY_KILL:
            fork_oldcity_debug_kill_child();
            break;
        case FORK_DEBUG_OLDCITY_STATUS:
            fork_oldcity_debug_status();
            break;
        case FORK_DEBUG_OLDCITY_ADD: {
            const dir_listing *saves = dir_find_files_with_extension_at_location(PATH_LOCATION_SAVEGAME, "svx");
            const char *path = cmd.value <= saves->num_files ?
                dir_get_file_at_location(saves->files[cmd.value - 1].name, PATH_LOCATION_SAVEGAME) : 0;
            why = path ? fork_oldcity_debug_add(path, cmd.value2) : "there is no such save";
            break;
        }
        case FORK_DEBUG_EMPIRE_SWITCH:
            fork_empire_mode_debug_set(cmd.value);
            break;
    }
    // In the play log either way, so a session's log shows where effects were forced
    fork_playlog_note(why ? "debug_refused" : "debug", "command", line);
    if (why) {
        return refused(line, why);
    }
    log_info("Fork debug:", line, 0);
    return 1;
}
