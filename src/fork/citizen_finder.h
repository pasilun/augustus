#ifndef FORK_CITIZEN_FINDER_H
#define FORK_CITIZEN_FINDER_H

#include "fork/citizens.h"
#include "input/hotkey.h"
#include "input/mouse.h"

/**
 * @file
 * Finding the notable citizens (plan: "Finding the notable citizens"). Each citizen walks as one
 * of the walkers their building already sends out (a temple's priest, a market's trader, a
 * warehouseman, a villa's patrician, a workshop's cart pusher); the name is a read-only tag, so walker
 * behaviour and saves are unchanged. A "Citizens" button above the spend meter opens a panel that
 * lists them by urgency, with Go to (their building) and Follow (the camera moves with their walker,
 * resting on the building while they are at home, until the player moves the camera or presses Esc).
 */

/** The walker carrying this citizen's name, 0 if none is out (they are at home) */
int fork_finder_walker(const fork_citizen *c);

/** Draws the Citizens button in the city view (screen coordinates) */
void fork_finder_draw_button(void);

/** First in the city window's input handling. Returns 1 if the input was used. */
int fork_finder_handle_city_input(const mouse *m, const hotkeys *h);

/** Every frame in the city view: keeps the camera on a followed citizen */
void fork_finder_on_frame(void);

void fork_finder_show_panel(void);

/** Serial of the citizen being followed, 0 if none */
int fork_finder_following(void);

void fork_finder_follow(int serial);
void fork_finder_stop_following(void);

/** New game or load: stops following and forgets every walker tag */
void fork_finder_reset(void);

#endif // FORK_CITIZEN_FINDER_H
