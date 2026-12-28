/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/graphics.h"
#include "test_memory.h"
int main(int argc,char **argv)
{
    CHECK(argc==2); AsterBackend backend=!strcmp(argv[1],"roman") ? ASTER_ROMAN : !strcmp(argv[1],"cairo") ? ASTER_CAIRO : ASTER_THORVG;
    TestMemory m={0}; Aster *a=test_instance(&m); size_t base=aster_memory_stats(a).live_bytes;
    AsterGraphics *g; OK(aster_graphics_create(a,backend,&g));
    size_t graph_base=aster_memory_stats(a).live_bytes;
    AsterImage *image; float x,y;
    OK(aster_image_round_rect_shadow(g,64,48,8,12,2,(AsterColor){40,80,160,255},&image,&x,&y));
    AsterImageSize size=aster_image_size(image); CHECK(size.width>68 && size.height>52 && x<0 && y<0);
    uint32_t *pixels=calloc((size_t)size.width*size.height,4); CHECK(pixels);
    OK(aster_graphics_target(g,(AsterDrawTarget){pixels,size.width,size.height,size.width}));
    AsterDrawNode *node; OK(aster_draw_image(g,image,&node)); OK(aster_draw_append(aster_graphics_root(g),node));
    OK(aster_graphics_render(g,(AsterColor){0,0,0,0}));
    unsigned mid_y=size.height/2, mid_x=size.width/2;
    CHECK((pixels[(size_t)mid_y*size.width+mid_x]>>24)>250);
    CHECK((pixels[0]>>24)<2);
    for (unsigned row=0;row<size.height;++row) for (unsigned col=0;col<size.width;++col) {
        uint32_t p=pixels[(size_t)row*size.width+col]; unsigned alpha=p>>24;
        CHECK(((p>>16)&255)<=alpha && ((p>>8)&255)<=alpha && (p&255)<=alpha);
        CHECK(p==pixels[(size_t)row*size.width+(size.width-1-col)]);
        CHECK(p==pixels[(size_t)(size.height-1-row)*size.width+col]);
    }
    for (unsigned col=1;col<mid_x;++col)
        CHECK((pixels[(size_t)mid_y*size.width+col]>>24)>=(pixels[(size_t)mid_y*size.width+col-1]>>24));
    aster_draw_destroy(node); OK(aster_image_destroy(image)); free(pixels);
    CHECK(aster_memory_stats(a).live_bytes==graph_base);
    size_t reached=0;
    for (size_t fail=1;fail<20;++fail) {
        m.fail_at=m.calls+fail;
        AsterStatus s=aster_image_round_rect_shadow(g,64,48,8,12,2,(AsterColor){40,80,160,255},&image,NULL,NULL);
        bool injected=m.calls>=m.fail_at; m.fail_at=0;
        CHECK(s==(injected ? ASTER_NOMEM : ASTER_OK)); if (image) OK(aster_image_destroy(image));
        CHECK(aster_memory_stats(a).live_bytes==graph_base);
        if (!injected) { reached=fail-1; break; }
    }
    CHECK(reached);
    printf("shadow recovered failures=%zu peak=%zu\n",reached,aster_memory_stats(a).peak_bytes);
    aster_graphics_destroy(g); CHECK(aster_memory_stats(a).live_bytes==base);
    OK(aster_destroy(a)); CHECK(!m.bytes && !m.blocks);
    return 0;
}
