#include "test.h"

#include "fork/expedition_state.h"
#include "fork/save_ext.h"

#include <stdlib.h>
#include <string.h>

static void start(void)
{
    fork_expedition_state_reset();
    fork_expedition.phase = FORK_EXPEDITION_OUT;
    fork_expedition.months_left = 2;
    fork_expedition.count = 2;
    fork_expedition.legions[0] = (fork_expedition_legion) { 11, 16, 16 };
    fork_expedition.legions[1] = (fork_expedition_legion) { 14, 9, 7 };
    strcpy(fork_expedition.his_save, "his.svx");
}

void test_expedition(void)
{
    fork_save_ext_unregister_all();
    fork_expedition_state_register();
    CHECK(fork_expedition.phase == FORK_EXPEDITION_NONE && !fork_expedition_state_month());

    // the section keeps everything
    start();
    fork_expedition_state before = fork_expedition;
    uint8_t *bytes = 0;
    size_t length = 0;
    CHECK(fork_save_ext_capture(&bytes, &length));
    fork_expedition_state_reset();
    CHECK(!fork_expedition_state_has(11));
    CHECK(fork_save_ext_restore(bytes, length) == 1);
    CHECK(memcmp(&before, &fork_expedition, sizeof(before)) == 0);
    CHECK(fork_expedition_state_has(11) && fork_expedition_state_has(14) && !fork_expedition_state_has(12));
    free(bytes);

    // a save from before the section: no expedition, not the last game's
    FILE *fp = tmpfile();
    CHECK(fork_save_ext_read(fp) == 0);
    CHECK(fork_expedition.phase == FORK_EXPEDITION_NONE && fork_expedition.count == 0);
    fclose(fp);

    // more legions than there is room for: nothing is read
    start();
    fork_expedition.count = FORK_EXPEDITION_MAX_LEGIONS;
    CHECK(fork_save_ext_capture(&bytes, &length));
    for (size_t i = 0; i + 12 <= length; i++) {
        if (bytes[i] == 1 && bytes[i + 4] == 2 && bytes[i + 8] == FORK_EXPEDITION_MAX_LEGIONS) {
            bytes[i + 8]++;
        }
    }
    fork_save_ext_restore(bytes, length);
    CHECK(fork_expedition.phase == FORK_EXPEDITION_NONE && fork_expedition.count == 0);
    free(bytes);

    // the march
    start();
    CHECK(fork_expedition_state_month() == 0);
    CHECK(fork_expedition_state_month() == FORK_EXPEDITION_OUT);
    CHECK(fork_expedition.phase == FORK_EXPEDITION_ARRIVED);
    CHECK(fork_expedition_state_month() == 0); // waits for the battle
    fork_expedition.phase = FORK_EXPEDITION_HOMEWARD;
    fork_expedition.months_left = 1;
    CHECK(fork_expedition_state_month() == FORK_EXPEDITION_HOMEWARD);
    fork_expedition_state_reset();
    fork_save_ext_unregister_all();
}
