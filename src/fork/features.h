#ifndef FORK_FEATURES_H
#define FORK_FEATURES_H

/*
 * On/off settings for big features (CLAUDE.md "Pace"): features.json in the config directory, next to keys.json:
 *
 *   {"opponent": true, "opponent_save": "/path/to/his start.svx", "opponent_attack_after_months": 0,
 *    "opponent_trade_after_months": 0, "opponent_decides": false, "opponent_reacts": true,
 *    "opponent_helps": false, "opponent_leads": false}
 *
 * A missing file or key means off, but opponent_reacts is on with the opponent unless it is false. No game code here, so that the unit tests can use it.
 */

#define FORK_FEATURES_PATH 300

typedef struct {
    int opponent; // a neighbour with a real city (11.6z)
    char opponent_save[FORK_FEATURES_PATH]; // his city's start; only read
    int opponent_attack_after_months; // 0: never. For trying out his attack until something decides on it
    int opponent_trade_after_months; // 0: never. The same for his move against the player's trade
    int opponent_decides; // he decides through tools/agent/opponent.py --mind; the two settings above then do nothing
    int opponent_reacts; // his captain answers missiles and a group about to break (react.h)
    int opponent_helps; // and sends a free group to one that is threatened by too many; only with opponent_reacts
    int opponent_leads; // the model leads his soldiers in the war between the cities (battlemind.h)
} fork_features_settings;

extern fork_features_settings fork_features;

/** Everything is off first. @return 1 if the file was read, 0 if there is none (0 as path too), -1 if it isn't valid */
int fork_features_load(const char *path);

#endif // FORK_FEATURES_H
