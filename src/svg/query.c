/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "query.h"
#include "element.h"
#include "instance.h"
#include "render.h"
#include "../graphics/path_hit.h"
#include <math.h>
bool svg_query_connected(const AsterNode *node)
{const AsterNode *top=node;while(top->parent)top=top->parent;return top==node->document->root;}
void svg_query_end(SvgQueryContext *q)
{while(q->count)css_computed_destroy(q->ancestors[--q->count].style);aster_free(q->geometry.owner,q->ancestors);q->ancestors=NULL;}
AsterStatus svg_query_begin(CssDocumentStyle *styles,AsterNode *node,double width,double height,SvgViewportVisitor visitor,void *context,SvgQueryContext *q)
{
    *q=(SvgQueryContext){.geometry={node->document->owner,NULL,width,height},.viewport={width,height}};
    q->detached=!svg_query_connected(node);
    AsterStatus status=css_document_style_flush(styles);if(status!=ASTER_OK)return status;
    for(AsterNode *n=node->document->root->first;n;n=n->next)if(n->type==ASTER_NODE_ELEMENT){
        status=css_document_style_get(styles,n,&q->geometry.root_style);break;}
    if(status!=ASTER_OK)return status;
    if(!q->detached){status=css_document_style_get(styles,node,&q->style);
        if(!q->geometry.root_style)q->geometry.root_style=q->style;
        if(status==ASTER_OK)status=svg_ancestor_viewport(&q->geometry,styles,node,visitor,context,&q->viewport);
        return status;}
    size_t count=0;
    for(AsterNode *n=node;n;n=n->parent){if(count==128)return ASTER_LIMIT;++count;}
    q->ancestors=aster_allocate(q->geometry.owner,count*sizeof(*q->ancestors));if(!q->ancestors)return ASTER_NOMEM;
    q->count=count;memset(q->ancestors,0,count*sizeof(*q->ancestors));
    for(AsterNode *n=node;n;n=n->parent)q->ancestors[--count].node=n;
    const CssComputed *parent=NULL;
    for(size_t i=0;i<q->count && status==ASTER_OK;++i){AsterNode *n=q->ancestors[i].node;if(n->type!=ASTER_NODE_ELEMENT)continue;
        CssComputed *style=NULL;status=svg_query_style(styles,n,NULL,parent,q->geometry.root_style,&style);
        if(status!=ASTER_OK)break;q->ancestors[i].style=style;
        if(!q->geometry.root_style)q->geometry.root_style=style;
        if(n==node){q->style=style;q->parent=parent;break;}
        if(svg_element(n,"svg")){
            double w=css_computed_length(style,CSS_WIDTH,q->viewport.width,0),h=css_computed_length(style,CSS_HEIGHT,q->viewport.height,0);
            SvgMatrix ignored;bool paintable;
            status=svg_viewport_resolve(n,isnan(w)?q->viewport.width:w,isnan(h)?q->viewport.height:h,&q->viewport,&ignored,&paintable);
        }
        parent=style;
    }
    return status;
}
AsterStatus svg_point_query(CssDocumentStyle *styles,AsterNode *node,double width,double height,SvgViewportVisitor visitor,void *context,
    const SvgGeometry *cached,double x,double y,bool stroke,bool *out)
{
    *out=false;SvgQueryContext query;AsterStatus status=svg_query_begin(styles,node,width,height,visitor,context,&query);
    const CssComputed *style=query.style;SvgViewport vp=query.viewport;
    SvgGeometry owned={0};const SvgGeometry *geometry=cached?cached:&owned;
    if(status==ASTER_OK && (!cached || (stroke && !geometry->count && svg_element(node,"rect")))){
        geometry=&owned;status=stroke?svg_shape_query(&query.geometry,node,style,vp,&owned):svg_shape(&query.geometry,node,style,vp,&owned);
        if(status==ASTER_INVALID)status=ASTER_OK;
    }
    if(status==ASTER_OK){AsterPathStyle metrics=svg_shape_style(style,vp);bool fill_hit=false,stroke_hit=false;
        if(!stroke)metrics.stroke_width=0;
        status=aster_path_geometry_hit(geometry->commands,geometry->count,&metrics,x,y,1e-5,&fill_hit,&stroke_hit);
        if(status==ASTER_OK)*out=stroke?stroke_hit:fill_hit;
    }
    svg_geometry_free(&owned);svg_query_end(&query);return status;
}
AsterStatus svg_document_query(AsterNode *node,unsigned operation,double out[6])
{
    if(!node || operation>4)return ASTER_INVALID;
    if(operation==1 || operation==2)return ASTER_NOT_FOUND;
    CssDocumentStyle *styles;AsterStatus status=css_document_style_acquire(node->document,&styles);
    if(status!=ASTER_OK)return status;
    if(!operation){SvgBounds bounds;status=svg_object_bounds(styles,node,0,0,NULL,NULL,&bounds);
        memset(out,0,6*sizeof(*out));if(status==ASTER_OK && bounds.valid){out[0]=bounds.x;out[1]=bounds.y;out[2]=bounds.width;out[3]=bounds.height;}}
    else {bool hit=false;status=svg_point_query(styles,node,0,0,NULL,NULL,NULL,out[0],out[1],operation==4,&hit);out[0]=hit;}
    return status;
}
