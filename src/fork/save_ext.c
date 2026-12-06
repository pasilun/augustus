#include "fork/save_ext.h"

#include <stdlib.h>
#include <string.h>

static const char MAGIC[4] = { 'C', 'E', 'F', 'K' };

static struct {
    fork_save_section sections[FORK_SAVE_EXT_MAX_SECTIONS];
    int num_sections;
    int bare;
} data;

int fork_save_ext_set_bare(int on)
{
    int was = data.bare;
    data.bare = on ? 1 : 0;
    return was;
}

int fork_save_ext_register(const fork_save_section *section)
{
    if (data.num_sections >= FORK_SAVE_EXT_MAX_SECTIONS) {
        return 0;
    }
    for (int i = 0; i < data.num_sections; i++) {
        if (memcmp(data.sections[i].tag, section->tag, 4) == 0) {
            return 0;
        }
    }
    data.sections[data.num_sections++] = *section;
    return 1;
}

void fork_save_ext_unregister_all(void)
{
    data.num_sections = 0;
}

void fork_save_ext_reset_all(void)
{
    for (int i = 0; i < data.num_sections; i++) {
        data.sections[i].reset();
    }
}

static void write_u32(FILE *fp, uint32_t value)
{
    uint8_t bytes[4];
    buffer buf;
    buffer_init(&buf, bytes, 4);
    buffer_write_u32(&buf, value);
    fwrite(bytes, 1, 4, fp);
}

int fork_save_ext_write(FILE *fp)
{
    if (data.bare) {
        return 1; // a plain Augustus save: an old city's snapshot carries no fork state
    }
    if (fwrite(MAGIC, 1, 4, fp) != 4) {
        return 0;
    }
    write_u32(fp, FORK_SAVE_EXT_FORMAT_VERSION);
    write_u32(fp, (uint32_t) data.num_sections);
    for (int i = 0; i < data.num_sections; i++) {
        const fork_save_section *s = &data.sections[i];
        size_t size = s->size();
        uint8_t *bytes = size ? malloc(size) : 0;
        if (size && !bytes) {
            return 0;
        }
        buffer buf;
        buffer_init(&buf, bytes, size);
        if (size) {
            s->save(&buf);
        }
        fwrite(s->tag, 1, 4, fp);
        write_u32(fp, (uint32_t) s->version);
        write_u32(fp, (uint32_t) size);
        if (size) {
            fwrite(bytes, 1, size, fp);
        }
        free(bytes);
        if (buf.overflow || buf.index != size) {
            return 0;
        }
    }
    return !ferror(fp);
}

static fork_save_section *find_section(const char *tag)
{
    for (int i = 0; i < data.num_sections; i++) {
        if (memcmp(data.sections[i].tag, tag, 4) == 0) {
            return &data.sections[i];
        }
    }
    return 0;
}

/** Parses a complete trailer held in memory. */
static int read_trailer(buffer *buf)
{
    int loaded[FORK_SAVE_EXT_MAX_SECTIONS] = { 0 };
    uint8_t magic[4];
    if (buffer_read_raw(buf, magic, 4) != 4 || memcmp(magic, MAGIC, 4) != 0) {
        fork_save_ext_reset_all();
        return 0;
    }
    uint32_t format_version = buffer_read_u32(buf);
    uint32_t count = buffer_read_u32(buf);
    if (buf->overflow || format_version > FORK_SAVE_EXT_FORMAT_VERSION) {
        fork_save_ext_reset_all();
        return -1;
    }
    for (uint32_t i = 0; i < count; i++) {
        char tag[4];
        if (buffer_read_raw(buf, tag, 4) != 4) {
            fork_save_ext_reset_all();
            return -1;
        }
        int version = (int) buffer_read_u32(buf);
        uint32_t size = buffer_read_u32(buf);
        if (buf->overflow || size > buf->size - buf->index) {
            fork_save_ext_reset_all();
            return -1;
        }
        fork_save_section *s = find_section(tag);
        if (s && version <= s->version) {
            buffer section_buf;
            buffer_init(&section_buf, buf->data + buf->index, size);
            s->load(&section_buf, version);
            loaded[s - data.sections] = 1;
        }
        // Unknown tags and sections from a newer build are skipped
        buffer_skip(buf, size);
    }
    for (int i = 0; i < data.num_sections; i++) {
        if (!loaded[i]) {
            data.sections[i].reset();
        }
    }
    return 1;
}

int fork_save_ext_read_buffer(buffer *buf)
{
    if (buffer_at_end(buf)) {
        fork_save_ext_reset_all();
        return 0;
    }
    buffer rest;
    buffer_init(&rest, buf->data + buf->index, buf->size - buf->index);
    return read_trailer(&rest);
}

int fork_save_ext_read(FILE *fp)
{
    long start = ftell(fp);
    if (start < 0 || fseek(fp, 0, SEEK_END)) {
        fork_save_ext_reset_all();
        return 0;
    }
    long end = ftell(fp);
    if (end <= start || fseek(fp, start, SEEK_SET)) {
        fork_save_ext_reset_all();
        return 0;
    }
    size_t length = (size_t) (end - start);
    uint8_t *bytes = malloc(length);
    if (!bytes) {
        fork_save_ext_reset_all();
        return -1;
    }
    int result;
    if (fread(bytes, 1, length, fp) != length) {
        fork_save_ext_reset_all();
        result = -1;
    } else {
        buffer buf;
        buffer_init(&buf, bytes, length);
        result = read_trailer(&buf);
    }
    free(bytes);
    return result;
}

int fork_save_ext_capture(uint8_t **bytes, size_t *length)
{
    *bytes = 0;
    *length = 0;
    FILE *fp = tmpfile();
    if (!fp) {
        return 0;
    }
    int was = fork_save_ext_set_bare(0);
    int ok = fork_save_ext_write(fp);
    fork_save_ext_set_bare(was);
    long size = ok ? ftell(fp) : -1;
    if (size > 0 && fseek(fp, 0, SEEK_SET) == 0) {
        *bytes = malloc((size_t) size);
        if (*bytes && fread(*bytes, 1, (size_t) size, fp) == (size_t) size) {
            *length = (size_t) size;
        } else {
            free(*bytes);
            *bytes = 0;
        }
    }
    fclose(fp);
    return *bytes != 0;
}

int fork_save_ext_restore(const uint8_t *bytes, size_t length)
{
    if (!bytes || !length) {
        return 0;
    }
    buffer buf;
    buffer_init(&buf, (void *) bytes, length);
    return read_trailer(&buf);
}
