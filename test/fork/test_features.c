#include "test.h"

#include "fork/features.h"

#include <stdio.h>
#include <string.h>

static int load(const char *text)
{
    FILE *fp = fopen("features-test.json", "wb");
    fputs(text, fp);
    fclose(fp);
    int result = fork_features_load("features-test.json");
    remove("features-test.json");
    return result;
}

static int all_off(void)
{
    return !fork_features.opponent && !*fork_features.opponent_save && !fork_features.opponent_attack_after_months &&
        !fork_features.opponent_trade_after_months && !fork_features.opponent_reacts && !fork_features.opponent_helps && !fork_features.opponent_leads;
}

void test_features(void)
{
    CHECK(load("{\"opponent\": true, \"opponent_save\": \"/a/his city.svx\", \"opponent_attack_after_months\": 6, \"opponent_trade_after_months\": 4}") == 1);
    CHECK(fork_features.opponent && fork_features.opponent_attack_after_months == 6 &&
        fork_features.opponent_trade_after_months == 4);
    CHECK(strcmp(fork_features.opponent_save, "/a/his city.svx") == 0);
    // nothing is left of the last file
    CHECK(fork_features_load("no-such-file.json") == 0 && all_off());
    CHECK(fork_features_load(0) == 0 && all_off());
    CHECK(load("{}") == 1 && all_off());
    CHECK(!fork_features.opponent_decides);
    CHECK(load("{\"opponent\": true, \"opponent_decides\": true, \"opponent_attack_after_months\": 6, "
        "\"opponent_trade_after_months\": 4}") == 1 && fork_features.opponent_decides);
    CHECK(!fork_features.opponent_attack_after_months && !fork_features.opponent_trade_after_months);
    CHECK(load("{\"opponent\": true}") == 1 && fork_features.opponent_reacts && !fork_features.opponent_helps);
    CHECK(load("{\"opponent\": true, \"opponent_helps\": true}") == 1 && fork_features.opponent_helps && !fork_features.opponent_leads);
    CHECK(load("{\"opponent\": true, \"opponent_leads\": true}") == 1 && fork_features.opponent_leads);
    CHECK(load("{\"opponent\": true, \"opponent_reacts\": false}") == 1 && !fork_features.opponent_reacts);
    CHECK(load("{\"opponent_reacts\": true}") == 1 && all_off());
    CHECK(load("{\"opponent\": tru") == -1 && all_off());
    CHECK(load("[1]") == -1 && all_off());
    CHECK(load("{\"opponent\": \"yes\", \"opponent_save\": 3, \"opponent_attack_after_months\": -2}") == 1 && all_off());
}
