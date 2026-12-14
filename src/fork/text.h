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

#endif // FORK_TEXT_H
