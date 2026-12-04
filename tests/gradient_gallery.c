/* Aster | A S T E R | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "gradient_span_oracle.h"
#include "background_paint.h"
#include "background_sample.h"
#include "test_memory.h"

enum { WIDTH=320,HEIGHT=112 };
/* File order: procedural then native for each CSS value. Even cases kept
 * on the procedural path in production can be visually evaluated here. */
static const char *const gradients[]={
    "linear-gradient(to bottom, transparent, #723b26)",
    "linear-gradient(to bottom, #723b26, #161613)",
    "radial-gradient(ellipse 140px 61px at 40% 54%, #ffe7a1, #cd6046 52%, #302837)",
    "linear-gradient(103deg, rgba(246,54,72,.9), rgba(33,147,245,.1))",
    "linear-gradient(30deg, #182435 0%, #182435 49.8%, #f2bd74 49.8%, #f2bd74 50.2%, #253443 50.2%, #253443 100%)",
    "linear-gradient(to right, color(srgb 1 0 0), blue)",
    "repeating-linear-gradient(31deg, #182435 0px, #182435 .6px, #efb774 .6px, #efb774 1.2px)"
};
void gradient_gallery(Aster *owner,AsterBackend backend,const char *output)
{
    (void)test_instance;
    AsterBitmap *photo=NULL;OK(aster_bitmap_load(owner,"ridge-wide.jpg",&photo));
    AsterImageSize size=aster_bitmap_size(photo);CHECK(size.width>=WIDTH && size.height>=HEIGHT);
    FILE *file=fopen(output,"wb");CHECK(file);
    uint32_t *pixels=malloc(WIDTH*HEIGHT*4);CHECK(pixels);
    CssNumericContext numeric={.font_size=16,.root_font_size=16,.viewport_width=WIDTH,.viewport_height=HEIGHT,.percent_basis=1};
    const float current[]={0,0,0,1};
    for(unsigned i=0;i<sizeof(gradients)/sizeof(*gradients);i++){
        CssSyntax syntax={0};CssGradient *gradient=NULL;
        OK(css_tokenize(owner,gradients[i],strlen(gradients[i]),false,&syntax));
        OK(css_gradient_compute(owner,&syntax,(CssRange){0,(uint32_t)syntax.count-1},&numeric,&gradient));
        ViewBackgroundSample sample={.geometry={.size={WIDTH,HEIGHT},.step={WIDTH,HEIGHT}},.map=CSS_AFFINE_IDENTITY};
        OK(css_gradient_resolve(gradient,WIDTH,HEIGHT,current,&sample.gradient));
        for(unsigned native=0;native<2;native++){
            AsterGraphics *g=NULL;AsterPath *p=NULL;AsterDrawNode *draw=NULL;
            OK(aster_graphics_create(owner,backend,&g));OK(aster_path_create(g,&p));OK(aster_path_round_rect(p,0,0,WIDTH,HEIGHT,0));
            for(unsigned y=0;y<HEIGHT;y++)for(unsigned x=0;x<WIDTH;x++){
                uint32_t value=0xff182435;
                if(i==0)value=aster_bitmap_pixels(photo)[(size_t)((size.height-HEIGHT)/2+y)*size.width+(size.width-WIDTH)/2+x];
                if(i==3)value=((x/16+y/16)&1)?0xffdee1e4:0xff838990;
                pixels[y*WIDTH+x]=value;
            }
            if(native)OK(view_background_gradient_path(g,p,&sample.gradient,0,0,&draw));
            else{
                AsterRasterSource source={&sample,gradient_reference_span};
                OK(aster_draw_raster(g,p,ASTER_FILL_NONZERO,&source,&draw));
            }
            OK(aster_draw_append(aster_graphics_root(g),draw));
            OK(aster_graphics_target(g,(AsterDrawTarget){pixels,WIDTH,HEIGHT,WIDTH}));OK(aster_graphics_render_over(g));
            CHECK(fwrite(pixels,4,WIDTH*HEIGHT,file)==WIDTH*HEIGHT);aster_graphics_destroy(g);
        }
        css_gradient_used_clear(&sample.gradient);css_gradient_release(gradient);css_syntax_destroy(&syntax);
    }
    free(pixels);CHECK(fclose(file)==0);aster_bitmap_release(photo);
}

/* Alternating uncomposited ARGB rows: legacy area reference and production
 * native tile. The review tool composites the same checker behind both. */
void gradient_detail(Aster *owner,AsterBackend backend,const char *name)
{
    enum {W=40,H=12};
    const char *cases[]={
        "linear-gradient(74deg,rgba(255,50,30,.5) 50%,rgba(0,90,255,.25) 50%)",
        "radial-gradient(circle at 20.5px 6.5px,red .25px,blue .25px)",
        "radial-gradient(circle .25px at 20.5px 6.5px,red,blue)",
        "repeating-linear-gradient(90deg,#182435 0px .6px,#efb774 .6px 1.2px)"};
    FILE *out=fopen(name,"wb");CHECK(out);
    AsterGraphics *graphics;OK(aster_graphics_create(owner,backend,&graphics));
    const float current[]={0,0,0,1};
    for(size_t k=0;k<sizeof(cases)/sizeof(*cases);++k){
        CssSyntax syntax={0};CssGradient *gradient=NULL;
        CssNumericContext numeric={.font_size=16,.viewport_width=W,.viewport_height=H,.percent_basis=1};
        OK(css_tokenize(owner,cases[k],strlen(cases[k]),false,&syntax));
        OK(css_gradient_compute(owner,&syntax,(CssRange){0,(uint32_t)syntax.count-1},&numeric,&gradient));
        ViewBackgroundSample s={.geometry={.size={W,H},.step={W,H}},.map=CSS_AFFINE_IDENTITY};
        OK(css_gradient_resolve(gradient,W,H,current,&s.gradient));
        AsterDrawNode *node;OK(view_background_gradient_texture(graphics,&s,&node,true));
        for(unsigned y=0;y<H;++y){
            uint32_t reference[W],native[W];
            AsterRasterSpan row={.x=.5,.y=y+.5,.dx=1,.ey=1,.count=W};
            for(unsigned x=0;x<W;++x){
                CssGradientFootprint f={x+.5,y+.5,1,0,0,1,W,H};
                reference[x]=css_gradient_sample_pixel(&s.gradient,&f);
            }
            OK(view_background_sample(&s,&row,native));
            CHECK(fwrite(reference,sizeof(*reference),W,out)==W);
            CHECK(fwrite(native,sizeof(*native),W,out)==W);
        }
        aster_vector_texture_destroy(s.vector);css_gradient_used_clear(&s.gradient);
        css_gradient_release(gradient);css_syntax_destroy(&syntax);
    }
    aster_graphics_destroy(graphics);CHECK(fclose(out)==0);
}
