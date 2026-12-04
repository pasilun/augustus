#include "fork/citizen_finder_rules.h"

#include <stdio.h>
#include <string.h>

static void explain_grievance(const fork_citizen_state *c, const fork_citizen_facts *f, const char *god,
    char *out, size_t size)
{
    switch (c->grievance) {
        case FORK_GRIEVANCE_TAXES:
            snprintf(out, size, "Taxes %d%%: fixed below 10%%", f->tax_percentage);
            break;
        case FORK_GRIEVANCE_FOOD:
            snprintf(out, size, "Food for under a month: fixed with a month in store");
            break;
        case FORK_GRIEVANCE_WORK:
            snprintf(out, size, "Unemployment %d%%: fixed below 15%%", f->unemployment_percentage);
            break;
        case FORK_GRIEVANCE_GAMES:
            snprintf(out, size, "No festival for %d months: fixed by holding one", f->months_since_festival);
            break;
        case FORK_GRIEVANCE_GOD:
            snprintf(out, size, "%s's happiness %d: fixed at 40 or more", god && god[0] ? god : "Their god",
                f->god_happiness);
            break;
        default:
            snprintf(out, size, "No grievance");
            break;
    }
}

void fork_finder_explain(const fork_citizen_state *c, const fork_citizen_facts *f,
    int petition_months_left, const char *god_name, fork_finder_row *out)
{
    memset(out, 0, sizeof(*out));
    explain_grievance(c, f, god_name, out->grievance, sizeof(out->grievance));
    int has_grievance = c->grievance != FORK_GRIEVANCE_NONE;
    int strike_wait = FORK_CITIZEN_STRIKE_PACE_MONTHS - c->months_since_strike;

    if (c->mood < FORK_CITIZEN_LEAVE_MOOD) {
        int months = c->months_unhappy < FORK_CITIZEN_LEAVE_MONTHS ? c->months_unhappy : FORK_CITIZEN_LEAVE_MONTHS;
        snprintf(out->risk, sizeof(out->risk), "Leaves after %d months below mood %d (now %d, month %d)",
            FORK_CITIZEN_LEAVE_MONTHS, FORK_CITIZEN_LEAVE_MOOD, c->mood, months);
        out->urgency = 100 + 10 * months;
    } else if (c->has_workplace && has_grievance && strike_wait > 0 && c->mood < FORK_CITIZEN_STRIKE_MOOD) {
        snprintf(out->risk, sizeof(out->risk), "Struck recently; can strike again in %d months", strike_wait);
        out->urgency = 70;
    } else if (c->has_workplace && has_grievance) {
        snprintf(out->risk, sizeof(out->risk), "Strikes below mood %d (now %d)", FORK_CITIZEN_STRIKE_MOOD, c->mood);
        out->urgency = c->mood < FORK_CITIZEN_STRIKE_MOOD ? 90 : 60;
    } else if (has_grievance) {
        snprintf(out->risk, sizeof(out->risk), "Speaks against you below mood %d (now %d)",
            FORK_CITIZEN_DECRY_MOOD, c->mood);
        out->urgency = c->mood < FORK_CITIZEN_DECRY_MOOD ? 55 : 40;
    } else if (c->mood >= FORK_CITIZEN_PRAISE_MOOD) {
        snprintf(out->risk, sizeof(out->risk), "May praise you (mood %d+, now %d)", FORK_CITIZEN_PRAISE_MOOD, c->mood);
        out->urgency = 5;
    } else {
        out->urgency = 10 + (FORK_CITIZEN_PRAISE_MOOD - c->mood) / 10; // calm, the unhappier first
    }
    if (petition_months_left > 0) {
        snprintf(out->petition, sizeof(out->petition), "Petition open: %d month%s left to grant it",
            petition_months_left, petition_months_left == 1 ? "" : "s");
        out->urgency += 25;
    }
}

int fork_finder_pick_walker(int current, const int *candidates, int num_candidates)
{
    int lowest = 0;
    for (int i = 0; i < num_candidates; i++) {
        if (candidates[i] == current && current > 0) {
            return current;
        }
        if (candidates[i] > 0 && (!lowest || candidates[i] < lowest)) {
            lowest = candidates[i];
        }
    }
    return lowest;
}

int fork_finder_camera_unmoved(int last_x, int last_y, int now_x, int now_y)
{
    return last_x == now_x && last_y == now_y;
}
