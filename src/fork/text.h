#ifndef FORK_TEXT_H
#define FORK_TEXT_H

#include <stddef.h>

/**
 * @file
 * Cleans model output (UTF-8) so the game's fonts can show it: typographic quotes, dashes and
 * ellipses become ASCII, accented Latin letters lose their accents, control characters become
 * spaces (newlines are kept) and anything else is dropped. Works in place; the text only shrinks.
 */
void fork_text_clean(char *text);

#define FORK_RICH_TEXT_LENGTH 800

/**
 * Makes plain text ready for the game's rich text: newlines become " @P " paragraph breaks and any
 * other @ (which would start a formatting code) is dropped. Works in place.
 */
void fork_text_to_rich(char *text, size_t size);

#endif // FORK_TEXT_H
