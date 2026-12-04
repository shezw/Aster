/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "composite.h"
#include "internal.h"
#include <math.h>
bool canvas_composite_unbounded(CanvasCompositeOperation op)
{return op==CANVAS_COPY || op==CANVAS_SOURCE_IN || op==CANVAS_SOURCE_OUT || op==CANVAS_DESTINATION_IN || op==CANVAS_DESTINATION_ATOP;}
AsterStatus canvas_composite_render(CanvasSurface *surface,const CanvasRendererOps *ops,void *renderer,
    const CanvasClip *clip,CanvasCompositeOperation op,CanvasTileFilter filter,void *filter_context)
{
    if(!surface || !ops || !renderer || (unsigned)op>CANVAS_SCREEN)return ASTER_INVALID;
    if(!surface->width || !surface->height || (clip&&clip->empty))return ASTER_OK;
    if(!ops->render_region || !ops->composite)return ASTER_UNSUPPORTED;
    double left=0,top=0,right=surface->width,bottom=surface->height;
    if(clip){left=fmax(left,clip->left);top=fmax(top,clip->top);right=fmin(right,clip->right);bottom=fmin(bottom,clip->bottom);}
    if(!canvas_composite_unbounded(op) && ops->bounds){double b[4];
        if(!ops->bounds(renderer,b))return ASTER_OK;
        left=fmax(left,floor(b[0]-1));top=fmax(top,floor(b[1]-1));right=fmin(right,ceil(b[2]+1));bottom=fmin(bottom,ceil(b[3]+1));
    }
    if(left>=right || top>=bottom)return ASTER_OK;
    uint32_t x0=(uint32_t)floor(left),y0=(uint32_t)floor(top),x1=(uint32_t)ceil(right),y1=(uint32_t)ceil(bottom);
    bool mask_needed=clip&&!clip->rectangle;
    bool fractional=clip&&clip->rectangle&&(clip->left!=floor(clip->left) || clip->top!=floor(clip->top) || clip->right!=floor(clip->right) || clip->bottom!=floor(clip->bottom));
    enum{W=128,H=32};Aster *a=surface->owner;uint32_t *pixels=NULL,*tile=NULL,*mask=NULL;void *mask_renderer=NULL;
    tile=aster_allocate(a,W*H*4);if(!tile)return ASTER_NOMEM;
    AsterStatus status=ASTER_OK;
    if(mask_needed){
        mask=aster_allocate(a,W*H*4);if(!mask)status=ASTER_NOMEM;
        if(status==ASTER_OK)status=ops->create(a,&mask_renderer);
        AsterPathCommand rectangle[]={{ASTER_MOVE,{0,0}},{ASTER_LINE,{surface->width,0}},
            {ASTER_LINE,{surface->width,surface->height}},{ASTER_LINE,{0,surface->height}},{ASTER_CLOSE,{0}}};
        AsterPathStyle white={.fill={.kind=ASTER_BRUSH_SOLID,.color={255,255,255,255}}};
        if(status==ASTER_OK)status=ops->path(mask_renderer,rectangle,5,&white,ASTER_TRANSFORM_IDENTITY,255,(CanvasClipView){clip,0,0});
    }
    if(status==ASTER_OK)status=canvas_surface_draw_pixels(surface,&pixels);
    for(uint32_t y=y0;status==ASTER_OK&&y<y1;y+=H)for(uint32_t x=x0;status==ASTER_OK&&x<x1;x+=W){
        uint32_t w=x1-x<W?x1-x:W,h=y1-y<H?y1-y:H;
        memset(tile,0,W*H*4);status=ops->render_region(renderer,tile,W,H,x,y);
        if(status==ASTER_OK && filter)status=filter(filter_context,tile,W,w,h,x,y);
        if(status==ASTER_OK && mask){memset(mask,0,W*H*4);status=ops->render_region(mask_renderer,mask,W,H,x,y);}
        if(status!=ASTER_OK)break;
        if(op==CANVAS_COPY && !mask && !fractional && !surface->opaque){
            for(uint32_t row=0;row<h;++row){
                uint32_t *dst=pixels+(size_t)(y+row)*surface->width+x;
                memcpy(dst,tile+row*W,w*sizeof(*dst));
            }
            continue;
        }
        AsterRect region={0,0,w,h};
        if(fractional)region=(AsterRect){clip->left-x,clip->top-y,clip->right-clip->left,clip->bottom-clip->top};
        CanvasCompositeTile pass={.src={tile,w,h,W},.dst={pixels+(size_t)y*surface->width+x,w,h,surface->width},
            .mask=mask,.clip=region,.op=op,.opaque=surface->opaque};
        status=ops->composite(renderer,&pass);
    }
    if(mask_renderer)ops->destroy(mask_renderer);aster_free(a,mask);aster_free(a,tile);
    if(status==ASTER_OK)canvas_surface_did_draw(surface);return status;
}
