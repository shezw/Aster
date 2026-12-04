/* Aster | CSS environment for HTML responsive images | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "document_style_internal.h"
#include "media.h"
#include "values.h"
#include <math.h>

AsterStatus css_image_source(void *styles,AsterStringView media,AsterStringView sizes,
                             bool *matches,double *slot)
{
    CssDocumentStyle *d=styles;
    const CssComputeEnvironment *e=&d->environment;
    CssSyntax s={0};
    AsterStatus st=ASTER_OK;
    *matches=true;
    *slot=e->width;
    if(media.length){
        st=css_tokenize(d->owner,media.data,media.length,false,&s);
        if(st==ASTER_OK)*matches=css_media_matches(&s,(CssRange){0,(uint32_t)s.count-1},e);
        css_syntax_destroy(&s);
        if(st!=ASTER_OK || !*matches)return st;
    }
    if(!sizes.length)return ASTER_OK;
    st=css_tokenize(d->owner,sizes.data,sizes.length,false,&s);
    if(st!=ASTER_OK){css_syntax_destroy(&s);return st;}
    double font=e->initial_font_size>0?e->initial_font_size:16;
    CssNumericContext context={.viewport_width=e->width,.viewport_height=e->height,
        .font_size=font,.root_font_size=font,.ex=font*.5,.ch=font*.5,.cap=font*.7,
        .ic=font,.line_height=font*1.2,.root_line_height=font*1.2,.percent_basis=NAN};
    uint32_t end=(uint32_t)s.count-1;
    for(uint32_t pos=0;pos<end;){
        uint32_t start=pos,last=end;
        while(pos<end && s.tokens[pos].kind!=CSS_COMMA){
            if(s.tokens[pos].kind!=CSS_SPACE)last=pos;
            pos=css_skip(&s,pos);
        }
        if(pos<end)++pos;
        if(last==end)continue;
        CssNumeric size;
        if(!css_numeric(&s,(CssRange){last,css_skip(&s,last)},CSS_LENGTH_VALUE,false,&context,&size) ||
           !isfinite(size.value) || size.value<0)continue;
        if(css_space(&s,start,last)<last && !css_media_matches(&s,(CssRange){start,last},e))continue;
        *slot=size.value;break;
    }
    css_syntax_destroy(&s);
    return ASTER_OK;
}
