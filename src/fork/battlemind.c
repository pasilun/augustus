#include "fork/battlemind.h"

#include "building/building.h"
#include "building/construction.h"
#include "cJSON/cJSON.h"
#include "city/view.h"
#include "core/calc.h"
#include "core/encoding.h"
#include "core/file.h"
#include "figure/formation.h"
#include "fork/attack.h"
#include "fork/battlebench.h"
#include "fork/defence.h"
#include "fork/features.h"
#include "fork/opponent_state.h"
#include "fork/raid.h"
#include "fork/visit.h"
#include "game/state.h"
#include "game/time.h"
#include "graphics/graphics.h"
#include "graphics/renderer.h"
#include "graphics/text.h"
#include "graphics/window.h"
#include "map/building.h"
#include "map/grid.h"
#include "map/terrain.h"
#include "spng/spng.h"
#include "widget/city/draw.h"
#include "window/city.h"

#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define FIRST_LOOK 100 // ticks: day 2
#define BETWEEN 200 // four days
#define FIGHTING 100 // two days, once anybody fights
#define MAX_LOOKS 24 // in the war, and 14 in a battle to play; as in battle_mind.py
#define DUEL_LOOKS 20 // as in battle_mind.py
#define LOOKS (war.on ? MAX_LOOKS : fork_battlemind_both() ? DUEL_LOOKS : 14)
#define PATIENCE 150 // seconds that the game waits for two minds: each may try twice
#define FAR 300 // six days between two looks while the armies are far apart
#define PLACES 5
#define EVERY 13 // ticks between two looks at the answers
#define LATE 600 // in the war: twelve days after a look nobody follows its answer any more
#define HOLD 1200 // and its orders last 24 days, so that they don't lapse while the next answer is on its way
#define GAP 400 // a jump this long is another game

static const char *const LAYOUTS[] = { "column", "line", "line", "single line", "single line", "tortoise", "mop up", "at rest" };

static struct {
    int looks; // written so far
    int last_look; // tick
    int read[MAX_LOOKS + 1];
    int carried_out; // the newest answer that was followed
    int tick_of[MAX_LOOKS + 1];
    int unreadable; // so was the newest answer
    char last[FORK_BATTLE_GROUPS][40]; // orders, as the mind gave them
    int tile_width; // in the last picture
    int seen[2][FORK_BATTLE_GROUPS]; // in the picture: his own groups, the enemy's
    int at[FORK_BATTLE_GROUPS][2]; // its groups in the last picture, pixels
    fork_defence_place places[MAX_LOOKS + 1][PLACES]; // that each look offered, A to E
    int place_count[MAX_LOOKS + 1];
} minds[2];

static int second; // the second mind of a battle of two is meant, not the first
#define mind minds[second]

static struct { // the newest answer, for a developer's display
    int day; // of the look it answers
    char he[300];
    char why[400];
    char orders[600];
} thoughts;

static struct { // a look on its way to the disk: a thread writes it, so that the game doesn't stop for the picture
    pthread_t thread;
    int busy;
    color_t *pixels;
    int width, height;
    char *text;
    color_t *map;
    int map_width, map_height;
    char map_picture[FILE_NAME_MAX + 20];
    char picture[FILE_NAME_MAX + 20], look[FILE_NAME_MAX + 20], temporary[FILE_NAME_MAX + 20];
} writing;

static struct {
    int on;
    int side; // his: 0 the legions, 1 the attackers
    int start, last, last_look; // the game's ticks
    int leads;
    int idle; // nobody to fight now: no looks
    int near; // one picture shows both sides
    int men[2]; // his, the enemy's
    int buildings; // that stood when it began
    FILE *log;
    char folder[FILE_NAME_MAX];
} war;

static const char *folder(void)
{
    const char *path = getenv(second ? "FORK_PLAYBATTLE_MIND2" : "FORK_PLAYBATTLE_MIND");
    return war.on ? war.folder : path && *path ? path : 0;
}

int fork_battlemind_on(void)
{
    return !war.on && folder() != 0;
}

int fork_battlemind_both(void)
{
    const char *path = getenv("FORK_PLAYBATTLE_MIND2");
    return fork_battlemind_on() && path && *path;
}

static const char *kind_name(int type)
{
    switch (type) {
        case FIGURE_FORT_LEGIONARY: return "legionaries";
        case FIGURE_FORT_INFANTRY: return "infantry";
        case FIGURE_FORT_JAVELIN: return "javelins";
        case FIGURE_FORT_MOUNTED: return "horsemen";
        default: return "archers";
    }
}

static int kind_from(const char *name) // 0: any
{
    static const int TYPES[] = { FIGURE_FORT_LEGIONARY, FIGURE_FORT_INFANTRY, FIGURE_FORT_JAVELIN, FIGURE_FORT_MOUNTED, FIGURE_FORT_ARCHER };
    for (int i = 0; name && i < 5; i++) {
        if (!strcmp(name, kind_name(TYPES[i]))) {
            return TYPES[i];
        }
    }
    return 0;
}

static int write_png(const char *path, const color_t *pixels, int width, int height)
{
    unsigned char *rgb = malloc((size_t) width * height * 3);
    FILE *file = 0;
    int ok = rgb && (file = fopen(path, "wb"));
    if (ok) {
        for (int i = 0; i < width * height; i++) {
            rgb[i * 3] = COLOR_COMPONENT(pixels[i], COLOR_BITSHIFT_RED);
            rgb[i * 3 + 1] = COLOR_COMPONENT(pixels[i], COLOR_BITSHIFT_GREEN);
            rgb[i * 3 + 2] = COLOR_COMPONENT(pixels[i], COLOR_BITSHIFT_BLUE);
        }
        spng_ctx *ctx = spng_ctx_new(SPNG_CTX_ENCODER);
        struct spng_ihdr head = { .width = width, .height = height, .bit_depth = 8, .color_type = SPNG_COLOR_TYPE_TRUECOLOR };
        spng_set_option(ctx, SPNG_IMG_COMPRESSION_LEVEL, 1);
        ok = !spng_set_png_file(ctx, file) && !spng_set_ihdr(ctx, &head) &&
            !spng_encode_image(ctx, rgb, (size_t) width * height * 3, SPNG_FMT_PNG, SPNG_ENCODE_FINALIZE);
        spng_ctx_free(ctx);
    }
    if (file) {
        ok = !fclose(file) && ok;
    }
    free(rgb);
    return ok;
}

static void *write_files(void *unused)
{
    FILE *file = 0;
    if ((!writing.map || (write_png(writing.temporary, writing.map, writing.map_width, writing.map_height) &&
        !rename(writing.temporary, writing.map_picture))) &&
        (!writing.pixels || (write_png(writing.temporary, writing.pixels, writing.width, writing.height) &&
        !rename(writing.temporary, writing.picture))) && (file = fopen(writing.temporary, "w"))) {
        int ok = fprintf(file, "%s\n", writing.text) > 0;
        if (!fclose(file) && ok) {
            rename(writing.temporary, writing.look); // the look comes last: the mind waits for it
        }
    }
    return 0;
}

static void finish_writing(void)
{
    if (writing.busy) {
        pthread_join(writing.thread, 0);
    }
    free(writing.pixels);
    free(writing.map);
    free(writing.text);
    memset(&writing, 0, sizeof(writing));
}

// The map alone, between two frames: the game draws the player's own view again before anything is shown to him.
static int take_picture(int own)
{
    int sum_u = 0, sum_v = 0, sides = war.on ? fork_battlebench_war_middle(own, &sum_u, &sum_v) : 0;
    for (int side = 0; side < 2 && !war.on; side++) {
        fork_battlebench_group_info g;
        int u = 0, v = 0, men = 0;
        for (int i = 0; fork_battlebench_group(side, i, &g); i++) {
            if (!g.broken) {
                u += g.u * g.men;
                v += g.v * g.men;
                men += g.men;
            }
        }
        if (men) {
            sum_u += u / men;
            sum_v += v / men;
            sides++;
        }
    }
    if (!sides) {
        return 0;
    }
    int camera_x, camera_y, x, y, width, height;
    int scale = city_view_get_scale(), selected = formation_get_selected();
    city_view_get_camera_in_pixels(&camera_x, &camera_y);
    city_view_get_viewport(&x, &y, &width, &height);
    int wide = 135000 / (width > 0 ? width : 1), high = 80000 / (height > 0 ? height : 1); // as the player's view at the start
    int overlay = game_state_overlay(), commands = fork_attack_player_commands();
    formation_set_selected(0);
    game_state_set_overlay(OVERLAY_NONE);
    fork_attack_set_player_commands(1); // nor those of the legions: their standards are drawn with the men
    fork_attack_hide_own(1); // without the flags that show where he has sent his men
    city_view_set_scale(calc_bound(((wide > high ? wide : high) + 9) / 10 * 10, 100, 200));
    city_view_go_to_grid_offset(fork_battlebench_tile(sum_u / sides, sum_v / sides));
    graphics_set_clip_rectangle(x, y, width, height);
    map_tile nowhere = { 0 };
    city_draw(0, 0, &nowhere, 0);
    graphics_reset_clip_rectangle();
    int left, top, percent = city_view_get_scale();
    city_view_get_camera_in_pixels(&left, &top);
    mind.tile_width = 60 * 100 / percent;
    fork_battlebench_group_info g;
    for (int whose = 0; whose < 2; whose++) {
        for (int i = 0; i < FORK_BATTLE_GROUPS && fork_battlebench_group(whose ? !own : own, i, &g); i++) {
            int column, row, at[2];
            city_view_grid_offset_to_xy_view(fork_battlebench_tile(g.u, g.v), &column, &row);
            at[0] = (column * 60 + (row & 1 ? 0 : 30) - left) * 100 / percent;
            at[1] = (row * 15 - top + y) * 100 / percent - y;
            mind.seen[whose][i] = !war.on || (at[0] >= 0 && at[1] >= 0 && at[0] < width && at[1] < height);
            if (!whose) {
                memcpy(mind.at[i], at, sizeof(at));
            }
        }
    }
    writing.width = width;
    writing.height = height;
    writing.pixels = malloc(sizeof(color_t) * width * height);
    int ok = writing.pixels && graphics_renderer()->save_screen_buffer(writing.pixels, x, y, width, height, width);
    fork_attack_hide_own(0);
    formation_set_selected(selected);
    game_state_set_overlay(overlay);
    fork_attack_set_player_commands(commands);
    city_view_set_scale(scale);
    city_view_set_camera_from_pixel_position(camera_x, camera_y);
    window_request_refresh();
    return ok;
}

#define RGB(r, g, b) ((color_t) (0xffu << COLOR_BITSHIFT_ALPHA | (r) << COLOR_BITSHIFT_RED | (g) << COLOR_BITSHIFT_GREEN | (b) << COLOR_BITSHIFT_BLUE))

static color_t tile_color(int x, int y)
{
    int offset = map_grid_offset(x, y), terrain = map_terrain_get(offset);
    if (terrain & TERRAIN_WALL_OR_GATEHOUSE) {
        return RGB(20, 20, 20);
    } else if (terrain & TERRAIN_BUILDING) {
        return building_get(map_building_at(offset))->house_size ? RGB(240, 200, 80) : RGB(165, 115, 70);
    } else if (terrain & TERRAIN_WATER) {
        return RGB(60, 105, 205);
    } else if (terrain & (TERRAIN_TREE | TERRAIN_ROCK | TERRAIN_SHRUB)) {
        return RGB(50, 90, 45);
    } else if (terrain & TERRAIN_RUBBLE) {
        return RGB(115, 105, 100);
    } else if (terrain & (TERRAIN_ROAD | TERRAIN_HIGHWAY)) {
        return RGB(222, 212, 190);
    }
    return terrain & (TERRAIN_GARDEN | TERRAIN_AQUEDUCT) ? RGB(110, 150, 90) : RGB(165, 210, 130);
}

static void fill(int x, int y, int width, int height, color_t color)
{
    for (int i = 0; i < width * height; i++) {
        int to_x = x + i % width, to_y = y + i / width;
        if (to_x >= 0 && to_y >= 0 && to_x < writing.map_width && to_y < writing.map_height) {
            writing.map[to_y * writing.map_width + to_x] = color;
        }
    }
}

// a marker with up to two signs, 0 to 9 and A to E
static void mark(int x, int y, int size, color_t color, const char *signs)
{
    static const int SIGNS[] = { 075557, 026227, 071747, 071717, 055711, 074717, 074757, 071111, 075757, 075717, // three wide, five high
        075755, 065656, 074447, 065556, 074647 };
    int count = (int) strlen(signs), wide = count ? count * 8 + 4 : 10;
    x = x * size + size / 2;
    y = y * size + size / 2;
    fill(x - wide / 2 - 1, y - 8, wide + 2, 16, RGB(255, 255, 255));
    fill(x - wide / 2, y - 7, wide, 14, color);
    for (int i = 0; i < count; i++) {
        int sign = SIGNS[signs[i] >= 'A' ? 10 + signs[i] - 'A' : signs[i] - '0'];
        for (int bit = 0; bit < 15; bit++) {
            if (sign >> (14 - bit) & 1) {
                fill(x - wide / 2 + 3 + i * 8 + bit % 3 * 2, y - 5 + bit / 3 * 2, 2, 2, RGB(255, 255, 255));
            }
        }
    }
}

// the whole city from above, north at the top: what a player sees by scrolling about
static void draw_map(int own, int n)
{
    int width = map_grid_width(), height = map_grid_height(), size = calc_bound(800 / (width > 0 ? width : 1), 3, 8);
    writing.map_width = width * size;
    writing.map_height = height * size;
    writing.map = malloc(sizeof(color_t) * writing.map_width * writing.map_height);
    if (!writing.map) {
        return;
    }
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            fill(x * size, y * size, size, size, tile_color(x, y));
        }
    }
    for (int i = 20; i < width || i < height; i += 20) {
        fill(i * size, 0, 1, writing.map_height, RGB(90, 90, 90));
        fill(0, i * size, writing.map_width, 1, RGB(90, 90, 90));
    }
    for (int i = 0; i < mind.place_count[n]; i++) {
        char sign[2] = { (char) ('A' + i), 0 };
        mark(mind.places[n][i].x, mind.places[n][i].y, size, RGB(150, 40, 160), sign);
    }
    fork_battlebench_group_info g;
    for (int whose = 1; whose >= 0; whose--) { // his own on top
        for (int i = 0; fork_battlebench_group(whose ? !own : own, i, &g); i++) {
            if (g.men && !g.broken) {
                int offset = fork_battlebench_tile(g.u, g.v);
                char sign[8] = "";
                if (!whose) {
                    snprintf(sign, sizeof(sign), "%d", i + 1);
                }
                mark(map_grid_offset_to_x(offset), map_grid_offset_to_y(offset), size, whose ? RGB(30, 60, 220) : RGB(205, 30, 30), sign);
            }
        }
    }
}

static void add_tile(cJSON *to, int x, int y)
{
    cJSON_AddItemToObject(to, "at_tile", cJSON_CreateIntArray((int[]) { x, y }, 2));
}

static void add_places(cJSON *root, int n)
{
    cJSON *list = cJSON_AddArrayToObject(root, "places");
    for (int i = 0; i < mind.place_count[n]; i++) {
        const fork_defence_place *p = &mind.places[n][i];
        char name[2] = { (char) ('A' + i), 0 };
        cJSON *place = cJSON_CreateObject();
        cJSON_AddStringToObject(place, "place", name);
        add_tile(place, p->x, p->y);
        cJSON_AddNumberToObject(place, "open_percent", p->open);
        cJSON_AddNumberToObject(place, "tiles_from_houses", p->from_houses);
        cJSON_AddNumberToObject(place, "enemy_there_in_days", p->enemy_days);
        cJSON_AddNumberToObject(place, "your_farthest_group_in_days", p->own_days);
        cJSON_AddItemToArray(list, place);
    }
}

static int count_buildings(void)
{
    int count = 0;
    for (int i = 1; i < building_count(); i++) {
        count += building_get(i)->state == BUILDING_STATE_IN_USE;
    }
    return count;
}

static void write_look(int tick, int side, FILE *log)
{
    fork_battlebench_group_info g;
    int n = mind.looks + 1;
    finish_writing(); // the last one, long done
    snprintf(writing.temporary, sizeof(writing.temporary), "%s/look.tmp", folder());
    snprintf(writing.picture, sizeof(writing.picture), "%s/%d.png", folder(), n);
    snprintf(writing.look, sizeof(writing.look), "%s/%d.json", folder(), n);
    snprintf(writing.map_picture, sizeof(writing.map_picture), "%s/%d.map.png", folder(), n);
    int defends = war.on && !side, pictured = !defends || war.near, ok = 1;
    memset(mind.seen, 0, sizeof(mind.seen));
    if (pictured) {
        ok = take_picture(side);
    }
    if (defends) {
        mind.place_count[n] = fork_defence_places(mind.places[n], PLACES);
        draw_map(side, n);
        ok = ok && writing.map;
    }
    cJSON *root = cJSON_CreateObject();
    cJSON_AddNumberToObject(root, "look", n);
    cJSON_AddNumberToObject(root, "day", tick / 50);
    if (war.on) {
        cJSON_AddStringToObject(root, "you", side ? "attack his city" : "defend your city");
        int lost = war.buildings - count_buildings();
        if (!side) {
            cJSON_AddNumberToObject(root, "buildings_lost", lost > 0 ? lost : 0);
        }
    }
    if (fork_battlemind_both()) {
        cJSON_AddStringToObject(root, "you", side ? "blue on the field" : "red on the field");
    }
    cJSON_AddNumberToObject(root, "tile_pixels", mind.tile_width);
    if (defends) {
        cJSON_AddBoolToObject(root, "armies_near", war.near);
        add_places(root, n);
    }
    cJSON *own = cJSON_AddArrayToObject(root, "your_groups");
    for (int i = 0; fork_battlebench_group(side, i, &g); i++) {
        const formation *m = formation_get(g.id);
        cJSON *group = cJSON_CreateObject();
        cJSON_AddNumberToObject(group, "group", i + 1);
        cJSON_AddStringToObject(group, "kind", kind_name(g.kind));
        cJSON_AddNumberToObject(group, "men", g.men);
        cJSON_AddNumberToObject(group, "morale", m->morale);
        cJSON_AddNumberToObject(group, "fighting", g.fighting);
        cJSON_AddBoolToObject(group, "broken", g.broken);
        cJSON_AddStringToObject(group, "formation", m->layout >= 0 && m->layout < 8 ? LAYOUTS[m->layout] : "?");
        cJSON_AddStringToObject(group, "last_order", mind.last[i][0] ? mind.last[i] : "none");
        if (g.men && !g.broken && mind.seen[0][i]) {
            cJSON_AddItemToObject(group, "at_pixel", cJSON_CreateIntArray(mind.at[i], 2));
        }
        if (defends && g.men && !g.broken) {
            int offset = fork_battlebench_tile(g.u, g.v);
            add_tile(group, map_grid_offset_to_x(offset), map_grid_offset_to_y(offset));
        }
        cJSON_AddItemToArray(own, group);
    }
    cJSON *enemies = cJSON_AddArrayToObject(root, defends ? "enemy_groups" : "enemy_in_view");
    for (int i = 0; fork_battlebench_group(!side, i, &g); i++) {
        if (g.men && !g.broken && (defends || mind.seen[1][i])) {
            cJSON *group = cJSON_CreateObject();
            cJSON_AddStringToObject(group, "kind", kind_name(g.kind));
            cJSON_AddNumberToObject(group, "about_men", g.men < 4 ? g.men : (g.men + 2) / 4 * 4);
            if (defends) {
                int offset = fork_battlebench_tile(g.u, g.v);
                add_tile(group, map_grid_offset_to_x(offset), map_grid_offset_to_y(offset));
            }
            cJSON_AddItemToArray(enemies, group);
        }
    }
    writing.text = cJSON_Print(root);
    ok = writing.busy = ok && writing.text && !pthread_create(&writing.thread, 0, write_files, 0);
    cJSON_Delete(root);
    mind.looks = n;
    mind.last_look = mind.tick_of[n] = tick;
    fprintf(log, "{\"day\":%.1f,\"tick\":%d,\"what\":\"his look\",\"look\":%d,\"written\":%d}\n", tick / 50.0, tick, n, ok);
    fflush(log);
}

static void log_answer(FILE *log, int tick, int n, int group, const char *order, const char *result)
{
    fprintf(log, "{\"day\":%.1f,\"tick\":%d,\"what\":\"his order\",\"look\":%d,\"group\":%d,\"order\":\"%s\",\"result\":\"%s\"}\n",
        tick / 50.0, tick, n, group, order, result);
    fflush(log);
}

static void note_order(const char *text)
{
    size_t used = strlen(thoughts.orders);
    snprintf(thoughts.orders + used, sizeof(thoughts.orders) - used, "%s%s", used ? "; " : "", text);
}

static void note_answer(int n, const cJSON *answer)
{
    const char *he = cJSON_GetStringValue(cJSON_GetObjectItem(answer, "he")), *why = cJSON_GetStringValue(cJSON_GetObjectItem(answer, "why"));
    memset(&thoughts, 0, sizeof(thoughts));
    thoughts.day = mind.tick_of[n] / 50;
    snprintf(thoughts.he, sizeof(thoughts.he), "%s", he ? he : "");
    snprintf(thoughts.why, sizeof(thoughts.why), "%s", why ? why : "");
}

static void log_reading(FILE *log, int tick, int n, const cJSON *answer)
{
    const char *he = cJSON_GetStringValue(cJSON_GetObjectItem(answer, "he")), *why = cJSON_GetStringValue(cJSON_GetObjectItem(answer, "why"));
    if (!he && !why) {
        return;
    }
    cJSON *line = cJSON_CreateObject();
    cJSON_AddNumberToObject(line, "day", tick / 5 / 10.0);
    cJSON_AddNumberToObject(line, "tick", tick);
    cJSON_AddStringToObject(line, "what", "his reading");
    cJSON_AddNumberToObject(line, "look", n);
    cJSON_AddStringToObject(line, "he", he ? he : "");
    cJSON_AddStringToObject(line, "why", why ? why : "");
    char *text = cJSON_PrintUnformatted(line);
    fprintf(log, "%s\n", text);
    free(text);
    cJSON_Delete(line);
}

// where "go" leads: a place of that look by its letter, or a tile [x, y]
static int find_tile(const cJSON *order, int n, int *x, int *y)
{
    const cJSON *to = cJSON_GetObjectItem(order, "to");
    const char *name = cJSON_GetStringValue(to);
    if (name && name[0] >= 'A' && name[0] < 'A' + mind.place_count[n] && !name[1]) {
        *x = mind.places[n][name[0] - 'A'].x;
        *y = mind.places[n][name[0] - 'A'].y;
        return 1;
    }
    const cJSON *first = cJSON_GetArrayItem(to, 0), *second = cJSON_GetArrayItem(to, 1);
    if (!cJSON_IsArray(to) || !cJSON_IsNumber(first) || !cJSON_IsNumber(second)) {
        return 0;
    }
    *x = first->valueint;
    *y = second->valueint;
    return 1;
}

static void carry_out(const cJSON *order, int n, int tick, int side, FILE *log)
{
    static const char *const ORDERS[] = { "line", "column", "attack", "back", "behind", "go" };
    const char *what = cJSON_GetStringValue(cJSON_GetObjectItem(order, "do"));
    const char *target = cJSON_GetStringValue(cJSON_GetObjectItem(order, "target"));
    const cJSON *number = cJSON_GetObjectItem(order, "group");
    int group = cJSON_IsNumber(number) && number->valuedouble >= 1 && number->valuedouble <= FORK_BATTLE_GROUPS ? number->valueint : 0;
    int chosen = -1, kind = kind_from(target);
    for (int i = 0; what && i < (war.on && !side ? 6 : 5); i++) {
        chosen = strcmp(what, ORDERS[i]) ? chosen : i;
    }
    if (chosen < 0 || !group) {
        log_answer(log, tick, n, group, "?", "ignored: no such order or group");
        return;
    }
    char text[40];
    snprintf(text, sizeof(text), "%s%s%s", ORDERS[chosen], chosen == 2 ? " " : "", chosen == 2 ? kind ? kind_name(kind) : "any" : "");
    int x = 0, y = 0;
    if (chosen == 5 && !find_tile(order, n, &x, &y)) {
        log_answer(log, tick, n, group, text, "ignored: no such place");
        return;
    }
    if (chosen == 5 && !fork_defence_outside(x, y)) { // men can't form up between houses: the nearest place outside instead
        int nearest = 999, to_x = x, to_y = y;
        for (int i = 0; i < mind.place_count[n]; i++) {
            const fork_defence_place *p = &mind.places[n][i];
            if (calc_maximum_distance(x, y, p->x, p->y) < nearest) {
                nearest = calc_maximum_distance(x, y, p->x, p->y);
                to_x = p->x;
                to_y = p->y;
            }
        }
        x = to_x;
        y = to_y;
    }
    if (chosen == 5) {
        snprintf(text, sizeof(text), "go to %d,%d", x, y);
    }
    if (!(chosen == 5 ? fork_battlebench_mind_go(side, group - 1, x, y) :
        fork_battlebench_mind_order(side, group - 1, FORK_BATTLE_LINE + chosen, kind))) {
        log_answer(log, tick, n, group, text, "ignored: no such group, or it is out of the battle");
        return;
    }
    snprintf(mind.last[group - 1], sizeof(mind.last[0]), "%s", text);
    log_answer(log, tick, n, group, text, "given");
    fork_battlebench_group_info g;
    if (fork_battlebench_group(side, group - 1, &g)) {
        char line[80];
        snprintf(line, sizeof(line), "%d %s: %s", group, kind_name(g.kind), text);
        note_order(line);
    }
}

static void read_answers(int tick, int side, FILE *log)
{
    for (int n = mind.looks; n > 0; n--) { // the newest first; an answer to an older look comes too late then
        char path[600];
        static char text[8000];
        if (mind.read[n]) {
            continue;
        }
        snprintf(path, sizeof(path), "%s/%d.answer.json", folder(), n);
        FILE *file = fopen(path, "rb");
        if (!file) {
            continue;
        }
        text[fread(text, 1, sizeof(text) - 1, file)] = 0;
        fclose(file);
        mind.read[n] = 1;
        if (n < mind.carried_out || (war.on && tick - mind.tick_of[n] > LATE)) {
            log_answer(log, tick, n, 0, "", "ignored: too late");
            continue;
        }
        cJSON *root = cJSON_Parse(text);
        const cJSON *orders = cJSON_GetObjectItem(root, "orders"), *order;
        if (cJSON_IsArray(orders)) {
            mind.carried_out = n;
            mind.unreadable = 0;
            log_reading(log, tick, n, root);
            note_answer(n, root);
            if (!cJSON_GetArraySize(orders)) {
                log_answer(log, tick, n, 0, "", "nothing new");
            }
            cJSON_ArrayForEach(order, orders) {
                carry_out(order, n, tick, side, log);
            }
        } else {
            mind.unreadable = 1;
            log_answer(log, tick, n, 0, "", "ignored: can't be read");
        }
        cJSON_Delete(root);
    }
}

void fork_battlemind_look(int tick, int side, FILE *log)
{
    read_answers(tick, side, log);
    int fighting = 0;
    fork_battlebench_group_info g;
    for (int i = 0; fork_battlebench_group(side, i, &g); i++) {
        fighting += g.fighting;
    }
    int due = mind.looks ? mind.last_look + (fighting ? FIGHTING : war.on && !war.near ? FAR : BETWEEN) : FIRST_LOOK;
    if (war.on && mind.looks && !mind.read[mind.looks]) { // one question at a time, so that each answer is to the newest look
        due = mind.last_look + LATE;
    }
    if (mind.looks < LOOKS && tick >= due && (window_is(WINDOW_CITY) || window_is(WINDOW_CITY_MILITARY))) {
        write_look(tick, side, log);
    }
}

void fork_battlemind_look_both(int tick, int side, FILE *log)
{
    static FILE *logs[2];
    int fighting = 0, answered = 0;
    fork_battlebench_group_info g;
    for (int i = 0; i < 2 * FORK_BATTLE_GROUPS; i++) {
        fighting += fork_battlebench_group(i / FORK_BATTLE_GROUPS, i % FORK_BATTLE_GROUPS, &g) && g.fighting;
    }
    second = 0;
    if (mind.looks >= LOOKS || tick < (mind.looks ? mind.last_look + (fighting ? FIGHTING : BETWEEN) : FIRST_LOOK) ||
        !(window_is(WINDOW_CITY) || window_is(WINDOW_CITY_MILITARY))) {
        return;
    }
    for (second = 0; second < 2; second++) {
        char path[FILE_NAME_MAX + 20];
        snprintf(path, sizeof(path), "%s/log.jsonl", folder());
        logs[second] = logs[second] ? logs[second] : fopen(path, "w");
        write_look(tick, second ? !side : side, logs[second] ? logs[second] : log);
        finish_writing();
    }
    for (int i = 0; i < PATIENCE * 20 && answered < 2; i++) {
        answered = 0;
        for (second = 0; second < 2; second++) {
            char path[FILE_NAME_MAX + 20];
            struct stat there;
            snprintf(path, sizeof(path), "%s/%d.answer.json", folder(), mind.looks);
            answered += !stat(path, &there);
        }
        if (answered < 2) {
            usleep(50000);
        }
    }
    for (second = 0; second < 2; second++) {
        read_answers(tick, second ? !side : side, logs[second] ? logs[second] : log);
    }
    second = 0;
}

// ---- the war between the cities ----

static int now(void)
{
    return (game_time_total_months() * 16 + game_time_day()) * 50 + game_time_tick();
}

static int his_side(void) // -1: he has no battle
{
    if (!fork_features.opponent_leads || fork_raid_is_raid()) {
        return -1;
    }
    return fork_visit_active() ? 0 : fork_opponent.phase == FORK_OPPONENT_HERE && !fork_opponent.leaving ? 1 : -1;
}

static void log_leader(int leads)
{
    if (war.leads != leads) {
        war.leads = leads;
        int tick = now() - war.start;
        fprintf(war.log, "{\"day\":%.1f,\"tick\":%d,\"what\":\"%s\"}\n", tick / 50.0, tick, leads ? "the mind leads" : "code leads");
        fflush(war.log);
    }
}

static void release(void)
{
    if (war.leads) {
        fork_battlebench_war_release();
        memset(mind.last, 0, sizeof(mind.last));
        log_leader(0);
    }
}

static void begin_war(int side)
{
    char name[40], path[FILE_NAME_MAX];
    int u, v, n = 1;
    fork_battlebench_war_begin(side);
    if (!fork_battlebench_war_middle(side, &u, &v) || (side && !fork_battlebench_war_near(side))) {
        return; // the defender leads from the moment they come, the attacker once he is near
    }
    do {
        snprintf(name, sizeof(name), "battle-%d", n++);
        fork_visit_path(name, path);
    } while (mkdir(path, 0755) && n < 1000);
    memset(&mind, 0, sizeof(mind));
    snprintf(war.folder, sizeof(war.folder), "%s", path);
    snprintf(name, sizeof(name), "battle-%d/log.jsonl", n - 1);
    war.log = fopen(fork_visit_path(name, path), "w");
    war.on = war.log != 0;
    war.leads = 0;
    war.start = now() - FIRST_LOOK; // the first look is at once
    war.buildings = count_buildings();
    memset(&thoughts, 0, sizeof(thoughts));
}

static void end_war(void)
{
    finish_writing();
    if (war.on) {
        release();
        fprintf(war.log, "{\"day\":%.1f,\"what\":\"over\",\"his_men\":%d,\"enemy_men\":%d}\n", (war.last - war.start) / 50.0,
            war.men[0], war.men[1]); // another city may be open by now
        fclose(war.log);
    }
    memset(&war, 0, sizeof(war));
}

void fork_battlemind_on_frame(void)
{
    int side = his_side(), tick = now(), u, v;
    if ((war.on || war.last) && (side != war.side || tick < war.last || tick > war.last + GAP)) { // over, or another game was loaded
        end_war();
    }
    if (side < 0 || tick < war.last_look + EVERY) {
        return;
    }
    war.side = side;
    war.last = war.last_look = tick;
    if (!war.on) {
        begin_war(side);
    }
    if (!war.on) {
        return;
    }
    war.men[0] = fork_battlebench_men(side, 0);
    war.men[1] = fork_battlebench_men(!side, 0);
    war.idle = !fork_battlebench_war_middle(side, &u, &v);
    war.near = !war.idle && fork_battlebench_war_near(side);
    war.idle |= side && !war.near;
    if (war.idle) {
        read_answers(tick - war.start, side, war.log); // else an answer would lie there until they meet again
        if (mind.carried_out && !mind.unreadable && tick - war.start - mind.tick_of[mind.carried_out] <= HOLD &&
            fork_battlebench_war_chase(side)) {
            log_leader(1); // an attack isn't called off because the enemy walked away
            return;
        }
        release(); // nobody to fight: code leads them on
        return;
    }
    if (!building_construction_type()) { // what the player is about to build would be in the picture
        struct timespec before, after;
        int looks = mind.looks;
        clock_gettime(CLOCK_MONOTONIC, &before);
        fork_battlemind_look(tick - war.start, side, war.log);
        clock_gettime(CLOCK_MONOTONIC, &after);
        if (mind.looks > looks) {
            fprintf(war.log, "{\"what\":\"took\",\"look\":%d,\"ms\":%.1f}\n", mind.looks,
                (after.tv_sec - before.tv_sec) * 1000 + (after.tv_nsec - before.tv_nsec) / 1000000.0);
        }
    } else {
        read_answers(tick - war.start, side, war.log);
    }
    if (mind.carried_out && !mind.unreadable && tick - war.start - mind.tick_of[mind.carried_out] <= HOLD) {
        log_leader(1);
        fork_battlebench_war_lead(side);
    } else {
        release();
    }
}

static int draw_part(const char *label, const char *words, int x, int y, int width, int measure)
{
    char text[700];
    static uint8_t encoded[700];
    snprintf(text, sizeof(text), "%s%s", label, words);
    encoding_from_utf8(text, encoded, sizeof(encoded));
    int height = text_measure_multiline(encoded, width, FONT_NORMAL_WHITE, 0) * 16 + 6;
    if (!measure) {
        text_draw_multiline(encoded, x, y, width, 0, FONT_NORMAL_WHITE, 0);
    }
    return height;
}

void fork_battlemind_draw(void)
{
    static int on = -1;
    if (on < 0) {
        const char *value = getenv("FORK_OPPONENT_THOUGHTS");
        on = value && !strcmp(value, "1");
    }
    if (!on || !war.on || !mind.looks) {
        return;
    }
    int x, y, width, height, waiting = !war.idle && !mind.read[mind.looks];
    city_view_get_viewport(&x, &y, &width, &height);
    width = calc_bound(width / 3, 260, 400);
    char head[200], seen[40];
    snprintf(head, sizeof(head), "Day %d. %s%s", (war.last - war.start) / 50, war.leads ? "The model leads." : "The code leads.",
        war.idle ? war.leads ? " The enemy is far off." : " No enemy near." : waiting ? " It is thinking about day " : mind.looks >= LOOKS ? " It has no looks left." : "");
    if (waiting) {
        size_t used = strlen(head);
        snprintf(head + used, sizeof(head) - used, "%d.", mind.tick_of[mind.looks] / 50);
    }
    snprintf(seen, sizeof(seen), "Saw on day %d: ", thoughts.day);
    const char *parts[][2] = { { "", head }, { seen, thoughts.he }, { "Why: ", thoughts.why },
        { war.leads ? "Orders: " : "Old orders, not followed now: ", *thoughts.orders ? thoughts.orders : "nothing new" } };
    int count = thoughts.day ? 4 : 1, high = 0;
    for (int pass = 1; pass >= 0; pass--) { // measured first, for the shade behind it
        int at = y + 16;
        for (int i = 0; i < count; i++) {
            at += draw_part(parts[i][0], parts[i][1], x + 16, at, width, pass);
        }
        if (pass) {
            high = at - y - 8;
            graphics_shade_rect(x + 8, y + 8, width + 16, high, 11);
        }
    }
}
