/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "length.h"
#include "geometry.h"
#include <math.h>
CssNumericContext svg_length_context(const CssComputed *s,const CssComputed *root,double vw,double vh)
{
    if(!root)root=s;
    return (CssNumericContext){.font_size=s->values[CSS_FONT_SIZE].data.number,.root_font_size=root->values[CSS_FONT_SIZE].data.number,
        .ex=s->metrics.ex,.ch=s->metrics.ch,.cap=s->metrics.cap,.ic=s->metrics.ic,.line_height=s->used_line_height,.root_line_height=root->used_line_height,
        .viewport_width=vw,.viewport_height=vh,.percent_basis=1};
}
AsterStatus svg_attribute_length(Aster *a,const AsterNode *node,const char *name,const CssNumericContext *context,double basis,double fallback,double *out)
{
    *out=fallback;AsterStringView text=aster_node_attribute(node,name,NULL);if(!text.length)return ASTER_OK;
    if(text.length>SVG_ATTRIBUTE_BYTE_LIMIT)return ASTER_LIMIT;
    CssSyntax syntax={0};AsterStatus status=css_tokenize(a,text.data,text.length,false,&syntax);
    if(status==ASTER_OK){
        CssRange range={0,syntax.count?(uint32_t)syntax.count-1:0};CssNumeric n;CssNumericContext c=*context;c.percent_basis=basis;
        bool valid=css_numeric(&syntax,range,CSS_NUMBER_VALUE,false,&c,&n) || css_numeric(&syntax,range,CSS_LENGTH_VALUE,true,&c,&n);
        if(valid && isfinite(n.value))*out=fmax(-1e9,fmin(1e9,n.value));
    }
    css_syntax_destroy(&syntax);return status;
}
AsterStatus svg_intrinsic_size(Aster *a,const AsterNode *node,const CssNumericContext *c,double *width,double *height,double *ratio)
{
    *width=*height=NAN;*ratio=0;
    AsterStatus status=svg_attribute_length(a,node,"width",c,NAN,NAN,width);
    if(status==ASTER_OK)status=svg_attribute_length(a,node,"height",c,NAN,NAN,height);
    if(*width<0)*width=NAN;if(*height<0)*height=NAN;
    if(*width>0 && *height>0)*ratio=*width / *height;
    else {double box[4];AsterStringView text=aster_node_attribute(node,"viewBox",NULL);
        if(text.length>SVG_ATTRIBUTE_BYTE_LIMIT)return ASTER_LIMIT;
        if(text.length && svg_viewbox_parse(text.data,text.length,box)==ASTER_OK && box[2]>0 && box[3]>0)*ratio=box[2]/box[3];}
    return status;
}
