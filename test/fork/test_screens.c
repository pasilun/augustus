#include "test.h"

#include "ai/provider.h"
#include "ai/llm.h"
#include "ai/request.h"
#include "fork/duty.h"
#include "fork/screens_parse.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void test_parse_look(void)
{
    screen_look l;
    char error[160];
    CHECK(screens_parse_look("ratings", &l, error, sizeof(error)) && l.kind == SCREEN_ADVISOR &&
        strcmp(l.name, "ratings") == 0 && !l.has_tile);
    CHECK(screens_parse_look("advisor finance", &l, error, sizeof(error)) && l.kind == SCREEN_ADVISOR &&
        strcmp(l.name, "finance") == 0);
    CHECK(screens_parse_look("Labor", &l, error, sizeof(error)) && strcmp(l.name, "labour") == 0);
    CHECK(screens_parse_look("advisors finance", &l, error, sizeof(error)) && l.kind == SCREEN_ADVISOR &&
        strcmp(l.name, "finance") == 0); // as Haiku wrote it
    CHECK(screens_parse_look("advisor", &l, error, sizeof(error)) && strcmp(l.name, "chief") == 0);
    // Religion, health, education, entertainment are both advisors and overlays
    CHECK(screens_parse_look("religion", &l, error, sizeof(error)) && l.kind == SCREEN_ADVISOR);
    CHECK(screens_parse_look("housing", &l, error, sizeof(error)) && l.kind == SCREEN_ADVISOR &&
        strcmp(l.name, "housing") == 0);
    CHECK(screens_parse_look("risks", &l, error, sizeof(error)) && strcmp(l.name, "risk") == 0);
    CHECK(screens_parse_look("sites clay_pit 60 40", &l, error, sizeof(error)) && l.kind == SCREEN_SITES &&
        strcmp(l.what, "clay_pit") == 0 && l.has_tile && l.x0 == 60);
    CHECK(screens_parse_look("why market 110 67", &l, error, sizeof(error)) && l.kind == SCREEN_SITES &&
        strcmp(l.name, "why") == 0 && strcmp(l.what, "market") == 0 && l.x0 == 110 && l.y0 == 67);
    CHECK(!screens_parse_look("why market", &l, error, sizeof(error)));
    CHECK(screens_parse_look("idle", &l, error, sizeof(error)) && strcmp(l.name, "idle") == 0);
    CHECK(!screens_parse_look("sites", &l, error, sizeof(error)) && strstr(error, "name the building"));
    CHECK(screens_parse_look("overlay religion", &l, error, sizeof(error)) && l.kind == SCREEN_OVERLAY);
    CHECK(screens_parse_look("health 10 10 20 20", &l, error, sizeof(error)) && l.kind == SCREEN_OVERLAY &&
        l.has_rect);
    CHECK(screens_parse_look("overlay water 40 30 70 55", &l, error, sizeof(error)) && l.kind == SCREEN_OVERLAY &&
        strcmp(l.name, "water") == 0 && l.has_rect && l.x0 == 40 && l.y0 == 30 && l.x1 == 70 && l.y1 == 55);
    CHECK(screens_parse_look("overlay: fire-risk (40,30)-(60,50)", &l, error, sizeof(error)) &&
        strcmp(l.name, "fire") == 0 && l.has_rect && l.x1 == 60);
    CHECK(screens_parse_look("desirability", &l, error, sizeof(error)) && l.kind == SCREEN_OVERLAY && !l.has_rect);
    CHECK(screens_parse_look("ceres 1 2 3 4", &l, error, sizeof(error)) && strcmp(l.name, "temple_ceres") == 0);
    CHECK(screens_parse_look("map 0 0 39 39", &l, error, sizeof(error)) && l.kind == SCREEN_MAP && l.has_rect);
    CHECK(screens_parse_look("building 45, 52", &l, error, sizeof(error)) && l.kind == SCREEN_BUILDING &&
        l.has_tile && !l.has_rect && l.x0 == 45 && l.y0 == 52);
    CHECK(!screens_parse_look("building", &l, error, sizeof(error)) && strstr(error, "needs the tile"));
    CHECK(screens_parse_look("stores", &l, error, sizeof(error)) && l.kind == SCREEN_STORES && !l.has_tile);
    CHECK(screens_parse_look("warehouse 60 40", &l, error, sizeof(error)) && l.kind == SCREEN_STORES && l.has_tile);
    CHECK(screens_parse_look("routes", &l, error, sizeof(error)) && l.kind == SCREEN_ROUTES);
    CHECK(screens_parse_look("empire", &l, error, sizeof(error)) && l.kind == SCREEN_ROUTES);
    CHECK(!screens_parse_look("weather", &l, error, sizeof(error)) && strstr(error, "no such screen"));
    CHECK(!screens_parse_look("overlay wind", &l, error, sizeof(error)) && strstr(error, "no such overlay"));
    CHECK(!screens_parse_look("", &l, error, sizeof(error)));
    CHECK(!screens_parse_look(0, &l, error, sizeof(error)));
}

static void test_clamp(void)
{
    screen_look l;
    memset(&l, 0, sizeof(l));
    l.x0 = 90; l.y0 = 80; l.x1 = 10; l.y1 = -5; // reversed and off the map
    screens_clamp_rect(&l, 100, 100);
    CHECK(l.x0 <= l.x1 && l.y0 <= l.y1);
    CHECK(l.x1 - l.x0 + 1 <= SCREENS_RECT_MAX && l.y1 - l.y0 + 1 <= SCREENS_RECT_MAX);
    CHECK(l.x0 >= 0 && l.y0 >= 0 && l.x1 < 100 && l.y1 < 100);
    l.x0 = 95; l.y0 = 95; l.x1 = 200; l.y1 = 200;
    screens_clamp_rect(&l, 100, 100);
    CHECK(l.x1 == 99 && l.y1 == 99 && l.x0 == 95);
    l.x0 = 150; l.y0 = 150; l.x1 = 160; l.y1 = 160; // wholly off the map
    screens_clamp_rect(&l, 100, 100);
    CHECK(l.x0 <= l.x1 && l.x1 == 99 && l.y1 == 99);
}

static void test_parse_answer(void)
{
    screen_look looks[SCREENS_MAX_PER_LOOK];
    int n, dropped;
    char notes[512];
    notes[0] = 0;
    CHECK(screens_parse_answer("Let me look first. {\"look\":[\"ratings\",\"overlay water 1 2 3 4\"]}", looks,
        SCREENS_MAX_PER_LOOK, &n, &dropped, notes, sizeof(notes)) == SCREENS_ANSWER_LOOK && n == 2 && !dropped);
    CHECK(screens_parse_answer("{\"orders\":[],\"why\":\"all is well\"}", looks, SCREENS_MAX_PER_LOOK, &n, &dropped,
        notes, sizeof(notes)) == SCREENS_ANSWER_ORDERS && n == 0);
    // Orders win over a look in the same answer
    CHECK(screens_parse_answer("{\"look\":[\"ratings\"],\"orders\":[{\"do\":\"repair\"}]}", looks,
        SCREENS_MAX_PER_LOOK, &n, &dropped, notes, sizeof(notes)) == SCREENS_ANSWER_ORDERS);
    // One look as a string, and looks written as objects
    CHECK(screens_parse_answer("{\"look\":\"finance\"}", looks, SCREENS_MAX_PER_LOOK, &n, &dropped, notes,
        sizeof(notes)) == SCREENS_ANSWER_LOOK && n == 1 && strcmp(looks[0].name, "finance") == 0);
    CHECK(screens_parse_answer("{\"look\":[{\"overlay\":\"fire\",\"x1\":5,\"y1\":6,\"x2\":20,\"y2\":21},"
        "{\"screen\":\"building\",\"x\":7,\"y\":8}]}", looks, SCREENS_MAX_PER_LOOK, &n, &dropped, notes,
        sizeof(notes)) == SCREENS_ANSWER_LOOK && n == 2 && looks[0].kind == SCREEN_OVERLAY && looks[0].x1 == 20 &&
        looks[1].kind == SCREEN_BUILDING && looks[1].x0 == 7);
    // Past the cap, and unknown screens, are dropped with a note
    notes[0] = 0;
    CHECK(screens_parse_answer("{\"look\":[\"chief\",\"weather\",\"labour\",\"trade\"]}", looks, 2, &n, &dropped,
        notes, sizeof(notes)) == SCREENS_ANSWER_LOOK && n == 2 && dropped == 2);
    CHECK(strstr(notes, "past 2") != 0 && strstr(notes, "no such screen") != 0);
    CHECK(screens_parse_answer("I would build a market.", looks, SCREENS_MAX_PER_LOOK, &n, &dropped, notes,
        sizeof(notes)) == SCREENS_ANSWER_INVALID);
    CHECK(screens_parse_answer("{\"why\":\"no key\"}", looks, SCREENS_MAX_PER_LOOK, &n, &dropped, notes,
        sizeof(notes)) == SCREENS_ANSWER_INVALID);
    CHECK(screens_parse_answer(0, looks, SCREENS_MAX_PER_LOOK, &n, &dropped, notes, sizeof(notes)) ==
        SCREENS_ANSWER_INVALID);
    CHECK(strstr(screens_menu(), "overlay <name>") != 0);
}

static void test_answers_provider(void)
{
    char dir[] = "/tmp/fork_answers_XXXXXX";
    CHECK(mkdtemp(dir) != 0);
    CHECK(ai_provider_answers_create(0) == 0 && ai_provider_answers_create("") == 0);
    ai_provider *p = ai_provider_answers_create(dir);
    CHECK(p != 0);
    if (!p) {
        return;
    }
    ai_request req;
    memset(&req, 0, sizeof(req));
    req.kind = AI_REQUEST_GENERATE;
    snprintf(req.role, sizeof(req.role), "governor_plan");
    req.system = "rules";
    req.state = "TOP BAR";
    req.question = "Turn 1";
    ai_response resp;
    CHECK(!ai_provider_execute(p, &req, &resp));
    CHECK(strncmp(resp.error, "answers: pending", 16) == 0);
    ai_response_free(&resp);
    char hash[AI_HASH_LENGTH];
    ai_request_hash(&req, hash);
    char path[256];
    snprintf(path, sizeof(path), "%s/pending.txt", dir);
    FILE *fp = fopen(path, "rb");
    CHECK(fp != 0);
    if (fp) {
        char text[512] = "";
        size_t n = fread(text, 1, sizeof(text) - 1, fp);
        text[n] = 0;
        fclose(fp);
        CHECK(strstr(text, hash) && strstr(text, "TOP BAR") && strstr(text, "Turn 1"));
    }
    snprintf(path, sizeof(path), "%s/%s.txt", dir, hash);
    fp = fopen(path, "wb");
    if (fp) {
        fputs("{\"look\":[\"ratings\"]}", fp);
        fclose(fp);
    }
    CHECK(ai_provider_execute(p, &req, &resp));
    CHECK(resp.ok && resp.text && strcmp(resp.text, "{\"look\":[\"ratings\"]}") == 0);
    ai_response_free(&resp);
    // A different request has no answer yet
    req.question = "Turn 2";
    CHECK(!ai_provider_execute(p, &req, &resp));
    ai_response_free(&resp);
    ai_provider_destroy(p);
    remove(path);
    snprintf(path, sizeof(path), "%s/pending.txt", dir);
    remove(path);
    rmdir(dir);
}

static int count(const char *text, const char *word)
{
    int n = 0;
    for (const char *p = text; p && (p = strstr(p, word)); p++) {
        n++;
    }
    return n;
}

// The look loop's growing state is sent as a cached part (cache_state), the rules always are
static void test_cache_state(void)
{
    static char state[2048];
    memset(state, 'x', sizeof(state) - 1);
    ai_request req;
    memset(&req, 0, sizeof(req));
    req.kind = AI_REQUEST_GENERATE;
    snprintf(req.role, sizeof(req.role), "governor_plan");
    req.system = "rules";
    req.state = state;
    req.question = "Turn 1";
    char *plain = ai_openrouter_build_body(&req, "m", 100, 0);
    req.cache_state = 1;
    char *cached = ai_openrouter_build_body(&req, "m", 100, 0);
    char *anthropic = ai_anthropic_build_body(&req, "m", 100);
    CHECK(plain && count(plain, "cache_control") == 1);
    CHECK(cached && count(cached, "cache_control") == 2 && strstr(cached, "Turn 1"));
    CHECK(anthropic && count(anthropic, "cache_control") == 2);
    free(plain);
    free(cached);
    free(anthropic);
}

static void test_duty_choose(void)
{
    CHECK(duty_choose(1, 0, 0, 0, 1) == DUTY_BUILD);
    CHECK(duty_choose(1, 2, 0, 0, 1) == DUTY_WORKERS);
    CHECK(duty_choose(1, 2, 1, 0, 1) == DUTY_STOCK);
    CHECK(duty_choose(1, 2, 1, 0, 0) == DUTY_GROW);
    CHECK(duty_choose(1, 2, 1, 1, 0) == DUTY_OK);
    CHECK(duty_choose(0, 1, 1, 0, 0) == DUTY_OK);
    CHECK(strcmp(duty_code_name(DUTY_GROW), "GROW") == 0);
}

void test_screens(void)
{
    test_duty_choose();
    test_cache_state();
    test_parse_look();
    test_clamp();
    test_parse_answer();
    test_answers_provider();
}
