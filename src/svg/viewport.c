/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "viewport.h"
#include "element.h"
#include <math.h>
AsterStatus svg_viewport_resolve(AsterNode *node,double width,double height,SvgViewport *units,SvgMatrix *matrix,bool *paintable)
{
    *units=(SvgViewport){width,height};*matrix=SVG_IDENTITY;*paintable=width>0 && height>0;
    double box[4];AsterStringView attr=aster_node_attribute(node,"viewBox",NULL);
    if(attr.length>SVG_ATTRIBUTE_BYTE_LIMIT)return ASTER_LIMIT;
    if(attr.length && svg_viewbox_parse(attr.data,attr.length,box)==ASTER_OK){
        if(!box[2] || !box[3]){*paintable=false;return ASTER_OK;}
        *units=(SvgViewport){box[2],box[3]};
        if(*paintable){AsterStringView aspect=aster_node_attribute(node,"preserveAspectRatio",NULL);
            AsterStatus status=svg_viewbox_matrix(box,width,height,aspect.data,aspect.length,matrix);
            if(status==ASTER_INVALID)status=svg_viewbox_matrix(box,width,height,NULL,0,matrix);
            if(status!=ASTER_OK)return status;
        }
    }
    return ASTER_OK;
}
AsterStatus svg_ancestor_viewport(const SvgGeometryContext *geometry,CssDocumentStyle *styles,AsterNode *node,SvgViewportVisitor visitor,void *context,SvgViewport *out)
{
    AsterNode *ancestors[128];size_t count=0;
    for(AsterNode *n=node->parent;n;n=n->parent)if(svg_element(n,"svg")){
        if(count==128)return ASTER_LIMIT;ancestors[count++]=n;}
    SvgViewport current={geometry->css_width,geometry->css_height};
    while(count){AsterNode *n=ancestors[--count];const CssComputed *style;
        AsterStatus status=css_document_style_get(styles,n,&style);if(status!=ASTER_OK)return status;
        if(!visitor || !visitor(context,n,&current)){
            double w=css_computed_length(style,CSS_WIDTH,current.width,0),h=css_computed_length(style,CSS_HEIGHT,current.height,0);
            if(!isnan(w))current.width=w;if(!isnan(h))current.height=h;
        }
        SvgMatrix ignored;bool paintable;
        status=svg_viewport_resolve(n,current.width,current.height,&current,&ignored,&paintable);
        if(status!=ASTER_OK)return status;
    }
    *out=current;return ASTER_OK;
}
