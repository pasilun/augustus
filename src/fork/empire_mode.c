#include "fork/empire_mode.h"

#include "core/buffer.h"
#include "empire/city.h"
#include "empire/object.h"
#include "fork/features.h"
#include "fork/oldcity.h"
#include "fork/playlog.h"
#include "fork/save_ext.h"
#include "core/string.h"
#include "game/campaign.h"
#include "scenario/empire.h"

#include <stdlib.h>
#include <string.h>

#define SAVE_VERSION 1

static struct {
    int active;     /**< this game is an Empire-mode campaign */
    int chosen;     /**< "Caesar III: Empire" was picked on the campaign list: its first mission starts in it */
    int carry;      /**< a promotion in Empire mode: it comes along into the next mission */
    int carried;    /**< attached to a new game, which must not turn out to be a load */
    dir_listing list;
    int list_capacity;
} data;

int fork_empire_mode_active(void)
{
    return data.active && fork_feature_empire_mode();
}

void fork_empire_mode_carry(void)
{
    if (data.active) {
        data.carry = 1;
    }
}

void fork_empire_mode_debug_set(int on)
{
    data.active = on ? 1 : 0;
}

// ---- The save section: one flag, kept across a promotion like the old cities (OLDC) ----

static size_t section_size(void)
{
    return 4;
}

static void section_save(buffer *buf)
{
    buffer_write_i32(buf, data.active);
}

static void section_load(buffer *buf, int version)
{
    (void) version;
    data.carry = data.carried = 0;
    data.active = buffer_read_i32(buf) == 1;
}

static void section_reset(void)
{
    if (data.carry) {
        return; // a new mission's reset: fork_empire_mode_on_new_game() keeps it
    }
    data.carried = 0;
    data.active = 0;
}

void fork_empire_mode_register(void)
{
    static const fork_save_section section = { { 'E', 'M', 'P', 'M' }, SAVE_VERSION, section_size, section_save,
        section_load, section_reset };
    fork_save_ext_register(&section);
}

void fork_empire_mode_on_new_game(void)
{
    if (data.carry) {
        data.carry = 0;
        data.carried = 1;
        return;
    }
    if (data.chosen && game_campaign_is_original() && fork_feature_empire_mode()) {
        data.active = 1;
        fork_playlog_note("empire_mode_started", 0, 0);
    }
    data.chosen = 0;
}

void fork_empire_mode_month_end(void)
{
    data.carry = 0;   // still in the same city a month after a promotion: it was "continue governing" after all
    data.carried = 0;
}

// ---- The campaign list ----

void fork_empire_mode_mission_starting(void)
{
    if (fork_empire_mode_active()) {
        // the next mission, or this one replayed: the empire and its old cities come along either way
        data.carry = 1;
        fork_oldcity_carry_list();
    }
}

const dir_listing *fork_empire_campaign_list(const dir_listing *list)
{
    data.active = 0; // the campaign list: whatever starts from here starts without the last game's empire
    data.carry = data.carried = 0;
    if (!fork_feature_empire_mode() || !list) {
        return list;
    }
    int n = list->num_files + 1;
    if (n > data.list_capacity) {
        dir_entry *files = realloc(data.list.files, sizeof(dir_entry) * n);
        if (!files) {
            return list;
        }
        data.list.files = files;
        data.list_capacity = n;
    }
    memcpy(data.list.files, list->files, sizeof(dir_entry) * list->num_files);
    data.list.files[n - 1].name = (char *) FORK_EMPIRE_CAMPAIGN_NAME;
    data.list.files[n - 1].modified_time = 0;
    data.list.num_files = n;
    return &data.list;
}

const char *fork_empire_campaign_name(const char *filename)
{
    // Any other campaign picked from the list clears the choice; so does a load (its EMPM section decides)
    data.chosen = filename && strcmp(filename, FORK_EMPIRE_CAMPAIGN_NAME) == 0;
    return data.chosen ? CAMPAIGN_ORIGINAL_NAME : filename;
}

void fork_empire_campaign_loaded(void *campaign)
{
    static const uint8_t *original_name, *original_description;
    static uint8_t name[64], description[300];
    campaign_info *info = campaign;
    if (!info || !game_campaign_is_original()) {
        return;
    }
    if (!original_name || (info->name != name && info->name != original_name)) {
        original_name = info->name; // the original campaign's own texts, from the language file
        original_description = info->description;
    }
    if (data.chosen) {
        string_copy(string_from_ascii(FORK_EMPIRE_CAMPAIGN_NAME), name, sizeof(name));
        string_copy(string_from_ascii("Rise through the ranks as in Caesar's own campaign, but the cities you leave "
            "stay yours. Governors rule them while you serve elsewhere, and send you their goods."), description,
            sizeof(description));
        info->name = name;
        info->description = description;
    } else {
        info->name = original_name;
        info->description = original_description;
    }
}

// ---- The empire map ----

void fork_empire_home_position(int *x, int *y)
{
    *x = *y = -1;
    int expanded = scenario_empire_is_expanded();
    for (int i = 0; i < empire_city_get_array_size(); i++) {
        const empire_city *city = empire_city_get(i);
        if (!city || !city->in_use || city->type != EMPIRE_CITY_OURS) {
            continue;
        }
        const empire_object *obj = empire_object_get(city->empire_object_id);
        if (!obj) {
            return;
        }
        *x = (expanded ? obj->expanded.x : obj->x) + obj->width / 2;
        *y = (expanded ? obj->expanded.y : obj->y) + obj->height / 2;
        return;
    }
}
