/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "canvas.h"
#include "../image/bitmap_internal.h"
#if ASTER_ENABLE_3D
#include "aster/web3d.h"
#endif
#include <string.h>

uint32_t dom_canvas_dimension(const AsterNode *n,bool height)
{
    uint32_t fallback=height?150:300;AsterStringView v=dom_control_attr(n,height?"height":"width",NULL);
    size_t i=0;while(i<v.length && html_space((unsigned char)v.data[i]))++i;
    if(i<v.length && v.data[i]=='+')++i;
    if(i==v.length || v.data[i]<'0' || v.data[i]>'9')return fallback;
    uint64_t value=0;
    while(i<v.length && v.data[i]>='0' && v.data[i]<='9'){
        value=value*10+(unsigned)(v.data[i++]-'0');if(value>INT32_MAX)return fallback;
    }
    return (uint32_t)value;
}
AsterStatus dom_canvas_context(AsterNode *n,CanvasPaint **out)
{return dom_canvas_context_options(n,(CanvasContextOptions){.alpha=true},out);}
AsterStatus dom_canvas_context_options(AsterNode *n,CanvasContextOptions options,CanvasPaint **out)
{
    if(!out)return ASTER_INVALID;*out=NULL;
    if(!n || !dom_is(n,"canvas"))return ASTER_INVALID;
#if ASTER_ENABLE_3D
    if(n->canvas_3d)return ASTER_INVALID;
#endif
    if(!n->canvas){
        AsterStatus status=canvas_paint_create_options(n->document->owner,dom_canvas_dimension(n,false),dom_canvas_dimension(n,true),options,&n->canvas);
        if(status!=ASTER_OK)return status;
    }
    *out=n->canvas;return ASTER_OK;
}
void dom_canvas_changed(AsterNode *n)
{
    AsterDocument *d=n->document;AsterNode *root=n;
    while(root->parent)root=root->parent;
    if(root==d->root && d->view_paint_changed)d->view_paint_changed(d->view,n);
    aster_wake(d->owner);
}
void dom_canvas_attribute(AsterNode *n,AsterNamespace ns,const char *name)
{
    if(!n || ns!=ASTER_NS_NONE || (strcmp(name,"width") && strcmp(name,"height")))return;
#if ASTER_ENABLE_3D
    if(n->canvas_3d){
        dom_canvas_3d_on_resize(n,dom_canvas_dimension(n,false),dom_canvas_dimension(n,true));
        return;
    }
#endif
    if(!n->canvas)return;
    AsterStatus status=canvas_paint_reset(n->canvas,dom_canvas_dimension(n,false),dom_canvas_dimension(n,true));
    /* DOM accepts a valid reflected size even if this implementation cannot
     * allocate/address its bitmap. The existing context becomes lost, and a
     * later supported resize recovers it without replacing its JS identity. */
    if(status!=ASTER_OK)canvas_paint_abandon(n->canvas);
    dom_canvas_changed(n);
}

#if !(ASTER_WEBGL_ENABLE || ASTER_WEBGPU_ENABLE)
#if ASTER_ENABLE_3D
uint32_t aster_3d_compiled_caps(void)
{
#if ASTER_CSS3D_ENABLE
    return ASTER_3D_CAP_CSS3D;
#else
    return 0u;
#endif
}
bool aster_3d_hardware_available(Aster *instance)
{
    (void)instance;
    return false;
}
void dom_canvas_3d_destroy(struct DomCanvas3D *c3d)
{
    (void)c3d;
}
#endif

void dom_canvas_3d_mark_dirty(AsterNode *canvas_node)
{
    if(canvas_node)dom_canvas_changed(canvas_node);
}
void dom_canvas_3d_on_resize(AsterNode *canvas_node,uint32_t w,uint32_t h)
{
    (void)w;(void)h;
    if(canvas_node)dom_canvas_changed(canvas_node);
}
uint64_t dom_canvas_any_revision(const AsterNode *canvas_node)
{
    if(!canvas_node)return 0u;
    return canvas_node->canvas?canvas_paint_info(canvas_node->canvas).revision:0u;
}
bool dom_canvas_any_lost(const AsterNode *canvas_node)
{
    if(!canvas_node)return true;
    return canvas_node->canvas?canvas_paint_info(canvas_node->canvas).lost:false;
}
bool dom_canvas_has_any_context(const AsterNode *canvas_node)
{
    return canvas_node && canvas_node->canvas!=NULL;
}
AsterStatus dom_canvas_any_snapshot(AsterNode *canvas_node,bool mark_composited,AsterBitmap **out_bitmap)
{
    if(!out_bitmap)return ASTER_INVALID;
    *out_bitmap=NULL;
    if(!canvas_node || !dom_is(canvas_node,"canvas") || !canvas_node->document)return ASTER_INVALID;
    if(canvas_node->canvas){
        AsterStatus st=canvas_paint_snapshot(canvas_node->canvas,out_bitmap);
        if(st!=ASTER_OK || *out_bitmap || mark_composited)return st;
    }
    uint32_t w=dom_canvas_dimension(canvas_node,false);
    uint32_t h=dom_canvas_dimension(canvas_node,true);
    if(!w || !h)return ASTER_INVALID;
    Aster *owner=canvas_node->document->owner;
    AsterBitmap *b=aster_allocate(owner,sizeof(*b));
    if(!b)return ASTER_NOMEM;
    *b=(AsterBitmap){.owner=owner,.width=w,.height=h,.natural_width=w,.natural_height=h,.references=1};
    if(!aster_bitmap_alloc_pixels(b,w,h,1u<<2,true)){
        aster_free(owner,b);
        return ASTER_NOMEM;
    }
    aster_bitmap_mark_cpu_dirty(b);
    *out_bitmap=b;
    return ASTER_OK;
}
bool dom_canvas_3d_export_gpu_texture(AsterNode *canvas_node,bool mark_composited,
                                      AsterGpuExternalTextureDesc *out_ext)
{
    (void)canvas_node;(void)mark_composited;
    if(out_ext)memset(out_ext,0,sizeof(*out_ext));
    return false;
}
#endif
