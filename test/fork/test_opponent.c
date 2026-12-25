#include "test.h"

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
    fork_opponent_state_reset();
    fork_save_ext_unregister_all();
}
