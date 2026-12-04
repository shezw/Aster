/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "image_style.h"
#include "length.h"
#include "../css/document_style_internal.h"
#include <math.h>
AsterStatus svg_image_styles(AsterDocument *d,double w,double h,CssDocumentStyle **out)
{
    CssComputeEnvironment env={.width=w,.height=h};CssDocumentStyle *styles=d->style;AsterStatus status=ASTER_OK;
    if(!styles)status=css_document_style_create(d,&env,&styles);
    else if(styles->environment.width!=w || styles->environment.height!=h)css_document_style_configure(styles,&env,NULL);
    if(status==ASTER_OK)status=css_document_style_flush_at(styles,0);
    *out=status==ASTER_OK?styles:NULL;return status;
}
AsterStatus svg_image_intrinsic(AsterDocument *d,double *w,double *h,double *ratio)
{
    /* The intrinsic measurement has its own fixed environment. A read of
     * naturalWidth must leave the last concrete paint viewport intact. */
    SvgImageDocument *image=dom_is_image_document(d)?(SvgImageDocument *)d:NULL;
    if(image && image->intrinsic_known && image->intrinsic_revision==d->revision){
        *w=image->intrinsic_width;*h=image->intrinsic_height;*ratio=image->intrinsic_ratio;
        return ASTER_OK;
    }
    CssDocumentStyle *styles=NULL;AsterStatus status=svg_image_styles(d,300,150,&styles);const CssComputed *root=NULL;
    AsterNode *node=svg_document_root(d);
    if(status==ASTER_OK)status=css_document_style_get(styles,node,&root);
    if(status==ASTER_OK){CssNumericContext c=svg_length_context(root,root,300,150);status=svg_intrinsic_size(d->owner,node,&c,w,h,ratio);}
    if(status==ASTER_OK && image){
        image->intrinsic_width=*w;image->intrinsic_height=*h;image->intrinsic_ratio=*ratio;
        image->intrinsic_revision=d->revision;image->intrinsic_known=true;
    }
    return status;
}
AsterStatus svg_image_concrete_size(AsterDocument *d,double default_width,double default_height,double *width,double *height)
{
    double w,h,ratio;AsterStatus status=svg_image_intrinsic(d,&w,&h,&ratio);if(status!=ASTER_OK)return status;
    if(isnan(w) && !isnan(h) && ratio>0)w=h*ratio;
    if(isnan(h) && !isnan(w) && ratio>0)h=w/ratio;
    if(isnan(w))w=ratio>0?fmin(default_width,default_height*ratio):default_width;
    if(isnan(h))h=ratio>0?w/ratio:default_height;
    *width=fmax(0,w);*height=fmax(0,h);return ASTER_OK;
}
AsterStatus svg_image_natural_size(AsterDocument *d,AsterImageSize *out)
{
    double w,h;AsterStatus status=svg_image_concrete_size(d,300,150,&w,&h);if(status!=ASTER_OK)return status;
    *out=(AsterImageSize){(uint32_t)fmin(UINT32_MAX,floor(fmax(0,w))),(uint32_t)fmin(UINT32_MAX,floor(fmax(0,h)))};
    return ASTER_OK;
}
