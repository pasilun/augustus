#include "test.h"

#include "fork/save_ext.h"

#include <stdlib.h>
#include <string.h>

// Two fake sections standing in for real fork modules
static int alpha_value;
static int alpha_loaded_version;
static char beta_text[16];

static size_t alpha_size(void) { return 4; }
static void alpha_save(buffer *buf) { buffer_write_i32(buf, alpha_value); }
static void alpha_load(buffer *buf, int version) { alpha_value = buffer_read_i32(buf); alpha_loaded_version = version; }
static void alpha_reset(void) { alpha_value = -1; alpha_loaded_version = 0; }

static size_t beta_size(void) { return sizeof(beta_text); }
static void beta_save(buffer *buf) { buffer_write_raw(buf, beta_text, sizeof(beta_text)); }
static void beta_load(buffer *buf, int version) { (void) version; buffer_read_raw(buf, beta_text, sizeof(beta_text)); }
static void beta_reset(void) { memset(beta_text, 0, sizeof(beta_text)); }

static const fork_save_section ALPHA = { { 'A', 'L', 'P', 'H' }, 2, alpha_size, alpha_save, alpha_load, alpha_reset };
static const fork_save_section BETA = { { 'B', 'E', 'T', 'A' }, 1, beta_size, beta_save, beta_load, beta_reset };

static void register_both(void)
{
    fork_save_ext_unregister_all();
    CHECK(fork_save_ext_register(&ALPHA));
    CHECK(fork_save_ext_register(&BETA));
}

/** Writes a fake standard save followed by the fork trailer, then rewinds to the trailer */
static FILE *write_save(const char *standard_bytes, size_t standard_length, int with_trailer)
{
    FILE *fp = tmpfile();
    fwrite(standard_bytes, 1, standard_length, fp);
    if (with_trailer) {
        CHECK(fork_save_ext_write(fp));
    }
    fseek(fp, (long) standard_length, SEEK_SET);
    return fp;
}

static void test_round_trip(void)
{
    register_both();
    alpha_value = 1234;
    strcpy(beta_text, "Ave Caesar");
    FILE *fp = write_save("STANDARD", 8, 1);

    alpha_reset();
    beta_reset();
    CHECK(fork_save_ext_read(fp) == 1);
    CHECK(alpha_value == 1234);
    CHECK(alpha_loaded_version == 2);
    CHECK(strcmp(beta_text, "Ave Caesar") == 0);
    fclose(fp);
}

static void test_old_save_without_trailer(void)
{
    register_both();
    alpha_value = 99;
    FILE *fp = write_save("STANDARD", 8, 0);
    CHECK(fork_save_ext_read(fp) == 0);
    CHECK(alpha_value == -1); // reset, not left over from the previous game
    fclose(fp);
}

static void test_missing_and_unknown_sections(void)
{
    // Save written by a build that only knew BETA plus a section this build doesn't know
    // EMPR (the cut Emperor's section) stands for any section this build no longer knows: skipped, never written
    static const fork_save_section GAMMA = { { 'E', 'M', 'P', 'R' }, 4, alpha_size, alpha_save, alpha_load, alpha_reset };
    fork_save_ext_unregister_all();
    fork_save_ext_register(&GAMMA);
    fork_save_ext_register(&BETA);
    strcpy(beta_text, "kept");
    FILE *fp = write_save("STD", 3, 1);

    register_both();
    alpha_value = 5;
    beta_reset();
    CHECK(fork_save_ext_read(fp) == 1);
    CHECK(alpha_value == -1);              // missing from the save: reset
    CHECK(strcmp(beta_text, "kept") == 0); // present: loaded; EMPR skipped
    fclose(fp);
}

static void test_corrupt_trailer(void)
{
    register_both();
    FILE *fp = tmpfile();
    fwrite("STDCEFK", 1, 7, fp);              // magic followed by a truncated header
    fwrite("\x01\x00\x00\x00\x05\x00\x00\x00", 1, 8, fp); // claims 5 sections, has none
    fseek(fp, 3, SEEK_SET);
    alpha_value = 7;
    CHECK(fork_save_ext_read(fp) == -1);
    CHECK(alpha_value == -1);
    fclose(fp);
}

static void test_buffer_variant(void)
{
    register_both();
    alpha_value = 42;
    FILE *fp = write_save("ABCD", 4, 1);
    fseek(fp, 0, SEEK_END);
    long length = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    unsigned char *bytes = malloc((size_t) length);
    CHECK(fread(bytes, 1, (size_t) length, fp) == (size_t) length);
    fclose(fp);

    buffer buf;
    buffer_init(&buf, bytes, (size_t) length);
    buffer_skip(&buf, 4); // the standard save has been read
    alpha_reset();
    CHECK(fork_save_ext_read_buffer(&buf) == 1);
    CHECK(alpha_value == 42);
    free(bytes);
}

static void test_duplicate_tag_rejected(void)
{
    fork_save_ext_unregister_all();
    CHECK(fork_save_ext_register(&ALPHA));
    CHECK(!fork_save_ext_register(&ALPHA));
}

static void test_bare_and_capture(void)
{
    register_both();
    alpha_value = 77;
    strcpy(beta_text, "Roma");
    // bare: nothing after the standard bytes, so the file reads as a plain save
    CHECK(fork_save_ext_set_bare(1) == 0);
    FILE *fp = write_save("STANDARD", 8, 1);
    fseek(fp, 0, SEEK_END);
    CHECK(ftell(fp) == 8);
    fseek(fp, 8, SEEK_SET);
    CHECK(fork_save_ext_read(fp) == 0);
    CHECK(alpha_value == -1);
    fclose(fp);
    // capture ignores bare mode and restores the empire's state after loading a bare city
    alpha_value = 77;
    strcpy(beta_text, "Roma");
    uint8_t *bytes = 0;
    size_t length = 0;
    CHECK(fork_save_ext_capture(&bytes, &length));
    CHECK(fork_save_ext_set_bare(0) == 1);
    alpha_reset();
    beta_reset();
    CHECK(fork_save_ext_restore(bytes, length) == 1);
    CHECK(alpha_value == 77);
    CHECK(strcmp(beta_text, "Roma") == 0);
    CHECK(fork_save_ext_restore(0, 0) == 0);
    free(bytes);
}

void test_save_ext(void)
{
    test_bare_and_capture();
    test_round_trip();
    test_old_save_without_trailer();
    test_missing_and_unknown_sections();
    test_corrupt_trailer();
    test_buffer_variant();
    test_duplicate_tag_rejected();
    fork_save_ext_unregister_all();
}
