/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "canvas.h"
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
    if(!n->canvas || ns!=ASTER_NS_NONE || (strcmp(name,"width") && strcmp(name,"height")))return;
    AsterStatus status=canvas_paint_reset(n->canvas,dom_canvas_dimension(n,false),dom_canvas_dimension(n,true));
    /* DOM accepts a valid reflected size even if this implementation cannot
     * allocate/address its bitmap. The existing context becomes lost, and a
     * later supported resize recovers it without replacing its JS identity. */
    if(status!=ASTER_OK)canvas_paint_abandon(n->canvas);
    dom_canvas_changed(n);
}
