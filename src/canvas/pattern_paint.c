/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "pattern.h"
#include "composite.h"
typedef struct {const CanvasPattern *pattern;CanvasMatrix inverse;uint8_t alpha;bool smooth;CanvasPatternShader shader;void *renderer;} PatternTile;
static AsterStatus pattern_tile(void *opaque,uint32_t *pixels,uint32_t stride,uint32_t w,uint32_t h,uint32_t x0,uint32_t y0)
{
    const PatternTile *p=opaque;
    return p->shader(p->renderer,p->pattern,p->inverse,p->alpha,p->smooth,(AsterDrawTarget){pixels,w,h,stride},x0,y0);
}
static AsterStatus composite_pattern(const CanvasPattern *pattern,CanvasMatrix inverse,CanvasMatrix path,
    const AsterPathCommand *commands,size_t count,const AsterPathStyle *style,bool stroke,const CanvasClip *clip,
    CanvasSurface *surface,const CanvasRendererOps *ops,void *renderer,uint8_t alpha,bool smooth,CanvasCompositeOperation op,CanvasPatternShader shader)
{
    AsterPathStyle coverage=*style;coverage.fill=coverage.stroke=(AsterBrush){0};AsterBrush white={.kind=ASTER_BRUSH_SOLID,.color={255,255,255,255}};
    if(stroke)coverage.stroke=white;else coverage.fill=white;
    AsterStatus status=ops->path(renderer,commands,count,&coverage,(AsterTransform){path.a,path.b,path.c,path.d,path.e,path.f},255,(CanvasClipView){0});
    PatternTile tile={.pattern=pattern,.inverse=inverse,.alpha=alpha,.smooth=smooth,.shader=shader,.renderer=renderer};
    if(status==ASTER_OK)status=canvas_composite_render(surface,ops,renderer,clip,op,pattern_tile,&tile);
    ops->reset(renderer);return status;
}
AsterStatus canvas_pattern_draw(const CanvasPattern *pattern,CanvasMatrix paint,CanvasMatrix path,
    const AsterPathCommand *commands,size_t count,const AsterPathStyle *style,bool stroke,const CanvasClip *clip,
    CanvasSurface *surface,const CanvasRendererOps *ops,void *renderer,uint8_t alpha,bool smooth,CanvasCompositeOperation op)
{
    if(!pattern->bitmap || !count || !alpha)return ASTER_OK;
    CanvasMatrix inverse;if(!canvas_matrix_inverse(canvas_matrix_multiply(paint,pattern->transform),&inverse)){
        AsterStatus status=canvas_composite_unbounded(op)?canvas_composite_render(surface,ops,renderer,clip,op,NULL,NULL):ASTER_OK;
        ops->reset(renderer);return status;
    }
    CanvasPatternShader shader=ops->pattern_shader?ops->pattern_shader(renderer,pattern,inverse,smooth):NULL;
    if(!shader)return ASTER_UNSUPPORTED;
    return composite_pattern(pattern,inverse,path,commands,count,style,stroke,clip,surface,ops,renderer,alpha,smooth,op,shader);
}
