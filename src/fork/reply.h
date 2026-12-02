#ifndef FORK_REPLY_H
#define FORK_REPLY_H

#include "input/mouse.h"

/**
 * @file
 * Replying to the Emperor: a Reply button in the window of his latest letter, and a small window
 * with the guided replies he offered, "Write your own" (the game's text input) and the messenger fee.
 */

/**
 * Called from the message dialog's foreground drawing with the open custom message (0 if the
 * message is not custom) and the dialog's rectangle.
 */
void fork_reply_draw_button(int custom_message_id, int x, int y, int width, int height);

/** Called first in the message dialog's mouse handling. Returns 1 if the Reply button took the click. */
int fork_reply_handle_button(int custom_message_id, const mouse *m);

#endif // FORK_REPLY_H
