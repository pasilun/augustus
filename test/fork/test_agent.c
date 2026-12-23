#include "test.h"

#include "cJSON/cJSON.h"
#include "fork/agent_parse.h"
#include "building/type.h"
#include "map/terrain.h"

#include <stdlib.h>
#include <string.h>

void test_agent(void)
{
    char tool[32], arg[256];
    CHECK(agent_parse_request("{\"tool\":\"look\",\"arg\":\"housing\"}", tool, sizeof(tool), arg, sizeof(arg)) &&
        strcmp(tool, "look") == 0 && strcmp(arg, "housing") == 0);
    CHECK(agent_parse_request("{\"tool\":\"menu\"}", tool, sizeof(tool), arg, sizeof(arg)) && !*arg);
    CHECK(!agent_parse_request("{\"arg\":\"x\"}", tool, sizeof(tool), arg, sizeof(arg)));
    CHECK(!agent_parse_request("not json", tool, sizeof(tool), arg, sizeof(arg)));
    CHECK(!agent_parse_request(0, tool, sizeof(tool), arg, sizeof(arg)));

    char text[400] = "one\ntwo\nthree\nfour\n";
    CHECK(agent_truncate(text, sizeof(text), 100) == strlen("one\ntwo\nthree\nfour\n"));
    CHECK(strcmp(text, "one\ntwo\nthree\nfour\n") == 0);
    agent_truncate(text, sizeof(text), 9);
    CHECK(strcmp(text, "one\ntwo\n(cut: 2 more lines)\n") == 0);
    char big[50];
    memset(big, 'x', 49);
    big[49] = 0;
    size_t n = agent_truncate(big, sizeof(big), 20);
    CHECK(n == strlen(big) && n < 50 && strstr(big, "(cut: 1 more lines)"));

    cJSON *book = cJSON_Parse("[{\"id\":\"a\",\"topic\":[\"money\"],\"note\":\"Tax hurts mood\"},"
        "{\"id\":\"b\",\"topic\":[\"food\"],\"note\":\"Granary near farms\"}]");
    char error[200];
    cJSON *ok = cJSON_Parse("{\"id\":\"c\",\"topic\":[\"x\"],\"note\":\"y\"}");
    cJSON *dup = cJSON_Parse("{\"id\":\"a\",\"topic\":[\"x\"],\"note\":\"y\"}");
    cJSON *bad = cJSON_Parse("{\"id\":\"d\",\"topic\":\"x\",\"note\":\"y\"}");
    CHECK(agent_note_valid(ok, book, error, sizeof(error)));
    CHECK(!agent_note_valid(dup, book, error, sizeof(error)) && strstr(error, "exists"));
    CHECK(!agent_note_valid(bad, book, error, sizeof(error)));
    cJSON *rule = cJSON_Parse("{\"id\":\"rule-x\",\"topic\":[\"x\"],\"note\":\"y\"}");
    cJSON *man = cJSON_Parse("{\"id\":\"manual-x\",\"topic\":[\"x\"],\"note\":\"y\"}");
    CHECK(!agent_note_valid(rule, book, error, sizeof(error)) && strstr(error, "fixed notes"));
    CHECK(!agent_note_valid(man, book, error, sizeof(error)) && strstr(error, "fixed notes"));
    char out[500] = "";
    CHECK(agent_search(book, "tax MOOD", 10, out, sizeof(out)) == 1 && strstr(out, "\"a\""));
    out[0] = 0;
    CHECK(agent_search(book, "granary", 10, out, sizeof(out)) == 1 && !strstr(out, "\"a\""));
    out[0] = 0;
    CHECK(agent_search(book, "nothing", 10, out, sizeof(out)) == 0);

    cJSON *rbook = cJSON_Parse("[{\"name\":\"r1\"}]");
    cJSON *r = cJSON_Parse("{\"name\":\"r2\",\"why\":\"w\",\"steps\":[{\"do\":\"build\"}]}");
    cJSON *r_dup = cJSON_Parse("{\"name\":\"r1\",\"why\":\"w\",\"steps\":[{\"do\":\"build\"}]}");
    cJSON *r_bad = cJSON_Parse("{\"name\":\"r3\",\"why\":\"w\",\"steps\":[{\"do\":\"fly\"}]}");
    CHECK(agent_recipe_valid(r, rbook, error, sizeof(error)));
    CHECK(!agent_recipe_valid(r_dup, rbook, error, sizeof(error)));
    CHECK(!agent_recipe_valid(r_bad, rbook, error, sizeof(error)) && strstr(error, "fly"));
    char date[40];
    agent_date_text(-268, 4, date, sizeof(date));
    CHECK(strcmp(date, "May 268 BC") == 0);
    agent_date_text(12, 11, date, sizeof(date));
    CHECK(strcmp(date, "Dec 12 AD") == 0);
    CHECK(agent_months_between(-268, 11, -267, 2) == 3);
    const char *cur = "status; housing ;advisor finance;";
    char part[64];
    CHECK(agent_next_part(&cur, part, sizeof(part)) && strcmp(part, "status") == 0);
    CHECK(agent_next_part(&cur, part, sizeof(part)) && strcmp(part, "housing") == 0);
    CHECK(agent_next_part(&cur, part, sizeof(part)) && strcmp(part, "advisor finance") == 0);
    CHECK(!agent_next_part(&cur, part, sizeof(part)));
    cJSON *n1 = cJSON_Parse("{\"id\":\"a\",\"topic\":[\"x\"],\"note\":\"old\",\"evidence\":\"e1\",\"confidence\":\"low\"}");
    cJSON *f1 = cJSON_Parse("{\"note\":\"new\",\"evidence\":\"e2\",\"confidence\":\"high\"}");
    cJSON *f2 = cJSON_Parse("{\"confidence\":\"sure\"}");
    CHECK(agent_note_edit(n1, f1, error, sizeof(error)));
    CHECK(strcmp(cJSON_GetObjectItem(n1, "note")->valuestring, "new") == 0);
    CHECK(strcmp(cJSON_GetObjectItem(n1, "evidence")->valuestring, "e1 | e2") == 0);
    CHECK(strcmp(cJSON_GetObjectItem(n1, "id")->valuestring, "a") == 0);
    CHECK(!agent_note_edit(n1, f2, error, sizeof(error)));
    cJSON_Delete(n1);
    cJSON_Delete(f1);
    cJSON_Delete(f2);
    {
        cJSON *a = cJSON_Parse("{\"id\":\"a\",\"topic\":[\"food\"],\"note\":\"Granary near farms keeps food stable\",\"evidence\":\"e1\",\"confidence\":\"low\",\"uses\":1}");
        cJSON *b = cJSON_Parse("{\"id\":\"b\",\"topic\":[\"food\",\"x\"],\"note\":\"Granary near farms keeps food supply stable\",\"evidence\":\"e2\",\"confidence\":\"high\",\"uses\":4}");
        cJSON *c = cJSON_Parse("{\"id\":\"c\",\"topic\":[\"money\"],\"note\":\"Granary near farms keeps food stable\"}");
        CHECK(agent_notes_duplicate(a, b));
        CHECK(!agent_notes_duplicate(a, c));
        CHECK(agent_words_shared("tax hurts mood", "wells give water") == 0);
        CHECK(agent_note_step_confidence(a, 1) == 1 && strcmp(cJSON_GetObjectItem(a, "confidence")->valuestring, "medium") == 0);
        CHECK(agent_note_step_confidence(a, 0) == 1 && agent_note_step_confidence(a, 0) == -1);
        CHECK(agent_note_step_confidence(b, 1) == 0);
        agent_note_merge(a, b);
        CHECK(strcmp(cJSON_GetObjectItem(a, "evidence")->valuestring, "e1 | e2") == 0);
        CHECK(strcmp(cJSON_GetObjectItem(a, "confidence")->valuestring, "high") == 0);
        CHECK(cJSON_GetObjectItem(a, "uses")->valueint == 4);
        agent_note_use(c);
        agent_note_use(c);
        CHECK(cJSON_GetObjectItem(c, "uses")->valueint == 2);
        char line[300], rep[800];
        agent_note_line(a, line, sizeof(line));
        CHECK(strstr(line, "a | high | uses 4 | food | Granary"));
        cJSON *all = cJSON_CreateArray();
        cJSON_AddItemToArray(all, cJSON_Parse("{\"id\":\"p\",\"topic\":[\"food\"],\"note\":\"Granary near farms keeps food stable\",\"uses\":3}"));
        cJSON_AddItemToArray(all, cJSON_Parse("{\"id\":\"q\",\"topic\":[\"food\"],\"note\":\"Granary near farms keeps food stable\"}"));
        agent_tidy_report(all, rep, sizeof(rep));
        CHECK(strstr(rep, "p + q") && strstr(rep, "p (uses 3)") && strstr(rep, "2 of 40"));
        cJSON *full = cJSON_CreateArray();
        for (int i = 0; i < AGENT_MAX_NOTES; i++) {
            char t[120];
            snprintf(t, sizeof(t), "{\"id\":\"n%d\",\"topic\":[\"x\"],\"note\":\"y\"}", i);
            cJSON_AddItemToArray(full, cJSON_Parse(t));
        }
        CHECK(!agent_note_valid(ok, full, error, sizeof(error)) && strstr(error, "playbook full: merge or remove first"));
        cJSON_Delete(a); cJSON_Delete(b); cJSON_Delete(c); cJSON_Delete(all); cJSON_Delete(full);
    }
    CHECK(agent_orders_need_try("{\"orders\":[{\"do\":\"tax\",\"value\":7},{\"do\":\"demolish\",\"types\":[\"well\"]}]}"));
    CHECK(agent_orders_need_try("{\"orders\":[{\"do\":\"clear_for\"}]}"));
    CHECK(agent_orders_need_try("{\"orders\":[{\"do\":\"replace_houses\"}],\"force\":false}"));
    CHECK(agent_orders_need_try("{\"orders\":[{\"do\":\"drag\",\"what\":\"clear_land\"}]}"));
    CHECK(agent_orders_need_try("{\"orders\":[{\"do\":\"drag\",\"what\":\"clear_area\"}]}"));
    CHECK(agent_orders_need_try("{\"orders\":[{\"do\":\"clear\",\"x\":1,\"y\":1}]}"));
    CHECK(!agent_orders_need_try("{\"orders\":[{\"do\":\"demolish\"}],\"force\":true}"));
    CHECK(!agent_orders_need_try("{\"orders\":[{\"do\":\"drag\",\"what\":\"road\"},{\"do\":\"build\",\"what\":\"well\"}]}"));
    CHECK(!agent_orders_need_try("{\"orders\":[{\"do\":\"check\",\"plan\":[{\"do\":\"demolish\"}]}]}"));
    CHECK(!agent_orders_need_try("not json") && !agent_orders_need_try("") && !agent_orders_need_try(0));
    cJSON *builds = cJSON_Parse("{\"steps\":[{\"do\":\"build\",\"type\":\"gardens\"}]}");
    cJSON *tears = cJSON_Parse("{\"steps\":[{\"do\":\"build\",\"type\":\"gardens\"},{\"do\":\"clear_for\"}]}");
    CHECK(!agent_recipe_needs_try(builds) && agent_recipe_needs_try(tears) && !agent_recipe_needs_try(0));
    cJSON_Delete(builds);
    cJSON_Delete(tears);
    CHECK(!agent_tile_lost(TERRAIN_TREE | TERRAIN_ORIGINALLY_TREE, 0) && !agent_tile_lost(TERRAIN_SHRUB, 0));
    CHECK(!agent_tile_lost(TERRAIN_RUBBLE, TERRAIN_BUILDING) && !agent_tile_lost(0, TERRAIN_ROAD));
    CHECK(!agent_tile_lost(TERRAIN_TREE | TERRAIN_RESERVOIR_RANGE, TERRAIN_RESERVOIR_RANGE));
    CHECK(agent_tile_lost(TERRAIN_BUILDING, 0) && agent_tile_lost(TERRAIN_ROAD, 0) && agent_tile_lost(TERRAIN_GARDEN, 0));
    CHECK(agent_tile_lost(TERRAIN_AQUEDUCT, 0) && agent_tile_lost(TERRAIN_ROAD | TERRAIN_AQUEDUCT, TERRAIN_ROAD));
    CHECK(agent_tile_lost(TERRAIN_HIGHWAY_TOP_LEFT | TERRAIN_AQUEDUCT, TERRAIN_HIGHWAY_TOP_LEFT));
    CHECK(agent_tile_lost(TERRAIN_HIGHWAY_BOTTOM_RIGHT, 0) && agent_tile_lost(TERRAIN_WALL, 0) && agent_tile_lost(TERRAIN_GATEHOUSE, 0));
    CHECK(agent_tile_lost(TERRAIN_ROAD | AGENT_TILE_PLAZA, TERRAIN_ROAD) && agent_tile_lost(TERRAIN_TREE | TERRAIN_GARDEN, 0));
    CHECK(agent_tile_lost(TERRAIN_RESERVOIR_RANGE, 0) && agent_tile_lost(TERRAIN_WATER, 0) && agent_tile_lost(1u << 28, 0));
    CHECK(agent_building_lost(BUILDING_WELL, BUILDING_STATE_IN_USE, BUILDING_WELL, BUILDING_STATE_DELETED_BY_PLAYER));
    CHECK(agent_building_lost(BUILDING_WELL, BUILDING_STATE_MOTHBALLED, BUILDING_WELL, BUILDING_STATE_UNUSED));
    CHECK(agent_building_lost(BUILDING_WELL, BUILDING_STATE_CREATED, BUILDING_FOUNTAIN, BUILDING_STATE_CREATED));
    CHECK(!agent_building_lost(BUILDING_WELL, BUILDING_STATE_IN_USE, BUILDING_WELL, BUILDING_STATE_MOTHBALLED));
    CHECK(!agent_building_lost(BUILDING_WELL, BUILDING_STATE_RUBBLE, BUILDING_WELL, BUILDING_STATE_DELETED_BY_GAME));
    CHECK(!agent_building_lost(BUILDING_BURNING_RUIN, BUILDING_STATE_IN_USE, BUILDING_BURNING_RUIN, BUILDING_STATE_DELETED_BY_GAME));
    CHECK(!agent_building_lost(BUILDING_NONE, BUILDING_STATE_UNUSED, BUILDING_WELL, BUILDING_STATE_CREATED));
    CHECK(agent_try_refuses(1000, 969) && !agent_try_refuses(1000, 970)); // over 3%
    CHECK(agent_try_refuses(100, 79) && !agent_try_refuses(100, 80));     // over 20 people
    CHECK(!agent_try_refuses(1000, 1100) && !agent_try_refuses(0, 0));
    for (int turn = 0; turn < AGENT_FORT_TURNS; turn++) { // the ground touches the 3x3 fort and never covers it
        int dx, dy, over = 0, beside = 0;
        agent_fort_ground(turn, &dx, &dy);
        for (int j = dy; j < dy + AGENT_FORT_GROUND_SIZE; j++) {
            for (int i = dx; i < dx + AGENT_FORT_GROUND_SIZE; i++) {
                over += i >= 0 && i < 3 && j >= 0 && j < 3;
                beside += ((i == -1 || i == 3) && j >= 0 && j < 3) || ((j == -1 || j == 3) && i >= 0 && i < 3);
            }
        }
        CHECK(!over && beside == 3);
    }
    cJSON_Delete(book);
    cJSON_Delete(ok);
    cJSON_Delete(dup);
    cJSON_Delete(bad);
    cJSON_Delete(rbook);
    cJSON_Delete(r);
    cJSON_Delete(r_dup);
    cJSON_Delete(r_bad);
}
