#ifndef FORK_EMPIRE_MODE_H
#define FORK_EMPIRE_MODE_H

#include "core/dir.h"

/**
 * @file
 * Empire mode (step 1, "the empire of old cities"): "Caesar III: Empire" is a second entry on the campaign
 * list. It plays the original campaign, but every city the player leaves for a promotion stays his, run by a
 * governor he chooses, and his old cities appear on each later empire map as provinces. Save section EMPM v1.
 * (EMPR is the Emperor's section, so this one is EMPM.) Switch: empire_mode in features.json.
 */

#define FORK_EMPIRE_CAMPAIGN_NAME "Caesar III: Empire"

void fork_empire_mode_register(void);
void fork_empire_mode_on_new_game(void);
void fork_empire_mode_month_end(void);

/** This game is an Empire-mode campaign */
int fork_empire_mode_active(void);
/** Empire mode comes along into the next mission (with the kept city) */
void fork_empire_mode_carry(void);

/** Hook first in game_campaign_load_scenario(): any campaign mission starting (next, or replayed) */
void fork_empire_mode_mission_starting(void);
/** Hook in select_campaign.c init(): the campaign list with "Caesar III: Empire" added at its end */
const dir_listing *fork_empire_campaign_list(const dir_listing *list);
/** Hook first in game_campaign_load(): "Caesar III: Empire" loads the original campaign, in Empire mode */
const char *fork_empire_campaign_name(const char *filename);

/** Hook at the end of game_campaign_load(): Empire mode's own name and description on the campaign list */
void fork_empire_campaign_loaded(void *campaign);

/** Centre of the player's own city on the empire map, or -1, -1 */
void fork_empire_home_position(int *x, int *y);

/** For the self-test */
void fork_empire_mode_debug_set(int on);

#endif // FORK_EMPIRE_MODE_H
