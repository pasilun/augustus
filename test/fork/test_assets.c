// The remembered image ids (assets.c): the same answers as a look through the group. assets.c is built into this file, with
// stubs for what it calls: one group "G" of three images.
#include "test.h"
#include "assets/assets.c"

static asset_image images[3];
static image_groups group_g = { .name = "G", .first_image_index = 0, .last_image_index = 2 };
static int lookups;

image_groups *group_get_from_name(const char *name) { lookups++; return strcmp(name, "G") == 0 ? &group_g : 0; }
asset_image *asset_image_get_from_id(unsigned int id) { return id < 3 ? &images[id] : 0; }
void log_info(const char *msg, const char *s, int i) {}
void log_error(const char *msg, const char *s, int i) {}
void asset_image_unload(asset_image *img) {}
int asset_image_init_array(void) { return 0; }
int asset_image_load_all(color_t **images_, int *widths) { return 0; }
void asset_image_reload_climate(void) {}
const asset_image *asset_image_create_external(const char *filename) { return 0; }
int group_create_all(int total) { return 0; }
void group_set_for_external_files(void) {}
const dir_listing *dir_find_files_with_extension(const char *dir, const char *extension) { return 0; }
const graphics_renderer_interface *graphics_renderer(void) { return 0; }
const image *image_get(int id) { return 0; }
void xml_init(void) {}
void xml_finish(void) {}
int xml_process_assetlist_file(const char *name) { return 0; }

void test_assets(void)
{
    static const char *names[] = { "first", "middle", "last" };
    for (int i = 0; i < 3; i++) {
        images[i].index = i;
        images[i].id = names[i];
    }
    forget_ids();
    for (int i = 0; i < 3; i++) {
        char buffer[16]; // one buffer for every name, as a caller may have
        strcpy(buffer, names[i]);
        int plain = assets_get_image_id("G", buffer);
        lookups = 0;
        CHECK(plain == i + IMAGE_MAIN_ENTRIES);
        CHECK(assets_get_image_id("G", buffer) == plain);
        CHECK(lookups == 0); // the second answer came from the table
    }
    char reused[16]; // the same two pointers, another name each time
    for (int n = 0; n < 6; n++) {
        strcpy(reused, names[n % 3]);
        CHECK(assets_get_image_id("G", reused) == n % 3 + IMAGE_MAIN_ENTRIES);
    }
    strcpy(reused, "first");
    assets_get_image_id("G", reused);
    forget_ids();
    lookups = 0;
    CHECK(assets_get_image_id("G", reused) == IMAGE_MAIN_ENTRIES);
    CHECK(lookups == 1); // forgotten with the rest
    CHECK(assets_get_image_id("G", "none") == data.roadblock_image_id);
    lookups = 0;
    CHECK(assets_get_image_id("G", "none") == data.roadblock_image_id);
    CHECK(lookups == 1); // not found is not remembered
    forget_ids();
    lookups = 0;
    CHECK(assets_get_image_id("G", "first") == IMAGE_MAIN_ENTRIES);
    CHECK(lookups == 1);
}
