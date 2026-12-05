#include "test.h"

#include "ai/budget.h"
#include "ai/decisions.h"
#include "ai/roles.h"
#include "cJSON/cJSON.h"

#include <stdlib.h>
#include <string.h>

static struct {
    char url[256];
    char headers[512];
    char *body;
    const char *reply;
    long status;
} fake;

static int fake_post(const char *url, const char *const *headers, const char *body,
    int timeout_seconds, ai_http_response *out)
{
    (void) timeout_seconds;
    memset(out, 0, sizeof(*out));
    snprintf(fake.url, sizeof(fake.url), "%s", url);
    fake.headers[0] = 0;
    for (int i = 0; headers[i]; i++) {
        strncat(fake.headers, headers[i], sizeof(fake.headers) - strlen(fake.headers) - 2);
        strcat(fake.headers, "\n");
    }
    free(fake.body);
    fake.body = malloc(strlen(body) + 1);
    strcpy(fake.body, body);
    out->status = fake.status;
    out->body = malloc(strlen(fake.reply) + 1);
    strcpy(out->body, fake.reply);
    return 1;
}

static void make_request(ai_request *req)
{
    ai_request_init(req, AI_REQUEST_DECIDE, "citizen");
    ai_request_set_system(req, "Marcus, a greedy grain merchant.");
    ai_request_set_state(req, "Grain stock is low. Prices are high.");
    ai_request_set_question(req, "What does Marcus do this month?");
    ai_request_add_option(req, "Hoard grain to raise its price.");
    ai_request_add_option(req, "Sell grain to the city.");
    ai_request_add_option(req, "Do nothing this month.");
}

static void test_body(void)
{
    ai_request req;
    make_request(&req);
    char *body = ai_decisions_build_body(&req, "typesafe/jev-1.14");
    cJSON *root = cJSON_Parse(body);
    CHECK(root != 0);
    const cJSON *state = cJSON_GetObjectItemCaseSensitive(root, "state");
    CHECK(cJSON_IsString(state) && strstr(state->valuestring, "greedy grain merchant") &&
        strstr(state->valuestring, "Prices are high"));
    const cJSON *q = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(root, "questions"), "d");
    CHECK(strcmp(cJSON_GetObjectItemCaseSensitive(q, "type")->valuestring, "choice") == 0);
    CHECK(strcmp(cJSON_GetObjectItemCaseSensitive(q, "instructions")->valuestring,
        "What does Marcus do this month?") == 0);
    const cJSON *criteria = cJSON_GetObjectItemCaseSensitive(q, "criteria");
    CHECK(cJSON_GetArraySize(criteria) == 3);
    CHECK(strcmp(cJSON_GetObjectItemCaseSensitive(criteria, "o2")->valuestring, "Sell grain to the city.") == 0);
    cJSON_Delete(root);
    free(body);

    ai_request gen;
    ai_request_init(&gen, AI_REQUEST_GENERATE, "citizen");
    CHECK(ai_decisions_build_body(&gen, "m") == 0);
    ai_request_free(&gen);
    ai_request_free(&req);
}

static void test_parse(void)
{
    ai_request req;
    make_request(&req);
    ai_response resp;

    CHECK(ai_decisions_parse_response(&req,
        "{\"model\":\"typesafe/jev-1.14\",\"answers\":{\"d\":{\"type\":\"choice\",\"choice\":\"o1\","
        "\"confidence\":0.7,\"probabilities\":{\"o1\":0.7,\"o2\":0.2,\"o3\":0.1}}},"
        "\"usage\":{\"input_tokens\":120,\"output_tokens\":1,\"cost\":0.000017}}", 0, &resp));
    CHECK(resp.ok && resp.choice == 0);
    CHECK(resp.probabilities[1] > 0.19f && resp.probabilities[1] < 0.21f);
    CHECK(resp.input_tokens == 120 && resp.cost_usd > 0.000016 && resp.cost_usd < 0.000018);
    float margin = ai_response_margin(&resp, req.num_options);
    CHECK(margin > 0.49f && margin < 0.51f);
    CHECK(resp.confidence > 0.69f && resp.confidence < 0.71f);
    CHECK(ai_response_confident(&resp, 0.5f));
    ai_response_free(&resp);

    // A real answer from typesafe/jev-1.14 (3 December 2026), six options
    ai_request six;
    ai_request_init(&six, AI_REQUEST_DECIDE, "citizen");
    for (int i = 0; i < 6; i++) {
        ai_request_add_option(&six, "x");
    }
    CHECK(ai_decisions_parse_response(&six,
        "{\"id\":\"gen-dec-1796318297-prNmPF5ClZFZZXtnfT3R\",\"model\":\"typesafe/jev-1.14-20261014\","
        "\"provider\":\"TypeSafe\",\"answers\":{\"d\":{\"type\":\"choice\",\"choice\":\"o5\","
        "\"probabilities\":{\"o1\":0,\"o2\":0.02,\"o3\":0.01,\"o4\":0.36,\"o5\":0.56,\"o6\":0.05},"
        "\"confidence\":0.47}},\"usage\":{\"input_tokens\":523,\"output_tokens\":66,\"cost\":0.000021966,"
        "\"is_byok\":false,\"cost_details\":{\"upstream_inference_cost\":0.000021966}}}", 0, &resp));
    CHECK(resp.choice == 4 && resp.input_tokens == 523 && resp.cost_usd > 0.0000219 && resp.cost_usd < 0.000022);
    margin = ai_response_margin(&resp, 6);
    CHECK(margin > 0.19f && margin < 0.21f);
    // 0.47: below the citizens' 0.5, so the citizen would do nothing that month
    CHECK(resp.confidence > 0.46f && resp.confidence < 0.48f);
    CHECK(!ai_response_confident(&resp, 0.5f));
    CHECK(ai_response_confident(&resp, 0.0f));
    ai_response_free(&resp);
    ai_request_free(&six);

    // Close call: the margin says so
    CHECK(ai_decisions_parse_response(&req,
        "{\"answers\":{\"d\":{\"type\":\"choice\",\"choice\":\"o3\","
        "\"probabilities\":{\"o1\":0.40,\"o2\":0.15,\"o3\":0.45}}},\"usage\":{}}", 0, &resp));
    CHECK(resp.choice == 2 && ai_response_margin(&resp, 3) < 0.15f);
    ai_response_free(&resp);

    // No probabilities: the choice still counts, with full weight
    CHECK(ai_decisions_parse_response(&req,
        "{\"answers\":{\"d\":{\"type\":\"choice\",\"choice\":\"o2\"}},\"usage\":{}}", 0, &resp));
    CHECK(resp.choice == 1 && resp.probabilities[1] == 1.0f);
    // No confidence given: -1, treated as low even with no threshold
    CHECK(resp.confidence < 0.0f);
    CHECK(!ai_response_confident(&resp, 0.5f) && !ai_response_confident(&resp, 0.0f));
    ai_response_free(&resp);

    // Out-of-range or non-number confidence is ignored (stays -1)
    CHECK(ai_decisions_parse_response(&req,
        "{\"answers\":{\"d\":{\"type\":\"choice\",\"choice\":\"o2\",\"confidence\":1.5}}}", 0, &resp));
    CHECK(resp.confidence < 0.0f);
    ai_response_free(&resp);
    CHECK(ai_decisions_parse_response(&req,
        "{\"answers\":{\"d\":{\"type\":\"choice\",\"choice\":\"o2\",\"confidence\":\"high\"}}}", 0, &resp));
    CHECK(resp.confidence < 0.0f);
    ai_response_free(&resp);

    // Price from roles when the API reports no cost
    ai_price price = { 1.0, 0, 0, 0 };
    CHECK(ai_decisions_parse_response(&req,
        "{\"answers\":{\"d\":{\"type\":\"choice\",\"choice\":\"o2\"}},\"usage\":{\"input_tokens\":1000000}}",
        &price, &resp));
    CHECK(resp.cost_usd > 0.99 && resp.cost_usd < 1.01);
    ai_response_free(&resp);

    // Fail closed
    CHECK(!ai_decisions_parse_response(&req, "{\"answers\":{\"d\":{\"type\":\"refusal\"}},\"usage\":{}}", 0, &resp));
    CHECK(!resp.ok && strstr(resp.error, "refused"));
    ai_response_free(&resp);
    CHECK(!ai_decisions_parse_response(&req, "{\"answers\":{},\"usage\":{}}", 0, &resp));
    ai_response_free(&resp);
    CHECK(!ai_decisions_parse_response(&req,
        "{\"answers\":{\"d\":{\"type\":\"choice\",\"choice\":\"o4\"}}}", 0, &resp));
    ai_response_free(&resp);
    CHECK(!ai_decisions_parse_response(&req,
        "{\"answers\":{\"d\":{\"type\":\"choice\",\"choice\":\"o1x\"}}}", 0, &resp));
    ai_response_free(&resp);
    CHECK(!ai_decisions_parse_response(&req,
        "{\"answers\":{\"d\":{\"type\":\"score\",\"score\":1}}}", 0, &resp));
    ai_response_free(&resp);
    CHECK(!ai_decisions_parse_response(&req, "{\"error\":{\"message\":\"no credits\"}}", 0, &resp));
    CHECK(strcmp(resp.error, "no credits") == 0);
    ai_response_free(&resp);
    CHECK(!ai_decisions_parse_response(&req, "not json", 0, &resp));
    ai_response_free(&resp);

    // Unknown margin without probabilities
    ai_response_init(&resp);
    CHECK(ai_response_margin(&resp, 3) < 0.0f);

    // The threshold: exactly at it stands, just below does not, a failed answer never does
    resp.ok = 1;
    resp.confidence = 0.5f;
    CHECK(ai_response_confident(&resp, 0.5f));
    resp.confidence = 0.49f;
    CHECK(!ai_response_confident(&resp, 0.5f));
    resp.confidence = 0.95f;
    CHECK(ai_response_confident(&resp, 0.5f) && ai_response_confident(&resp, 1.0f) == 0);
    resp.ok = 0;
    CHECK(!ai_response_confident(&resp, 0.5f));
    ai_request_free(&req);
}

static void test_provider(void)
{
    ai_roles roles;
    ai_roles_defaults(&roles);
    // Notable citizens were cut on 5 December: no citizen role is built in; a Jev role comes from roles.json
    CHECK(ai_roles_find(&roles, "citizen") == 0);
    // Walker voices were cut on 4 December: no walker role is built in
    CHECK(ai_roles_find(&roles, "walker") == 0);
    CHECK(ai_roles_find(&roles, "emperor") && ai_roles_find(&roles, "emperor")->reasoning[0] == 0);
    char error[100];
    CHECK(ai_roles_parse(&roles, "{\"roles\":{\"rival\":{\"provider\":\"openrouter\","
        "\"model\":\"x/small\",\"reasoning\":\"low\"},\"emperor\":{\"max_tokens\":1200}}}", error, sizeof(error)));
    CHECK(strcmp(ai_roles_find(&roles, "rival")->reasoning, "low") == 0);
    CHECK(strcmp(ai_roles_find(&roles, "rival")->model, "x/small") == 0);
    CHECK(ai_roles_find(&roles, "emperor")->reasoning[0] == 0);
    // min_confidence: 0 (no threshold) unless roles.json says, clamped to 0..1
    ai_roles_defaults(&roles);
    CHECK(ai_roles_find(&roles, "emperor")->min_confidence == 0.0f);
    CHECK(ai_roles_parse(&roles, "{\"roles\":{\"decider\":{\"provider\":\"jev\",\"model\":\"typesafe/jev-1.14\","
        "\"min_confidence\":0.6},\"rival\":{\"min_confidence\":3},\"governor\":{\"min_confidence\":-1}}}", error,
        sizeof(error)));
    CHECK(ai_roles_find(&roles, "decider")->min_confidence == 0.6f);
    CHECK(strcmp(ai_roles_find(&roles, "decider")->model, "typesafe/jev-1.14") == 0);
    CHECK(ai_roles_find(&roles, "rival")->min_confidence == 1.0f);
    CHECK(ai_roles_find(&roles, "governor")->min_confidence == 0.0f);
    CHECK(ai_roles_parse(&roles, "{\"roles\":{\"decider\":{\"model\":\"typesafe/jev-2\"}}}", error, sizeof(error)));
    CHECK(ai_roles_find(&roles, "decider")->min_confidence == 0.6f);
    CHECK(ai_roles_parse(&roles, "{\"roles\":{\"decider\":{\"model\":\"typesafe/jev-1.14\"}}}", error, sizeof(error)));
    const ai_role *role = ai_roles_find(&roles, "decider");
    CHECK(ai_provider_decisions_create(role, "", 0, fake_post) == 0);

    ai_provider *provider = ai_provider_decisions_create(role, "sk-or-test", 0, fake_post);
    CHECK(provider && strcmp(provider->name, "jev") == 0);
    ai_request req;
    make_request(&req);
    ai_response resp;
    fake.status = 200;
    fake.reply = "{\"answers\":{\"d\":{\"type\":\"choice\",\"choice\":\"o2\"}},\"usage\":{\"cost\":0.00002}}";
    CHECK(ai_provider_execute(provider, &req, &resp));
    CHECK(resp.choice == 1);
    CHECK(strcmp(fake.url, AI_DECISIONS_URL) == 0);
    CHECK(strstr(fake.headers, "Authorization: Bearer sk-or-test") != 0);
    CHECK(strstr(fake.body, "typesafe/jev-1.14") != 0);
    ai_response_free(&resp);

    fake.status = 402;
    fake.reply = "{\"error\":{\"message\":\"Insufficient credits\"}}";
    CHECK(!ai_provider_execute(provider, &req, &resp));
    CHECK(strstr(resp.error, "HTTP 402") && strstr(resp.error, "Insufficient credits"));
    ai_response_free(&resp);

    ai_request gen;
    ai_request_init(&gen, AI_REQUEST_GENERATE, "citizen");
    CHECK(!ai_provider_execute(provider, &gen, &resp));
    ai_response_free(&resp);
    ai_request_free(&gen);

    ai_request_free(&req);
    ai_provider_destroy(provider);
    free(fake.body);
    fake.body = 0;
}

static void test_spend_meter_text(void)
{
    char line[96];
    ai_budget_describe(0.4212, 5.0, AI_BUDGET_NORMAL, line, sizeof(line));
    CHECK(strcmp(line, "AI $0.42 of $5.00 this hour") == 0);
    ai_budget_describe(3.6, 5.0, AI_BUDGET_STRETCH, line, sizeof(line));
    CHECK(strcmp(line, "AI $3.60 of $5.00 this hour, slowing down") == 0);
    ai_budget_describe(4.6, 5.0, AI_BUDGET_CHEAP, line, sizeof(line));
    CHECK(strstr(line, "cheaper models") != 0);
    ai_budget_describe(5.2, 5.0, AI_BUDGET_EXHAUSTED, line, sizeof(line));
    CHECK(strstr(line, "$5.20") && strstr(line, "paused"));
    ai_budget_describe(-1, 5.0, 17, line, sizeof(line));
    CHECK(strcmp(line, "AI $0.00 of $5.00 this hour") == 0);
}

void test_decisions(void)
{
    test_spend_meter_text();
    test_body();
    test_parse();
    test_provider();
}
