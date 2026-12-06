#ifndef FORK_SAVE_EXT_H
#define FORK_SAVE_EXT_H

#include "core/buffer.h"

#include <stddef.h>
#include <stdio.h>

/**
 * @file
 * Fork save extension: optional data appended after a standard Augustus save.
 *
 * The fork never changes Augustus's own save pieces or SAVE_GAME_CURRENT_VERSION, so merging
 * upstream never collides with fork data. Instead each fork module registers a tagged section.
 * Sections are written as a trailer after the last standard piece:
 *
 *   "CEFK" | u32 format version | u32 section count | sections...
 *   section: 4-byte tag | u32 section version | u32 size | size bytes
 *
 * Upstream Augustus ignores the trailer, so fork saves still open there (without fork data).
 * Saves without a trailer load fine here: every section is reset.
 */

#define FORK_SAVE_EXT_FORMAT_VERSION 1
#define FORK_SAVE_EXT_MAX_SECTIONS 32

typedef struct {
    /** Four ASCII characters, unique per section, e.g. "META", "EMPO", "AILG" */
    char tag[4];
    /** Version written with the section; passed to load() for upgrades */
    int version;
    /** Bytes needed to save the current state */
    size_t (*size)(void);
    /** Writes exactly size() bytes */
    void (*save)(buffer *buf);
    /** Reads a section written by any version up to the current one */
    void (*load)(buffer *buf, int version);
    /** Resets to the state of a new game; called for sections missing from a save */
    void (*reset)(void);
} fork_save_section;

/** Registers a section. Returns 0 if the tag is taken or the table is full. */
int fork_save_ext_register(const fork_save_section *section);

/** Removes all registered sections (used by tests). */
void fork_save_ext_unregister_all(void);

/** Resets every registered section, e.g. when a new scenario starts. */
void fork_save_ext_reset_all(void);

/** Appends the trailer to an open save file. Returns 1 on success. */
int fork_save_ext_write(FILE *fp);

/**
 * Reads the trailer at the current file position, if there is one.
 * Sections missing from the file are reset; unknown tags are skipped.
 * @return 1 if a trailer was read, 0 if none was present, -1 if it was present but corrupt
 */
int fork_save_ext_read(FILE *fp);

/**
 * Bare mode: while on, fork_save_ext_write() writes no trailer at all, so the file is a plain Augustus save.
 * Used for an old city's snapshot and by the background copy, so one old city's save never carries the
 * others (the empire's own state stays in the player's save only). Returns the previous setting.
 */
int fork_save_ext_set_bare(int on);

/**
 * Captures every section's current state as a trailer in memory (malloc'd; free it). Used to carry the
 * empire's state across loading a bare city save (a swap): capture, load, restore.
 * @return 1 on success
 */
int fork_save_ext_capture(uint8_t **bytes, size_t *length);

/** Loads a captured trailer back into the sections. @return as fork_save_ext_read */
int fork_save_ext_restore(const uint8_t *bytes, size_t length);

/** Same as fork_save_ext_read, from the remaining bytes of a buffer. */
int fork_save_ext_read_buffer(buffer *buf);

#endif // FORK_SAVE_EXT_H
