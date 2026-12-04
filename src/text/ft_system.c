/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
/* Replace FreeType's stdio/mmap system adapter. Fonts use FT_OPEN_STREAM. */
#include <ft2build.h>
#include FT_FREETYPE_H
#include <freetype/internal/ftstream.h>
#include <freetype/internal/ftmemory.h>
#include "vendor_memory.h"
static void *allocate(FT_Memory memory, long size)
{ (void)memory; return size>0 ? aster_vendor_malloc((size_t)size) : NULL; }
static void release(FT_Memory memory, void *block)
{ (void)memory; aster_vendor_free(block); }
static void *resize(FT_Memory memory, long old_size, long new_size, void *block)
{ (void)memory; (void)old_size; return new_size>=0 ? aster_vendor_realloc(block,(size_t)new_size) : NULL; }
FT_BASE_DEF(FT_Memory) FT_New_Memory(void)
{
    FT_Memory memory=aster_vendor_malloc(sizeof(*memory));
    if (memory) *memory=(struct FT_MemoryRec_){NULL,allocate,release,resize};
    return memory;
}
FT_BASE_DEF(void) FT_Done_Memory(FT_Memory memory) { aster_vendor_free(memory); }
FT_BASE_DEF(FT_Error) FT_Stream_Open(FT_Stream stream, const char *path)
{ (void)stream; (void)path; return FT_Err_Cannot_Open_Resource; }
