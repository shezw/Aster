/* Aster | A S T E R | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_TEXT_BIDI_H
#define ASTER_TEXT_BIDI_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <unicode/uchar.h>
typedef uint8_t TextBidiType;
typedef uint8_t TextBidiLevel;
typedef int32_t TextBidiIndex;
typedef uint32_t TextBidiBase;
#define TEXT_BIDI_LTR 0
#define TEXT_BIDI_RTL 1
#define TEXT_BIDI_AUTO 2
#define TEXT_BIDI_BS U_BLOCK_SEPARATOR
#define TEXT_BIDI_SS U_SEGMENT_SEPARATOR
#define TEXT_BIDI_WS U_WHITE_SPACE_NEUTRAL
#define TEXT_BIDI_IS_RTL(base) ((base)==TEXT_BIDI_RTL)
typedef struct {
    void *paragraph, *line;
    uint16_t *utf16;
    int32_t *offsets;
    size_t start, count, capacity;
} TextBidiContext;
void text_bidi_close(TextBidiContext *);
void text_bidi_types(const uint32_t *, TextBidiIndex, TextBidiType *);
void text_bidi_mirror(uint32_t, uint32_t *);
bool text_bidi_resolve(TextBidiContext *, const uint32_t *, const TextBidiType *,
                       size_t, size_t, TextBidiBase *, TextBidiLevel *);
bool text_bidi_reorder(TextBidiContext *, const TextBidiType *, size_t, size_t,
                       TextBidiBase, TextBidiLevel *, TextBidiIndex *);
#endif
