/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_TEXT_UNICODE_H
#define ASTER_TEXT_UNICODE_H
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
/* Private text/view boundary: canonical scalar decoding and standalone glyph
 * eligibility shared by font demand and native grapheme fallback. */
size_t aster_text_decode(const unsigned char *,size_t,uint32_t *);
/* Requires a live AsterText; its creation initializes the shared UCD object. */
bool aster_text_ignorable(uint32_t);
#endif
