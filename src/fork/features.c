#include "fork/features.h"

#include "cJSON/cJSON.h"

#include <stdio.h>
#include <string.h>

fork_features_settings fork_features;

int fork_features_load(const char *path)
{
    memset(&fork_features, 0, sizeof(fork_features));
    FILE *fp = path ? fopen(path, "rb") : 0;
    if (!fp) {
        return 0;
    }
    char text[4096];
    size_t length = fread(text, 1, sizeof(text) - 1, fp);
    fclose(fp);
    text[length] = 0;
    cJSON *root = cJSON_Parse(text);
    if (!cJSON_IsObject(root)) {
        cJSON_Delete(root);
        return -1;
    }
    const cJSON *save = cJSON_GetObjectItemCaseSensitive(root, "opponent_save");
    if (cJSON_IsString(save) && strlen(save->valuestring) < FORK_FEATURES_PATH) {
        strcpy(fork_features.opponent_save, save->valuestring);
    }
    fork_features.opponent = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(root, "opponent"));
    const cJSON *months = cJSON_GetObjectItemCaseSensitive(root, "opponent_attack_after_months");
    if (cJSON_IsNumber(months) && months->valueint > 0) {
        fork_features.opponent_attack_after_months = months->valueint;
    }
    months = cJSON_GetObjectItemCaseSensitive(root, "opponent_trade_after_months");
    if (cJSON_IsNumber(months) && months->valueint > 0) {
        fork_features.opponent_trade_after_months = months->valueint;
    }
    fork_features.opponent_decides = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(root, "opponent_decides"));
    fork_features.opponent_reacts = fork_features.opponent && !cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(root, "opponent_reacts"));
    fork_features.opponent_helps = fork_features.opponent_reacts && cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(root, "opponent_helps"));
    fork_features.opponent_leads = fork_features.opponent && cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(root, "opponent_leads"));
    if (fork_features.opponent_decides) {
        fork_features.opponent_attack_after_months = fork_features.opponent_trade_after_months = 0;
    }
    cJSON_Delete(root);
    return 1;
}
