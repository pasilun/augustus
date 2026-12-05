#include "fork/debug.h"

#include "core/log.h"
#include "fork/citizens.h"
#include "fork/emperor.h"
#include "fork/features.h"
#include "fork/holdings.h"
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
        case FORK_DEBUG_CITIZEN_MOOD:
            if (!fork_citizens_debug_mood(cmd.index, cmd.value, cmd.value2)) {
                why = "no such citizen";
            }
            break;
        case FORK_DEBUG_CITIZEN_DO:
            why = fork_citizens_debug_deed(cmd.index, cmd.word);
            break;
        case FORK_DEBUG_CITIZENS_QUIET:
            fork_citizens_debug_quiet(cmd.value);
            break;
        case FORK_DEBUG_CITIZENS_LIST:
            fork_citizens_debug_list();
            break;
        case FORK_DEBUG_EMPEROR_TRUST:
            fork_emperor_debug_trust(cmd.value);
            break;
        case FORK_DEBUG_EMPEROR_WRITE:
            why = fork_emperor_debug_write(cmd.word);
            break;
        case FORK_DEBUG_EMPEROR_FAIL:
            fork_emperor_debug_fail_next();
            break;
        case FORK_DEBUG_HOLDINGS_SWITCH:
            fork_features_set_holdings(cmd.value);
            break;
        case FORK_DEBUG_HOLDING_GRANT:
            why = fork_holdings_debug_grant();
            break;
        case FORK_DEBUG_HOLDING_LOYALTY:
            if (!fork_holdings_debug_loyalty(cmd.index, cmd.value)) {
                why = "no such holding";
            }
            break;
        case FORK_DEBUG_HOLDING_MOOD:
            if (!fork_holdings_debug_mood(cmd.index, cmd.value)) {
                why = "no such holding";
            }
            break;
        case FORK_DEBUG_HOLDING_PLAN:
            if (cmd.index >= fork_holdings_count()) {
                why = "no such holding";
            } else {
                fork_holdings_debug_plan(cmd.index);
            }
            break;
        case FORK_DEBUG_HOLDING_AUDIT:
            fork_holdings_debug_audit();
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
        case FORK_DEBUG_OLDCITY_THREAT:
            why = fork_oldcity_debug_threat(cmd.value, cmd.value2);
            break;
        case FORK_DEBUG_OLDCITY_KILL:
            fork_oldcity_debug_kill_child();
            break;
        case FORK_DEBUG_OLDCITY_STATUS:
            fork_oldcity_debug_status();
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
