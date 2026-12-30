/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/text.h"
#include "test_memory.h"
#include <math.h>

static const char *fonts[]={"NotoSans-Regular.ttf","NotoNaskhArabic-Regular.ttf",
                          "NotoSansDevanagari-Regular.ttf","NotoSansCJKsc-Regular.otf"};
static AsterText *make_text(Aster *a)
{
    AsterText *t; OK(aster_text_create(a,64*1024,&t));
    for (size_t i=0;i<4;++i) {
        uint32_t id; AsterStatus s=aster_text_add_font(t,fonts[i],&id);
        fprintf(stderr,"font=%s status=%s live=%zu peak=%zu\n",fonts[i],aster_status_string(s),aster_memory_stats(a).live_bytes,aster_memory_stats(a).peak_bytes);
        OK(s); CHECK(id==i);
    }
    return t;
}
static AsterTextLayout *layout(AsterText *t, const char *source, float width)
{
    AsterTextStyle style={.size=24,.max_width=width,.line_height=40};
    AsterTextLayout *l; OK(aster_text_layout(t,source,strlen(source),&style,&l));
    return l;
}
static void correctness(AsterText *t)
{
    /* Independent SFNT table values from the locked Noto Sans fixture:
     * unitsPerEm=1000, hhea ascent=1069/descent=-293/gap=0,
     * OS/2 sxHeight=536, sCapHeight=714. Allow one FreeType 26.6 step. */
    AsterFontMetrics metrics; OK(aster_text_font_metrics(t,0,24,&metrics));
    CHECK(fabsf(metrics.ascent-24*1.069f)<1.0f/64 && fabsf(metrics.descent-24*.293f)<1.0f/64);
    CHECK(fabsf(metrics.line_height-24*1.362f)<1.0f/64 && fabsf(metrics.ex-24*.536f)<1.0f/64);
    CHECK(fabsf(metrics.cap-24*.714f)<1.0f/64 && metrics.ic==24);
    AsterTextLayout *zero=layout(t,"0",0); CHECK(fabsf(aster_text_metrics(zero).width-metrics.ch)<1.0f/64); aster_text_layout_destroy(zero);
    OK(aster_text_font_metrics(t,3,24,&metrics)); CHECK(fabsf(metrics.ic-24)<1.0f/64);
    OK(aster_text_font_metrics(t,0,0,&metrics)); CHECK(!metrics.ascent && !metrics.line_height && !metrics.ch);
    CHECK(aster_text_font_metrics(t,99,24,&metrics)==ASTER_INVALID && aster_text_font_metrics(t,0,NAN,&metrics)==ASTER_INVALID);
    OK(aster_text_font_metrics(t,0,.001f,&metrics)); CHECK(metrics.ascent<1);
    uint32_t preferred[]={3,3}; AsterTextStyle selected={.size=24,.fonts=preferred,.font_count=2}; AsterTextLayout *choice;
    OK(aster_text_layout(t,"A中",4,&selected,&choice)); CHECK(aster_text_metrics(choice).glyphs==2);
    CHECK(aster_text_glyphs(choice)[0].font==3 && aster_text_glyphs(choice)[1].font==3); aster_text_layout_destroy(choice);
    OK(aster_text_layout(t,"مرحبا",strlen("مرحبا"),&selected,&choice));
    for (size_t i=0;i<aster_text_metrics(choice).glyphs;++i) CHECK(aster_text_glyphs(choice)[i].font==1);
    aster_text_layout_destroy(choice); preferred[0]=99;
    CHECK(aster_text_layout(t,"A",1,&selected,&choice)==ASTER_INVALID && !choice);
    AsterTextLayout *composed=layout(t,"é",0), *combining=layout(t,"e\xcc\x81",0);
    AsterTextMetrics a=aster_text_metrics(composed), b=aster_text_metrics(combining);
#if MCU_OPTIMIZE
    CHECK(a.glyphs==1 && b.glyphs==2 && aster_text_glyphs(combining)[1].cluster==1);
    CHECK(fabsf(a.width-b.width)<.01f);
#else
    CHECK(a.glyphs==b.glyphs && fabsf(a.width-b.width)<.01f);
    CHECK(aster_text_glyphs(composed)[0].glyph==aster_text_glyphs(combining)[0].glyph);
#endif
    CHECK(aster_text_glyphs(combining)[0].cluster==0);
    aster_text_layout_destroy(composed); aster_text_layout_destroy(combining);
    AsterTextLayout *l=layout(t,"中文",0);
    CHECK(aster_text_metrics(l).glyphs==2);
    for (size_t i=0;i<2;++i) CHECK(aster_text_glyphs(l)[i].font==3 && aster_text_glyphs(l)[i].glyph);
    aster_text_layout_destroy(l);
    l=layout(t,"مرحبا",0); a=aster_text_metrics(l);
    CHECK(a.glyphs==5);
    CHECK(aster_text_glyphs(l)[0].cluster==8 && aster_text_glyphs(l)[4].cluster==0);
    for (size_t i=0;i<a.glyphs;++i) CHECK(aster_text_glyphs(l)[i].font==1 && aster_text_glyphs(l)[i].glyph);
    aster_text_layout_destroy(l);
    l=layout(t,"नमस्ते",0); a=aster_text_metrics(l);
    CHECK(MCU_OPTIMIZE ? a.glyphs==6 : a.glyphs>0 && a.glyphs<6);
    for (size_t i=0;i<a.glyphs;++i) CHECK(aster_text_glyphs(l)[i].font==2 && aster_text_glyphs(l)[i].glyph);
    aster_text_layout_destroy(l);
    l=layout(t,"first\n\nlast\n",0); CHECK(aster_text_metrics(l).lines==4); aster_text_layout_destroy(l);
    l=layout(t,"a\xe2\x80\xa8" "b\v" "c\f" "d\xc2\x85" "e\r\nf\xe2\x80\xa9",0);
    CHECK(aster_text_metrics(l).lines==7 && aster_text_metrics(l).glyphs==6);
    aster_text_layout_destroy(l);
    AsterTextStyle boundary={.size=16,.max_width=43.140625f,.trim_spaces=true};
    OK(aster_text_layout(t,"AV AV",5,&boundary,&l));
    CHECK(aster_text_metrics(l).lines==(MCU_OPTIMIZE?2u:1u));
    CHECK(aster_text_lines(l)[0].end==(MCU_OPTIMIZE?3u:5u));
    aster_text_layout_destroy(l);
    l=layout(t,"one two three four five six seven",110); CHECK(aster_text_metrics(l).lines>=3); aster_text_layout_destroy(l);
    l=layout(t,"",0); CHECK(aster_text_metrics(l).lines==1 && !aster_text_metrics(l).glyphs); aster_text_layout_destroy(l);
    l=layout(t,"bad \xf0\x28\x8c\x28 UTF8",0); aster_text_layout_destroy(l);
}
static void render(const char *path, AsterBackend backend, const char *output)
{
    TestMemory m={0}; Aster *a=test_instance(&m); OK(aster_mount(a,path));
    size_t base=aster_memory_stats(a).live_bytes;
    AsterText *t=make_text(a); correctness(t);
    AsterGraphics *g; OK(aster_graphics_create(a,backend,&g));
    const float tiny_sizes[]={0,.001f,.25f,.75f};
    for (size_t i=0;i<sizeof(tiny_sizes)/sizeof(*tiny_sizes);++i) {
        AsterTextStyle small={.size=tiny_sizes[i]}; AsterTextLayout *tiny; AsterImage *raster;
        OK(aster_text_layout(t,"A",1,&small,&tiny)); AsterTextMetrics m=aster_text_metrics(tiny);
        CHECK(m.width<1 && m.first_baseline<1 && (!small.size ? !m.width && !m.height : true));
        OK(aster_text_image(tiny,g,(AsterColor){255,255,255,255},&raster,NULL,NULL));
        OK(aster_image_destroy(raster)); aster_text_layout_destroy(tiny);
    }
    uint32_t *target=calloc(800*480,4); CHECK(target);
    OK(aster_graphics_target(g,(AsterDrawTarget){target,800,480,800}));
    const char *source="Aster — shared Unicode shaping\n中文应用 · 你好世界\nمرحبا بالعالم 123 — العربية\nनमस्ते दुनिया\ne\xcc\x81 · naïve · fi ffi\nLatin العربية 中文 mixed direction";
    AsterTextLayout *l=layout(t,source,740); AsterImage *image; float x,y;
    OK(aster_text_image(l,g,(AsterColor){240,244,255,255},&image,&x,&y));
    AsterDrawNode *node; OK(aster_draw_image(g,image,&node));
    OK(aster_draw_transform(node,(AsterTransform){1,0,0,1,x+25,y+20}));
    OK(aster_draw_append(aster_graphics_root(g),node));
    const char *mixed_source="Aster مرحبا 中";
    AsterTextStyle mixed_style={.size=24,.line_height=48};
    AsterTextSpan spans[]={{.begin=0,.end=6,.style=mixed_style},{.begin=6,.end=16,.style=mixed_style},{.begin=16,.end=20,.style=mixed_style}};
    spans[1].style.size=32; spans[2].style.size=40;
    AsterTextLayout *mixed; AsterImage *mixed_image; AsterDrawNode *mixed_node;
    OK(aster_text_layout_spans(t,mixed_source,strlen(mixed_source),&mixed_style,spans,3,&mixed));
    OK(aster_text_image(mixed,g,(AsterColor){250,210,140,255},&mixed_image,&x,&y));
    OK(aster_draw_image(g,mixed_image,&mixed_node));
    OK(aster_draw_transform(mixed_node,(AsterTransform){1,0,0,1,x+25,y+390}));
    OK(aster_draw_append(aster_graphics_root(g),mixed_node));
    OK(aster_graphics_render(g,(AsterColor){20,25,40,255}));
    FILE *file=fopen(output,"wb"); CHECK(file); CHECK(fwrite(target,800*480*4,1,file)==1); fclose(file);
    size_t stable=aster_memory_stats(a).live_bytes;
    for (int i=0;i<100;++i) {
        AsterTextLayout *again=layout(t,source,740); AsterImage *bitmap;
        OK(aster_text_image(again,g,(AsterColor){200,180,160,255},&bitmap,NULL,NULL));
        OK(aster_image_destroy(bitmap)); aster_text_layout_destroy(again);
        CHECK(aster_memory_stats(a).live_bytes==stable);
    }
    printf("text backend=%d live=%zu peak=%zu glyphs=%zu\n",backend,stable,aster_memory_stats(a).peak_bytes,aster_text_metrics(l).glyphs);
    aster_text_layout_destroy(mixed); aster_graphics_destroy(g); aster_text_destroy(t); free(target);
    CHECK(aster_memory_stats(a).live_bytes==base);
    OK(aster_destroy(a)); CHECK(!m.bytes && !m.blocks);
}
static void lifecycle_faults(const char *path)
{
    TestMemory m={0}; Aster *a=test_instance(&m); OK(aster_mount(a,path));
    size_t base=aster_memory_stats(a).live_bytes, reached=0;
    for (size_t fail=1;fail<1000;++fail) {
        m.fail_at=m.calls+fail;
        AsterText *t=NULL;
        AsterStatus s=aster_text_create(a,4096,&t);
        bool injected=m.calls>=m.fail_at; m.fail_at=0;
        CHECK(s==(injected ? ASTER_NOMEM : ASTER_OK));
        aster_text_destroy(t); CHECK(aster_memory_stats(a).live_bytes==base);
        if (!injected) { reached=fail-1; break; }
    }
    CHECK(reached); printf("text create recovered failures=%zu\n",reached);
    AsterText *t; OK(aster_text_create(a,4096,&t));
    size_t text_base=aster_memory_stats(a).live_bytes; reached=0;
    for (size_t fail=1;fail<2000;++fail) {
        m.fail_at=m.calls+fail;
        AsterStatus s=aster_text_add_font(t,fonts[0],NULL);
        bool injected=m.calls>=m.fail_at; m.fail_at=0;
        CHECK(s==(injected ? ASTER_NOMEM : ASTER_OK));
        /* Shared HarfBuzz lazy objects may survive a failed add. Destroying
         * the text owner must still return exactly to the mount baseline. */
        aster_text_destroy(t); CHECK(aster_memory_stats(a).live_bytes==base);
        if (!injected) { reached=fail-1; break; }
        OK(aster_text_create(a,4096,&t)); CHECK(aster_memory_stats(a).live_bytes==text_base);
    }
    CHECK(reached); printf("font add recovered failures=%zu\n",reached);
    for (int i=0;i<100;++i) {
        OK(aster_text_create(a,4096,&t)); OK(aster_text_add_font(t,fonts[0],NULL));
        AsterTextLayout *l=layout(t,"owner cycle e\xcc\x81",0); aster_text_layout_destroy(l);
        aster_text_destroy(t); CHECK(aster_memory_stats(a).live_bytes==base);
    }
    OK(aster_destroy(a)); CHECK(!m.bytes && !m.blocks);
}
static void layout_faults(const char *path)
{
    size_t reached=0;
    for (size_t fail=1;fail<2000;++fail) {
        TestMemory m={0}; Aster *a=test_instance(&m); OK(aster_mount(a,path));
        size_t base=aster_memory_stats(a).live_bytes;
        AsterText *t; OK(aster_text_create(a,4096,&t));
        OK(aster_text_add_font(t,fonts[0],NULL)); OK(aster_text_add_font(t,fonts[1],NULL));
        const char *source="mixed مرحبا test e\xcc\x81";
        AsterTextStyle style={.size=24,.max_width=120,.line_height=40};
        AsterTextLayout *l=NULL;
        m.fail_at=m.calls+fail;
        AsterStatus s=aster_text_layout(t,source,strlen(source),&style,&l);
        bool injected=m.calls>=m.fail_at; m.fail_at=0;
        CHECK(s==(injected ? ASTER_NOMEM : ASTER_OK));
        aster_text_layout_destroy(l);
        l=layout(t,source,120); aster_text_layout_destroy(l);
        aster_text_destroy(t); CHECK(aster_memory_stats(a).live_bytes==base);
        OK(aster_destroy(a)); CHECK(!m.bytes && !m.blocks);
        if (!injected) { reached=fail-1; break; }
    }
    CHECK(reached); printf("text layout recovered failures=%zu\n",reached);
}
static void metric_faults(const char *path)
{
    size_t reached=0;
    for (size_t fail=1;fail<2000;++fail) {
        TestMemory m={0}; Aster *a=test_instance(&m); OK(aster_mount(a,path)); size_t base=aster_memory_stats(a).live_bytes;
        AsterText *t; OK(aster_text_create(a,4096,&t)); OK(aster_text_add_font(t,fonts[0],NULL));
        AsterFontMetrics metrics={0}; m.fail_at=m.calls+fail;
        AsterStatus status=aster_text_font_metrics(t,0,24,&metrics); bool injected=m.calls>=m.fail_at; m.fail_at=0;
        CHECK(status==(injected ? ASTER_NOMEM : ASTER_OK)); if (injected) CHECK(!metrics.ascent && !metrics.ch);
        OK(aster_text_font_metrics(t,0,24,&metrics)); CHECK(fabsf(metrics.ex-24*.536f)<1.0f/64);
        aster_text_destroy(t); CHECK(aster_memory_stats(a).live_bytes==base); OK(aster_destroy(a)); CHECK(!m.bytes && !m.blocks);
        if (!injected) { reached=fail-1; break; }
    }
    CHECK(reached); printf("font metrics recovered failures=%zu\n",reached);
}
typedef struct { TestMemory memory; size_t reads,fail; } FontIO;
static AsterStatus font_read_fault(void *context,void *file,uint64_t offset,void *buffer,size_t capacity,size_t *read)
{
    FontIO *io=context;
    if (++io->reads==io->fail) { *read=0; return ASTER_IO; }
    return aster_posix_platform().file_read_at(NULL,file,offset,buffer,capacity,read);
}
static void raster_io_retry(const char *path)
{
    FontIO io={0}; AsterConfig config; aster_config_init(&config); config.platform=aster_posix_platform();
    /* TestMemory is the initial member and is also the allocator context. */
    config.platform.context=&io; config.platform.allocate=test_allocate; config.platform.deallocate=test_free;
    config.platform.file_read_at=font_read_fault; Aster *a; OK(aster_create(&config,&a)); OK(aster_mount(a,path));
    AsterText *t; OK(aster_text_create(a,0,&t)); OK(aster_text_add_font(t,fonts[0],NULL));
    AsterGraphics *g; AsterStatus status=aster_graphics_create(a,ASTER_ROMAN,&g);
    if (status==ASTER_UNSUPPORTED) status=aster_graphics_create(a,ASTER_CAIRO,&g);
    if (status==ASTER_UNSUPPORTED) status=aster_graphics_create(a,ASTER_THORVG,&g); OK(status);
    AsterTextLayout *l=layout(t,"retry glyph reads",0); AsterImage *image; float x,y;
    OK(aster_text_image(l,g,(AsterColor){255,255,255,255},&image,&x,&y));
    AsterImageSize expected=aster_image_size(image); OK(aster_image_destroy(image));
    io.fail=io.reads+1; status=aster_text_image(l,g,(AsterColor){255,255,255,255},&image,NULL,NULL);
    CHECK(io.reads>=io.fail && status==ASTER_IO && !image); io.fail=0;
    float rx,ry; OK(aster_text_image(l,g,(AsterColor){255,255,255,255},&image,&rx,&ry));
    AsterImageSize actual=aster_image_size(image); CHECK(actual.width==expected.width && actual.height==expected.height && rx==x && ry==y);
    OK(aster_image_destroy(image)); aster_graphics_destroy(g); aster_text_destroy(t); OK(aster_destroy(a)); CHECK(!io.memory.bytes && !io.memory.blocks);
}
int main(int argc,char **argv)
{
    CHECK(argc==4);
    if (!strcmp(argv[2],"faults")) {
        lifecycle_faults(argv[1]); layout_faults(argv[1]); metric_faults(argv[1]); raster_io_retry(argv[1]); puts("Aster text fault recovery: PASS"); return 0;
    }
    AsterBackend backend=!strcmp(argv[2],"roman") ? ASTER_ROMAN : (!strcmp(argv[2],"cairo") ? ASTER_CAIRO : ASTER_THORVG);
    render(argv[1],backend,argv[3]);
    puts("Aster shared text: PASS"); return 0;
}
