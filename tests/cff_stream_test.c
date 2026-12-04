/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
/* Compare every glyph's outline, metrics and raster with the pinned eager
 * loader. Test bookkeeping and output buffers are outside the runtime. */
#include "text_internal.h"
#include "test_memory.h"
#include <inttypes.h>
static uint64_t hash=UINT64_C(14695981039346656037);
static void number(int64_t value)
{uint64_t n=(uint64_t)value;for(unsigned i=0;i<8;++i){hash^=(uint8_t)(n>>(8*i));hash*=UINT64_C(1099511628211);}}
static void glyph(FT_Face face,FT_UInt id,FT_Int32 flags)
{
    CHECK(!FT_Load_Glyph(face,id,flags));FT_GlyphSlot g=face->glyph;
    number(id);number(g->advance.x);number(g->advance.y);
    number(g->metrics.width);number(g->metrics.height);number(g->metrics.horiBearingX);number(g->metrics.horiBearingY);
    number(g->metrics.horiAdvance);number(g->metrics.vertBearingX);number(g->metrics.vertBearingY);number(g->metrics.vertAdvance);
    number(g->outline.n_points);number(g->outline.n_contours);
    for(int i=0;i<g->outline.n_points;++i){number(g->outline.points[i].x);number(g->outline.points[i].y);number(g->outline.tags[i]);}
    for(int i=0;i<g->outline.n_contours;++i)number(g->outline.contours[i]);
    CHECK(!FT_Render_Glyph(g,FT_RENDER_MODE_NORMAL));number(g->bitmap_left);number(g->bitmap_top);
    number(g->bitmap.width);number(g->bitmap.rows);number(g->bitmap.pixel_mode);
    for(unsigned y=0;y<g->bitmap.rows;++y)for(unsigned x=0;x<g->bitmap.width;++x)number(g->bitmap.buffer[y*g->bitmap.pitch+x]);
}
static FT_Stream_IoFunc original_read;
static size_t reads,fail_read,read_bytes;
static unsigned long monitored_read(FT_Stream stream,unsigned long offset,unsigned char *buffer,unsigned long count)
{
    if(++reads==fail_read){((AsterFont*)stream->descriptor.pointer)->io_status=ASTER_IO;return count?0:1;}
    read_bytes+=count;
    return original_read(stream,offset,buffer,count);
}
static void faults(const char *root,const char *name)
{
    uint64_t expected=0;
    for(unsigned io=0;io<2;++io){size_t required=0;
        for(size_t n=0;!n || n<=required;++n){
            TestMemory memory={0};Aster *a=test_instance(&memory);OK(aster_mount(a,root));
            AsterText *t;OK(aster_text_create(a,0,&t));uint32_t id;OK(aster_text_add_font(t,name,&id));
            AsterFont *f=aster_font(t,id);FT_Face face=f->face;AsterVendorScope *previous=aster_vendor_enter(&t->scope);
            CHECK(!FT_Set_Pixel_Sizes(face,0,24));FT_UInt gid=FT_Get_Char_Index(face,0x9f8d);CHECK(gid);
            original_read=f->stream.read;f->stream.read=monitored_read;reads=0;fail_read=io?n:0;
            size_t before=memory.calls;if(!io && n)memory.fail_at=before+n;
            FT_Error error=FT_Load_Glyph(face,gid,FT_LOAD_NO_HINTING);
            if(!n)required=io?reads:memory.calls-before;
            else CHECK(error || t->scope.failed || f->io_status!=ASTER_OK);
            memory.fail_at=0;fail_read=0;f->io_status=ASTER_OK;t->scope.failed=false;
            hash=UINT64_C(14695981039346656037);glyph(face,gid,FT_LOAD_NO_HINTING);
            if(!expected)expected=hash;CHECK(hash==expected);
            size_t stable=aster_memory_stats(a).live_bytes;
            for(unsigned repeat=0;repeat<(n?2:1000);++repeat){
                hash=UINT64_C(14695981039346656037);glyph(face,gid,FT_LOAD_NO_HINTING);
                CHECK(hash==expected && aster_memory_stats(a).live_bytes==stable);
            }
            aster_vendor_leave(previous);aster_text_destroy(t);OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);
        }
        CHECK(required);printf("FAULTS %s recovered=%zu\n",io?"stream":"allocation",required);
    }
}
static void malformed(const char *root,const char *name)
{
    TestMemory memory={0};Aster *a=test_instance(&memory);OK(aster_mount(a,root));
    AsterText *t;OK(aster_text_create(a,0,&t));uint32_t id;OK(aster_text_add_font(t,name,&id));
    AsterFont *font=aster_font(t,id);FT_Face face=font->face;AsterVendorScope *previous=aster_vendor_enter(&t->scope);
    original_read=font->stream.read;font->stream.read=monitored_read;reads=read_bytes=0;fail_read=0;
    CHECK(!FT_Set_Pixel_Sizes(face,0,24));FT_UInt bad=FT_Get_Char_Index(face,'A'),good=FT_Get_Char_Index(face,'C');CHECK(bad && good);
    size_t stable=0;
    for(unsigned i=0;i<100;++i){
        CHECK(FT_Load_Glyph(face,bad,FT_LOAD_NO_HINTING));hash=UINT64_C(14695981039346656037);glyph(face,good,FT_LOAD_NO_HINTING);
        size_t live=aster_memory_stats(a).live_bytes;if(i)CHECK(live==stable);stable=live;
    }
    aster_vendor_leave(previous);aster_text_destroy(t);OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);
    printf("MALFORMED rejected and recovered: %s\n",name);
}
int main(int argc,char **argv)
{
    CHECK(argc==4);if(!strcmp(argv[3],"faults")){faults(argv[1],argv[2]);return 0;}
    if(!strcmp(argv[3],"malformed")){malformed(argv[1],argv[2]);return 0;}
    TestMemory memory={0};Aster *a=test_instance(&memory);
    a->config.memory_limit=a->memory.limit_bytes=16*1024*1024;OK(aster_mount(a,argv[1]));
    AsterText *t;OK(aster_text_create(a,0,&t));uint32_t id;OK(aster_text_add_font(t,argv[2],&id));
    AsterFont *font=aster_font(t,id);FT_Face face=font->face;AsterVendorScope *previous=aster_vendor_enter(&t->scope);
    original_read=font->stream.read;font->stream.read=monitored_read;reads=read_bytes=0;fail_read=0;
    size_t opened=aster_memory_stats(a).live_bytes;unsigned step=(unsigned)strtoul(argv[3],NULL,10);CHECK(step);
    const unsigned sizes[]={12,24,48};size_t count=0;
    for(unsigned s=0;s<3;++s){CHECK(!FT_Set_Pixel_Sizes(face,0,sizes[s]));
        for(unsigned mode=0;mode<2;++mode){hash=UINT64_C(14695981039346656037);
            for(FT_UInt gid=0;gid<(FT_UInt)face->num_glyphs;gid+=step){glyph(face,gid,mode?FT_LOAD_NO_HINTING:FT_LOAD_DEFAULT);++count;}
            printf("GLYPHS font=%s size=%u unhinted=%u count=%ld step=%u hash=%016" PRIx64 "\n",argv[2],sizes[s],mode,face->num_glyphs,step,hash);fflush(stdout);}}
    printf("MEMORY opened=%zu live=%zu peak=%zu glyph_loads=%zu\n",opened,aster_memory_stats(a).live_bytes,aster_memory_stats(a).peak_bytes,count);
    printf("IO requests=%zu requested_bytes=%zu\n",reads,read_bytes);
    aster_vendor_leave(previous);aster_text_destroy(t);OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);
    return 0;
}
