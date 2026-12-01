#include "test.h"

#include "ai/log.h"
#include "ai/provider.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void make_governor_request(ai_request *req, const char *state)
{
    ai_request_init(req, AI_REQUEST_DECIDE, "governor");
    ai_request_set_state(req, state);
    ai_request_set_question(req, "What does Governor Brutus do this month?");
    ai_request_add_option(req, "Raise taxes");
    ai_request_add_option(req, "Export marble");
    ai_request_add_option(req, "Recruit guards");
}

static void test_hash_is_stable_and_sensitive(void)
{
    ai_request a, b;
    char ha[AI_HASH_LENGTH], hb[AI_HASH_LENGTH];
    make_governor_request(&a, "Tarentum: grain low");
    make_governor_request(&b, "Tarentum: grain low");
    ai_request_hash(&a, ha);
    ai_request_hash(&b, hb);
    CHECK(strcmp(ha, hb) == 0);
    CHECK(strlen(ha) == 16);
    ai_request_set_state(&b, "Tarentum: grain high");
    ai_request_hash(&b, hb);
    CHECK(strcmp(ha, hb) != 0);
    ai_request_free(&a);
    ai_request_free(&b);
}

static void test_mock_provider(void)
{
    ai_provider *first = ai_provider_mock_create(AI_MOCK_FIRST_OPTION);
    ai_provider *hashed = ai_provider_mock_create(AI_MOCK_HASHED_OPTION);
    ai_request req;
    ai_response resp, again;
    make_governor_request(&req, "Tarentum: grain low");

    CHECK(ai_provider_execute(first, &req, &resp));
    CHECK(resp.choice == 0);
    ai_response_free(&resp);

    CHECK(ai_provider_execute(hashed, &req, &resp));
    CHECK(ai_provider_execute(hashed, &req, &again));
    CHECK(resp.choice >= 0 && resp.choice < 3);
    CHECK(resp.choice == again.choice); // reproducible
    ai_response_free(&resp);
    ai_response_free(&again);

    ai_request letter;
    ai_request_init(&letter, AI_REQUEST_GENERATE, "emperor");
    ai_request_set_question(&letter, "Write to the governor about late grain");
    CHECK(ai_provider_execute(first, &letter, &resp));
    CHECK(resp.text && strstr(resp.text, "emperor"));
    ai_response_free(&resp);

    ai_request empty;
    ai_request_init(&empty, AI_REQUEST_DECIDE, "citizen");
    CHECK(!ai_provider_execute(first, &empty, &resp));
    CHECK(resp.error[0] != 0);

    ai_request_free(&req);
    ai_request_free(&letter);
    ai_request_free(&empty);
    ai_provider_destroy(first);
    ai_provider_destroy(hashed);
}

static void test_log_and_replay(void)
{
    const char *path = "fork_test_ai_log.jsonl";
    remove(path);

    // Record a short session with the mock provider
    ai_provider *mock = ai_provider_mock_create(AI_MOCK_HASHED_OPTION);
    ai_log *log = ai_log_open(path);
    CHECK(log != 0);
    ai_request requests[3];
    ai_response recorded[3];
    make_governor_request(&requests[0], "month 1: \"quotes\", newline\n and unicode Ave \xc3\x86");
    make_governor_request(&requests[1], "month 2");
    make_governor_request(&requests[2], "month 1: \"quotes\", newline\n and unicode Ave \xc3\x86"); // repeat
    for (int i = 0; i < 3; i++) {
        ai_provider_execute(mock, &requests[i], &recorded[i]);
        recorded[i].input_tokens = 100 + i;
        recorded[i].cost_usd = 0.001 * (i + 1);
        CHECK(ai_log_write(log, &requests[i], &recorded[i], mock->name));
    }
    ai_request letter;
    ai_response letter_resp;
    ai_request_init(&letter, AI_REQUEST_GENERATE, "emperor");
    ai_request_set_question(&letter, "Write about tribute");
    ai_response_init(&letter_resp);
    letter_resp.ok = 1;
    ai_response_set_text(&letter_resp, "Governor, your tribute is late.\nCaesar");
    CHECK(ai_log_write(log, &letter, &letter_resp, "test"));
    ai_log_close(log);

    // Replay it: same answers, in order, without the mock
    ai_provider *replay = ai_provider_replay_create(path);
    CHECK(replay != 0);
    if (replay) {
        CHECK(ai_provider_replay_remaining(replay) == 4);
        for (int i = 0; i < 3; i++) {
            ai_response resp;
            CHECK(ai_provider_execute(replay, &requests[i], &resp));
            CHECK(resp.choice == recorded[i].choice);
            CHECK(resp.input_tokens == 100 + i);
            ai_response_free(&resp);
        }
        ai_response resp;
        CHECK(ai_provider_execute(replay, &letter, &resp));
        CHECK(resp.text && strcmp(resp.text, "Governor, your tribute is late.\nCaesar") == 0);
        ai_response_free(&resp);

        // A request that was never recorded fails clearly instead of inventing an answer
        ai_request unknown;
        make_governor_request(&unknown, "month 99");
        CHECK(!ai_provider_execute(replay, &unknown, &resp));
        CHECK(strstr(resp.error, "no recorded response") != 0);
        ai_request_free(&unknown);
        CHECK(ai_provider_replay_remaining(replay) == 0);
        ai_provider_destroy(replay);
    }

    for (int i = 0; i < 3; i++) {
        ai_request_free(&requests[i]);
        ai_response_free(&recorded[i]);
    }
    ai_request_free(&letter);
    ai_response_free(&letter_resp);
    ai_provider_destroy(mock);
    remove(path);
}

void test_ai(void)
{
    test_hash_is_stable_and_sensitive();
    test_mock_provider();
    test_log_and_replay();
}
