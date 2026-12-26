#include "foreign.h"

#include "building/building.h"
#include "city/constants.h"
#include "core/lang.h"
#include "fork/attack.h"
#include "fork/visit.h"
#include "graphics/panel.h"
#include "graphics/text.h"
#include "translation/translation.h"

int fork_foreign_city(void)
{
    return fork_visit_active() || fork_attack_blocks_legions();
}

int fork_foreign_advisor(int advisor)
{
    return !fork_foreign_city() || advisor == ADVISOR_MILITARY;
}

int fork_foreign_empire_map(void)
{
    return !fork_foreign_city() || fork_visit_active();
}

const hotkeys *fork_foreign_keys(const hotkeys *h)
{
    static hotkeys allowed;
    if (!fork_foreign_city()) {
        return h;
    }
    allowed = *h;
    allowed.building = allowed.clone_building = allowed.build_menu_index_num = 0;
    allowed.rotate_building = allowed.rotate_building_back = allowed.undo = 0;
    allowed.copy_building_settings = allowed.paste_building_settings = 0;
    allowed.mothball_toggle = allowed.storage_order = 0;
    allowed.show_messages = 0;
    if (!fork_foreign_empire_map()) {
        allowed.show_empire_map = 0;
    }
    if (!fork_foreign_advisor(allowed.show_advisor)) {
        allowed.show_advisor = 0;
    }
    return &allowed;
}

int fork_foreign_window(const building_info_context *c)
{
    return fork_foreign_city() && c->type != BUILDING_INFO_LEGION; // a legion's window opens only for his own groups (11.6z p8, p16)
}

// the text of the game that says what the building is for; its other texts tell how it goes there
static const struct {
    building_type type;
    int group;
    int text;
} DESCRIPTIONS[] = {
    { BUILDING_HOUSE_VACANT_LOT, 128, 1 },
    { BUILDING_AMPHITHEATER, 71, 1 }, { BUILDING_THEATER, 72, 1 }, { BUILDING_HIPPODROME, 73, 1 }, { BUILDING_COLOSSEUM, 74, 1 },
    { BUILDING_GLADIATOR_SCHOOL, 75, 1 }, { BUILDING_LION_HOUSE, 76, 1 }, { BUILDING_ACTOR_COLONY, 77, 1 }, { BUILDING_CHARIOT_MAKER, 78, 1 },
    { BUILDING_SMALL_STATUE, 80, 1 }, { BUILDING_MEDIUM_STATUE, 80, 1 }, { BUILDING_LARGE_STATUE, 80, 1 }, { BUILDING_TRIUMPHAL_ARCH, 80, 1 },
    { BUILDING_GODDESS_STATUE, 80, 1 }, { BUILDING_SENATOR_STATUE, 80, 1 }, { BUILDING_LEGION_STATUE, 80, 1 }, { BUILDING_HORSE_STATUE, 80, 1 },
    { BUILDING_GLADIATOR_STATUE, 80, 1 }, { BUILDING_DECORATIVE_COLUMN, 80, 1 },
    { BUILDING_DOCTOR, 81, 1 }, { BUILDING_HOSPITAL, 82, 1 }, { BUILDING_BATHHOUSE, 83, 1 }, { BUILDING_BARBER, 84, 1 },
    { BUILDING_SCHOOL, 85, 1 }, { BUILDING_ACADEMY, 86, 1 }, { BUILDING_LIBRARY, 87, 1 }, { BUILDING_PREFECTURE, 88, 1 },
    { BUILDING_FORT_LEGIONARIES, 89, 2 }, { BUILDING_FORT_JAVELIN, 89, 2 }, { BUILDING_FORT_MOUNTED, 89, 2 },
    { BUILDING_FORT_AUXILIA_INFANTRY, 89, 2 }, { BUILDING_FORT_ARCHERS, 89, 2 }, { BUILDING_FORT_GROUND, 89, 2 },
    { BUILDING_GATEHOUSE, 90, 1 }, { BUILDING_TOWER, 91, 1 },
    { BUILDING_SMALL_TEMPLE_CERES, 92, 1 }, { BUILDING_LARGE_TEMPLE_CERES, 92, 1 }, { BUILDING_SMALL_TEMPLE_NEPTUNE, 93, 1 },
    { BUILDING_LARGE_TEMPLE_NEPTUNE, 93, 1 }, { BUILDING_SMALL_TEMPLE_MERCURY, 94, 1 }, { BUILDING_LARGE_TEMPLE_MERCURY, 94, 1 },
    { BUILDING_SMALL_TEMPLE_MARS, 95, 1 }, { BUILDING_LARGE_TEMPLE_MARS, 95, 1 }, { BUILDING_SMALL_TEMPLE_VENUS, 96, 1 },
    { BUILDING_LARGE_TEMPLE_VENUS, 96, 1 },
    { BUILDING_MARKET, 97, 1 }, { BUILDING_GRANARY, 98, 1 }, { BUILDING_WAREHOUSE, 99, 1 }, { BUILDING_WAREHOUSE_SPACE, 99, 1 },
    { BUILDING_SHIPYARD, 100, 1 }, { BUILDING_DOCK, 101, 1 }, { BUILDING_WHARF, 102, 1 },
    { BUILDING_GOVERNORS_HOUSE, 103, 1 }, { BUILDING_GOVERNORS_VILLA, 103, 1 }, { BUILDING_GOVERNORS_PALACE, 103, 1 },
    { BUILDING_ENGINEERS_POST, 104, 1 }, { BUILDING_SENATE, 105, 1 }, { BUILDING_FORUM, 106, 1 },
    { BUILDING_RESERVOIR, 107, 1 }, { BUILDING_FOUNTAIN, 108, 1 }, { BUILDING_WELL, 109, 1 }, { BUILDING_BURNING_RUIN, 111, 1 },
    { BUILDING_WHEAT_FARM, 112, 1 }, { BUILDING_VEGETABLE_FARM, 113, 1 }, { BUILDING_FRUIT_FARM, 114, 1 }, { BUILDING_OLIVE_FARM, 115, 1 },
    { BUILDING_VINES_FARM, 116, 1 }, { BUILDING_PIG_FARM, 117, 1 }, { BUILDING_MARBLE_QUARRY, 118, 1 }, { BUILDING_IRON_MINE, 119, 1 },
    { BUILDING_TIMBER_YARD, 120, 1 }, { BUILDING_CLAY_PIT, 121, 1 }, { BUILDING_WINE_WORKSHOP, 122, 1 }, { BUILDING_OIL_WORKSHOP, 123, 1 },
    { BUILDING_WEAPONS_WORKSHOP, 124, 1 }, { BUILDING_FURNITURE_WORKSHOP, 125, 1 }, { BUILDING_POTTERY_WORKSHOP, 126, 1 },
    { BUILDING_NATIVE_HUT, 131, 1 }, { BUILDING_NATIVE_MEETING, 132, 1 }, { BUILDING_NATIVE_CROPS, 133, 1 }, { BUILDING_MISSION_POST, 134, 1 },
    { BUILDING_MILITARY_ACADEMY, 135, 1 }, { BUILDING_BARRACKS, 136, 1 },
    { BUILDING_ROADBLOCK, CUSTOM_TRANSLATION, TR_BUILDING_ROADBLOCK_DESC },
    { BUILDING_ARCHITECT_GUILD, CUSTOM_TRANSLATION, TR_BUILDING_ARCHITECT_GUILD_DESC },
    { BUILDING_WORKCAMP, CUSTOM_TRANSLATION, TR_BUILDING_WORK_CAMP_DESC },
    { BUILDING_DEPOT, CUSTOM_TRANSLATION, TR_BUILDING_DEPOT_DESC },
    { BUILDING_MESS_HALL, CUSTOM_TRANSLATION, TR_BUILDING_MESS_HALL_DESC },
    { BUILDING_OBELISK, CUSTOM_TRANSLATION, TR_BUILDING_OBELISK_DESC },
    { BUILDING_SMALL_POND, CUSTOM_TRANSLATION, TR_BUILDING_POND_DESC },
    { BUILDING_LARGE_POND, CUSTOM_TRANSLATION, TR_BUILDING_POND_DESC },
    { BUILDING_LARARIUM, CUSTOM_TRANSLATION, TR_WINDOW_BUILDING_LARARIUM_DESC },
    { BUILDING_WATCHTOWER, CUSTOM_TRANSLATION, TR_BUILDING_WATCHTOWER_DESC },
    { BUILDING_ORACLE, CUSTOM_TRANSLATION, TR_BUILDING_ORACLE_DESC },
    { BUILDING_NYMPHAEUM, CUSTOM_TRANSLATION, TR_BUILDING_NYMPHAEUM_DESC },
    { BUILDING_SMALL_MAUSOLEUM, CUSTOM_TRANSLATION, TR_BUILDING_SMALL_MAUSOLEUM_DESC },
    { BUILDING_LARGE_MAUSOLEUM, CUSTOM_TRANSLATION, TR_BUILDING_LARGE_MAUSOLEUM_DESC },
    { BUILDING_ROOFED_GARDEN_WALL_GATE, CUSTOM_TRANSLATION, TR_BUILDING_GARDEN_WALL_GATE_DESC },
    { BUILDING_PALISADE, CUSTOM_TRANSLATION, TR_BUILDING_PALISADE_DESC },
    { BUILDING_PALISADE_GATE, CUSTOM_TRANSLATION, TR_BUILDING_PALISADE_GATE_DESC },
    { BUILDING_GOLD_MINE, CUSTOM_TRANSLATION, TR_BUILDING_GOLD_MINE_DESC },
    { BUILDING_STONE_QUARRY, CUSTOM_TRANSLATION, TR_BUILDING_STONE_QUARRY_DESC },
    { BUILDING_SAND_PIT, CUSTOM_TRANSLATION, TR_BUILDING_SAND_PIT_DESC },
    { BUILDING_BRICKWORKS, CUSTOM_TRANSLATION, TR_BUILDING_BRICKWORKS_DESC },
    { BUILDING_CONCRETE_MAKER, CUSTOM_TRANSLATION, TR_BUILDING_CONCRETE_MAKER_DESC },
    { BUILDING_CITY_MINT, CUSTOM_TRANSLATION, TR_BUILDING_CITY_MINT_DESC },
    { BUILDING_HIGHWAY_STATION, CUSTOM_TRANSLATION, TR_BUILDING_HIGHWAY_STATION_DESC },
    { BUILDING_SHRINE_CERES, CUSTOM_TRANSLATION, TR_BUILDING_SHRINE_DESC }, { BUILDING_SHRINE_NEPTUNE, CUSTOM_TRANSLATION, TR_BUILDING_SHRINE_DESC },
    { BUILDING_SHRINE_MERCURY, CUSTOM_TRANSLATION, TR_BUILDING_SHRINE_DESC }, { BUILDING_SHRINE_MARS, CUSTOM_TRANSLATION, TR_BUILDING_SHRINE_DESC },
    { BUILDING_SHRINE_VENUS, CUSTOM_TRANSLATION, TR_BUILDING_SHRINE_DESC },
    { BUILDING_ARMOURY, CUSTOM_TRANSLATION, TR_BUILDING_ARMOURY_DESC },
};

void fork_foreign_draw_building(building_info_context *c)
{
    building_type type = building_get(c->building_id)->type;
    c->help_id = 0;
    outer_panel_draw(c->x_offset, c->y_offset, c->width_blocks, c->height_blocks);
    text_draw_centered(lang_get_building_type_string(type), c->x_offset, c->y_offset + 10, BLOCK_SIZE * c->width_blocks, FONT_LARGE_BLACK, 0);
    for (unsigned int i = 0; i < sizeof(DESCRIPTIONS) / sizeof(DESCRIPTIONS[0]); i++) {
        if (DESCRIPTIONS[i].type == type) {
            window_building_draw_description(c, DESCRIPTIONS[i].group, DESCRIPTIONS[i].text);
            return;
        }
    }
}
