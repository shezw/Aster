/* Aster | A S T E R | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "background_paint.h"
#include "gradient_span_oracle.h"
#include "test_memory.h"
#include <math.h>
#include <cairo.h>
#include <thorvg_capi.h>

/* Linux/ELF test executable only. Linker wrapping leaves both adapters and
 * the production libraries unchanged. The native path row is a positive
 * control for shape AA, separate from the hard stops inside a brush. */
enum { W=320, H=112, BAND_ROWS=8 };
static const char *quality;
static unsigned settings_applied,filters_applied;
/* Independent switch for the Cairo gradient pattern's own sampling hint. */
static const char *pattern_filter;
extern void __real_cairo_set_source(cairo_t *,cairo_pattern_t *);
void __wrap_cairo_set_source(cairo_t *cr,cairo_pattern_t *pattern)
{
    if(pattern_filter && cairo_pattern_get_type(pattern)==CAIRO_PATTERN_TYPE_LINEAR){
        cairo_pattern_set_filter(pattern,!strcmp(pattern_filter,"best")?CAIRO_FILTER_BEST:CAIRO_FILTER_NEAREST);
        ++filters_applied;
    }
    __real_cairo_set_source(cr,pattern);
}
extern void __real_cairo_set_antialias(cairo_t *,cairo_antialias_t);
extern Tvg_Canvas __real_tvg_swcanvas_create(Tvg_Engine_Option);
void __wrap_cairo_set_antialias(cairo_t *cr,cairo_antialias_t mode)
{
    ++settings_applied;
    if(!strcmp(quality,"off"))mode=CAIRO_ANTIALIAS_NONE;
    if(!strcmp(quality,"high"))mode=CAIRO_ANTIALIAS_BEST;
    __real_cairo_set_antialias(cr,mode);
}
Tvg_Canvas __wrap_tvg_swcanvas_create(Tvg_Engine_Option mode)
{
    ++settings_applied;
    if(!strcmp(quality,"off"))mode=TVG_ENGINE_OPTION_ALIASED;
    return __real_tvg_swcanvas_create(mode);
}

static void solid(AsterGraphics *g,AsterDrawNode *parent,const AsterPathCommand *cmd,size_t count,AsterColor color)
{
    AsterPath *path;AsterDrawNode *node;
    AsterPathStyle style={.fill={.kind=ASTER_BRUSH_SOLID,.color=color}};
    OK(aster_path_create(g,&path));OK(aster_path_set(path,cmd,count));
    OK(aster_draw_path(g,path,&style,&node));OK(aster_draw_append(parent,node));
}
static void strip(AsterPathCommand cmd[5],const CssGradientUsed *gradient,double start,double end)
{
    const double normal[]={start,end,end,start},tangent[]={-512,-512,512,512};
    for(unsigned i=0;i<4;i++){
        cmd[i]=(AsterPathCommand){i?ASTER_LINE:ASTER_MOVE,{
            (float)(gradient->x+normal[i]*gradient->dx-tangent[i]*gradient->dy),
            (float)(gradient->y+normal[i]*gradient->dy+tangent[i]*gradient->dx)}};
    }
    cmd[4]=(AsterPathCommand){.op=ASTER_CLOSE};
}
static void bands(AsterGraphics *g,AsterDrawNode *group,const CssGradientUsed *u,bool periodic)
{
    const AsterColor dark={24,36,53,255},gold={242,189,116,255},right={37,52,67,255},stripe={239,183,116,255};
    AsterPathCommand rect[]={{ASTER_MOVE,{0,0}},{ASTER_LINE,{W,0}},{ASTER_LINE,{W,H}},{ASTER_LINE,{0,H}},{.op=ASTER_CLOSE}};
    solid(g,group,rect,5,periodic?dark:gold);
    if(!periodic){
        AsterPathCommand cmd[5];
        strip(cmd,u,-1,u->stops[1].position);solid(g,group,cmd,5,dark);
        strip(cmd,u,u->stops[3].position,u->length+1);solid(g,group,cmd,5,right);
    }else{
        double period=u->stops[3].position;
        size_t count=(size_t)ceil(u->length/period);
        AsterPathCommand *cmd=calloc(count*5,sizeof(*cmd));CHECK(cmd);
        for(size_t k=0;k<count;k++)strip(cmd+k*5,u,k*period+u->stops[1].position,(k+1)*period);
        solid(g,group,cmd,count*5,stripe);free(cmd);
    }
}
/* Box-resolve in target sRGB codes; opaque colors throughout. Banding
 * bounds scratch memory without changing the logical CSS gradient box. */
static void capture(Aster *a,AsterBackend backend,ViewBackgroundSample *sample,
                    bool periodic,unsigned route,unsigned scale,FILE *out)
{
    AsterGraphics *g;AsterDrawNode *group;
    OK(aster_graphics_create(a,backend,&g));OK(aster_draw_group(g,&group));
    OK(aster_draw_append(aster_graphics_root(g),group));
    if(route==2)bands(g,group,&sample->gradient,periodic);
    else{
        AsterDrawNode *node;AsterPath *path;OK(aster_path_create(g,&path));OK(aster_path_round_rect(path,0,0,W,H,0));
        if(route==1)OK(view_background_gradient_path(g,path,&sample->gradient,0,0,&node));
        else{AsterRasterSource src={sample,gradient_reference_span};OK(aster_draw_raster(g,path,ASTER_FILL_NONZERO,&src,&node));}
        OK(aster_draw_append(group,node));
    }
    const unsigned sw=W*scale,sh=BAND_ROWS*scale,n=scale*scale;
    uint32_t *pixels=malloc((size_t)sw*sh*4);CHECK(pixels);
    OK(aster_graphics_target(g,(AsterDrawTarget){pixels,sw,sh,sw}));
    for(unsigned y0=0;y0<H;y0+=BAND_ROWS){
        OK(aster_draw_transform(group,(AsterTransform){scale,0,0,scale,0,-(float)(y0*scale)}));
        AsterColor clear=(route==2 && !periodic)?(AsterColor){242,189,116,255}:(AsterColor){24,36,53,255};
        OK(aster_graphics_render(g,clear));
        for(unsigned y=0;y<BAND_ROWS;y++)for(unsigned x=0;x<W;x++){
            unsigned sums[3]={0};
            for(unsigned sy=0;sy<scale;sy++)for(unsigned sx=0;sx<scale;sx++){
                uint32_t pixel=pixels[(y*scale+sy)*sw+x*scale+sx];CHECK((pixel>>24)==255);
                for(unsigned c=0;c<3;c++)sums[c]+=(pixel>>(8*c))&255;
            }
            uint32_t result=0xff000000;
            for(unsigned c=0;c<3;c++)result|=((sums[c]+n/2)/n)<<(8*c);
            CHECK(fwrite(&result,4,1,out)==1);
        }
    }
    free(pixels);aster_graphics_destroy(g);
}
int main(int argc,char **argv)
{
    CHECK(argc==4 && (!strcmp(argv[1],"cairo") || !strcmp(argv[1],"thorvg")));
    pattern_filter=getenv("ASTER_TEST_GRADIENT_FILTER");
    CHECK(!pattern_filter || !strcmp(pattern_filter,"best") || !strcmp(pattern_filter,"nearest"));
    quality=argv[2];CHECK(!strcmp(quality,"off") || !strcmp(quality,"adapter") || !strcmp(quality,"high"));
    const char *css[]={
        "linear-gradient(30deg, #182435 0%, #182435 49.8%, #f2bd74 49.8%, #f2bd74 50.2%, #253443 50.2%, #253443 100%)",
        "repeating-linear-gradient(31deg, #182435 0px, #182435 .6px, #efb774 .6px, #efb774 1.2px)"};
    TestMemory memory={0};Aster *a=test_instance(&memory);AsterBackend backend=!strcmp(argv[1],"cairo")?ASTER_CAIRO:ASTER_THORVG;
    FILE *out=fopen(argv[3],"wb");CHECK(out);
    for(unsigned i=0;i<2;i++){
        CssSyntax syn={0};CssGradient *gradient;CssNumericContext numeric={.font_size=16,.root_font_size=16,.viewport_width=W,.viewport_height=H,.percent_basis=1};
        OK(css_tokenize(a,css[i],strlen(css[i]),false,&syn));
        OK(css_gradient_compute(a,&syn,(CssRange){0,(uint32_t)syn.count-1},&numeric,&gradient));
        ViewBackgroundSample sample={.geometry={.size={W,H},.step={W,H}},.map=CSS_AFFINE_IDENTITY};
        OK(css_gradient_resolve(gradient,W,H,(float[]){0,0,0,1},&sample.gradient));
        for(unsigned route=0;route<3;route++)capture(a,backend,&sample,i!=0,route,1,out);
        if(!strcmp(quality,"high")){
            for(unsigned scale=4;scale<=8;scale*=2)
                for(unsigned route=0;route<2;route++)capture(a,backend,&sample,i!=0,route,scale,out);
        }
        css_gradient_used_clear(&sample.gradient);css_gradient_release(gradient);css_syntax_destroy(&syn);
    }
    CHECK(!pattern_filter || filters_applied);CHECK(settings_applied);CHECK(!fclose(out));OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);
    return 0;
}
