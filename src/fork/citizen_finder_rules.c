#include "fork/citizen_finder_rules.h"

#include <stdio.h>
#include <string.h>

const char *fork_finder_mood_word(int mood)
{
    if (mood < FORK_CITIZEN_LEAVE_MOOD) return "Bitter";
    if (mood < FORK_CITIZEN_STRIKE_MOOD) return "Angry";
    if (mood < FORK_CITIZEN_DECRY_MOOD) return "Unhappy";
    if (mood < FORK_CITIZEN_PRAISE_MOOD) return "Content";
    if (mood < 80) return "Pleased";
    return "Devoted";
}

// Words, not numbers: how bad it is, then what fixes it
static void explain_grievance(const fork_citizen_state *c, const fork_citizen_facts *f, const char *god,
    char *out, size_t size)
{
    const char *g = god && god[0] ? god : "their god";
    switch (c->grievance) {
        case FORK_GRIEVANCE_TAXES:
            snprintf(out, size, "%s; lower them", f->tax_percentage <= 11 ? "Finds taxes a little high" :
                f->tax_percentage <= 15 ? "Resents high taxes" : "Feels crushed by taxes");
            break;
        case FORK_GRIEVANCE_FOOD:
            snprintf(out, size, "Fears hunger; store more food");
            break;
        case FORK_GRIEVANCE_WORK:
            snprintf(out, size, "%s; add workplaces", f->unemployment_percentage < 20 ?
                "Sees idle hands" : "Sees idle crowds");
            break;
        case FORK_GRIEVANCE_GAMES:
            snprintf(out, size, "%s; hold a festival", f->months_since_festival < 36 ?
                "Misses the games" : "Starved of games");
            break;
        case FORK_GRIEVANCE_GOD:
            snprintf(out, size, "%s %s; build temples", f->god_happiness >= 20 ?
                "Fears the anger of" : "Dreads the wrath of", g);
            break;
        default:
            snprintf(out, size, "No complaints");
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
        snprintf(out->risk, sizeof(out->risk), "%s", months >= FORK_CITIZEN_LEAVE_MONTHS - 1 ?
            "Packing to leave the city!" : "Thinking of leaving the city");
        out->urgency = 100 + 10 * months;
    } else if (c->has_workplace && has_grievance && strike_wait > 0 && c->mood < FORK_CITIZEN_STRIKE_MOOD) {
        snprintf(out->risk, sizeof(out->risk), "%s", strike_wait <= 2 ?
            "Struck lately, and will strike again soon" : "Struck lately; resting for now");
        out->urgency = 70;
    } else if (c->has_workplace && has_grievance) {
        snprintf(out->risk, sizeof(out->risk), "%s", c->mood < FORK_CITIZEN_STRIKE_MOOD ? "Ready to strike" :
            c->mood < FORK_CITIZEN_STRIKE_MOOD + 6 ? "Close to striking" : "Muttering about a strike");
        out->urgency = c->mood < FORK_CITIZEN_STRIKE_MOOD ? 90 : 60;
    } else if (has_grievance) {
        snprintf(out->risk, sizeof(out->risk), "%s", c->mood < FORK_CITIZEN_DECRY_MOOD ?
            "Speaking against you" : c->mood < FORK_CITIZEN_DECRY_MOOD + 6 ? "Close to speaking against you" :
            "Grumbling in private");
        out->urgency = c->mood < FORK_CITIZEN_DECRY_MOOD ? 55 : 40;
    } else if (c->mood >= FORK_CITIZEN_PRAISE_MOOD) {
        snprintf(out->risk, sizeof(out->risk), "May speak well of you");
        out->urgency = 5;
    } else {
        out->urgency = 10 + (FORK_CITIZEN_PRAISE_MOOD - c->mood) / 10; // calm, the unhappier first
    }
    if (petition_months_left > 0) {
        snprintf(out->petition, sizeof(out->petition), "%s", petition_months_left <= 2 ?
            "Petition waiting: answer it soon!" : "Petition waiting for your answer");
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
