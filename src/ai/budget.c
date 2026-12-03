#include "ai/budget.h"

#include <stdio.h>
#include <string.h>

#define HOUR_MS 3600000ULL
#define MAX_ENTRIES 4096

static struct {
    double per_hour;
    struct {
        uint64_t time;
        double cost;
    } entries[MAX_ENTRIES];
    int first;
    int count;
} data;

void ai_budget_init(double usd_per_hour)
{
    memset(&data, 0, sizeof(data));
    data.per_hour = usd_per_hour;
}

double ai_budget_per_hour(void)
{
    return data.per_hour;
}

static void prune(uint64_t now_ms)
{
    while (data.count && data.entries[data.first].time + HOUR_MS <= now_ms) {
        data.first = (data.first + 1) % MAX_ENTRIES;
        data.count--;
    }
}

void ai_budget_record(uint64_t now_ms, double cost_usd)
{
    prune(now_ms);
    if (data.count == MAX_ENTRIES) {
        // Fold the oldest entry into the next one rather than losing its cost
        int next = (data.first + 1) % MAX_ENTRIES;
        data.entries[next].cost += data.entries[data.first].cost;
        data.first = next;
        data.count--;
    }
    int index = (data.first + data.count) % MAX_ENTRIES;
    data.entries[index].time = now_ms;
    data.entries[index].cost = cost_usd;
    data.count++;
}

double ai_budget_spent(uint64_t now_ms)
{
    prune(now_ms);
    double total = 0;
    for (int i = 0; i < data.count; i++) {
        total += data.entries[(data.first + i) % MAX_ENTRIES].cost;
    }
    return total;
}

ai_budget_level ai_budget_level_at(uint64_t now_ms)
{
    if (data.per_hour <= 0) {
        return AI_BUDGET_EXHAUSTED;
    }
    double share = ai_budget_spent(now_ms) / data.per_hour;
    if (share >= 1.0) {
        return AI_BUDGET_EXHAUSTED;
    } else if (share >= 0.9) {
        return AI_BUDGET_CHEAP;
    } else if (share >= 0.7) {
        return AI_BUDGET_STRETCH;
    }
    return AI_BUDGET_NORMAL;
}

int ai_budget_interval_multiplier(ai_budget_level level)
{
    switch (level) {
        case AI_BUDGET_NORMAL: return 1;
        case AI_BUDGET_STRETCH:
        case AI_BUDGET_CHEAP: return 2;
        default: return 0;
    }
}

void ai_budget_describe(double spent, double budget, ai_budget_level level, char *out, size_t size)
{
    static const char *SUFFIX[] = { "", ", slowing down", ", cheaper models", ", paused until spend falls" };
    if (level < AI_BUDGET_NORMAL || level > AI_BUDGET_EXHAUSTED) {
        level = AI_BUDGET_NORMAL;
    }
    snprintf(out, size, "AI $%.2f of $%.2f this hour%s", spent < 0 ? 0.0 : spent, budget, SUFFIX[level]);
}
