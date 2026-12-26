#include "fork/battlemind.h"

#include "cJSON/cJSON.h"
#include "city/view.h"
#include "core/calc.h"
#include "figure/formation.h"
#include "fork/attack.h"
#include "fork/battlebench.h"
#include "graphics/renderer.h"
#include "graphics/window.h"
#include "spng/spng.h"
#include "window/city.h"

#include <stdlib.h>
#include <string.h>

#define FIRST_LOOK 100 // ticks: day 2
#define BETWEEN 200 // four days
#define FIGHTING 100 // two days, once anybody fights
#define MAX_LOOKS 14

static const char *const LAYOUTS[] = { "column", "line", "line", "single line", "single line", "tortoise", "mop up", "at rest" };

static struct {
    int looks; // written so far
    int last_look; // tick
    int read[MAX_LOOKS + 1];
    int carried_out; // the newest answer that was followed
    char last[10][40]; // orders, as the mind gave them
    int tile_width; // in the last picture
    int at[10][2]; // its groups in the last picture, pixels
} mind;

static const char *folder(void)
{
    const char *path = getenv("FORK_PLAYBATTLE_MIND");
    return path && *path ? path : 0;
}

int fork_battlemind_on(void)
{
    return folder() != 0;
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

static int write_png(const char *path, int x, int y, int width, int height)
{
    color_t *pixels = malloc(sizeof(color_t) * width * height);
    unsigned char *rgb = malloc((size_t) width * height * 3);
    FILE *file = 0;
    int ok = pixels && rgb && graphics_renderer()->save_screen_buffer(pixels, x, y, width, height, width) && (file = fopen(path, "wb"));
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
    free(pixels);
    free(rgb);
    return ok;
}

// The map alone, between two frames: the game draws the player's own view again before anything is shown to him.
static int take_picture(const char *path, int own)
{
    int sum_u = 0, sum_v = 0, sides = 0;
    for (int side = 0; side < 2; side++) {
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
    int scale = city_view_get_scale(), selected = formation_get_selected(), commands = fork_attack_player_commands();
    city_view_get_camera_in_pixels(&camera_x, &camera_y);
    city_view_get_viewport(&x, &y, &width, &height);
    int wide = 135000 / (width > 0 ? width : 1), high = 80000 / (height > 0 ? height : 1); // as the player's view at the start
    formation_set_selected(0);
    fork_attack_set_player_commands(0); // without the flags that show where he has sent his men
    city_view_set_scale(calc_bound(((wide > high ? wide : high) + 9) / 10 * 10, 100, 200));
    city_view_go_to_grid_offset(fork_battlebench_tile(sum_u / sides, sum_v / sides));
    window_city_draw();
    int left, top, percent = city_view_get_scale();
    city_view_get_camera_in_pixels(&left, &top);
    mind.tile_width = 60 * 100 / percent;
    fork_battlebench_group_info g;
    for (int i = 0; i < 10 && fork_battlebench_group(own, i, &g); i++) {
        int column, row;
        city_view_grid_offset_to_xy_view(fork_battlebench_tile(g.u, g.v), &column, &row);
        mind.at[i][0] = (column * 60 + (row & 1 ? 0 : 30) - left) * 100 / percent;
        mind.at[i][1] = (row * 15 - top + y) * 100 / percent - y;
    }
    int ok = write_png(path, x, y, width, height);
    fork_attack_set_player_commands(commands);
    formation_set_selected(selected);
    city_view_set_scale(scale);
    city_view_set_camera_from_pixel_position(camera_x, camera_y);
    window_request_refresh();
    return ok;
}

static void write_look(int tick, int side, FILE *log)
{
    char path[600], temporary[600];
    fork_battlebench_group_info g;
    int n = mind.looks + 1;
    snprintf(temporary, sizeof(temporary), "%s/look.tmp", folder());
    snprintf(path, sizeof(path), "%s/%d.png", folder(), n);
    int ok = take_picture(temporary, side) && !rename(temporary, path);
    cJSON *root = cJSON_CreateObject();
    cJSON_AddNumberToObject(root, "look", n);
    cJSON_AddNumberToObject(root, "day", tick / 50);
    cJSON_AddNumberToObject(root, "tile_pixels", mind.tile_width);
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
        cJSON_AddStringToObject(group, "last_order", i < 10 && mind.last[i][0] ? mind.last[i] : "none");
        if (i < 10 && g.men && !g.broken) {
            cJSON_AddItemToObject(group, "at_pixel", cJSON_CreateIntArray(mind.at[i], 2));
        }
        cJSON_AddItemToArray(own, group);
    }
    cJSON *enemies = cJSON_AddArrayToObject(root, "enemy_in_view");
    for (int i = 0; fork_battlebench_group(!side, i, &g); i++) {
        if (g.men && !g.broken) {
            cJSON *group = cJSON_CreateObject();
            cJSON_AddStringToObject(group, "kind", kind_name(g.kind));
            cJSON_AddNumberToObject(group, "about_men", g.men < 4 ? g.men : (g.men + 2) / 4 * 4);
            cJSON_AddItemToArray(enemies, group);
        }
    }
    char *text = cJSON_Print(root);
    FILE *file = fopen(temporary, "w");
    if (file) {
        fprintf(file, "%s\n", text);
        fclose(file);
        snprintf(path, sizeof(path), "%s/%d.json", folder(), n);
        ok = !rename(temporary, path) && ok;
    } else {
        ok = 0;
    }
    free(text);
    cJSON_Delete(root);
    mind.looks = n;
    mind.last_look = tick;
    fprintf(log, "{\"day\":%.1f,\"tick\":%d,\"what\":\"his look\",\"look\":%d,\"written\":%d}\n", tick / 50.0, tick, n, ok);
    fflush(log);
}

static void log_answer(FILE *log, int tick, int n, int group, const char *order, const char *result)
{
    fprintf(log, "{\"day\":%.1f,\"tick\":%d,\"what\":\"his order\",\"look\":%d,\"group\":%d,\"order\":\"%s\",\"result\":\"%s\"}\n",
        tick / 50.0, tick, n, group, order, result);
    fflush(log);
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

static void carry_out(const cJSON *order, int n, int tick, int side, FILE *log)
{
    static const char *const ORDERS[] = { "line", "column", "attack", "back", "behind" };
    const char *what = cJSON_GetStringValue(cJSON_GetObjectItem(order, "do"));
    const char *target = cJSON_GetStringValue(cJSON_GetObjectItem(order, "target"));
    const cJSON *number = cJSON_GetObjectItem(order, "group");
    int group = cJSON_IsNumber(number) && number->valuedouble >= 1 && number->valuedouble <= 10 ? number->valueint : 0;
    int chosen = -1, kind = kind_from(target);
    for (int i = 0; what && i < 5; i++) {
        chosen = strcmp(what, ORDERS[i]) ? chosen : i;
    }
    if (chosen < 0 || !group) {
        log_answer(log, tick, n, group, "?", "ignored: no such order or group");
        return;
    }
    char text[40];
    snprintf(text, sizeof(text), "%s%s%s", ORDERS[chosen], chosen == 2 ? " " : "", chosen == 2 ? kind ? kind_name(kind) : "any" : "");
    if (!fork_battlebench_mind_order(side, group - 1, FORK_BATTLE_LINE + chosen, kind)) {
        log_answer(log, tick, n, group, text, "ignored: no such group, or it is out of the battle");
        return;
    }
    snprintf(mind.last[group - 1], sizeof(mind.last[0]), "%s", text);
    log_answer(log, tick, n, group, text, "given");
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
        if (n < mind.carried_out) {
            log_answer(log, tick, n, 0, "", "ignored: too late");
            continue;
        }
        cJSON *root = cJSON_Parse(text);
        const cJSON *orders = cJSON_GetObjectItem(root, "orders"), *order;
        if (cJSON_IsArray(orders)) {
            mind.carried_out = n;
            log_reading(log, tick, n, root);
            if (!cJSON_GetArraySize(orders)) {
                log_answer(log, tick, n, 0, "", "nothing new");
            }
            cJSON_ArrayForEach(order, orders) {
                carry_out(order, n, tick, side, log);
            }
        } else {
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
    int due = mind.looks ? mind.last_look + (fighting ? FIGHTING : BETWEEN) : FIRST_LOOK;
    if (mind.looks < MAX_LOOKS && tick >= due && (window_is(WINDOW_CITY) || window_is(WINDOW_CITY_MILITARY))) {
        write_look(tick, side, log);
    }
}
