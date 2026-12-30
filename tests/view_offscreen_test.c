/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#include "../src/canvas/paint.h"
#include "test_memory.h"
int main(int argc,char **argv)
{
    CHECK(argc==3);AsterBackend backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"cairo")?ASTER_CAIRO:ASTER_THORVG));
    TestMemory memory={0};Aster *a=test_instance(&memory);size_t base=aster_memory_stats(a).live_bytes;
    OK(aster_mount(a,argv[1]));AsterDocument *doc;OK(aster_document_create(a,&doc));
    const char html[]="<!doctype html><style>body{margin:0;background:#123;color:white;font:18px Test}div{padding:12px;background:#648}</style><div>Page text</div>";
    AsterHTMLParser *parser;OK(aster_html_parser_create(doc,NULL,NULL,&parser));
    OK(aster_html_parser_feed(parser,html,sizeof(html)-1,true));OK(aster_html_parser_destroy(parser));
    AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};AsterViewConfig config;aster_view_config_init(&config);
    config.width=config.height=128;config.backend=backend;config.fonts=&font;config.font_count=1;
    AsterView *view;OK(aster_view_create(doc,&config,&view));
    uint32_t pixels[128*128],reference[128*128],offscreen_pixels[128*128],offscreen_reference[128*128];
    AsterDrawTarget target={pixels,128,128,128};OK(aster_view_render(view,target));memcpy(reference,pixels,sizeof(pixels));
    AsterGraphics *offscreen;size_t before=aster_memory_stats(a).live_bytes;
    OK(aster_graphics_create_offscreen(view->graphics,&offscreen));
    OK(aster_graphics_target(offscreen,(AsterDrawTarget){offscreen_pixels,128,128,128}));
    /* Shared text shaping emits an independently owned raster image into the
     * other scene. The old page's text/font lifetime must not be borrowed. */
    uint32_t font_id;OK(aster_text_font_at(view->text,0,&font_id));
    AsterTextStyle style={.fonts=&font_id,.font_count=1,.size=18,.max_width=128};AsterTextLayout *layout;
    OK(aster_text_layout(view->text,"Canvas",6,&style,&layout));AsterImage *image;float x,y;
    OK(aster_text_image(layout,offscreen,(AsterColor){255,255,255,255},&image,&x,&y));aster_text_layout_destroy(layout);
    AsterDrawNode *draw;OK(aster_draw_image(offscreen,image,&draw));OK(aster_draw_append(aster_graphics_root(offscreen),draw));
    OK(aster_draw_transform(draw,(AsterTransform){1,0,0,1,10,10}));
    memory.fail_at=memory.calls+1;AsterStatus status=aster_graphics_render(offscreen,(AsterColor){0,0,0,255});
    bool injected=memory.calls>=memory.fail_at;memory.fail_at=0;CHECK(injected && status==ASTER_NOMEM);
    OK(aster_view_render(view,target));CHECK(!memcmp(reference,pixels,sizeof(pixels)));
    OK(aster_graphics_render(offscreen,(AsterColor){0,0,0,255}));memcpy(offscreen_reference,offscreen_pixels,sizeof(offscreen_pixels));
    unsigned ink=0;for(size_t i=0;i<128*128;++i)if(offscreen_pixels[i]!=0xff000000u)++ink;CHECK(ink>100);
    printf("backend=%d page_plus_text_scene_added_bytes=%zu internal_target_bytes=65536(separate-test-storage)\n",backend,aster_memory_stats(a).live_bytes-before);
    CanvasPaint *canvas;OK(canvas_paint_create(a,16,16,&canvas));
    OK(canvas_paint_rect(canvas,0,0,16,16,false));
    memory.fail_at=memory.calls+1;CHECK(canvas_paint_flush(canvas)==ASTER_NOMEM);memory.fail_at=0;
    CHECK(canvas_paint_info(canvas).lost);OK(canvas_paint_reset(canvas,16,16));
    OK(canvas_paint_rect(canvas,0,0,16,16,false));OK(canvas_paint_flush(canvas));
    for(unsigned i=0;i<3;++i){
        OK(aster_view_destroy(view));OK(aster_graphics_render(offscreen,(AsterColor){0,0,0,255}));
        CHECK(!memcmp(offscreen_reference,offscreen_pixels,sizeof(offscreen_pixels)));
        OK(aster_view_create(doc,&config,&view));OK(aster_view_render(view,target));CHECK(!memcmp(reference,pixels,sizeof(pixels)));
        AsterBitmap *b;OK(canvas_paint_snapshot(canvas,&b));CHECK(aster_bitmap_pixels(b)[0]==0xff000000);aster_bitmap_release(b);
    }
    OK(aster_document_destroy(doc));OK(aster_graphics_render(offscreen,(AsterColor){0,0,0,255}));
    CHECK(!memcmp(offscreen_reference,offscreen_pixels,sizeof(offscreen_pixels)));
    OK(canvas_paint_rect(canvas,0,0,1,1,false));OK(canvas_paint_flush(canvas));
    aster_close(a);CHECK(aster_memory_stats(a).live_bytes==base);OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);
    puts("PASS retained offscreen text and Canvas pixels across OOM/page recreation/document destruction/full close");return 0;
}
