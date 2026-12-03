#include "test.h"

#include "fork/walker_cache.h"

#include <stdio.h>
#include <string.h>

static void test_cache(void)
{
    fork_walker_cache_clear();
    fork_walker_key a = { 12, 85, 3 };
    fork_walker_key b = { 12, 85, 2 };
    CHECK(fork_walker_cache_get(&a, 10) == 0);
    fork_walker_cache_put(&a, "The baths are warm again.", 10);
    CHECK(fork_walker_cache_get(&a, 15) && strcmp(fork_walker_cache_get(&a, 15), "The baths are warm again.") == 0);
    CHECK(fork_walker_cache_get(&b, 15) == 0);  // another mood is another situation
    // Expires after a year, and a line from the future (a reloaded game) does not count
    CHECK(fork_walker_cache_get(&a, 10 + FORK_WALKER_LINE_MONTHS) == 0);
    CHECK(fork_walker_cache_count() == 0);
    fork_walker_cache_put(&a, "x", 20);
    CHECK(fork_walker_cache_get(&a, 19) == 0);

    // Full: the least recently used line goes
    fork_walker_cache_clear();
    for (int i = 0; i < FORK_WALKER_CACHE_SIZE; i++) {
        fork_walker_key k = { i, 1, 0 };
        fork_walker_cache_put(&k, "line", 0);
    }
    fork_walker_key first = { 0, 1, 0 }, second = { 1, 1, 0 };
    CHECK(fork_walker_cache_get(&first, 1) != 0);  // used again, so it stays
    fork_walker_key extra = { 999, 1, 0 };
    fork_walker_cache_put(&extra, "new", 1);
    CHECK(fork_walker_cache_count() == FORK_WALKER_CACHE_SIZE);
    CHECK(fork_walker_cache_get(&first, 1) != 0);
    CHECK(fork_walker_cache_get(&second, 1) == 0);
    CHECK(fork_walker_cache_get(&extra, 1) != 0);
    // Putting the same key again replaces it
    fork_walker_cache_put(&extra, "newer", 2);
    CHECK(strcmp(fork_walker_cache_get(&extra, 2), "newer") == 0);
    CHECK(fork_walker_cache_count() == FORK_WALKER_CACHE_SIZE);
    fork_walker_cache_clear();
}

static void test_clean(void)
{
    char line[512];
    snprintf(line, sizeof(line), "\"**The granary is half empty.** My children ask why.\nI tell them to pray. And wait.\"");
    CHECK(fork_walker_clean_line(line));
    CHECK(strcmp(line, "The granary is half empty. My children ask why.") == 0);

    snprintf(line, sizeof(line), "'I can't complain, the work is steady.'");
    CHECK(fork_walker_clean_line(line));
    CHECK(strcmp(line, "I can't complain, the work is steady.") == 0);

    snprintf(line, sizeof(line), "  ** @@ \"\"  ");
    CHECK(!fork_walker_clean_line(line) && line[0] == 0);

    char longer[600];
    memset(longer, 0, sizeof(longer));
    for (int i = 0; i < 70; i++) {
        strcat(longer, "word ");
    }
    CHECK(fork_walker_clean_line(longer));
    CHECK(strlen(longer) < FORK_WALKER_LINE_LENGTH);
    CHECK(longer[strlen(longer) - 1] != ' ');
}

static void test_hold(void)
{
    // Nothing on its way: the vanilla phrase shows
    CHECK(!fork_walker_hold_phrase(0, 1000, 1000));
    // On its way: empty until the wait runs out, then the vanilla phrase
    CHECK(fork_walker_hold_phrase(1, 1000, 1000));
    CHECK(fork_walker_hold_phrase(1, 1000, 1000 + FORK_WALKER_WAIT_MS - 1));
    CHECK(!fork_walker_hold_phrase(1, 1000, 1000 + FORK_WALKER_WAIT_MS));
    CHECK(!fork_walker_hold_phrase(1, 1000, 1000000));
    // A clock that went backwards never holds the phrase forever
    CHECK(!fork_walker_hold_phrase(1, 5000, 1000));
}

void test_walker(void)
{
    test_cache();
    test_clean();
    test_hold();
}
