#include "test.h"

#include "core/random.h"
#include "fork/features.h"
#include "fork/opponent_state.h"
#include "fork/save_ext.h"

#include <stdlib.h>
#include <string.h>

static void start(void)
{
    fork_opponent_state_reset();
    fork_opponent.phase = FORK_OPPONENT_HERE;
    fork_opponent.months_left = 2;
    fork_opponent.leaving = 1;
    fork_opponent.count = 2;
    fork_opponent.legions[0] = (fork_opponent_legion) { 11, 40, 1, 1, 80, 16, 9, 2 };
    fork_opponent.legions[1] = (fork_opponent_legion) { 14, 0, 2, 0, 35, 8, 0, 1 };
}

static void test_trade(void)
{
    fork_features.opponent = 1;
    fork_opponent_trade.clock = 30;
    CHECK(fork_opponent_trade_price_factor() == 1 && fork_opponent_trade_limit(5, 3, 25) == 25);
    fork_opponent_trade_begin(FORK_OPPONENT_TRADE_SQUEEZE, 5, 3);
    CHECK(fork_opponent_trade_limit(5, 3, 25) == 25); // not started
    CHECK(!fork_opponent_trade_month() && !fork_opponent_trade_month());
    CHECK(fork_opponent_trade_limit(5, 3, 25) == 12 && fork_opponent_trade_limit(5, 4, 25) == 25);
    CHECK(fork_opponent_trade_limit(6, 3, 25) == 25);
    CHECK(fork_opponent_trade_limit(5, 3, 40) == 20); // an event of the game has raised it
    fork_features.opponent = 0;
    CHECK(fork_opponent_trade_limit(5, 3, 25) == 25);
    fork_features.opponent = 1;
    fork_opponent_trade_state before = fork_opponent_trade;
    uint8_t *bytes = 0;
    size_t length = 0;
    CHECK(fork_save_ext_capture(&bytes, &length));
    memset(&fork_opponent_trade, 0, sizeof(fork_opponent_trade));
    CHECK(fork_save_ext_restore(bytes, length) == 1);
    CHECK(memcmp(&before, &fork_opponent_trade, sizeof(before)) == 0);
    free(bytes);
    for (int i = 0; i < 11; i++) {
        CHECK(!fork_opponent_trade_month());
    }
    CHECK(fork_opponent_trade_month());
    fork_opponent_trade.kind = FORK_OPPONENT_TRADE_NONE; // as opponent_trade.c does after its letter
    CHECK(fork_opponent_trade_limit(5, 3, 40) == 40);
    CHECK(fork_opponent_trade_price_factor() == 2);
    fork_opponent_trade_begin(FORK_OPPONENT_TRADE_BLOCKADE, 6, 0);
    fork_opponent_trade_month();
    fork_opponent_trade_month();
    CHECK(fork_opponent_trade_limit(6, 3, 25) == 0 && fork_opponent_trade_limit(5, 3, 25) == 25);
    for (int i = 0; i < 8; i++) {
        fork_opponent_trade_month();
    }
    fork_opponent_trade.kind = FORK_OPPONENT_TRADE_NONE;
    CHECK(fork_opponent_trade_price_factor() == 4); // 24 months after the first order, 10 after the second
    for (int i = 0; i < 12; i++) {
        CHECK(fork_opponent_trade_price_factor() == 4);
        fork_opponent_trade_month();
    }
    CHECK(fork_opponent_trade_price_factor() == 2); // the first is 36 months ago
    for (int i = 0; i < 14; i++) {
        fork_opponent_trade_month();
    }
    CHECK(fork_opponent_trade_price_factor() == 1);
    // a save from before the section
    FILE *fp = tmpfile();
    fork_save_ext_read(fp);
    fclose(fp);
    CHECK(!fork_opponent_trade.kind && !fork_opponent_trade.clock && fork_opponent_trade_price_factor() == 1);
    fork_features.opponent = 0;
}

static void test_spy(void)
{
    fork_opponent_spy_state before = { 1, 2, 3, -198, 11 }, none = { 0 };
    fork_opponent_spy = before;
    uint8_t *bytes = 0;
    size_t length = 0;
    CHECK(fork_save_ext_capture(&bytes, &length));
    fork_opponent_spy = none;
    CHECK(fork_save_ext_restore(bytes, length) == 1);
    CHECK(memcmp(&before, &fork_opponent_spy, sizeof(before)) == 0);
    free(bytes);
    FILE *fp = tmpfile(); // a save from before the section
    fork_save_ext_read(fp);
    fclose(fp);
    CHECK(memcmp(&none, &fork_opponent_spy, sizeof(none)) == 0);
    random_init();
    int caught = 0;
    for (int i = 0; i < 1000; i++) {
        random_generate_next();
        caught += fork_opponent_spy_caught(random_byte());
    }
    printf("spies caught in 1000: %d\n", caught);
    CHECK(caught > 200 && caught < 300);
}

void test_opponent(void)
{
    fork_save_ext_unregister_all();
    fork_opponent_state_register();
    CHECK(fork_opponent.phase == FORK_OPPONENT_NONE && !fork_opponent_state_month());

    // the section keeps everything
    start();
    fork_opponent_state before = fork_opponent;
    fork_opponent_city = (fork_opponent_city_state) { 7, 30, 1, "his-city-2.svx" };
    fork_opponent_city_state city_before = fork_opponent_city;
    uint8_t *bytes = 0;
    size_t length = 0;
    CHECK(fork_save_ext_capture(&bytes, &length));
    fork_opponent_state_reset();
    CHECK(fork_save_ext_restore(bytes, length) == 1);
    CHECK(memcmp(&before, &fork_opponent, sizeof(before)) == 0);
    CHECK(memcmp(&city_before, &fork_opponent_city, sizeof(city_before)) == 0);
    free(bytes);

    // a save from before the section: no attack, not the last game's
    FILE *fp = tmpfile();
    CHECK(fork_save_ext_read(fp) == 0);
    CHECK(fork_opponent.phase == FORK_OPPONENT_NONE && fork_opponent.count == 0);
    CHECK(!*fork_opponent_city.file && !fork_opponent_city.city_id);
    fclose(fp);

    // more legions than there is room for: nothing is read
    start();
    fork_opponent.count = FORK_OPPONENT_MAX_LEGIONS;
    CHECK(fork_save_ext_capture(&bytes, &length));
    for (size_t i = 0; i + 16 <= length; i++) {
        if (bytes[i] == 2 && bytes[i + 4] == 2 && bytes[i + 8] == 1 && bytes[i + 12] == FORK_OPPONENT_MAX_LEGIONS) {
            bytes[i + 12]++;
        }
    }
    fork_save_ext_restore(bytes, length);
    CHECK(fork_opponent.phase == FORK_OPPONENT_NONE && fork_opponent.count == 0);
    free(bytes);

    // a third of 24 are left: beaten, with one more not yet
    start();
    fork_opponent.legions[0].men = 8;
    CHECK(fork_opponent_state_beaten());
    fork_opponent.legions[0].men = 9;
    CHECK(!fork_opponent_state_beaten());

    // the months
    fork_opponent.phase = FORK_OPPONENT_OUT;
    CHECK(fork_opponent_state_month() == 0);
    CHECK(fork_opponent_state_month() == FORK_OPPONENT_OUT);
    fork_opponent.phase = FORK_OPPONENT_HOMEWARD;
    fork_opponent.months_left = 1;
    CHECK(fork_opponent_state_month() == FORK_OPPONENT_HOMEWARD && fork_opponent.phase == FORK_OPPONENT_RETURNED);
    CHECK(fork_opponent_state_month() == 0); // waits for his city
    test_trade();
    test_spy();
    fork_opponent_state_reset();
    fork_save_ext_unregister_all();
}
