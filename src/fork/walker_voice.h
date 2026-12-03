#ifndef FORK_WALKER_VOICE_H
#define FORK_WALKER_VOICE_H

#include <stdint.h>

/**
 * @file
 * Walker voices: when the governor clicks a walker, a small model (role "walker") writes one or
 * two lines of what they think, from their job, the vanilla phrase they would say, the city's
 * mood and the notable citizens' latest deeds. Lines are cached per walker type and situation
 * (fork/walker_cache.h), so repeat clicks cost nothing. With no model, no budget or no answer
 * yet, the vanilla text shows. Words only: walker behaviour never changes.
 */

/** A walker's info window opened or switched figure: phrase is the vanilla text number in group 130 */
void fork_walker_voice_on_click(int figure_id, int phrase);

/** The voice line to draw in place of vanilla phrase number in group 130, or 0 for vanilla */
const uint8_t *fork_walker_voice_text(int phrase);

/** Each frame while the info window is open: redraws it once when the wait for a line runs out */
void fork_walker_voice_on_frame(void);

/** Requests sent, for the self-test */
int fork_walker_voice_requests(void);

#endif // FORK_WALKER_VOICE_H
