#ifndef FORK_OLDCITY_VICTORY_H
#define FORK_OLDCITY_VICTORY_H

#include "input/mouse.h"

/*
 * Holdings v3: where a city is kept, as the original would offer it. The victory dialog gains one more choice
 * under "Accept promotion" and "Continue governing": "Accept promotion, and leave this city to a governor". It
 * opens a dialog in the same style to choose between two governors; choosing keeps the city and accepts the
 * promotion. Hooks: fork_victory_draw() at the end of the victory dialog's draw_foreground(), and
 * fork_victory_handle_input() first in its handle_input() (dialog coordinates).
 */
void fork_victory_draw(void);
int fork_victory_handle_input(const mouse *m_dialog);
/** Opens the choice of governor (the screen check uses it) */
void fork_victory_show_choice(void);

/** The same choice of two governors, to replace the governor of an old city (active index) for 300 Dn */
void fork_victory_show_recall(int index, int back_to_previous);

#endif // FORK_OLDCITY_VICTORY_H
