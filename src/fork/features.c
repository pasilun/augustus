#include "fork/features.h"

#include "cJSON/cJSON.h"
#include "core/dir.h"
#include "core/log.h"

#include <stdio.h>
#include <stdlib.h>

static struct {
    int holdings;
    int holdings_v3;
    int v3_invasions;
    int v3_growth;
} data = { 0, 1, 0, 1 };

static char *read_file(const char *path)
{
    FILE *fp = path ? fopen(path, "rb") : 0;
    if (!fp) {
        return 0;
    }
    char *text = malloc(4096);
    size_t n = text ? fread(text, 1, 4095, fp) : 0;
    fclose(fp);
    if (text) {
        text[n] = 0;
    }
    return text;
}

static int read_switch(const cJSON *root, const char *name, int fallback)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(root, name);
    return cJSON_IsBool(item) ? cJSON_IsTrue(item) : fallback;
}

void fork_features_load(void)
{
    data.holdings = 0; // v2 off by default until Patrik decides v2 or v3
    data.holdings_v3 = data.v3_growth = 1;
    data.v3_invasions = 0;
    char *text = read_file(dir_get_file_at_location("features.json", PATH_LOCATION_CONFIG));
    if (!text) {
        return;
    }
    cJSON *root = cJSON_Parse(text);
    if (cJSON_IsObject(root)) {
        data.holdings = read_switch(root, "holdings", 0);
        data.holdings_v3 = read_switch(root, "holdings_v3", 1);
        data.v3_invasions = read_switch(root, "v3_invasions", 0);
        data.v3_growth = read_switch(root, "v3_growth", 1);
        log_info("Features: holdings", data.holdings ? "on" : "off", 0);
        log_info("Features: holdings v3 (old cities)", data.holdings_v3 ? "on" : "off", 0);
    } else {
        log_error("Features: ignoring features.json, not a JSON object", 0, 0);
    }
    cJSON_Delete(root);
    free(text);
}

int fork_feature_holdings(void)
{
    return data.holdings;
}

void fork_features_set_holdings(int on)
{
    data.holdings = on ? 1 : 0;
}

int fork_feature_holdings_v3(void)
{
    return data.holdings_v3;
}

int fork_feature_v3_invasions(void)
{
    return data.holdings_v3 && data.v3_invasions;
}

int fork_feature_v3_growth(void)
{
    return data.holdings_v3 && data.v3_growth;
}

void fork_features_set_holdings_v3(int on)
{
    data.holdings_v3 = on ? 1 : 0;
}
