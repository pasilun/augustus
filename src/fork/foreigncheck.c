#include "fork/screencheck.h"

#include "building/building.h"
#include "building/construction.h"
#include "city/constants.h"
#include "city/finance.h"
#include "city/view.h"
#include "city/warning.h"
#include "fork/foreign.h"
#include "graphics/menu.h"
#include "graphics/screen.h"
#include "graphics/screenshot.h"
#include "graphics/window.h"
#include "input/hotkey.h"
#include "input/mouse.h"
#include "map/building.h"
#include "widget/city/city.h"
#include "widget/sidebar/common.h"
#include "window/advisors.h"
#include "window/city.h"
#include "window/empire.h"

#include <stdio.h>
#include <unistd.h>

// Presses every control of a city with the mouse and the keys (FORK.md "11.6z p17"): abroad nothing may happen, at home it must

static const int KEYS[] = {
    HOTKEY_BUILD_CLEAR_LAND, HOTKEY_BUILD_VACANT_HOUSE, HOTKEY_BUILD_ROAD, HOTKEY_BUILD_PREFECTURE, HOTKEY_BUILD_WAREHOUSE,
    HOTKEY_BUILD_REPAIR_LAND, HOTKEY_BUILD_CLONE, HOTKEY_STORAGE_ORDER, HOTKEY_SHOW_MESSAGES, HOTKEY_SHOW_EMPIRE_MAP, HOTKEY_SHOW_ADVISOR_LABOR,
    HOTKEY_SHOW_ADVISOR_TRADE, HOTKEY_SHOW_ADVISOR_FINANCIAL, HOTKEY_SHOW_ADVISOR_CHIEF, HOTKEY_SHOW_ADVISOR_HOUSING
};
#define NUM_KEYS (int) (sizeof(KEYS) / sizeof(KEYS[0]))

static void picture(const char *what)
{
    window_draw(1);
    window_draw(1);
    graphics_save_screenshot(SCREENSHOT_DISPLAY);
    printf("{\"picture\":\"%s\"}\n", what);
    fflush(stdout);
    sleep(1); // the file's name is the time
}

static void city(void)
{
    building_construction_cancel();
    building_construction_clear_type();
    window_city_show();
    city_warning_clear_all();
    mouse_set_position(300, 300);
    window_draw(1);
    window_draw(0);
}

static int something_opened(void)
{
    return !window_is(WINDOW_CITY) || building_construction_type();
}

static int count_buildings(void)
{
    int sum = 0;
    for (int i = 1; i < building_count(); i++) {
        const building *b = building_get(i);
        sum += b->state * (i % 97 + 1); // also a change of state
    }
    return sum;
}

static void key(int action)
{
    hotkey_set_value_for_action(action, 1);
    window_draw(0);
}

static void sidebar(int x, int y)
{
    city();
    fork_attackcheck_press(sidebar_common_get_x_offset_expanded() + x + 10, TOP_MENU_HEIGHT + y + 10);
}

static int find_store(int *x, int *y) // on the screen
{
    int id = 0;
    for (int i = 1; i < building_count() && !id; i++) {
        const building *b = building_get(i);
        id = b->state == BUILDING_STATE_IN_USE && (b->type == BUILDING_WAREHOUSE || b->type == BUILDING_GRANARY) ? i : 0;
    }
    if (!id) {
        return 0;
    }
    city_view_go_to_grid_offset(building_get(id)->grid_offset);
    int left, top, width, height;
    city_view_get_viewport(&left, &top, &width, &height);
    for (*y = top + height / 2 - 100; *y < top + height / 2 + 100; *y += 15) {
        for (*x = left + width / 2 - 100; *x < left + width / 2 + 100; *x += 15) {
            mouse_set_position(*x, *y);
            window_draw(0);
            if (building_main(building_get(map_building_at(widget_city_current_grid_offset())))->id == id) {
                return id;
            }
        }
    }
    return 0;
}

static void right_press(int x, int y)
{
    mouse_set_position(x, y);
    window_draw(0);
    mouse_set_right_down(1);
    window_draw(0);
    mouse_set_right_down(0);
    window_draw(0);
}

void fork_foreigncheck(const char *where)
{
    int abroad = fork_foreign_city(), opened = 0, x = 0, y = 0;
    char text[100];
    city();
    int treasury = city_finance_treasury(), buildings = count_buildings();
    printf("{\"where\":\"%s\",\"abroad\":%d,\"screen\":[%d,%d]}\n", where, abroad, screen_width(), screen_height());
    picture("nothing selected");
    for (int i = 0; i < 12; i++) {
        sidebar(13 + 50 * (i % 3), 277 + 36 * (i / 3));
        opened += something_opened();
    }
    fork_attackcheck_check("build buttons that open something: none abroad, at least 10 at home", abroad ? !opened : opened >= 10, opened);
    sidebar(63, 421);
    fork_attackcheck_check("the messages open only at home", something_opened() == !abroad, window_get_id());
    sidebar(84, 155);
    fork_attackcheck_check("the empire map opens at home and on a visit", window_is(WINDOW_EMPIRE) == fork_foreign_empire_map(), window_get_id());
    if (window_is(WINDOW_EMPIRE)) {
        picture("empire map");
        fork_attackcheck_press(screen_width() - 34, screen_height() - 85);
        fork_attackcheck_check("the empire map's way to the trade advisor is open only at home", window_is(WINDOW_EMPIRE) == abroad, window_get_id());
        window_empire_show();
        window_draw(1);
        fork_attackcheck_press(34, screen_height() - 85);
        fork_attackcheck_check("its prices too", window_is(WINDOW_EMPIRE) == abroad, window_get_id());
        window_empire_show();
        window_draw(1);
        window_draw(0);
        fork_attackcheck_press(717, 36); // at 1024x768
        fork_attackcheck_check("its trade history too", window_is(WINDOW_EMPIRE) == abroad, window_get_id());
    }
    city();
    opened = 0;
    for (int at = 360; at < screen_width(); at += 25) { // the numbers in the bar on top
        fork_attackcheck_press(at, 10);
        opened += something_opened();
        city();
    }
    fork_attackcheck_check("numbers in the bar that open something: none abroad", abroad ? !opened : opened > 5, opened);
    sidebar(7, 155);
    fork_attackcheck_check("the advisors' button", window_is(WINDOW_ADVISORS), window_advisors_get_advisor());
    window_advisors_show_advisor(ADVISOR_MILITARY);
    window_draw(1);
    picture("military advisor");
    opened = 0;
    for (int i = 0; i < ADVISOR_MAX - 1; i++) {
        fork_attackcheck_press((screen_width() - 640) / 2 + 45 * i + 29, (screen_height() - 480) / 2 + 460);
        opened += window_advisors_get_advisor() != ADVISOR_MILITARY;
    }
    fork_attackcheck_check("tabs of other advisors that open: none abroad", abroad ? !opened : opened == 12, opened);
    city();
    int store = find_store(&x, &y);
    fork_attackcheck_check("a warehouse or granary under the mouse", store, building_get(store)->type);
    opened = 0;
    for (int i = 0; i < NUM_KEYS; i++) {
        city();
        mouse_set_position(x, y);
        window_draw(0);
        key(KEYS[i]);
        int meant = KEYS[i] == HOTKEY_SHOW_EMPIRE_MAP && fork_foreign_empire_map();
        if (abroad && something_opened() && !meant) {
            printf("{\"key\":%d,\"window\":%d}\n", KEYS[i], window_get_id());
        }
        opened += something_opened() && !(abroad && meant);
    }
    snprintf(text, sizeof(text), "keys of %d that open or build something: none abroad", NUM_KEYS);
    fork_attackcheck_check(text, abroad ? !opened : opened >= NUM_KEYS - 1, opened);
    city();
    mouse_set_position(x, y);
    window_draw(0);
    key(HOTKEY_MOTHBALL_TOGGLE);
    fork_attackcheck_check("the mothball key works only at home", (building_get(store)->state == BUILDING_STATE_MOTHBALLED) == !abroad, building_get(store)->state);
    if (!abroad) {
        key(HOTKEY_MOTHBALL_TOGGLE);
    }
    key(HOTKEY_COPY_BUILDING_SETTINGS);
    key(HOTKEY_PASTE_BUILDING_SETTINGS);
    key(HOTKEY_UNDO);
    key(HOTKEY_SHOW_ADVISOR_MILITARY);
    fork_attackcheck_check("the key for the military advisor works", window_is(WINDOW_ADVISORS) && window_advisors_get_advisor() == ADVISOR_MILITARY, 0);
    city();
    right_press(x, y);
    fork_attackcheck_check("a right click opens the building's window", window_is(WINDOW_BUILDING_INFO), window_get_id());
    picture("right click on a store");
    if (abroad) {
        for (int py = 30; py < screen_height(); py += 14) { // anywhere on the screen: nothing but help and close
            for (int px = 10; px < screen_width() - 170; px += 25) {
                fork_attackcheck_press(px, py);
                if (!window_is(WINDOW_BUILDING_INFO) && !window_is(WINDOW_CITY) && !window_is(WINDOW_MESSAGE_DIALOG)) {
                    fork_attackcheck_check("a button in the building's window opens something", 0, window_get_id());
                }
                if (!window_is(WINDOW_BUILDING_INFO)) {
                    city();
                    right_press(x, y);
                }
            }
        }
    }
    city();
    fork_attackcheck_check("the treasury and the buildings are as before", city_finance_treasury() == treasury && count_buildings() == buildings,
        city_finance_treasury() - treasury);
}
