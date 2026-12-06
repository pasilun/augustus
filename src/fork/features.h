#ifndef FORK_FEATURES_H
#define FORK_FEATURES_H

/**
 * On/off switches for big features, so one Patrik dislikes is switched off and play goes on (CLAUDE.md
 * "Pace"). features.json in the config directory, next to roles.json:
 *
 *   {"holdings_v3": true, "v3_growth": true, "v3_invasions": false,
 *    "empire_mode": true, "empire_goods": true, "empire_provinces": true}
 *
 * A missing file or key means on, except "v3_invasions". A switched-off feature keeps its save data untouched, so switching
 * it back on later finds everything as it was.
 */

void fork_features_load(void);



/** Holdings v3: keep an old city as a holding, played on in a background copy of the game */
int fork_feature_holdings_v3(void);
/** Inside v3: the scenario's own invasions also come to the old city (off: design A) */
int fork_feature_v3_invasions(void);
/** Inside v3: the governor may build new workshops and farms */
int fork_feature_v3_growth(void);
void fork_features_set_holdings_v3(int on);
/** Empire mode: "Caesar III: Empire" on the campaign list; every city you leave stays yours (needs holdings_v3) */
int fork_feature_empire_mode(void);
/** Empire mode: an old city can be asked for goods once a year, delivered to your warehouses */
int fork_feature_empire_goods(void);
/** Empire mode: old cities shown on the empire map, with a panel of standing orders */
int fork_feature_empire_provinces(void);

#endif // FORK_FEATURES_H
