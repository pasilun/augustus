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
    cJSON_Delete(book);
    cJSON_Delete(ok);
    cJSON_Delete(dup);
    cJSON_Delete(bad);
    cJSON_Delete(rbook);
    cJSON_Delete(r);
    cJSON_Delete(r_dup);
    cJSON_Delete(r_bad);
}
