#ifndef FORK_OPPONENT_MIND_H
#define FORK_OPPONENT_MIND_H

#include "cJSON/cJSON.h"

/*
 * The game's side of the opponent's own decisions (11.6z k5), only with "opponent" and "opponent_decides" on: each month
 * it writes what he can see and do into visit/view, and it carries out what he answers in visit/orders. The program is
 * tools/agent/opponent_mind.py; the format is in FORK.md "11.6z k3".
 */

/** In the opponent's city: writes his treasury and the legions that could march to <save>.legions, for the next view */
void fork_opponent_mind_write_means(const char *save);

void fork_opponent_mind_write_view(void);

/** The view as it would be written now, for the check; to be freed */
char *fork_opponent_mind_view_text(void);

/** Takes up a new order, if there is one. @return 1 if an order waits to be carried out */
int fork_opponent_mind_read_orders(void);

/** His spy's months; then the view and the clock are written */
void fork_opponent_mind_on_month_end(void);

void fork_opponent_mind_on_frame(void);

/** What is written of his city for the decisions: treasury, legions, trade. The caller deletes it; null if there is none */
cJSON *fork_opponent_mind_read_means(void);

#endif // FORK_OPPONENT_MIND_H
