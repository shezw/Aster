/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_HB_CONFIG_H
#define ASTER_HB_CONFIG_H
/* HarfBuzz trimming policy (see Aster/runtime/text.cmake & dependencies.json):
 * Aster is a modern embedded-oriented Web runtime with full globalization.
 *
 * PRESERVED (never disabled here):
 * - Full OpenType shaping (GSUB/GPOS) for all scripts: Arabic, Indic, Hebrew,
 *   Thai, Lao, Khmer, Myanmar, Tibetan, Hangul, CJK, Latin, Cyrillic, Greek.
 * - OpenType fallback shapers & legacy kern/cmap subtables (HB_NO_LEGACY off).
 * - Vertical writing modes / VORG / vmtx / vhea (HB_NO_VERTICAL off).
 * - OpenType variable fonts / fvar / avar / HVAR / VVAR / MVAR (HB_NO_VAR off).
 * - OpenType BASE metrics & GDEF ligature carets (HB_NO_METRICS &
 *   HB_NO_LAYOUT_UNUSED off; required by Aster metrics.c and caret.c).
 * - Full Unicode Character Database (HB_NO_UCD_UNASSIGNED off).
 * - hb_atexit hook into aster_text_at_exit for leak-free teardown.
 *
 * TRIMMED (lossless for globalization & Web text):
 * - Host OS/threading/IO surfaces (MT, setlocale, getenv, mmap, open).
 * - CLI/debug/subsetter helpers (serialize, verify, message, subset-depend).
 * - Glyph rasterization/outlines/color/bitmap/SVG/hinting (handled by FreeType
 *   and Aster's own graphics layer).
 * - Unused font metadata introspection (name, meta, style, glyph names,
 *   unicode/glyph collection, feature params, rarely-used alternates).
 * - Apple-only proprietary AAT tables (morx/kerx/trak); modern Web & global
 *   fonts use OpenType GSUB/GPOS.
 * - Compact lookup dispatch (HB_OPTIMIZE_SIZE_MORE) without changing output.
 */
/* hb.hh declares all four custom allocator functions after macro substitution. */
#ifdef __cplusplus
extern "C" {
#endif
void aster_text_at_exit(void (*cleanup)(void));
#ifdef __cplusplus
}
#endif
#define HB_CUSTOM_MALLOC
#define hb_malloc_impl aster_vendor_malloc
#define hb_calloc_impl aster_vendor_calloc
#define hb_realloc_impl aster_vendor_realloc
#define hb_free_impl aster_vendor_free
#define hb_atexit aster_text_at_exit
#define HB_DISABLE_DEPRECATED
#define HB_NO_MT
#define HB_NO_SETLOCALE
#define HB_NO_GETENV
#define HB_NO_MMAP
#define HB_NO_OPEN
#define HB_NO_BUFFER_SERIALIZE
#define HB_NO_BUFFER_VERIFY
#define HB_NO_BUFFER_MESSAGE
#define HB_NO_DRAW
#define HB_NO_PAINT
#define HB_NO_COLOR
#define HB_NO_BITMAP
#define HB_NO_HINTING
#define HB_NO_SVG
#define HB_NO_MATH
#define HB_NO_CUBIC_GLYF
#define HB_NO_AAT
#define HB_NO_META
#define HB_NO_NAME
#define HB_NO_STYLE
#define HB_NO_OT_FONT_GLYPH_NAMES
#define HB_NO_FACE_COLLECT_UNICODES
#define HB_NO_LAYOUT_COLLECT_GLYPHS
#define HB_NO_LAYOUT_FEATURE_PARAMS
#define HB_NO_LAYOUT_RARELY_USED
#define HB_NO_SUBSET_DEPEND
#define HB_NO_OT_FETCH
/* Keep OT font funcs: disabling them makes hb_font_create pick hb-ft's
 * whole-blob fallback before we install the existing streaming FT_Face. */
#define HB_MINIMIZE_MEMORY_USAGE
#define HB_OPTIMIZE_SIZE_MORE
#define HAVE_FREETYPE 1
#define HB_NO_FEATURES_H
#endif
