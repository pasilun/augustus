#ifndef FORK_REPLY_H
#define FORK_REPLY_H

#include "input/mouse.h"

/**
 * @file
 * Answering an old city's governor: a Reply button in the window of any of his letters, and a small
 * window with the answers the game offers (fund, refuse, lighter, heavier, recall).
 */

/**
 * Called from the message dialog's foreground drawing: the open custom message (0 if the message
 * is not custom) and the dialog's rectangle.
 */
void fork_reply_draw_button(int custom_message_id, int x, int y, int width, int height);

/** Opens the reply window for the letter in the open message window (the screen check uses it) */
void fork_reply_show(void);

/** Called first in the message dialog's mouse handling. Returns 1 if the Reply button took the click. */
int fork_reply_handle_button(const mouse *m);

#endif // FORK_REPLY_H
