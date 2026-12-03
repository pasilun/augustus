#include "test.h"

#include "core/buffer.h"
#include "fork/emperor_rules.h"
#include "fork/letter.h"
#include "fork/voice.h"

#include <stdlib.h>
#include <string.h>

static void test_voice_store(void)
{
    fork_voice_reset();
    CHECK(fork_voice_latest() == -1);

    int notice = fork_voice_add_notice(28, 3, 4, 7, 40);
    CHECK(notice >= 0);
    CHECK(fork_voice_find_notice(28, 3, 4, 7) == notice);
    CHECK(fork_voice_find_notice(28, 3, 4, 8) == -1);
    CHECK(fork_voice_find_notice(29, 3, 4, 7) == -1);
    CHECK(fork_voice_get(notice)->state == FORK_VOICE_PENDING);
    CHECK(!fork_voice_can_reply(notice, 40)); // nothing to answer until his words arrive

    fork_voice_set_text(notice, "Rome needs wine.\n\nCaesar");
    CHECK(fork_voice_get(notice)->state == FORK_VOICE_READY);
    CHECK(strcmp(fork_voice_get(notice)->text, "Rome needs wine. @P Caesar") == 0);
    CHECK(fork_voice_can_reply(notice, 40));
    CHECK(fork_voice_can_reply(notice, 40 + FORK_VOICE_REPLY_MONTHS));
    CHECK(!fork_voice_can_reply(notice, 41 + FORK_VOICE_REPLY_MONTHS)); // too old
    fork_voice_get(notice)->answered = 1;
    CHECK(!fork_voice_can_reply(notice, 40)); // once only

    // The same message again replaces its letter instead of adding one
    CHECK(fork_voice_add_notice(28, 3, 4, 7, 41) == notice);
    CHECK(fork_voice_get(notice)->state == FORK_VOICE_PENDING);
    CHECK(fork_voice_get(notice)->answered == 0);

    int custom = fork_voice_add_custom(12, 42, "Welcome, governor.");
    CHECK(fork_voice_find_custom(12) == custom);
    CHECK(fork_voice_find_custom(0) == -1);
    CHECK(fork_voice_get(custom)->state == FORK_VOICE_READY);
    CHECK(fork_voice_latest() == custom);

    char replies[2][FORK_VOICE_REPLY_LENGTH] = { "Yes, Caesar.", "No." };
    fork_voice_set_replies(custom, 2, replies);
    CHECK(fork_voice_get(custom)->num_replies == 2);
    CHECK(strcmp(fork_voice_get(custom)->replies[1], "No.") == 0);

    // An empty letter is a failure, so the game's own text stays
    int empty = fork_voice_add_notice(31, 3, 5, 7, 42);
    fork_voice_set_text(empty, "");
    CHECK(fork_voice_get(empty)->state == FORK_VOICE_FAILED);
}

static void test_voice_rich_text(void)
{
    char text[FORK_VOICE_TEXT_LENGTH];
    snprintf(text, sizeof(text), "Mail me @ Rome.@P\nNext line");
    fork_voice_to_rich_text(text, sizeof(text));
    CHECK(strchr(text, '@') && strstr(text, " @P Next line"));
    CHECK(strstr(text, "@ Rome") == 0); // stray codes removed
    CHECK(strstr(text, "@P\n") == 0);

    snprintf(text, sizeof(text), "\nLeading newline");
    fork_voice_to_rich_text(text, sizeof(text));
    CHECK(strcmp(text, "Leading newline") == 0);
}

static void test_voice_full_table(void)
{
    fork_voice_reset();
    for (int i = 0; i < FORK_VOICE_MAX_LETTERS + 5; i++) {
        fork_voice_add_custom(i + 1, i, "Letter");
    }
    // The oldest letters were reused
    CHECK(fork_voice_find_custom(1) == -1);
    CHECK(fork_voice_find_custom(5) == -1);
    CHECK(fork_voice_find_custom(6) >= 0);
    CHECK(fork_voice_find_custom(FORK_VOICE_MAX_LETTERS + 5) == fork_voice_latest());
}

static void test_voice_save_load(void)
{
    fork_voice_reset();
    int a = fork_voice_add_notice(32, 5, 2, 3, 70);
    fork_voice_set_text(a, "Received with thanks.");
    char replies[1][FORK_VOICE_REPLY_LENGTH] = { "My pleasure, Caesar." };
    fork_voice_set_replies(a, 1, replies);
    int b = fork_voice_add_notice(33, 5, 3, 4, 71); // still pending when saved
    int c = fork_voice_add_custom(9, 72, "Thank you for the gift.");
    fork_voice_get(c)->answered = 1;

    size_t size = fork_voice_size();
    uint8_t *mem = malloc(size);
    buffer buf;
    buffer_init(&buf, mem, size);
    fork_voice_save(&buf);
    CHECK(buf.index == size);

    fork_voice_reset();
    CHECK(fork_voice_latest() == -1);
    buffer_reset(&buf);
    fork_voice_load(&buf, 1);
    CHECK(fork_voice_find_notice(32, 5, 2, 3) == a);
    CHECK(strcmp(fork_voice_get(a)->text, "Received with thanks.") == 0);
    CHECK(fork_voice_get(a)->num_replies == 1);
    CHECK(fork_voice_get(b)->state == FORK_VOICE_FAILED); // its request died with the old session
    CHECK(fork_voice_find_custom(9) == c);
    CHECK(fork_voice_get(c)->answered == 1);
    CHECK(fork_voice_latest() == c);
    free(mem);
}

static void test_rules_trust(void)
{
    CHECK(fork_rules_apply_trust(50, FORK_TRUST_EARLY_DELIVERY) == 54);
    CHECK(fork_rules_apply_trust(50, FORK_TRUST_ON_TIME) == 51);
    CHECK(fork_rules_apply_trust(50, FORK_TRUST_LATE) == 47);
    CHECK(fork_rules_apply_trust(50, FORK_TRUST_IGNORED) == 44);
    CHECK(fork_rules_apply_trust(50, FORK_TRUST_GIFT) == 52);
    CHECK(fork_rules_apply_trust(50, FORK_TRUST_LAVISH_GIFT) == 54);
    CHECK(fork_rules_apply_trust(50, FORK_TRUST_MANIPULATION) == 47);
    CHECK(fork_rules_apply_trust(50, FORK_TRUST_WARNING) == 45);
    CHECK(fork_rules_apply_trust(98, FORK_TRUST_EARLY_DELIVERY) == 100);
    CHECK(fork_rules_apply_trust(3, FORK_TRUST_IGNORED) == 0);
    CHECK(fork_rules_trust_drift(40) == 41);
    CHECK(fork_rules_trust_drift(60) == 59);
    CHECK(fork_rules_trust_drift(50) == 50);

    CHECK(strcmp(fork_rules_stance(65), "trusting") == 0);
    CHECK(strcmp(fork_rules_stance(64), "watchful") == 0);
    CHECK(strcmp(fork_rules_stance(36), "watchful") == 0);
    CHECK(strcmp(fork_rules_stance(35), "suspicious") == 0);

    CHECK(fork_rules_scale_favour(2, 50) == 2);
    CHECK(fork_rules_scale_favour(2, 70) == 3);   // trusting: positive counts 1.5 times
    CHECK(fork_rules_scale_favour(-3, 70) == -1); // and negative half
    CHECK(fork_rules_scale_favour(2, 30) == 1);   // suspicious: the reverse
    CHECK(fork_rules_scale_favour(-3, 30) == -4);
    CHECK(fork_rules_scale_favour(9, 70) == FORK_LETTER_FAVOUR_CAP);
    CHECK(fork_rules_scale_favour(-9, 30) == -FORK_LETTER_FAVOUR_CAP);
}

static void test_rules_actions(void)
{
    fork_rules_context c;
    memset(&c, 0, sizeof(c));
    c.trust = 50;
    c.months_since_praise = 1000;
    c.months_since_forgive = 1000;
    c.extend_target = -1;
    c.forgive_target = -1;

    CHECK(fork_rules_action_legal(FORK_ACTION_NONE, &c));
    CHECK(!fork_rules_action_legal(FORK_ACTION_PRAISE, &c)); // trust 50 is too low
    c.trust = 55;
    CHECK(fork_rules_action_legal(FORK_ACTION_PRAISE, &c));
    c.months_since_praise = 11;
    CHECK(!fork_rules_action_legal(FORK_ACTION_PRAISE, &c)); // once a year

    CHECK(!fork_rules_action_legal(FORK_ACTION_WARN, &c));
    c.warn_cause = 1;
    CHECK(fork_rules_action_legal(FORK_ACTION_WARN, &c));

    CHECK(!fork_rules_action_legal(FORK_ACTION_EXTEND, &c)); // nothing to extend
    c.extend_target = 2;
    CHECK(!fork_rules_action_legal(FORK_ACTION_EXTEND, &c)); // trust 55, not asked
    c.governor_asked_more_time = 1;
    CHECK(fork_rules_action_legal(FORK_ACTION_EXTEND, &c));
    c.governor_asked_more_time = 0;
    c.trust = 60;
    CHECK(fork_rules_action_legal(FORK_ACTION_EXTEND, &c));

    c.forgive_target = 3;
    CHECK(!fork_rules_action_legal(FORK_ACTION_FORGIVE, &c)); // trust 60 < 70
    c.trust = 70;
    CHECK(fork_rules_action_legal(FORK_ACTION_FORGIVE, &c));
    c.months_since_forgive = 5;
    CHECK(!fork_rules_action_legal(FORK_ACTION_FORGIVE, &c));

    CHECK(!fork_rules_action_legal(FORK_ACTION_DEMAND, &c));
    c.open_play = 1;
    c.demand_review = 1;
    CHECK(!fork_rules_action_legal(FORK_ACTION_DEMAND, &c)); // no candidate
    c.has_demand_candidate = 1;
    CHECK(fork_rules_action_legal(FORK_ACTION_DEMAND, &c));
    c.open_play = 0;
    CHECK(!fork_rules_action_legal(FORK_ACTION_DEMAND, &c)); // scenarios keep their own requests

    CHECK(fork_rules_action_from_name("praise") == FORK_ACTION_PRAISE);
    CHECK(fork_rules_action_from_name("forgive") == FORK_ACTION_FORGIVE);
    CHECK(fork_rules_action_from_name("raise favour to 100") == FORK_ACTION_NONE);
    CHECK(fork_rules_action_from_name(0) == FORK_ACTION_NONE);
    CHECK(strcmp(fork_rules_action_name(FORK_ACTION_EXTEND), "extend") == 0);
}

static void test_rules_demands(void)
{
    CHECK(fork_rules_demand_share(10, 0, 50) == 5);   // grace period: symbolic
    CHECK(fork_rules_demand_share(24, 0, 50) == 15);
    CHECK(fork_rules_demand_share(24, 6, 50) == 17);  // 1 per 3 ranks
    CHECK(fork_rules_demand_share(24, 6, 30) == 19);  // +2 suspicious
    CHECK(fork_rules_demand_share(24, 10, 30) == 20); // capped

    CHECK(fork_rules_demand_goods(100, 10, 15) == 20); // (100 + 60) * 15% = 24, down to 20
    CHECK(fork_rules_demand_goods(100, -10, 15) == 15); // falling stock: no production counted
    CHECK(fork_rules_demand_goods(20, 0, 15) == 0);   // 3 is not worth asking
    CHECK(fork_rules_demand_goods(0, 0, 20) == 0);
    for (int stock = 0; stock < 1000; stock += 37) {
        for (int share = 5; share <= 20; share += 5) {
            int amount = fork_rules_demand_goods(stock, 5, share);
            CHECK(amount % 5 == 0);
            CHECK(amount * 100 <= (stock + 30) * 20); // never over 20% of stock plus six months
        }
    }

    CHECK(fork_rules_demand_denarii(10000, 15) == 1500);
    CHECK(fork_rules_demand_denarii(10000, 20) == 1500); // never over 15% of the treasury
    CHECK(fork_rules_demand_denarii(10000, 5) == 500);
    CHECK(fork_rules_demand_denarii(500, 15) == 0);      // under 100
    CHECK(fork_rules_demand_denarii(-2000, 15) == 0);    // in debt: nothing
}

static void test_letter_action(void)
{
    fork_letter letter;
    CHECK(fork_letter_parse("{\"letter\": \"Well done.\", \"action\": \"Praise\"}", &letter));
    CHECK(strcmp(letter.action, "praise") == 0);
    CHECK(fork_letter_parse("{\"letter\": \"Send it.\", \"action\": \"demand_furniture\"}", &letter));
    CHECK(strcmp(letter.action, "demand_furniture") == 0);
    CHECK(fork_letter_parse("{\"letter\": \"Hm.\"}", &letter));
    CHECK(letter.action[0] == 0);
}

void test_voice(void)
{
    test_voice_store();
    test_voice_rich_text();
    test_voice_full_table();
    test_voice_save_load();
    test_rules_trust();
    test_rules_actions();
    test_rules_demands();
    test_letter_action();
}
