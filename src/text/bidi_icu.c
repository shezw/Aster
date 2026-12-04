/* Aster | A S T E R | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "bidi.h"
#include "vendor_memory.h"
#include <unicode/ubidi.h>
#include <limits.h>
#include <string.h>

void text_bidi_close(TextBidiContext *ctx)
{
    ubidi_close(ctx->line); ubidi_close(ctx->paragraph);
    aster_vendor_free(ctx->utf16); aster_vendor_free(ctx->offsets);
    memset(ctx,0,sizeof(*ctx));
}
void text_bidi_types(const uint32_t *cp,TextBidiIndex n,TextBidiType *types)
{ for(TextBidiIndex i=0;i<n;++i)types[i]=(TextBidiType)u_charDirection((UChar32)cp[i]); }
void text_bidi_mirror(uint32_t cp,uint32_t *out) { *out=(uint32_t)u_charMirror((UChar32)cp); }

bool text_bidi_resolve(TextBidiContext *ctx,const uint32_t *cp,const TextBidiType *types,
    size_t start,size_t count,TextBidiBase *base,TextBidiLevel *levels)
{
    if(count>INT32_MAX/2 || count>(SIZE_MAX/sizeof(int32_t))-1)return false;
    if(!ctx->paragraph)ctx->paragraph=ubidi_open();
    if(!ctx->line)ctx->line=ubidi_open();
    if(!ctx->paragraph || !ctx->line)return false;
    if(count>ctx->capacity) {
        uint16_t *text=aster_vendor_realloc(ctx->utf16,count*2*sizeof(*text));
        if(!text)return false;ctx->utf16=text;
        int32_t *offsets=aster_vendor_realloc(ctx->offsets,(count+1)*sizeof(*offsets));
        if(!offsets)return false;ctx->offsets=offsets;ctx->capacity=count;
    }
    int32_t units=0;
    for(size_t i=0;i<count;++i) {
        uint32_t c=cp[start+i];ctx->offsets[i]=units;
        /* Aster's single-line path normalizes B/S to WS before resolution. */
        if(types[start+i]==TEXT_BIDI_WS &&
            (u_charDirection((UChar32)c)==U_BLOCK_SEPARATOR || u_charDirection((UChar32)c)==U_SEGMENT_SEPARATOR))c=0x20;
        if(c<=0xffff)ctx->utf16[units++]=(uint16_t)c;
        else {c-=0x10000;ctx->utf16[units++]=(uint16_t)(0xd800+(c>>10));ctx->utf16[units++]=(uint16_t)(0xdc00+(c&1023));}
    }
    ctx->offsets[count]=units;ctx->start=start;ctx->count=count;
    UErrorCode error=U_ZERO_ERROR;
    ubidi_setPara(ctx->paragraph,ctx->utf16,units,*base==TEXT_BIDI_AUTO?UBIDI_DEFAULT_LTR:(UBiDiLevel)*base,NULL,&error);
    if(U_FAILURE(error))return false;
    *base=ubidi_getParaLevel(ctx->paragraph)&1;
    const UBiDiLevel *resolved=ubidi_getLevels(ctx->paragraph,&error);
    if(U_FAILURE(error))return false;
    for(size_t i=0;i<count;++i)levels[start+i]=resolved[ctx->offsets[i]];
    return true;
}
bool text_bidi_reorder(TextBidiContext *ctx,const TextBidiType *types,size_t count,size_t start,
    TextBidiBase base,TextBidiLevel *levels,TextBidiIndex *map)
{
    (void)types;(void)base;
    if(!count)return true;
    if(start<ctx->start || start-ctx->start>ctx->count || count>ctx->count-(start-ctx->start))return false;
    size_t first=start-ctx->start;int32_t offset=ctx->offsets[first];
    UErrorCode error=U_ZERO_ERROR;
    ubidi_setLine(ctx->paragraph,offset,ctx->offsets[first+count],ctx->line,&error);
    if(U_FAILURE(error))return false;
    const UBiDiLevel *resolved=ubidi_getLevels(ctx->line,&error);
    if(U_FAILURE(error))return false;
    for(size_t i=0;i<count;++i)levels[start+i]=resolved[ctx->offsets[first+i]-offset];
    /* Reorder code points, keeping UTF-16 surrogate pairs indivisible. */
    ubidi_reorderVisual(levels+start,(int32_t)count,map+start);
    for(size_t i=0;i<count;++i)map[start+i]+=(int32_t)start;
    return true;
}
