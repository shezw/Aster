/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/graphics.h"
#include "test_memory.h"
int main(int argc, char **argv)
{
    CHECK(argc==3);
    AsterBackend backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"cairo")?ASTER_CAIRO:ASTER_THORVG));
    TestMemory memory={0}; Aster *a=test_instance(&memory); OK(aster_mount(a,argv[1]));
    size_t base=aster_memory_stats(a).live_bytes;
    AsterGraphics *g; OK(aster_graphics_create(a,backend,&g));
    size_t graph_base=aster_memory_stats(a).live_bytes;
    AsterImage *image; AsterDrawNode *node;
    OK(aster_image_load_png(g,"pixels.png",&image));
    OK(aster_draw_image(g,image,&node)); OK(aster_draw_append(aster_graphics_root(g),node));
    uint32_t target[4]={0}; OK(aster_graphics_target(g,(AsterDrawTarget){target,2,2,2}));
    OK(aster_graphics_render(g,(AsterColor){0,0,0,0}));
    const uint32_t expected[]={0xffff0000,0x80008000,0,0xffffffff};
    CHECK(memcmp(target,expected,sizeof(target))==0);
    aster_draw_destroy(node); OK(aster_image_destroy(image));
    CHECK(aster_memory_stats(a).live_bytes==graph_base);
    CHECK(aster_image_load_png(g,"missing.png",&image)==ASTER_NOT_FOUND);
    CHECK(aster_image_load_png(g,"truncated.png",&image)==ASTER_CORRUPT);
    CHECK(aster_image_load_png(g,"invalid.png",&image)==ASTER_CORRUPT);
    CHECK(aster_memory_stats(a).live_bytes==graph_base);
    AsterBitmap *bitmap=NULL;OK(aster_bitmap_load_png(a,"pixels.png",&bitmap));
    AsterImage *shared,*changed;OK(aster_image_from_bitmap(g,bitmap,&shared));OK(aster_image_from_bitmap(g,bitmap,&changed));
    const uint32_t opaque[]={0xff112233,0xff112233,0xff112233,0xff112233};
    memory.fail_at=memory.calls+1;CHECK(aster_image_update(changed,opaque,2)==ASTER_NOMEM);memory.fail_at=0;
    CHECK(!memcmp(aster_bitmap_pixels(bitmap),expected,sizeof(expected)));
    OK(aster_image_update(changed,opaque,2));CHECK(!memcmp(aster_bitmap_pixels(bitmap),expected,sizeof(expected)));
    OK(aster_draw_image(g,changed,&node));OK(aster_draw_append(aster_graphics_root(g),node));
    OK(aster_graphics_render(g,(AsterColor){0,0,0,0}));CHECK(!memcmp(target,opaque,sizeof(target)));aster_draw_destroy(node);
    OK(aster_draw_image(g,shared,&node));OK(aster_draw_append(aster_graphics_root(g),node));
    OK(aster_graphics_render(g,(AsterColor){0,0,0,0}));CHECK(!memcmp(target,expected,sizeof(target)));
    aster_graphics_reset(g);CHECK(!memcmp(aster_bitmap_pixels(bitmap),expected,sizeof(expected)));
    aster_bitmap_release(bitmap);CHECK(aster_memory_stats(a).live_bytes==graph_base);
    size_t reached=0;
    for (size_t fail=1;fail<200;++fail) {
        memory.fail_at=memory.calls+fail;
        AsterStatus s=aster_image_load_png(g,"pixels.png",&image);
        bool injected=memory.calls>=memory.fail_at;
        memory.fail_at=0;
        CHECK(s==(injected ? ASTER_NOMEM : ASTER_OK));
        if (image) OK(aster_image_destroy(image));
        CHECK(aster_memory_stats(a).live_bytes==graph_base);
        if (!injected) { reached=fail-1; break; }
    }
    CHECK(reached);
    printf("PNG recovered allocation failures=%zu\n",reached);
    aster_graphics_destroy(g); CHECK(aster_memory_stats(a).live_bytes==base);
    OK(aster_destroy(a)); CHECK(!memory.bytes && !memory.blocks);
    puts("Aster streaming PNG: PASS"); return 0;
}
