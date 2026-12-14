#include "test.h"

#include "cJSON/cJSON.h"
#include "fork/agent_parse.h"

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
    cJSON_Delete(book);
    cJSON_Delete(ok);
    cJSON_Delete(dup);
    cJSON_Delete(bad);
    cJSON_Delete(rbook);
    cJSON_Delete(r);
    cJSON_Delete(r_dup);
    cJSON_Delete(r_bad);
}
