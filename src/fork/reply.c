#include "fork/reply.h"

#include "core/string.h"
#include "fork/oldcity.h"
#include "fork/oldcity_victory.h"
#include "fork/text.h"
#include "graphics/button.h"
#include "graphics/color.h"
#include "graphics/generic_button.h"
#include "graphics/graphics.h"
#include "graphics/panel.h"
#include "graphics/text.h"
#include "graphics/window.h"
#include "input/input.h"

#include <stdio.h>

#define BUTTON_WIDTH 80
#define CANCEL_WIDTH 120
#define BUTTON_HEIGHT 26

#define WINDOW_X 80
#define WINDOW_Y 80
#define WINDOW_WIDTH_BLOCKS 32
#define WINDOW_HEIGHT_BLOCKS 18
#define OPTION_X 24
#define OPTION_Y 64
#define OPTION_WIDTH (WINDOW_WIDTH_BLOCKS * BLOCK_SIZE - 2 * OPTION_X)
#define OPTION_HEIGHT 30
#define OPTION_GAP 8
#define MAX_ANSWERS 4
#define CANCEL_OPTION MAX_ANSWERS

static void button_option(const generic_button *button);

static generic_button options[CANCEL_OPTION + 1];

static struct {
    struct {
        int x;
        int y;
        int visible;
        int focused;
    } reply_button;
    char notice[120];         /**< why his answer could not be given */
    unsigned int focus_option;
} data;

static const uint8_t *ascii(const char *text)
{
    // Everything shown here went through fork_text_clean, so it is plain ASCII
    const uint8_t *converted = string_from_ascii(text);
    return converted ? converted : string_from_ascii("?");
}

void fork_reply_draw_button(int custom_message_id, int x, int y, int width, int height)
{
    data.reply_button.visible = fork_oldcity_owns_letter(custom_message_id);
    if (!data.reply_button.visible) {
        return;
    }
    // Left of the Close button
    data.reply_button.x = x + width - 38 - 8 - BUTTON_WIDTH;
    data.reply_button.y = y + height - 38;
    button_border_draw(data.reply_button.x, data.reply_button.y, BUTTON_WIDTH, BUTTON_HEIGHT,
        data.reply_button.focused);
    text_draw_centered(ascii("Reply"), data.reply_button.x, data.reply_button.y + 7, BUTTON_WIDTH,
        FONT_NORMAL_BLACK, 0);
}

static void button_option(const generic_button *button)
{
    int option = button->parameter1;
    if (option == CANCEL_OPTION) {
        window_go_back();
        return;
    }
    int answer = option;
    if (fork_oldcity_reply_is_recall(answer)) {
        fork_victory_show_recall(fork_oldcity_reply_city_index(), 0);
        return;
    }
    const char *why = answer < fork_oldcity_reply_count() ? fork_oldcity_reply(answer) : "no such answer";
    if (!why) {
        window_go_back();
    } else {
        snprintf(data.notice, sizeof(data.notice), "It cannot be done: %s.", why);
        fork_text_clean(data.notice);
        window_request_refresh();
    }
}

static void layout(void)
{
    int y = OPTION_Y;
    for (int i = 0; i <= CANCEL_OPTION; i++) {
        generic_button *button = &options[i];
        button->x = OPTION_X;
        button->y = y;
        button->width = i == CANCEL_OPTION ? CANCEL_WIDTH : OPTION_WIDTH;
        button->height = OPTION_HEIGHT;
        button->left_click_handler = button_option;
        button->parameter1 = i;
        y += OPTION_HEIGHT + OPTION_GAP;
    }
    options[CANCEL_OPTION].x = OPTION_X + OPTION_WIDTH - CANCEL_WIDTH;
}

static int option_visible(int option)
{
    return option == CANCEL_OPTION || option < fork_oldcity_reply_count();
}

static void draw_background(void)
{
    window_draw_underlying_window();
    graphics_in_dialog();
    outer_panel_draw(WINDOW_X, WINDOW_Y, WINDOW_WIDTH_BLOCKS, WINDOW_HEIGHT_BLOCKS);
    char title[96];
    snprintf(title, sizeof(title), "Reply to %s", fork_oldcity_governor_name());
    fork_text_clean(title);
    text_draw_centered(ascii(title), WINDOW_X, WINDOW_Y + 20, WINDOW_WIDTH_BLOCKS * BLOCK_SIZE, FONT_LARGE_BLACK, 0);
    if (data.notice[0]) {
        text_draw(ascii(data.notice), WINDOW_X + OPTION_X, WINDOW_Y + options[CANCEL_OPTION].y + 8,
            FONT_NORMAL_BLACK, COLOR_FONT_RED);
    }
    graphics_reset_dialog();
}

static void draw_foreground(void)
{
    graphics_in_dialog();
    for (int i = 0; i <= CANCEL_OPTION; i++) {
        if (!option_visible(i)) {
            continue;
        }
        const generic_button *button = &options[i];
        int x = WINDOW_X + button->x;
        int y = WINDOW_Y + button->y;
        button_border_draw(x, y, button->width, button->height, data.focus_option == (unsigned int) i + 1);
        const char *label = i == CANCEL_OPTION ? "Cancel" : fork_oldcity_reply_label(i);
        text_draw_centered(ascii(label), x, y + 9, button->width, FONT_NORMAL_BLACK, 0);
    }
    graphics_reset_dialog();
}

static void handle_input(const mouse *m, const hotkeys *h)
{
    const mouse *m_dialog = mouse_in_dialog(m);
    unsigned int focus = 0;
    data.focus_option = 0;
    for (int i = 0; i <= CANCEL_OPTION; i++) {
        if (option_visible(i) &&
            generic_buttons_handle_mouse(m_dialog, WINDOW_X, WINDOW_Y, &options[i], 1, &focus)) {
            return;
        }
        if (focus) {
            data.focus_option = i + 1;
            focus = 0;
        }
    }
    if (input_go_back_requested(m, h)) {
        window_go_back();
    }
}

void fork_reply_show(void)
{
    layout();
    data.focus_option = 0;
    data.notice[0] = 0;
    window_type window = {
        WINDOW_FORK_REPLY,
        draw_background,
        draw_foreground,
        handle_input
    };
    window_show(&window);
}

int fork_reply_handle_button(const mouse *m)
{
    if (!data.reply_button.visible) {
        data.reply_button.focused = 0;
        return 0;
    }
    data.reply_button.focused = m->x >= data.reply_button.x && m->x < data.reply_button.x + BUTTON_WIDTH &&
        m->y >= data.reply_button.y && m->y < data.reply_button.y + BUTTON_HEIGHT;
    if (data.reply_button.focused && m->left.went_up) {
        fork_reply_show();
        return 1;
    }
    return 0;
}
