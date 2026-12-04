#ifndef FORK_CITIZEN_FINDER_RULES_H
#define FORK_CITIZEN_FINDER_RULES_H

#include "fork/citizens_rules.h"

/**
 * @file
 * Pure rules for finding and reading the notable citizens (plan: "Finding the notable citizens"):
 * how urgent each one is, what their grievance means in city facts, what they will do next and at
 * which threshold, and which walker carries their name. No game code, so the unit tests check them.
 */

#define FORK_FINDER_TEXT_LENGTH 96

typedef struct {
    int urgency;                                /**< Higher first in the panel */
    char grievance[FORK_FINDER_TEXT_LENGTH];    /**< The grievance in words and what fixes it, or "No complaints" */
    char risk[FORK_FINDER_TEXT_LENGTH];         /**< What they do next and when, "" if nothing is near */
    char petition[FORK_FINDER_TEXT_LENGTH];     /**< An open petition and its time left, "" if none */
} fork_finder_row;

/**
 * Explains one citizen for the panel. petition_months_left is the months left to grant their open
 * petition (0 or less: none open). god_name is the priest's god, else ignored.
 */
/** One word for a mood: Bitter, Angry, Unhappy, Content, Pleased or Devoted. */
const char *fork_finder_mood_word(int mood);

void fork_finder_explain(const fork_citizen_state *citizen, const fork_citizen_facts *facts,
    int petition_months_left, const char *god_name, fork_finder_row *out);

/**
 * Picks the walker who carries a citizen's name among the candidates (alive walkers of the right
 * type from their building): the current one while it is still a candidate, so the name does not
 * jump between walkers, else the lowest id. Returns 0 if there are no candidates.
 */
int fork_finder_pick_walker(int current, const int *candidates, int num_candidates);

/**
 * Follow: returns 1 if the camera stayed where follow last put it, 0 if the player moved it
 * (keys, edge scroll, dragging, minimap or zoom), which stops following.
 */
int fork_finder_camera_unmoved(int last_x, int last_y, int now_x, int now_y);

#endif // FORK_CITIZEN_FINDER_RULES_H
