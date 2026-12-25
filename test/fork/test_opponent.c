#include "test.h"

#include "core/random.h"
#include "fork/features.h"
#include "fork/opponent_kept.h"
#include "fork/opponent_ledger.h"
#include "fork/opponent_lock.h"
#include "fork/conquest_state.h"
#include "fork/opponent_state.h"
#include "fork/raid_state.h"
#include "fork/save_ext.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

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
    // the player's own: counted only while his city carries the mark, and the mark works with the setting off
    fork_trade_begin(&fork_player_trade.move, FORK_OPPONENT_TRADE_BLOCKADE, 4, 0);
    CHECK(!fork_player_trade_holds() && !fork_player_trade_month() && !fork_player_trade_month() && fork_player_trade_holds());
    CHECK(fork_opponent_trade_limit(4, 3, 25) == 25); // his route 4, not the player's
    CHECK(!fork_player_trade_month() && fork_player_trade.move.months_left == 6 && fork_player_trade.move.clock == 3);
    fork_player_trade.applied = 1;
    snprintf(fork_player_trade.city, sizeof(fork_player_trade.city), "Tarsus");
    fork_trade_marked = (fork_trade_mark) { FORK_OPPONENT_TRADE_SQUEEZE, 4, 3 };
    fork_player_trade_state move = fork_player_trade;
    CHECK(fork_save_ext_capture(&bytes, &length));
    fork_player_trade.move.kind = 0;
    fork_trade_marked.kind = 0;
    CHECK(fork_save_ext_restore(bytes, length) == 1);
    free(bytes);
    CHECK(memcmp(&move, &fork_player_trade, sizeof(move)) == 0);
    fork_features.opponent = 0;
    CHECK(fork_opponent_trade_limit(4, 3, 25) == 12 && fork_opponent_trade_limit(4, 5, 25) == 25);
    for (int i = 0; i < 5; i++) {
        CHECK(!fork_player_trade_month());
    }
    CHECK(fork_player_trade_month() && !fork_opponent_trade.kind);
    CHECK(fork_trade_price_factor(&fork_player_trade.move) == 2 && fork_opponent_trade_price_factor() == 1);
    fp = tmpfile();
    fork_save_ext_read(fp);
    fclose(fp);
    CHECK(!fork_player_trade.move.kind && !fork_trade_marked.kind);
}

static void test_raid(void)
{
    fork_raid_state_register();
    // the count: eight days with eight men, not one after the other, but nobody there starts it anew
    CHECK(fork_raid_state_day(5, 7) == 0 && !fork_raid.hold_count);
    CHECK(fork_raid_state_day(5, 8) == 1 && fork_raid_state_day(5, 8) == 0 && fork_raid_state_day(5, 3) == 0);
    CHECK(fork_raid_state_days(5) == 2 && fork_raid_state_day(9, 20) == 1);
    CHECK(fork_raid_state_day(5, 0) == 0 && !fork_raid_state_days(5) && fork_raid_state_days(9) == 1);
    for (int day = 2; day < FORK_RAID_DAYS; day++) {
        CHECK(fork_raid_state_day(9, 8) == 0 && fork_raid_state_days(9) == day);
    }

    // loads
    CHECK(fork_raid_state_loads(17, 40, 0) == 8 && fork_raid_state_loads(40, 40, 15) == 5 && fork_raid_state_loads(9, 9, 9) == 0);
    int there[RESOURCE_MAX] = { 0 }, prices[RESOURCE_MAX] = { 0 }, picked[RESOURCE_MAX];
    there[RESOURCE_WHEAT] = 20;
    there[RESOURCE_WINE] = 5;
    there[RESOURCE_OIL] = 4;
    prices[RESOURCE_WHEAT] = 22;
    prices[RESOURCE_WINE] = 160;
    prices[RESOURCE_OIL] = 140;
    CHECK(fork_raid_state_pick(there, prices, 8, picked) == 8 && picked[RESOURCE_WINE] == 5 && picked[RESOURCE_OIL] == 3 && !picked[RESOURCE_WHEAT]);
    CHECK(fork_raid_state_pick(there, prices, 100, picked) == 29 && fork_raid_state_sum(picked) == 29);
    CHECK(fork_raid_state_pick(there, prices, 0, picked) == 0);
    fork_raid_state_keep(there, prices, 13);
    CHECK(there[RESOURCE_WINE] == 5 && there[RESOURCE_OIL] == 1 && !there[RESOURCE_WHEAT]);
    fork_raid_state_keep(there, prices, 0);
    CHECK(!fork_raid_state_sum(there));

    // the section keeps everything
    fork_raid_state_send(FORK_RAID_OPPONENT, 1);
    fork_raid.armies[FORK_RAID_OPPONENT].goods[RESOURCE_WINE] = 7;
    fork_raid.armies[FORK_RAID_PLAYER].taken = 30;
    fork_raid.store = 9;
    fork_raid.told = 9;
    fork_raid_state before = fork_raid;
    uint8_t *bytes;
    size_t length;
    CHECK(fork_save_ext_capture(&bytes, &length));
    fork_save_ext_reset_all();
    CHECK(!fork_raid.store && !fork_raid.armies[FORK_RAID_OPPONENT].raiding);
    fork_save_ext_restore(bytes, length);
    free(bytes);
    CHECK(fork_raid.hold_count == 1 && memcmp(before.armies, fork_raid.armies, sizeof(before.armies)) == 0 && fork_raid.store == 9 && fork_raid.told == 9);
    CHECK(fork_raid_state_day(9, 8) == 2 && !fork_raid.hold_count);

    // a save from before the section: armies on the way are sent to attack and carry nothing
    fork_raid_state_send(FORK_RAID_PLAYER, 1);
    FILE *fp = tmpfile();
    fork_save_ext_read(fp);
    fclose(fp);
    CHECK(!fork_raid.armies[FORK_RAID_PLAYER].raiding && !fork_raid_state_sum(fork_raid.armies[FORK_RAID_OPPONENT].goods));
}

static void test_conquest(void)
{
    fork_conquest_state_register();
    CHECK(!fork_conquest.taken && !fork_conquest.days);
    CHECK(fork_conquest_state_day(0, 0) == 0 && fork_conquest_state_day(7, 0) == 0 && fork_conquest_state_day(8, 2) == 0 && !fork_conquest.days);
    CHECK(fork_conquest_state_day(9, 2) == 1);
    for (int day = 2; day < FORK_CONQUEST_DAYS; day++) {
        CHECK(fork_conquest_state_day(8, 1) == 0 && fork_conquest.days == day);
        CHECK(fork_conquest_state_day(12, 11) == 0 && fork_conquest_state_day(3, 0) == 0 && fork_conquest.days == day);
    }
    fork_conquest.x = 10; // a senate of five tiles
    fork_conquest.y = 20;
    fork_conquest.size = 5;
    CHECK(!fork_conquest_state_distance(14, 24) && fork_conquest_state_distance(17, 20) == 3 && fork_conquest_state_distance(12, 16) == 4);
    uint8_t *bytes;
    size_t length;
    CHECK(fork_save_ext_capture(&bytes, &length));
    fork_save_ext_reset_all();
    CHECK(!fork_conquest.days && fork_conquest.last_day == -1); // as with a save from before the section
    fork_save_ext_restore(bytes, length);
    free(bytes);
    CHECK(fork_conquest.days == FORK_CONQUEST_DAYS - 1 && fork_conquest.size == 5);
    CHECK(fork_conquest_state_day(40, 9) == 2);
    CHECK(fork_conquest_state_day(12, 12) == 0 && !fork_conquest.days); // somebody came home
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

static void put_file(const char *path, const char *text)
{
    FILE *fp = fopen(path, "w");
    if (fp) {
        fputs(text, fp);
        fclose(fp);
    }
}

static void test_lock(void)
{
    char folder[] = "/tmp/fork-lock-XXXXXX", inside[60], save[80], lock[90], text[200] = "";
    CHECK(mkdtemp(folder) != 0);
    snprintf(inside, sizeof(inside), "%s/", folder);
    snprintf(save, sizeof(save), "%shis-city.svx", inside);
    snprintf(lock, sizeof(lock), "%s.lock", save);
    CHECK(fork_opponent_lock_take(save, 0) && fork_opponent_lock_take(save, 0)); // free, then ours already
    FILE *fp = fopen(lock, "r");
    CHECK(fp && fgets(text, sizeof(text), fp) && strstr(text, "\"pid\": ") && strstr(text, "\"name\": \""));
    if (fp) {
        fclose(fp);
    }
    fork_opponent_lock_release();
    fp = fopen(lock, "r");
    CHECK(fp && fgetc(fp) == EOF);
    if (fp) {
        fclose(fp);
    }
    pid_t child = fork();
    if (!child) {
        for (;;) {
            pause();
        }
    }
    FILE *self = fopen("/proc/self/comm", "r"); // the child has this program's name
    char name[40] = "fork_tests";
    if (self) {
        CHECK(fgets(name, sizeof(name), self) != 0);
        name[strcspn(name, "\n")] = 0;
        fclose(self);
    }
    snprintf(text, sizeof(text), "{\"pid\": %d, \"name\": \"%s\"}\n", (int) child, name);
    put_file(lock, text);
    CHECK(!fork_opponent_lock_take(save, 60)); // a living owner
    snprintf(text, sizeof(text), "{\"pid\": %d, \"name\": \"python\"}\n", (int) child);
    put_file(lock, text);
    CHECK(fork_opponent_lock_take(save, 0)); // its number now belongs to another program
    snprintf(text, sizeof(text), "{\"pid\": %d, \"name\": \"%s\"}\n", (int) child, name);
    put_file(lock, text);
    kill(child, SIGKILL);
    waitpid(child, 0, 0);
    CHECK(fork_opponent_lock_take(save, 0)); // a dead owner
    fork_opponent_lock_release();
    put_file(lock, "nonsense");
    CHECK(fork_opponent_lock_take(save, 0));
    fork_opponent_lock_release();
    CHECK(fork_opponent_clock_write(inside, "his-city.svx", 7, "a-1", 3));
    char clock[90];
    snprintf(clock, sizeof(clock), "%sclock", inside);
    fp = fopen(clock, "r");
    CHECK(fp && fgets(text, sizeof(text), fp) && strstr(text, "{\"month\": 7, \"save\": \"his-city.svx\", \"pid\": ") == text);
    if (fp) {
        fclose(fp);
    }
    remove(clock);
    remove(lock);
    rmdir(folder);
}

static int file_has(const char *folder, const char *name, const char *wanted)
{
    char path[200], text[100] = "";
    snprintf(path, sizeof(path), "%s/%s", folder, name);
    FILE *fp = fopen(path, "r");
    if (!fp) {
        return !wanted;
    }
    if (!fgets(text, sizeof(text), fp)) {
        *text = 0;
    }
    fclose(fp);
    return wanted && !strcmp(text, wanted);
}

static void put_in(const char *folder, const char *name, const char *text)
{
    char path[200];
    snprintf(path, sizeof(path), "%s/%s", folder, name);
    put_file(path, text);
}

static void test_ledger(void)
{
    char folder[] = "/tmp/fork-ledger-XXXXXX", path[200];
    int paid = 0;
    CHECK(mkdtemp(folder) != 0);
    snprintf(path, sizeof(path), "%s/a.svx", folder);
    CHECK(fork_opponent_ledger_checksum(path) == 0 && fork_opponent_ledger_treasury(path) == 0);
    CHECK(!fork_opponent_ledger_last(path, "spy", &paid) && paid == 0);
    put_in(folder, "a.svx", "123456789");
    CHECK(fork_opponent_ledger_checksum(path) == 0xcbf43926u); // the known one of CRC-32, as Python's
    put_in(folder, "a.svx.legions", "{\"treasury\":-250,\"legions\":[]}");
    CHECK(fork_opponent_ledger_treasury(path) == -250);
    fork_opponent_ledger_cause("spy");
    fork_opponent_ledger_add(path, 3, 1000, 700, 5);
    fork_opponent_ledger_cause("copy 1 kept");
    fork_opponent_ledger_add(path, 3, 700, 700, 5);
    CHECK(fork_opponent_ledger_last(path, "spy", &paid) && paid == 300);
    CHECK(!fork_opponent_ledger_last(path, "squeeze", &paid));
}

static void test_kept(void)
{
    char folder[] = "/tmp/fork-kept-XXXXXX", inside[60], path[200];
    CHECK(mkdtemp(folder) != 0);
    snprintf(inside, sizeof(inside), "%s/", folder);
    CHECK(!fork_opponent_kept_restore(inside, "a.svx", 1)); // nothing kept: his city stays
    put_in(folder, "a.svx", "month 1");
    fork_opponent_turn_new(0);
    CHECK(fork_opponent_kept_keep(inside, "a.svx") == 1); // the program has never run
    CHECK(file_has(folder, "kept/a.svx/1.memory", 0));
    snprintf(path, sizeof(path), "%s/own", folder);
    mkdir(path, 0755);
    snprintf(path, sizeof(path), "%s/own/a.svx", folder);
    mkdir(path, 0755);
    snprintf(path, sizeof(path), "%s/own\n", folder);
    put_in(folder, "state", path);
    put_in(folder, "own/a.svx/memory.pickle", "memory 2");
    put_in(folder, "own/a.svx/mind.json", "mind 2");
    put_in(folder, "a.svx", "month 2");
    put_in(folder, "a.svx.legions", "legions 2");
    CHECK(fork_opponent_kept_keep(inside, "a.svx") == 2);
    put_in(folder, "a.svx", "month 3");
    put_in(folder, "own/a.svx/memory.pickle", "memory 3");
    CHECK(fork_opponent_kept_restore(inside, "a.svx", 2) == 2);
    CHECK(file_has(folder, "a.svx", "month 2") && file_has(folder, "a.svx.legions", "legions 2"));
    fork_opponent_turn_new(2);
    CHECK(fork_opponent_turn_back() == 2);
    CHECK(fork_opponent_kept_keep(inside, "a.svx") == 3); // saved before the program has gone back: not its newer memory
    CHECK(file_has(folder, "kept/a.svx/3.memory", "memory 2") && file_has(folder, "kept/a.svx/3.mind", "mind 2"));
    put_in(folder, "own/a.svx/turn", fork_opponent_turn());
    CHECK(fork_opponent_kept_keep(inside, "a.svx") == 4);
    CHECK(file_has(folder, "kept/a.svx/4.memory", "memory 3"));
    for (int i = 5; i <= FORK_OPPONENT_KEPT + 2; i++) {
        CHECK(fork_opponent_kept_keep(inside, "a.svx") == i);
    }
    CHECK(file_has(folder, "kept/a.svx/2.svx", 0) && file_has(folder, "kept/a.svx/2.memory", 0));
    CHECK(fork_opponent_kept_restore(inside, "a.svx", 1) == 3); // gone: the oldest there is
    snprintf(path, sizeof(path), "rm -r %s", folder);
    CHECK(system(path) == 0);
}

static void test_events(void)
{
    fork_features.opponent = 1;
    fork_opponent_city.file[0] = 0;
    fork_opponent_event_add(FORK_OPPONENT_EVENT_ARMY_SEEN, 1, 0, 0, 0);
    CHECK(!fork_opponent_mind.n.event_count); // no opponent
    strcpy(fork_opponent_city.file, "his-city.svx");
    for (int i = 1; i <= 25; i++) {
        fork_opponent_event_add(FORK_OPPONENT_EVENT_ARMY_SEEN, i * 10, 0, 0, 0);
    }
    CHECK(fork_opponent_mind.n.event_count == FORK_OPPONENT_EVENTS && fork_opponent_mind.n.last_event == 25);
    CHECK(fork_opponent_mind.n.events[0].number == 6 && fork_opponent_mind.n.events[19].values[0] == 250);
    fork_opponent_mind.n.order = 4; // an order that waits is in the saved game
    fork_opponent_mind.n.waiting = 1;
    fork_opponent_mind.n.legions[15] = 9;
    strcpy(fork_opponent_mind.report, "nobody at home");
    static fork_opponent_mind_state before;
    before = fork_opponent_mind;
    uint8_t *bytes = 0;
    size_t length = 0;
    CHECK(fork_save_ext_capture(&bytes, &length));
    memset(&fork_opponent_mind, 0, sizeof(fork_opponent_mind));
    CHECK(fork_save_ext_restore(bytes, length) == 1);
    CHECK(memcmp(&before, &fork_opponent_mind, sizeof(before)) == 0);
    free(bytes);
    memset(&fork_opponent_mind, 0, sizeof(fork_opponent_mind));
    fork_opponent_city_state_reset();
    fork_features.opponent = 0;
}

void test_opponent(void)
{
    test_ledger();
    test_kept();
    test_lock();
    fork_save_ext_unregister_all();
    fork_opponent_state_register();
    CHECK(fork_opponent.phase == FORK_OPPONENT_NONE && !fork_opponent_state_month());
    test_events();

    // the section keeps everything
    start();
    fork_opponent_state before = fork_opponent;
    fork_opponent_city = (fork_opponent_city_state) { 7, 30, 1, 4, "his-city-2.svx", 12 };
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
    test_conquest();
    test_raid();
    fork_opponent_state_reset();
    fork_save_ext_unregister_all();
}
