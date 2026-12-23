#include "fork/house_log.h"

#include "building/building.h"
#include "city/resource.h"
#include "fork/holding_play.h"
#include "game/resource.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_IDS 20000

typedef struct {
    short level, people;
    unsigned char seen, size;
    int reason, pottery, furniture, oil, wine, food, desirability, plague, x, y;
} house;

void house_log_month(const char *dir, int month)
{
    static house was[MAX_IDS], now[MAX_IDS];
    const char *on = getenv("FORK_HOUSE_LOG");
    if (!on || strcmp(on, "1") != 0) {
        return;
    }
    char path[640];
    snprintf(path, sizeof(path), "%s/houses.jsonl", dir);
    FILE *f = fopen(path, "ab");
    if (!f) {
        return;
    }
    memset(now, 0, sizeof(now));
    for (int i = 1; i < building_count() && i < MAX_IDS; i++) {
        building *b = building_get(i);
        if (b->state != BUILDING_STATE_IN_USE || !b->house_size) {
            continue;
        }
        house *h = &now[i];
        h->seen = 1;
        h->size = b->house_size;
        h->level = b->subtype.house_level;
        h->people = b->house_population;
        h->reason = b->house_population > 0 ? holding_play_house_reason(b) : -1;
        h->pottery = b->resources[RESOURCE_POTTERY];
        h->furniture = b->resources[RESOURCE_FURNITURE];
        h->oil = b->resources[RESOURCE_OIL];
        h->wine = b->resources[RESOURCE_WINE];
        for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
            if (resource_is_food(r)) {
                h->food += b->resources[r];
            }
        }
        h->desirability = b->desirability;
        h->plague = b->has_plague;
        h->x = b->x;
        h->y = b->y;
    }
    for (int i = 1; i < MAX_IDS; i++) {
        const house *a = &was[i], *n = &now[i];
        if (!a->seen && !n->seen) {
            continue;
        }
        if (a->seen && n->seen && a->level == n->level && a->people == n->people) {
            continue;
        }
        const house *h = n->seen ? n : a;
        // a house that vanishes or appears next to one that grew or shrank in size is a merge or a split
        fprintf(f, "{\"m\":%d,\"id\":%d,\"x\":%d,\"y\":%d,\"old\":%d,\"new\":%d,\"old_people\":%d,\"people\":%d,"
            "\"old_size\":%d,\"size\":%d,\"reason\":%d,\"old_reason\":%d,\"pottery\":%d,\"old_pottery\":%d,"
            "\"furniture\":%d,\"oil\":%d,\"wine\":%d,\"food\":%d,\"des\":%d,\"plague\":%d}\n",
            month, i, h->x, h->y, a->seen ? a->level : -1, n->seen ? n->level : -1, a->people, n->people,
            a->size, n->size, n->reason, a->seen ? a->reason : -1, h->pottery, a->pottery,
            h->furniture, h->oil, h->wine, h->food, h->desirability, h->plague);
    }
    int workshops = 0, staffed = 0, busy = 0, in_workshops = 0, markets = 0, stocked = 0;
    for (building *b = building_first_of_type(BUILDING_POTTERY_WORKSHOP); b; b = b->next_of_type) {
        if (b->state == BUILDING_STATE_IN_USE) {
            workshops++;
            staffed += b->num_workers > 0;
            in_workshops += b->resources[RESOURCE_POTTERY];
            busy += b->data.industry.has_raw_materials || b->resources[RESOURCE_CLAY] > 0;
        }
    }
    for (building *b = building_first_of_type(BUILDING_MARKET); b; b = b->next_of_type) {
        if (b->state == BUILDING_STATE_IN_USE) {
            markets++;
            stocked += b->resources[RESOURCE_POTTERY] > 0;
        }
    }
    fprintf(f, "{\"m\":%d,\"city\":1,\"warehoused\":%d,\"workshops\":%d,\"staffed\":%d,\"in_workshops\":%d,\"busy\":%d,\"trade\":%d,"
        "\"markets\":%d,\"markets_stocked\":%d}\n", month, city_resource_count_warehouses_amount(RESOURCE_POTTERY),
        workshops, staffed, in_workshops, busy, city_resource_trade_status(RESOURCE_POTTERY), markets, stocked);
    fclose(f);
    memcpy(was, now, sizeof(was));
}
