#ifndef FORK_FORK_H
#define FORK_FORK_H

#include "core/lang.h"
#include "input/hotkey.h"
#include "input/mouse.h"

/**
 * @file
 * Entry points from Augustus into the fork. Every hook into upstream code calls one of these,
 * so upstream merges only ever touch a handful of one-line calls.
 */

/** Called once at startup: registers save sections and initializes fork modules */
void fork_init(void);

/** Called when a new scenario starts (not when a save is loaded) */
void fork_new_game(void);

/** Called at the end of each game month, after ratings and before the monthly autosave */
void fork_on_month_end(void);

/** Called every frame after the game ticks: hands finished AI responses to the game */
void fork_on_frame(void);

/** The governor sent the Emperor a gift of the given size (GIFT_MODEST..GIFT_LAVISH) */
void fork_on_gift_sent(int size, int cost);

/** The scenario's emperor change just happened */
void fork_on_emperor_change(void);

/** First in the city window's input handling (the Citizens button, Esc to stop following). Returns 1 if used. */
int fork_city_handle_input(const mouse *m, const hotkeys *h);

/** Called at the end of city_message_post for every message the game posts */
void fork_on_city_message(int message_type, int param1, int param2);

/**
 * The message dialog's text for a standard message (not a custom one): the Emperor's own words
 * when the message is one of his notices and his letter is ready, else msg unchanged.
 */
const lang_message *fork_message_text(const lang_message *msg, int text_id, int year, int month, int param1);

/** Called while drawing the city view's foreground: the spend meter */
void fork_draw_city_overlay(void);

/** The empire window: first in its input handling (the holding's manage button). Returns 1 if used. */
int fork_empire_handle_input(const mouse *m, const hotkeys *h);
/** The empire map, after its cities: a pennant on each holding */
void fork_empire_draw_markers(int x_offset, int y_offset);
/** The end of the empire window's foreground: the manage button for a selected holding */
void fork_empire_draw_foreground(int x_min, int x_max, int y_max);

/** 1 if open play should keep favour instead of resetting it every month */
int fork_keeps_favour(void);

/** Called once when the game exits */
void fork_shutdown(void);

#endif // FORK_FORK_H
