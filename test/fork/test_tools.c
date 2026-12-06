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
    CHECK(fork_debug_parse("fork oldcity add 2", &c) == FORK_DEBUG_OLDCITY_ADD && c.value == 2 && c.value2 == 0);
    CHECK(fork_debug_parse("fork oldcity add 3 greedy", &c) == FORK_DEBUG_OLDCITY_ADD && c.value2 == 2);
    CHECK(fork_debug_parse("fork oldcity add 0", &c) == FORK_DEBUG_INVALID);
    CHECK(fork_debug_parse("fork oldcity add 1 lazy", &c) == FORK_DEBUG_INVALID);
    CHECK(fork_debug_parse("fork empire on", &c) == FORK_DEBUG_EMPIRE_SWITCH && c.value == 1);
    CHECK(fork_debug_parse("fork empire maybe", &c) == FORK_DEBUG_INVALID);
    CHECK(fork_debug_parse("fork dance", &c) == FORK_DEBUG_INVALID);

    CHECK(fork_debug_parse("fork citizen 2 mood 10", &c) == FORK_DEBUG_INVALID); // cut 5 December
    CHECK(fork_debug_parse("fork holding grant", &c) == FORK_DEBUG_INVALID);      // cut 5 December
    CHECK(fork_debug_parse("fork oldcity keep cautious", &c) == FORK_DEBUG_OLDCITY_KEEP && c.value == 1);
    CHECK(fork_debug_parse("fork oldcity keep", &c) == FORK_DEBUG_OLDCITY_KEEP && c.value == 0);
    CHECK(fork_debug_parse("fork oldcity keep lazy", &c) == FORK_DEBUG_INVALID);
    CHECK(fork_debug_parse("fork oldcity quarter", &c) == FORK_DEBUG_OLDCITY_QUARTER);

    CHECK(fork_debug_parse("fork emperor trust 75", &c) == FORK_DEBUG_EMPEROR_TRUST && c.value == 75);
    CHECK(fork_debug_parse("fork emperor write demand_wine", &c) == FORK_DEBUG_EMPEROR_WRITE);
    CHECK(strcmp(c.word, "demand_wine") == 0);
    CHECK(fork_debug_parse("fork emperor fail", &c) == FORK_DEBUG_EMPEROR_FAIL);
    CHECK(fork_debug_parse("fork emperor fail now", &c) == FORK_DEBUG_INVALID);
    // A long word is cut, not overflowed
    CHECK(fork_debug_parse("fork emperor write aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", &c) == FORK_DEBUG_EMPEROR_WRITE);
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
