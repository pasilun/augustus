#include "test.h"

#include "fork/holding_supply.h"
#include "fork/playlog.h"

#include <string.h>

static void test_supply(void)
{
    // Syracusae: 13 oil workshops and one olive farm: the farm comes first, not a fourteenth workshop
    CHECK(holding_supply_short(13, 1));
    CHECK(holding_supply_short(1, 0));    // a workshop and no raw material at all
    CHECK(!holding_supply_short(1, 1));   // one to one is fed
    CHECK(!holding_supply_short(2, 3));
    CHECK(!holding_supply_short(0, 0));
    CHECK(holding_supply_short(2, -1));   // nonsense counts count as none
}

static void test_line(void)
{
    fork_playlog_line l;
    fork_playlog_line_begin(&l, "2026-12-04 20:31:07", -267, 4, "citizen_deed");
    fork_playlog_line_str(&l, "name", "Julia \"the Pious\"\n\\");
    fork_playlog_line_int(&l, "mood", 34);
    const char *text = fork_playlog_line_end(&l);
    CHECK(strcmp(text, "{\"time\":\"2026-12-04 20:31:07\",\"year\":-267,\"month\":4,\"event\":\"citizen_deed\","
        "\"name\":\"Julia \\\"the Pious\\\"\\n\\\\\",\"mood\":34}") == 0);
    CHECK(strchr(text, '\n') == 0);

    // Control characters are escaped
    fork_playlog_line_begin(&l, "", 1, 1, "x");
    fork_playlog_line_str(&l, "t", "a\tb");
    CHECK(strstr(fork_playlog_line_end(&l), "\"a\\u0009b\"") != 0);

    // Bytes above ASCII (game encoding, not UTF-8) are escaped too
    fork_playlog_line_begin(&l, "", 1, 1, "x");
    fork_playlog_line_str(&l, "t", "caf\xe9\x7f");
    CHECK(strstr(fork_playlog_line_end(&l), "\"caf\\u00e9\\u007f\"") != 0);

    // Too much: fields are dropped whole and the line says so, still valid and closed
    char big[600];
    memset(big, 'a', sizeof(big) - 1);
    big[sizeof(big) - 1] = 0;
    fork_playlog_line_begin(&l, "", 1, 1, "big");
    fork_playlog_line_str(&l, "one", big);
    fork_playlog_line_str(&l, "two", big);
    fork_playlog_line_int(&l, "n", 7);
    text = fork_playlog_line_end(&l);
    CHECK(strstr(text, "\"one\":\"aaa") != 0);
    CHECK(strstr(text, "\"two\"") == 0);
    CHECK(strstr(text, ",\"n\":7,\"cut\":1}") != 0);
    CHECK(strlen(text) < FORK_PLAYLOG_LINE_LENGTH);
}

void test_tools(void)
{
    test_supply();
    test_line();
}
