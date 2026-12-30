/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "geometry.h"
#include "test_memory.h"
#include "svg_cases.h"
static AsterStatus geometry(Aster *a,const SvgCase *c,SvgGeometry *g)
{
    const double *p=c->numbers;
    if(!strcmp(c->tag,"path"))return svg_path_parse(a,c->data,strlen(c->data),g);
    if(!strcmp(c->tag,"rect"))return svg_geometry_rect(a,p[0],p[1],p[2],p[3],p[4],p[5],g);
    if(!strcmp(c->tag,"circle"))return svg_geometry_ellipse(a,p[0],p[1],p[2],p[2],g);
    if(!strcmp(c->tag,"ellipse"))return svg_geometry_ellipse(a,p[0],p[1],p[2],p[3],g);
    return svg_geometry_points(a,c->data,strlen(c->data),!strcmp(c->tag,"polygon"),g);
}
static AsterStatus scene(Aster *a,AsterGraphics *graphics,FILE *json)
{
    if(json)fputs("[\n",json);
    for(size_t i=0;i<sizeof(svg_cases)/sizeof(*svg_cases);++i){
        const SvgCase *c=svg_cases+i;SvgGeometry g;AsterStatus status=geometry(a,c,&g);
        if(status!=ASTER_OK && !(status==ASTER_INVALID && c->invalid))return status;
        SvgBounds b=svg_geometry_bounds(&g);SvgMatrix transform=SVG_IDENTITY,viewport=SVG_IDENTITY;
        status=svg_transform_parse(c->transform,strlen(c->transform),&transform);
        if(status==ASTER_INVALID && c->invalid_transform)status=ASTER_OK;
        if(status==ASTER_OK && c->has_viewbox)status=svg_viewbox_matrix(c->viewbox,128,112,c->aspect,strlen(c->aspect),&viewport);
        if(status!=ASTER_OK){svg_geometry_free(&g);return status;}
        SvgMatrix matrix=svg_matrix_multiply(viewport,transform);
        if(json)fprintf(json,"%s{\"id\":\"%s\",\"bounds\":[%.9g,%.9g,%.9g,%.9g],\"matrix\":[%.9g,%.9g,%.9g,%.9g,%.9g,%.9g]}",
            i?",\n":"",c->id,b.x,b.y,b.width,b.height,matrix.a,matrix.b,matrix.c,matrix.d,matrix.e,matrix.f);
        AsterPath *path=NULL,*clip=NULL;AsterDrawNode *cell=NULL,*draw=NULL;
        status=aster_path_create(graphics,&path);
        if(status==ASTER_OK)status=aster_path_set(path,g.commands,g.count);svg_geometry_free(&g);
        if(status==ASTER_OK)status=aster_draw_group(graphics,&cell);
        if(status==ASTER_OK)status=aster_draw_append(aster_graphics_root(graphics),cell);
        if(status==ASTER_OK)status=aster_draw_transform(cell,(AsterTransform){1,0,0,1,(float)(i%4*128),(float)(i/4*112)});
        if(status==ASTER_OK)status=aster_path_create(graphics,&clip);
        if(status==ASTER_OK)status=aster_path_round_rect(clip,0,0,128,112,0);
        if(status==ASTER_OK)status=aster_draw_clip(cell,clip,ASTER_FILL_NONZERO);
        AsterBrush brush={.kind=ASTER_BRUSH_SOLID,.color={c->color[0],c->color[1],c->color[2],255}};
        AsterPathStyle style={.rule=c->evenodd?ASTER_FILL_EVENODD:ASTER_FILL_NONZERO,.stroke_width=4,
            .cap=ASTER_CAP_ROUND,.join=ASTER_JOIN_ROUND,.miter_limit=4};
        if(c->stroke)style.stroke=brush;else style.fill=brush;
        if(status==ASTER_OK)status=aster_draw_path(graphics,path,&style,&draw);
        if(status==ASTER_OK)status=aster_draw_transform(draw,(AsterTransform){(float)matrix.a,(float)matrix.b,(float)matrix.c,(float)matrix.d,(float)matrix.e,(float)matrix.f});
        if(status==ASTER_OK)status=aster_draw_append(cell,draw);
        if(status!=ASTER_OK)return status;
    }
    if(json)fputs("\n]\n",json);return ASTER_OK;
}
int main(int argc,char **argv)
{
    CHECK(argc==4);AsterBackend backend=(!strcmp(argv[1],"roman")?ASTER_ROMAN:(!strcmp(argv[1],"cairo")?ASTER_CAIRO:ASTER_THORVG));
    TestMemory memory={0};Aster *a=test_instance(&memory);size_t base=aster_memory_stats(a).live_bytes;
    AsterGraphics *graphics=NULL;OK(aster_graphics_create(a,backend,&graphics));
    uint32_t *pixels=calloc(512*896,4);CHECK(pixels);OK(aster_graphics_target(graphics,(AsterDrawTarget){pixels,512,896,512}));
    FILE *json=fopen(argv[3],"w");CHECK(json);OK(scene(a,graphics,json));CHECK(!fclose(json));
    OK(aster_graphics_render(graphics,(AsterColor){255,255,255,255}));
    FILE *raw=fopen(argv[2],"wb");CHECK(raw);CHECK(fwrite(pixels,4,512*896,raw)==512*896);CHECK(!fclose(raw));
    /* Real scene replacement exercises backend cache and geometry ownership. */
    size_t steady=aster_memory_stats(a).live_bytes;
    for(unsigned i=0;i<100;++i){aster_graphics_reset(graphics);OK(scene(a,graphics,NULL));OK(aster_graphics_render(graphics,(AsterColor){255,255,255,255}));
        CHECK(aster_memory_stats(a).live_bytes==steady);}
    aster_graphics_destroy(graphics);CHECK(aster_memory_stats(a).live_bytes==base);
    /* Fail every construction allocation. Backend render failures are already
     * covered by graphics_test; this sweep covers the new conversion/submission. */
    size_t reached=0;
    for(size_t fail=1;fail<3000;++fail){
        OK(aster_graphics_create(a,backend,&graphics));memory.fail_at=memory.calls+fail;
        AsterStatus status=scene(a,graphics,NULL);bool injected=memory.calls>=memory.fail_at;memory.fail_at=0;
        CHECK(status==(injected?ASTER_NOMEM:ASTER_OK));aster_graphics_destroy(graphics);CHECK(aster_memory_stats(a).live_bytes==base);
        if(!injected){reached=fail-1;break;}
    }
    CHECK(reached);printf("backend=%s cases=%zu replacements=100 recovered_allocations=%zu peak_bytes=%zu external_target_bytes=%u\n",
        argv[1],sizeof(svg_cases)/sizeof(*svg_cases),reached,aster_memory_stats(a).peak_bytes,512*896*4);
    free(pixels);OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);return 0;
}
