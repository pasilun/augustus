#include "fork/citizen_finder.h"

#include "fork/playlog.h"

#include "building/building.h"
#include "building/construction.h"
#include "city/warning.h"
#include "city/view.h"
#include "core/string.h"
#include "figure/figure.h"
#include "figure/type.h"
#include "fork/citizen_finder_rules.h"
#include "fork/citizens_rules.h"
#include "fork/text.h"
#include "graphics/button.h"
#include "graphics/color.h"
#include "graphics/generic_button.h"
#include "graphics/graphics.h"
#include "graphics/panel.h"
#include "graphics/screen.h"
#include "graphics/text.h"
#include "graphics/window.h"
#include "input/input.h"
#include "window/building_info.h"
#include "window/city.h"

#include <stdio.h>
#include <string.h>

#define MAX_TAGS 16
#define MARGIN 8
#define CITIZENS_BUTTON_WIDTH 220
#define FOLLOWING_BUTTON_WIDTH 320
#define CITIZENS_BUTTON_HEIGHT 26
#define SPEND_METER_SPACE 32      /**< The spend meter's line sits below the button */

#define PANEL_WIDTH_BLOCKS 44
#define PANEL_MIN_WIDTH_BLOCKS 38
#define ROW_HEIGHT 72
#define HEADER_HEIGHT 56
#define FOOTER_HEIGHT 52
#define ROW_BUTTON_WIDTH 84
#define ROW_BUTTON_HEIGHT 24
#define CLOSE_WIDTH 120

typedef struct {
    int serial;
    int figure_id;
} walker_tag;

static void button_row(const generic_button *button);
static void button_close(const generic_button *button);

static generic_button row_buttons[FORK_CITIZENS_MAX * 2];
static generic_button close_button[1];

static struct {
    walker_tag tags[MAX_TAGS];
    struct {
        int serial;
        int target;           /**< Grid offset the camera was last sent to, -1 = none yet */
        int camera_x;
        int camera_y;
    } follow;
    struct {
        int focused;
        int visible;
    } button;
    // Panel
    int order[FORK_CITIZENS_MAX];   /**< Citizen indices by urgency */
    int serials[FORK_CITIZENS_MAX];
    int rows;
    int hidden;                     /**< Citizens that did not fit on screen */
    int width_blocks;
    int x;
    int y;
    int height_blocks;
    unsigned int focus_row_button;
    unsigned int focus_close;
    char notice[96];                /**< Why the last button did nothing, shown in the panel */
} data;

static const uint8_t *ascii(const char *text)
{
    const uint8_t *converted = string_from_ascii(text);
    return converted ? converted : string_from_ascii("?");
}

// ---- Who walks as whom ----

static int walker_type(const fork_citizen *c)
{
    switch (c->kind) {
        case FORK_CITIZEN_PRIEST:
            return FIGURE_PRIEST;
        case FORK_CITIZEN_MERCHANT:
            if (c->building_type == BUILDING_MARKET) {
                return FIGURE_MARKET_TRADER;
            }
            return c->building_type == BUILDING_WAREHOUSE ? FIGURE_WAREHOUSEMAN : FIGURE_NONE;
        case FORK_CITIZEN_GUILD:
            return FIGURE_CART_PUSHER;
        case FORK_CITIZEN_PATRICIAN:
            return FIGURE_PATRICIAN;
        default:
            return FIGURE_NONE;
    }
}

static walker_tag *tag_for(int serial)
{
    walker_tag *free_tag = 0;
    for (int i = 0; i < MAX_TAGS; i++) {
        if (data.tags[i].serial == serial) {
            return &data.tags[i];
        }
        if (!free_tag && !data.tags[i].serial) {
            free_tag = &data.tags[i];
        }
    }
    if (!free_tag) {
        // Reclaim a tag whose citizen has gone, so a living citizen's walker never changes name
        for (int i = 0; i < MAX_TAGS && !free_tag; i++) {
            int alive = 0;
            for (int c = 0; c < fork_citizens_count(); c++) {
                const fork_citizen *citizen = fork_citizens_get(c);
                alive |= citizen && citizen->serial == data.tags[i].serial;
            }
            if (!alive) {
                free_tag = &data.tags[i];
            }
        }
    }
    if (!free_tag) {
        free_tag = &data.tags[0]; // more than MAX_TAGS living citizens cannot happen (at most 8)
    }
    free_tag->serial = serial;
    free_tag->figure_id = 0;
    return free_tag;
}

int fork_finder_walker(const fork_citizen *c)
{
    if (!c || !c->active) {
        return 0;
    }
    int type = walker_type(c);
    if (type == FIGURE_NONE) {
        return 0;
    }
    // Read only: alive walkers of their type from their building. Nothing in the game changes.
    int candidates[32];
    int count = 0;
    unsigned int total = figure_count();
    for (unsigned int id = 1; id < total && count < 32; id++) {
        const figure *f = figure_get(id);
        if (f && f->state == FIGURE_STATE_ALIVE && f->type == type && f->building_id == (unsigned int) c->building_id) {
            candidates[count++] = (int) id;
        }
    }
    walker_tag *tag = tag_for(c->serial);
    tag->figure_id = fork_finder_pick_walker(tag->figure_id, candidates, count);
    return tag->figure_id;
}

static const fork_citizen *citizen_by_serial(int serial)
{
    for (int i = 0; i < fork_citizens_count(); i++) {
        const fork_citizen *c = fork_citizens_get(i);
        if (c && c->serial == serial) {
            return c;
        }
    }
    return 0;
}

static int citizen_grid_offset(const fork_citizen *c)
{
    int walker = fork_finder_walker(c);
    if (walker) {
        return figure_get(walker)->grid_offset;
    }
    const building *b = building_get(c->building_id);
    return b && b->state == BUILDING_STATE_IN_USE ? b->grid_offset : -1;
}

// ---- Follow ----

int fork_finder_following(void)
{
    return data.follow.serial;
}

void fork_finder_follow(int serial)
{
    data.follow.serial = serial;
    data.follow.target = -1;
}

void fork_finder_stop_following(void)
{
    data.follow.serial = 0;
    data.follow.target = -1;
}

void fork_finder_reset(void)
{
    fork_finder_stop_following();
    memset(data.tags, 0, sizeof(data.tags));
}

void fork_finder_on_frame(void)
{
    if (!data.follow.serial || !window_is(WINDOW_CITY)) {
        return;
    }
    const fork_citizen *c = citizen_by_serial(data.follow.serial);
    int target = c ? citizen_grid_offset(c) : -1;
    if (target < 0) {
        fork_finder_stop_following(); // they left, or their building is gone
        city_warning_show_custom(ascii("Stopped following: that citizen is no longer in the city."), 0);
        return;
    }
    int x, y;
    city_view_get_camera_in_pixels(&x, &y);
    if (data.follow.target >= 0 && !fork_finder_camera_unmoved(data.follow.camera_x, data.follow.camera_y, x, y)) {
        fork_finder_stop_following(); // the player moved the camera
        return;
    }
    if (target != data.follow.target) {
        city_view_go_to_grid_offset(target);
        data.follow.target = target;
        city_view_get_camera_in_pixels(&data.follow.camera_x, &data.follow.camera_y);
    }
}

// ---- The Citizens button ----

static int button_x(void)
{
    return MARGIN;
}

static int button_width(void)
{
    return data.follow.serial ? FOLLOWING_BUTTON_WIDTH : CITIZENS_BUTTON_WIDTH;
}

static int button_y(void)
{
    return screen_height() - MARGIN - SPEND_METER_SPACE - CITIZENS_BUTTON_HEIGHT;
}

void fork_finder_draw_button(void)
{
    data.button.visible = fork_citizens_count() > 0;
    if (!data.button.visible) {
        return;
    }
    char label[96];
    const fork_citizen *followed = citizen_by_serial(data.follow.serial);
    if (followed) {
        snprintf(label, sizeof(label), "Following %s - Esc stops", followed->name);
    } else {
        snprintf(label, sizeof(label), "Citizens (%d)", fork_citizens_count());
    }
    fork_text_clean(label);
    button_border_draw(button_x(), button_y(), button_width(), CITIZENS_BUTTON_HEIGHT, data.button.focused);
    graphics_fill_rect(button_x() + 1, button_y() + 1, button_width() - 2, CITIZENS_BUTTON_HEIGHT - 2,
        COLOR_BLACK);
    text_draw_centered_ellipsized(ascii(label), button_x() + 4, button_y() + 7, button_width() - 8,
        FONT_NORMAL_WHITE, 0);
}

int fork_finder_handle_city_input(const mouse *m, const hotkeys *h)
{
    if (data.follow.serial && h->close_pressed) {
        fork_finder_stop_following();
        return 1;
    }
    // While the player is placing a building the button is not a button, as with upstream's widgets
    if (!data.button.visible || building_construction_in_progress()) {
        data.button.focused = 0;
        return 0;
    }
    data.button.focused = m->x >= button_x() && m->x < button_x() + button_width() &&
        m->y >= button_y() && m->y < button_y() + CITIZENS_BUTTON_HEIGHT;
    if (data.button.focused && m->left.went_down) {
        return 1; // the press belongs to the button, so no construction starts under it
    }
    if (data.button.focused && m->left.went_up) {
        if (data.follow.serial) {
            fork_finder_stop_following();
        } else {
            fork_finder_show_panel();
        }
        return 1;
    }
    return 0;
}

// ---- The panel ----

static int panel_width(void)
{
    return data.width_blocks * BLOCK_SIZE;
}

static void layout(void)
{
    // Most urgent first
    int count = fork_citizens_count();
    int urgency[FORK_CITIZENS_MAX];
    data.rows = 0;
    for (int i = 0; i < count && i < FORK_CITIZENS_MAX; i++) {
        fork_finder_row row;
        fork_citizens_explain(fork_citizens_get(i), &row);
        int pos = data.rows++;
        while (pos > 0 && urgency[pos - 1] < row.urgency) {
            urgency[pos] = urgency[pos - 1];
            data.order[pos] = data.order[pos - 1];
            pos--;
        }
        urgency[pos] = row.urgency;
        data.order[pos] = i;
    }
    // Fits the 640x480 minimum: narrower panel, and a line for citizens that do not fit
    data.width_blocks = (screen_width() - 16) / BLOCK_SIZE;
    if (data.width_blocks > PANEL_WIDTH_BLOCKS) {
        data.width_blocks = PANEL_WIDTH_BLOCKS;
    }
    if (data.width_blocks < PANEL_MIN_WIDTH_BLOCKS) {
        data.width_blocks = PANEL_MIN_WIDTH_BLOCKS;
    }
    int fit = (screen_height() - 16 - HEADER_HEIGHT - FOOTER_HEIGHT) / ROW_HEIGHT;
    if (fit < 1) {
        fit = 1;
    }
    data.hidden = 0;
    if (data.rows > fit) {
        data.hidden = data.rows - fit;
        data.rows = fit;
    }
    int height = HEADER_HEIGHT + data.rows * ROW_HEIGHT + FOOTER_HEIGHT;
    data.height_blocks = (height + BLOCK_SIZE - 1) / BLOCK_SIZE;
    data.x = (screen_width() - panel_width()) / 2;
    data.y = (screen_height() - data.height_blocks * BLOCK_SIZE) / 2;
    if (data.x < 0) {
        data.x = 0;
    }
    if (data.y < 0) {
        data.y = 0;
    }
    for (int r = 0; r < data.rows; r++) {
        data.serials[r] = fork_citizens_get(data.order[r])->serial;
        for (int b = 0; b < 2; b++) {
            generic_button *button = &row_buttons[r * 2 + b];
            button->x = panel_width() - 24 - ROW_BUTTON_WIDTH;
            button->y = HEADER_HEIGHT + r * ROW_HEIGHT + 6 + b * (ROW_BUTTON_HEIGHT + 6);
            button->width = ROW_BUTTON_WIDTH;
            button->height = ROW_BUTTON_HEIGHT;
            button->left_click_handler = button_row;
            button->parameter1 = r;
            button->parameter2 = b; // 0 Go to, 1 Follow
        }
    }
    close_button[0].x = panel_width() - 24 - CLOSE_WIDTH;
    close_button[0].y = data.height_blocks * BLOCK_SIZE - 40;
    close_button[0].width = CLOSE_WIDTH;
    close_button[0].height = ROW_BUTTON_HEIGHT;
    close_button[0].left_click_handler = button_close;
}

static void draw_line(const char *text, int x, int y, int width, font_t font, color_t color)
{
    char clean[200];
    snprintf(clean, sizeof(clean), "%s", text);
    fork_text_clean(clean);
    text_draw_ellipsized(ascii(clean), x, y, width, font, color);
}

static void draw_background(void)
{
    window_draw_underlying_window();
    outer_panel_draw(data.x, data.y, data.width_blocks, data.height_blocks);
    text_draw_centered(ascii("Notable citizens"), data.x, data.y + 16, panel_width(), FONT_LARGE_BLACK, 0);
    if (!data.rows) {
        draw_line("No notable citizens yet. They come from markets, temples, workshops and villas.",
            data.x + 24, data.y + HEADER_HEIGHT, panel_width() - 48, FONT_NORMAL_BLACK, 0);
    }
    for (int r = 0; r < data.rows; r++) {
        const fork_citizen *c = citizen_by_serial(data.serials[r]);
        if (!c) {
            continue;
        }
        fork_finder_row row;
        fork_citizens_explain(c, &row);
        int x = data.x + 24;
        int y = data.y + HEADER_HEIGHT + r * ROW_HEIGHT;
        if (r > 0) {
            graphics_fill_rect(x, y - 4, panel_width() - 48, 1, COLOR_BLACK);
        }
        char who[FORK_CITIZEN_NAME_LENGTH + 140];
        char role[120];
        fork_citizens_describe(c, role, sizeof(role));
        snprintf(who, sizeof(who), "%s, %s", c->name, role);
        int text_width = panel_width() - 48 - ROW_BUTTON_WIDTH - 12;
        draw_line(who, x, y + 4, text_width, FONT_NORMAL_BLACK, 0);
        char status[96];
        snprintf(status, sizeof(status), "%s. %s", fork_finder_mood_word(c->mood), fork_finder_walker(c) ? "Out walking." : "At home.");
        draw_line(status, x, y + 22, 210, FONT_SMALL_PLAIN, 0);
        color_t urgent = row.urgency >= 90 ? COLOR_FONT_RED : 0;
        draw_line(row.grievance, x + 220, y + 22, text_width - 220, FONT_SMALL_PLAIN, 0);
        if (row.risk[0]) {
            draw_line(row.risk, x, y + 38, text_width, FONT_SMALL_PLAIN, urgent);
        }
        if (row.petition[0]) {
            draw_line(row.petition, x, y + 54, text_width, FONT_SMALL_PLAIN, COLOR_FONT_RED);
        }
    }
    char footer[96];
    footer[0] = 0;
    if (data.notice[0]) {
        snprintf(footer, sizeof(footer), "%s", data.notice);
    } else if (data.hidden) {
        snprintf(footer, sizeof(footer), "+%d more, the calmest: a larger window shows all", data.hidden);
    }
    if (footer[0]) {
        draw_line(footer, data.x + 24, data.y + data.height_blocks * BLOCK_SIZE - 34,
            panel_width() - 48 - CLOSE_WIDTH - 12, FONT_NORMAL_BLACK, COLOR_FONT_RED);
    }
}

static void draw_foreground(void)
{
    for (int r = 0; r < data.rows; r++) {
        for (int b = 0; b < 2; b++) {
            const generic_button *button = &row_buttons[r * 2 + b];
            int x = data.x + button->x;
            int y = data.y + button->y;
            button_border_draw(x, y, button->width, button->height, data.focus_row_button == (unsigned int) (r * 2 + b + 1));
            text_draw_centered(ascii(b ? "Follow" : "Go to"), x, y + 6, button->width, FONT_NORMAL_BLACK, 0);
        }
    }
    const generic_button *close = &close_button[0];
    button_border_draw(data.x + close->x, data.y + close->y, close->width, close->height, data.focus_close);
    text_draw_centered(ascii("Close"), data.x + close->x, data.y + close->y + 6, close->width, FONT_NORMAL_BLACK, 0);
}

static void button_row(const generic_button *button)
{
    int r = button->parameter1;
    const fork_citizen *c = r >= 0 && r < data.rows ? citizen_by_serial(data.serials[r]) : 0;
    if (!c) {
        return;
    }
    const building *b = building_get(c->building_id);
    int has_building = b && b->state == BUILDING_STATE_IN_USE;
    if (!has_building) {
        // Their building is gone: they will leave at the month's end. Say so instead of doing nothing.
        snprintf(data.notice, sizeof(data.notice), "%s has no building any more and is leaving.", c->name);
        window_request_refresh(); // the footer is drawn with the background
        return;
    }
    if (button->parameter2) {
        window_city_show();
        fork_finder_follow(c->serial);
        fork_playlog_note("follow_started", "name", c->name);
        fork_finder_on_frame();
    } else {
        // Their building: the temple, market, workshop or villa their deeds come from
        fork_finder_stop_following();
        window_city_show();
        city_view_go_to_grid_offset(b->grid_offset);
        window_building_info_show(b->grid_offset);
    }
}

static void button_close(const generic_button *button)
{
    (void) button;
    window_go_back();
}

static void handle_input(const mouse *m, const hotkeys *h)
{
    if (generic_buttons_handle_mouse(m, data.x, data.y, row_buttons, data.rows * 2, &data.focus_row_button)) {
        return;
    }
    if (generic_buttons_handle_mouse(m, data.x, data.y, close_button, 1, &data.focus_close)) {
        return;
    }
    if (input_go_back_requested(m, h)) {
        window_go_back();
    }
}

void fork_finder_show_panel(void)
{
    data.notice[0] = 0;
    layout();
    data.focus_row_button = 0;
    data.focus_close = 0;
    window_type window = {
        WINDOW_FORK_CITIZENS,
        draw_background,
        draw_foreground,
        handle_input
    };
    window_show(&window);
    fork_playlog_note("citizens_panel", 0, 0);
}
