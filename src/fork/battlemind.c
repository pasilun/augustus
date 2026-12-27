#include "fork/battlemind.h"

#include "building/construction.h"
#include "cJSON/cJSON.h"
#include "city/view.h"
#include "core/calc.h"
#include "core/file.h"
#include "figure/formation.h"
#include "fork/attack.h"
#include "fork/battlebench.h"
#include "fork/features.h"
#include "fork/opponent_state.h"
#include "fork/raid.h"
#include "fork/visit.h"
#include "game/state.h"
#include "game/time.h"
#include "graphics/graphics.h"
#include "graphics/renderer.h"
#include "graphics/window.h"
#include "spng/spng.h"
#include "widget/city/draw.h"
#include "window/city.h"

#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#define FIRST_LOOK 100 // ticks: day 2
#define BETWEEN 200 // four days
#define FIGHTING 100 // two days, once anybody fights
#define MAX_LOOKS 14
#define EVERY 13 // ticks between two looks at the answers
#define LATE 400 // eight days after a look nobody follows its answer any more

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
} mind;

static struct { // a look on its way to the disk: a thread writes it, so that the game doesn't stop for the picture
    pthread_t thread;
    int busy;
    color_t *pixels;
    int width, height;
    char *text;
    char picture[FILE_NAME_MAX + 20], look[FILE_NAME_MAX + 20], temporary[FILE_NAME_MAX + 20];
} writing;

static struct {
    int on;
    int side; // his: 0 the legions, 1 the attackers
    int start, last, last_look; // the game's ticks
    int leads;
    int men[2]; // his, the enemy's
    FILE *log;
    char folder[FILE_NAME_MAX];
} war;

static const char *folder(void)
{
    const char *path = getenv("FORK_PLAYBATTLE_MIND");
    return war.on ? war.folder : path && *path ? path : 0;
}

int fork_battlemind_on(void)
{
    return !war.on && folder() != 0;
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
    if (write_png(writing.temporary, writing.pixels, writing.width, writing.height) && !rename(writing.temporary, writing.picture) &&
        (file = fopen(writing.temporary, "w"))) {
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

static void write_look(int tick, int side, FILE *log)
{
    fork_battlebench_group_info g;
    int n = mind.looks + 1;
    finish_writing(); // the last one, long done
    snprintf(writing.temporary, sizeof(writing.temporary), "%s/look.tmp", folder());
    snprintf(writing.picture, sizeof(writing.picture), "%s/%d.png", folder(), n);
    snprintf(writing.look, sizeof(writing.look), "%s/%d.json", folder(), n);
    int ok = take_picture(side);
    cJSON *root = cJSON_CreateObject();
    cJSON_AddNumberToObject(root, "look", n);
    cJSON_AddNumberToObject(root, "day", tick / 50);
    if (war.on) {
        cJSON_AddStringToObject(root, "you", side ? "attack his city" : "defend your city");
    }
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
        cJSON_AddStringToObject(group, "last_order", mind.last[i][0] ? mind.last[i] : "none");
        if (g.men && !g.broken && mind.seen[0][i]) {
            cJSON_AddItemToObject(group, "at_pixel", cJSON_CreateIntArray(mind.at[i], 2));
        }
        cJSON_AddItemToArray(own, group);
    }
    cJSON *enemies = cJSON_AddArrayToObject(root, "enemy_in_view");
    for (int i = 0; fork_battlebench_group(!side, i, &g); i++) {
        if (g.men && !g.broken && mind.seen[1][i]) {
            cJSON *group = cJSON_CreateObject();
            cJSON_AddStringToObject(group, "kind", kind_name(g.kind));
            cJSON_AddNumberToObject(group, "about_men", g.men < 4 ? g.men : (g.men + 2) / 4 * 4);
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
    int group = cJSON_IsNumber(number) && number->valuedouble >= 1 && number->valuedouble <= FORK_BATTLE_GROUPS ? number->valueint : 0;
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
    int due = mind.looks ? mind.last_look + (fighting ? FIGHTING : BETWEEN) : FIRST_LOOK;
    if (mind.looks < MAX_LOOKS && tick >= due && (window_is(WINDOW_CITY) || window_is(WINDOW_CITY_MILITARY))) {
        write_look(tick, side, log);
    }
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
    if (!fork_battlebench_war_middle(side, &u, &v)) {
        return;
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
    if ((war.on || war.last) && (side != war.side || tick < war.last || tick > war.last + LATE)) { // over, or another game was loaded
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
    if (!fork_battlebench_war_middle(side, &u, &v)) {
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
    if (mind.carried_out && !mind.unreadable && tick - war.start - mind.tick_of[mind.carried_out] <= LATE) {
        log_leader(1);
        fork_battlebench_war_lead(side);
    } else {
        release();
    }
}
