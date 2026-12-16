/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "presentation.h"
#include "geometry.h"
#include "../css/properties.h"
#include "../css/serialize.h"
static bool attribute(CssProperty p,const AsterNode *node)
{
    if(p>=CSS_SVG_PROPERTY_BEGIN && p<CSS_PHYSICAL_COUNT)return true;
    switch(p){
    case CSS_COLOR:case CSS_OPACITY:case CSS_DISPLAY:case CSS_VISIBILITY:case CSS_OVERFLOW:
    case CSS_TRANSFORM:case CSS_TRANSFORM_ORIGIN:case CSS_FONT_SIZE:case CSS_FONT_FAMILY:
    case CSS_FONT_WEIGHT:case CSS_FONT_STYLE:case CSS_POINTER_EVENTS:case CSS_CLIP_PATH:return true;
    case CSS_WIDTH:case CSS_HEIGHT:return svg_element(node,"svg") || svg_element(node,"rect") || svg_element(node,"symbol") || svg_element(node,"use");
    default:return false;
    }
}
static AsterStatus transform(Aster *a,AsterStringView input,HtmlBuffer *value)
{
    SvgMatrix m;AsterStatus status=svg_transform_parse(input.data,input.length,&m);if(status!=ASTER_OK)return status;
    if(!html_buffer_append(a,value,"matrix(",7))return ASTER_NOMEM;
    double v[]={m.a,m.b,m.c,m.d,m.e,m.f};
    for(unsigned i=0;i<6 && status==ASTER_OK;++i){
        if(i && !html_buffer_cp(a,value,','))status=ASTER_NOMEM;
        if(status==ASTER_OK)status=css_serialize_number(a,v[i],value);
    }
    return status!=ASTER_OK?status:html_buffer_cp(a,value,')')?ASTER_OK:ASTER_NOMEM;
}
static AsterStatus value(Aster *a,CssProperty p,AsterStringView input,HtmlBuffer *out)
{
    if(input.length>SVG_ATTRIBUTE_BYTE_LIMIT)return ASTER_LIMIT;
    if(p==CSS_TRANSFORM)return transform(a,input,out);
    CssSyntax syntax={0};AsterStatus status=css_tokenize(a,input.data,input.length,false,&syntax);
    if(status!=ASTER_OK){css_syntax_destroy(&syntax);return status;}
    CssRange r={0,syntax.count?(uint32_t)syntax.count-1:0};r.begin=css_space(&syntax,r.begin,r.end);
    while(r.end>r.begin && syntax.tokens[r.end-1].kind==CSS_SPACE)--r.end;
    bool valid=r.begin<r.end;
    for(uint32_t at=r.begin;valid && at<r.end;){
        const CssToken *t=syntax.tokens+at;
        if(t->kind==CSS_SEMICOLON || t->kind==CSS_OPEN_CURLY || t->kind==CSS_CLOSE_CURLY ||
            (t->kind==CSS_DELIM && css_equal(&syntax,t->text,"!",false)))valid=false;
        uint32_t next=css_skip(&syntax,at);at=next>at?next:at+1;
    }
    bool unitless=valid && (p==CSS_WIDTH || p==CSS_HEIGHT || p==CSS_FONT_SIZE) && r.end==r.begin+1 && syntax.tokens[r.begin].kind==CSS_NUMBER;
    if(unitless){
        valid=syntax.tokens[r.begin].number>=0;
        if(valid){status=css_serialize_number(a,syntax.tokens[r.begin].number,out);
            if(status==ASTER_OK && !html_buffer_append(a,out,"px",2))status=ASTER_NOMEM;}
    }else if(valid){
        CssExpansion expansion;valid=css_expand(p,&syntax,r,&expansion);
        if(valid)status=css_serialize_tokens(a,&syntax,r,false,false,out);
    }
    css_syntax_destroy(&syntax);return status!=ASTER_OK?status:valid?ASTER_OK:ASTER_INVALID;
}
bool svg_is_presentation_attribute(const AsterNode *node,const char *name)
{
    if(!node || !name || node->ns!=ASTER_NS_SVG || node->type!=ASTER_NODE_ELEMENT || svg_element(node,"style"))return false;
    AsterStringView view={name,strlen(name)};
    if((svg_element(node,"linearGradient") || svg_element(node,"radialGradient")) &&
        view.length==17 && !memcmp(view.data,"gradientTransform",17))view=(AsterStringView){"transform",9};
    CssProperty p=css_property_find(view);
    return attribute(p,node) && !strcmp(view.data,css_property_name(p));
}
AsterStatus svg_presentation_source(Aster *a,const AsterNode *node,HtmlBuffer *out)
{
    if(!a || !node || !out)return ASTER_INVALID;
    if(node->ns!=ASTER_NS_SVG || node->type!=ASTER_NODE_ELEMENT || svg_element(node,"style"))return ASTER_OK;
    for(size_t i=0;i<node->attribute_count;++i){
        const DomAttribute *attr=node->attributes+i;if(attr->ns!=ASTER_NS_NONE)continue;
        AsterStringView name={html_string(&attr->name),attr->name.length};
        if((svg_element(node,"linearGradient") || svg_element(node,"radialGradient")) &&
            name.length==17 && !memcmp(name.data,"gradientTransform",17))name=(AsterStringView){"transform",9};
        CssProperty p=css_property_find(name);
        /* XML presentation attribute names are case-sensitive. */
        if(!attribute(p,node) || strcmp(name.data,css_property_name(p)))continue;
        HtmlBuffer text={0};AsterStatus status=value(a,p,(AsterStringView){html_string(&attr->value),attr->value.length},&text);
        if(status==ASTER_OK && (!html_buffer_append(a,out,name.data,name.length) || !html_buffer_cp(a,out,':') ||
            !html_buffer_append(a,out,html_string(&text),text.length) || !html_buffer_cp(a,out,';')))status=ASTER_NOMEM;
        html_buffer_free(a,&text);if(status!=ASTER_OK && status!=ASTER_INVALID)return status;
    }
    return ASTER_OK;
}
