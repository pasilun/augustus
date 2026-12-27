#include "fork/screens_parse.h"

#include "cJSON/cJSON.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *ADVISORS[] = {
    "labour", "military", "imperial", "ratings", "trade", "population", "health", "education", "entertainment",
    "religion", "finance", "chief", "housing", "risk", "supply", "ruins"
};

static const char *OVERLAYS[] = {
    "water", "fire", "damage", "crime", "desirability", "tax", "problems",
    "temple_ceres", "temple_neptune", "temple_mercury", "temple_mars", "temple_venus", "religion",
    "market", "school", "library", "academy", "barber", "bathhouse", "doctor", "hospital",
    "theater", "amphitheater", "colosseum", "hippodrome", "entertainment", "education", "health"
};

#define COUNT(a) ((int) (sizeof(a) / sizeof((a)[0])))

static void note(char *buf, size_t size, const char *format, ...)
{
    if (!buf || !size) {
        return;
    }
    size_t used = strlen(buf);
    if (used + 1 >= size) {
        return;
    }
    va_list args;
    va_start(args, format);
    vsnprintf(buf + used, size - used, format, args);
    va_end(args);
}

static int in_list(const char *name, const char **list, int n)
{
    for (int i = 0; i < n; i++) {
        if (strcmp(name, list[i]) == 0) {
            return 1;
        }
    }
    return 0;
}

int screens_is_advisor(const char *name)
{
    return name && in_list(name, ADVISORS, COUNT(ADVISORS));
}

int screens_is_overlay(const char *name)
{
    return name && (in_list(name, OVERLAYS, COUNT(OVERLAYS)) || strcmp(name, "roads") == 0 || strncmp(name, "fit_", 4) == 0);
}

// Splits on spaces, commas, colons and brackets; lower-cases words. Returns the number of tokens.
static int tokenize(const char *text, char tokens[8][SCREENS_NAME_LENGTH])
{
    int n = 0;
    const char *p = text;
    while (*p && n < 8) {
        while (*p && (isspace((unsigned char) *p) || *p == ',' || *p == ':' || *p == '(' || *p == ')' ||
            *p == '[' || *p == ']' || *p == '/')) {
            p++;
        }
        if (!*p) {
            break;
        }
        int k = 0;
        while (*p && !isspace((unsigned char) *p) && *p != ',' && *p != ':' && *p != '(' && *p != ')' &&
            *p != '[' && *p != ']' && *p != '/') {
            if (k < SCREENS_NAME_LENGTH - 1) {
                char c = (char) tolower((unsigned char) *p);
                tokens[n][k] = c == '-' && k > 0 ? '_' : c;
                k++;
            }
            p++;
        }
        tokens[n][k] = 0;
        n++;
    }
    return n;
}

static int is_number(const char *s)
{
    if (!*s) {
        return 0;
    }
    if (*s == '-') {
        s++;
    }
    if (!*s) {
        return 0;
    }
    for (; *s; s++) {
        if (!isdigit((unsigned char) *s)) {
            return 0;
        }
    }
    return 1;
}

static const char *canonical(const char *word)
{
    static const struct { const char *alias; const char *name; } ALIASES[] = {
        { "labor", "labour" }, { "favor", "imperial" }, { "emperor", "imperial" }, { "caesar", "imperial" },
        { "finances", "finance" }, { "treasury", "finance" }, { "rating", "ratings" }, { "advisor", "chief" },
        { "warehouse", "stores" }, { "warehouses", "stores" }, { "granary", "stores" }, { "granaries", "stores" },
        { "store", "stores" }, { "empire", "routes" }, { "trade_routes", "routes" }, { "route", "routes" },
        { "house", "building" }, { "tile", "building" }, { "info", "building" }, { "fire_risk", "fire" },
        { "collapse", "damage" }, { "clinic", "doctor" }, { "baths", "bathhouse" }, { "theatre", "theater" },
        { "amphitheatre", "amphitheater" }, { "ceres", "temple_ceres" }, { "neptune", "temple_neptune" },
        { "mercury", "temple_mercury" }, { "mars", "temple_mars" }, { "venus", "temple_venus" },
        { "taxes", "tax" }, { "tax_collector", "tax" }, { "markets", "market" }, { "schools", "school" },
        { "religion_advisor", "religion" }, { "houses", "housing" }, { "risks", "risk" }, { "supply_chains", "supply" }, { "goods", "supply" }, { "industry", "supply" }, { "danger", "risk" }, { "census", "housing" },
    };
    for (int i = 0; i < COUNT(ALIASES); i++) {
        if (strcmp(word, ALIASES[i].alias) == 0) {
            return ALIASES[i].name;
        }
    }
    return word;
}

int screens_parse_look(const char *text, screen_look *out, char *error, size_t error_size)
{
    memset(out, 0, sizeof(*out));
    if (error && error_size) {
        error[0] = 0;
    }
    if (!text) {
        note(error, error_size, "empty look");
        return 0;
    }
    char tokens[8][SCREENS_NAME_LENGTH];
    int n = tokenize(text, tokens);
    if (!n) {
        note(error, error_size, "empty look");
        return 0;
    }
    int t = 0;
    int said_overlay = 0;
    const char *first = canonical(tokens[t]);
    // "advisor ratings", "overlay water ...": the kind word is optional for advisors and overlays
    if (n > 1 && (strcmp(tokens[0], "advisor") == 0 || strcmp(tokens[0], "advisors") == 0 ||
        strcmp(tokens[0], "screen") == 0)) {
        first = canonical(tokens[++t]);
    } else if (strcmp(first, "overlay") == 0 && n > 1) {
        first = canonical(tokens[++t]);
        said_overlay = 1;
        if (!screens_is_overlay(first)) {
            note(error, error_size, "'%s': no such overlay", tokens[t]);
            return 0;
        }
    }
    t++;
    int numbers[4], n_numbers = 0;
    for (int i = t; i < n && n_numbers < 4; i++) {
        if (is_number(tokens[i])) {
            numbers[n_numbers++] = atoi(tokens[i]);
        }
    }
    if (screens_is_overlay(first) && (said_overlay || !screens_is_advisor(first) || n_numbers > 0)) {
        out->kind = SCREEN_OVERLAY;
    } else if (screens_is_advisor(first)) {
        out->kind = SCREEN_ADVISOR;
    } else if (strcmp(first, "map") == 0) {
        out->kind = SCREEN_MAP;
    } else if (strcmp(first, "building") == 0) {
        out->kind = SCREEN_BUILDING;
    } else if (strcmp(first, "stores") == 0) {
        out->kind = SCREEN_STORES;
    } else if (strcmp(first, "routes") == 0) {
        out->kind = SCREEN_ROUTES;
    } else if (strcmp(first, "chain") == 0) {
        out->kind = SCREEN_SITES; // drawn by screens.c as a chain's status when the name is "chain"
        if (t >= n) {
            note(error, error_size, "'%s': name the good, e.g. \"chain pottery\"", text);
            return 0;
        }
        snprintf(out->what, sizeof(out->what), "%s", tokens[t]);
    } else if (strcmp(first, "idle") == 0) {
        out->kind = SCREEN_SITES; // drawn by duty.c, as "why" is
    } else if (strcmp(first, "why") == 0) {
        out->kind = SCREEN_SITES;
        if (t >= n || is_number(tokens[t]) || n_numbers < 2) {
            note(error, error_size, "'%s': name the building and the house's tile, e.g. \"why market 45 52\"", text);
            return 0;
        }
        snprintf(out->what, sizeof(out->what), "%s", tokens[t]);
    } else if (strcmp(first, "sites") == 0 || strcmp(first, "site") == 0 || strcmp(first, "plots") == 0) {
        out->kind = SCREEN_SITES;
        if (t >= n || is_number(tokens[t])) {
            note(error, error_size, "'%s': name the building, e.g. \"sites clay_pit\"", text);
            return 0;
        }
        snprintf(out->what, sizeof(out->what), "%s", tokens[t]);
    } else {
        note(error, error_size, "'%s': no such screen", text);
        return 0;
    }
    snprintf(out->name, sizeof(out->name), "%.*s", SCREENS_NAME_LENGTH - 1, first);
    if (n_numbers >= 2) {
        out->has_tile = 1;
        out->x0 = out->x1 = numbers[0];
        out->y0 = out->y1 = numbers[1];
    }
    if (n_numbers >= 4) {
        out->has_rect = 1;
        out->x1 = numbers[2];
        out->y1 = numbers[3];
    }
    if (out->kind == SCREEN_BUILDING && !out->has_tile) {
        note(error, error_size, "'%s': a building look needs the tile, e.g. \"building 45 52\"", text);
        return 0;
    }
    return 1;
}

void screens_clamp_rect(screen_look *look, int map_width, int map_height)
{
    if (look->x0 > look->x1) {
        int t = look->x0; look->x0 = look->x1; look->x1 = t;
    }
    if (look->y0 > look->y1) {
        int t = look->y0; look->y0 = look->y1; look->y1 = t;
    }
    if (look->x1 - look->x0 + 1 > SCREENS_RECT_MAX) {
        look->x1 = look->x0 + SCREENS_RECT_MAX - 1;
    }
    if (look->y1 - look->y0 + 1 > SCREENS_RECT_MAX) {
        look->y1 = look->y0 + SCREENS_RECT_MAX - 1;
    }
    if (look->x0 < 0) look->x0 = 0;
    if (look->y0 < 0) look->y0 = 0;
    if (look->x1 >= map_width) look->x1 = map_width - 1;
    if (look->y1 >= map_height) look->y1 = map_height - 1;
    if (look->x0 > look->x1) look->x0 = look->x1;
    if (look->y0 > look->y1) look->y0 = look->y1;
}

// A look written as an object: {"screen":"overlay","name":"water","x1":..} or {"overlay":"water","x":..}
static void object_to_text(const cJSON *o, char *text, size_t size)
{
    text[0] = 0;
    const char *keys[] = { "screen", "name", "advisor", "overlay", "what" };
    for (int i = 0; i < COUNT(keys); i++) {
        const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, keys[i]);
        if (cJSON_IsString(v)) {
            note(text, size, "%s%s", text[0] ? " " : "", strcmp(keys[i], "overlay") == 0 && !text[0] ?
                "overlay " : "");
            note(text, size, "%s", v->valuestring);
        }
    }
    const char *coords[] = { "x", "y", "x1", "y1", "x2", "y2" };
    for (int i = 0; i < COUNT(coords); i++) {
        const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, coords[i]);
        if (cJSON_IsNumber(v)) {
            note(text, size, " %d", v->valueint);
        }
    }
}

screens_answer screens_parse_answer(const char *answer, screen_look *looks, int max, int *n_looks, int *n_dropped,
    char *notes, size_t notes_size)
{
    *n_looks = 0;
    *n_dropped = 0;
    const char *start = answer ? strchr(answer, '{') : 0;
    const char *end = answer ? strrchr(answer, '}') : 0;
    cJSON *root = start && end > start ? cJSON_ParseWithLength(start, (size_t) (end - start + 1)) : 0;
    if (!root) {
        return SCREENS_ANSWER_INVALID;
    }
    screens_answer result = SCREENS_ANSWER_INVALID;
    const cJSON *orders = cJSON_GetObjectItemCaseSensitive(root, "orders");
    const cJSON *look = cJSON_GetObjectItemCaseSensitive(root, "look");
    if (!look) {
        look = cJSON_GetObjectItemCaseSensitive(root, "looks");
    }
    if (cJSON_IsArray(orders)) {
        result = SCREENS_ANSWER_ORDERS;
    } else if (cJSON_IsArray(look) || cJSON_IsString(look)) {
        result = SCREENS_ANSWER_LOOK;
        const cJSON *item;
        cJSON *single = cJSON_IsString(look) ? cJSON_CreateArray() : 0;
        if (single) {
            cJSON_AddItemToArray(single, cJSON_CreateString(look->valuestring));
            look = single;
        }
        cJSON_ArrayForEach(item, look) {
            char text[160];
            if (cJSON_IsString(item)) {
                snprintf(text, sizeof(text), "%s", item->valuestring);
            } else if (cJSON_IsObject(item)) {
                object_to_text(item, text, sizeof(text));
            } else {
                (*n_dropped)++;
                continue;
            }
            if (*n_looks >= max) {
                (*n_dropped)++;
                note(notes, notes_size, "- not opened, past %d screens a look: %s\n", max, text);
                continue;
            }
            char error[160];
            if (screens_parse_look(text, &looks[*n_looks], error, sizeof(error))) {
                (*n_looks)++;
            } else {
                (*n_dropped)++;
                note(notes, notes_size, "- not opened: %s\n", error);
            }
        }
        cJSON_Delete(single);
    }
    cJSON_Delete(root);
    return result;
}

const char *screens_menu(void)
{
    return
        "SCREENS you can open (a look). Each is what the player sees on that screen, as text:\n"
        "- \"housing\": what each group of houses needs next to grow (from their info panels), the cheapest fix with its "
        "cost, and where they stand; houses that will decline first.\n"
        "- \"risk\": the buildings whose fire risk or damage is building up, worst first, URGENT ones marked, and the fix.\n"
        "- \"supply\": each good from raw material to market: producers, workshops idle for lack of raw material, stock, "
        "markets that have it, trade, and which goods houses use.\n"
        "- Advisors: \"labour\", \"military\", \"imperial\" (Caesar's requests, favour, salary), \"ratings\" (with the "
        "advisor's reasons and the scenario's targets), \"trade\" (each good: stock, made, used, trade setting), "
        "\"population\", \"health\", \"education\", \"entertainment\", \"religion\", \"finance\" (income and spending), "
        "\"chief\".\n"
        "- Overlays over a rectangle of the map: \"overlay <name> x1 y1 x2 y2\" (at most 40x40 tiles; without a "
        "rectangle, the middle of the city). Names: water, fire, damage, crime, desirability, tax, problems, "
        "temple_ceres, temple_neptune, temple_mercury, temple_mars, temple_venus, religion, market, school, "
        "library, academy, barber, bathhouse, doctor, hospital, theater, amphitheater, colosseum, hippodrome, "
        "entertainment, education, health, roads (which belong to the city's network), fit_NAME (where a building fits).\n"
        "- \"map x1 y1 x2 y2\": that rectangle of the text map, one letter a tile.\n"
        "- \"building x y\": what right-clicking that tile shows (a house: people, level, what it lacks to grow or why "
        "it will decline, the services that reach it; a workplace: workers, risks, stock).\n"
        "- \"stores\": every warehouse and granary with its contents and orders; \"stores x y\" one of them.\n"
        "- \"sites NAME [x y]\": the plots where the game would accept that building (near x y if given): ready now, "
        "needing a road, or after clearing trees, with the road, warehouse and houses near each.\n"
        "- \"chain GOOD\": one good step by step: producers, workshops (workers, road, raw stock, production, whether "
        "a warehouse on its road network takes what it makes), warehouses, markets.\n"
        "- \"why NAME x y\": why the house at (or nearest) x y lacks that service, the first broken link: BUILD (none "
        "reaches it by road), WORKERS, STOCK (market without food, a granary on its roads has some), GROW (no food "
        "there either) or OK.\n"
        "- \"idle\": every service, producer and workshop that cannot do its job, and why.\n"
        "- \"routes\": the empire map: each trade city, open or not and its cost, what it buys and sells and how "
        "much a year, and the prices.\n";
}
