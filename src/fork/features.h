#ifndef FORK_FEATURES_H
#define FORK_FEATURES_H

/**
 * On/off switches for big features, so one Patrik dislikes is switched off and play goes on (CLAUDE.md
 * "Pace"). features.json in the config directory, next to roles.json:
 *
 *   {"holdings": true}
 *
 * A missing file or key means on. A switched-off feature keeps its save data untouched, so switching
 * it back on later finds everything as it was.
 */

void fork_features_load(void);

/** Holdings on the empire map: grants, the panel, shipments, governors and the procurator */
int fork_feature_holdings(void);

/** For tests and debug: sets a switch without the file */
void fork_features_set_holdings(int on);

#endif // FORK_FEATURES_H
