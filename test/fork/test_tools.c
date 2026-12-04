#include "test.h"

#include "fork/debug.h"
#include "fork/playlog.h"

#include <string.h>

static void test_parse(void)
{
    fork_debug_command_t c;
    CHECK(fork_debug_parse("addmoney 500", &c) == FORK_DEBUG_NOT_FORK);
    CHECK(fork_debug_parse("", &c) == FORK_DEBUG_NOT_FORK);
    CHECK(fork_debug_parse("fork", &c) == FORK_DEBUG_INVALID);
    CHECK(fork_debug_parse("fork dance", &c) == FORK_DEBUG_INVALID);

    CHECK(fork_debug_parse("fork citizen 2 mood 10", &c) == FORK_DEBUG_CITIZEN_MOOD);
    CHECK(c.index == 1 && c.value == 10 && c.value2 == -1);
    CHECK(fork_debug_parse("fork  citizen 1 mood 5 3", &c) == FORK_DEBUG_CITIZEN_MOOD);
    CHECK(c.index == 0 && c.value == 5 && c.value2 == 3);
    CHECK(fork_debug_parse("fork citizen 0 mood 10", &c) == FORK_DEBUG_INVALID);   // counts from 1
    CHECK(fork_debug_parse("fork citizen 1 mood 101", &c) == FORK_DEBUG_INVALID);
    CHECK(fork_debug_parse("fork citizen 1 mood x", &c) == FORK_DEBUG_INVALID);
    CHECK(fork_debug_parse("fork citizen 1 mood", &c) == FORK_DEBUG_INVALID);

    CHECK(fork_debug_parse("fork citizen 3 do strike", &c) == FORK_DEBUG_CITIZEN_DO);
    CHECK(c.index == 2 && strcmp(c.word, "strike") == 0);
    CHECK(fork_debug_parse("fork citizens quiet on", &c) == FORK_DEBUG_CITIZENS_QUIET && c.value == 1);
    CHECK(fork_debug_parse("fork citizens quiet off", &c) == FORK_DEBUG_CITIZENS_QUIET && c.value == 0);
    CHECK(fork_debug_parse("fork citizens quiet maybe", &c) == FORK_DEBUG_INVALID);
    CHECK(fork_debug_parse("fork citizens list", &c) == FORK_DEBUG_CITIZENS_LIST);

    CHECK(fork_debug_parse("fork emperor trust 75", &c) == FORK_DEBUG_EMPEROR_TRUST && c.value == 75);
    CHECK(fork_debug_parse("fork emperor write demand_wine", &c) == FORK_DEBUG_EMPEROR_WRITE);
    CHECK(strcmp(c.word, "demand_wine") == 0);
    CHECK(fork_debug_parse("fork emperor fail", &c) == FORK_DEBUG_EMPEROR_FAIL);
    CHECK(fork_debug_parse("fork emperor fail now", &c) == FORK_DEBUG_INVALID);
    // A long word is cut, not overflowed
    CHECK(fork_debug_parse("fork citizen 1 do aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", &c) == FORK_DEBUG_CITIZEN_DO);
    CHECK(strlen(c.word) == 31);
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
    test_parse();
    test_line();
}
