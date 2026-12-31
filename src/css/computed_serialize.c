/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "grid_definition.h"
#include "aspect_ratio.h"
#include "sparse_style.h"
#include "computed_value.h"
#include "shadow.h"
#include "filter.h"
#include "background.h"
#include "grid_tracks.h"
#include "grid_areas.h"
#include "clip_shape.h"
#if SVG_ENABLE
#include "../svg/style.h"
#endif
#include "serialize.h"
#include <math.h>
static AsterStatus put(Aster *a,HtmlBuffer *out,const char *s)
{ return html_buffer_append(a,out,s,strlen(s)) ? ASTER_OK : ASTER_NOMEM; }
static bool equal(const HtmlBuffer *a,const HtmlBuffer *b)
{ return a->length==b->length && (!a->length || !memcmp(a->data,b->data,a->length)); }
AsterStatus css_value_serialize(const CssComputed *s,CssProperty p,const CssComputedValue *v,HtmlBuffer *out)
{
    Aster *a=s->owner; const CssPropertyInfo *info=css_property_info(p); AsterStatus status=ASTER_OK;
    switch (v->kind) {
    case CSS_COMPUTED_RATIO:return css_aspect_ratio_serialize(a,v->data.ratio,v->modifier,NULL,NULL,out);
    case CSS_COMPUTED_POSITION:return css_position_serialize(a,&v->data.position->value,out);
    case CSS_COMPUTED_BACKGROUND:return css_background_serialize(v->data.background,css_used_rgba(&s->values[CSS_COLOR], (float[4]){0}),out);
    case CSS_COMPUTED_GRID_AREAS:{const HtmlBuffer *vtext=&v->data.grid_areas->serialization;return html_buffer_append(a,out,vtext->data,vtext->length)?ASTER_OK:ASTER_NOMEM;}
    case CSS_COMPUTED_GRID_TRACKS:{
        const HtmlBuffer *text=&v->data.grid_tracks->serialization;
        return html_buffer_append(a,out,text->data,text->length)?ASTER_OK:ASTER_NOMEM;
    }
    case CSS_COMPUTED_FILTER:return css_filter_serialize(v->data.filter,css_used_rgba(&s->values[CSS_COLOR], (float[4]){0}),out);
    case CSS_COMPUTED_SHADOW:return css_shadow_serialize(v->data.shadow,css_used_rgba(&s->values[CSS_COLOR], (float[4]){0}),p==CSS_TEXT_SHADOW,out);
    case CSS_COMPUTED_CLIP_SHAPE:return css_clip_shape_serialize(a,v->data.clip_shape,out);
#if SVG_ENABLE
    case CSS_COMPUTED_PAINT:return svg_paint_serialize(s,p,v->data.paint,out);
#endif
    case CSS_COMPUTED_NUMBER:
        if(info->grammar==CSS_GRAMMAR_GRID_LINE && v->modifier){status=put(a,out,"span ");if(status!=ASTER_OK)return status;}
        if (p==CSS_LETTER_SPACING && v->data.number==0) return put(a,out,"normal");
        if (p==CSS_FONT_STYLE) { status=put(a,out,"oblique "); if (status!=ASTER_OK) return status; }
        status=css_serialize_number(a,p==CSS_LINE_HEIGHT ? s->used_line_height : v->data.number,out);
        if (status!=ASTER_OK) return status;
        if (p==CSS_FONT_STYLE) return put(a,out,"deg");
#if SVG_ENABLE
        if(info->grammar==CSS_GRAMMAR_SVG_LENGTH)return put(a,out,"px");
#endif
        return info->grammar==CSS_GRAMMAR_LENGTH || info->grammar==CSS_GRAMMAR_RADIUS || p==CSS_LINE_HEIGHT ? put(a,out,"px") : ASTER_OK;
    case CSS_COMPUTED_PERCENT:
        status=css_serialize_number(a,v->data.number*100,out); return status==ASTER_OK ? put(a,out,"%") : status;
    case CSS_COMPUTED_LENGTH_BLEND: return css_length_serialize(a,&v->data.length,out);
    case CSS_COMPUTED_EXPRESSION: return css_numeric_serialize(v->data.expression,out);
    case CSS_COMPUTED_KEYWORD: {
        if(p==CSS_CARET_COLOR)return css_value_serialize(s,CSS_COLOR,&s->values[CSS_COLOR],out);
        if(p==CSS_OBJECT_FIT && v->keyword==CSS_FIT_COVER_SCALE_DOWN)return put(a,out,"cover scale-down");
        if(p==CSS_SCROLLBAR_GUTTER && v->modifier)return put(a,out,"stable both-edges");
        if(p==CSS_TEXT_DECORATION_LINE){
            static const char *const lines[8]={
                "none","underline","overline","underline overline",
                "line-through","underline line-through","overline line-through","underline overline line-through"
            };
            return put(a,out,lines[v->modifier&7]);
        }
        if(p==CSS_CONTAIN && !v->keyword && v->modifier){
            static const struct { unsigned bit; const char *name; } flags[]={
                {CSS_CONTAIN_SIZE,"size"},{CSS_CONTAIN_INLINE_SIZE,"inline-size"},
                {CSS_CONTAIN_LAYOUT,"layout"},{CSS_CONTAIN_STYLE,"style"},{CSS_CONTAIN_PAINT,"paint"}
            };
            bool wrote=false;
            for(size_t i=0;i<5 && status==ASTER_OK;++i){
                if(!(v->modifier&flags[i].bit))continue;
                if(wrote)status=put(a,out," ");
                if(status==ASTER_OK)status=put(a,out,flags[i].name);
                wrote=true;
            }
            return status;
        }
        if(p==CSS_COLOR_SCHEME && v->modifier){
            bool light=(v->modifier&CSS_SCHEME_LIGHT)!=0,dark=(v->modifier&CSS_SCHEME_DARK)!=0;
            bool dark_first=(v->modifier&CSS_SCHEME_DARK_FIRST)!=0,only=(v->modifier&CSS_SCHEME_ONLY)!=0;
            if(light && dark)status=put(a,out,dark_first?"dark light":"light dark");
            else status=put(a,out,dark?"dark":"light");
            if(status==ASTER_OK && only)status=put(a,out," only");
            return status;
        }
        if(p==CSS_GRID_AUTO_FLOW && v->modifier)return put(a,out,"column dense");
        if(p==CSS_SCROLL_SNAP_TYPE && v->modifier){
            static const char *const axes[]={"none","x","y","block","inline","both"};
            unsigned axis=v->modifier&0xFu,strict=(v->modifier>>4)&0xFu;
            status=put(a,out,axis<6?axes[axis]:"none");
            if(status==ASTER_OK && axis && strict==CSS_SNAP_STRICT_MANDATORY)status=put(a,out," mandatory");
            return status;
        }
        if(p==CSS_SCROLL_SNAP_ALIGN && v->modifier){
            static const char *const aligns[]={"none","start","end","center"};
            unsigned b=v->modifier&0xFu,inl=(v->modifier>>4)&0xFu;
            status=put(a,out,b<4?aligns[b]:"none");
            if(status==ASTER_OK && inl!=b){
                status=put(a,out," ");
                if(status==ASTER_OK)status=put(a,out,inl<4?aligns[inl]:"none");
            }
            return status;
        }
        if (p==CSS_WORD_SPACING) return put(a,out,"0px");
#if ASTER_CSS3D_ENABLE
        if (p==CSS_PERSPECTIVE_ORIGIN) return put(a,out,"50% 50%");
#endif
        const char *word=info->keywords;
        for (uint16_t i=0;i<v->keyword && *word;++i) { const char *end=strchr(word,' '); word=end ? end+1 : word+strlen(word); }
        if (v->modifier) {
            const char *prefix=v->modifier==1 ? "safe " : v->modifier==2 ? "unsafe " : v->modifier==4 ? "last " : "";
            status=put(a,out,prefix); if (status!=ASTER_OK) return status;
        }
        const char *end=strchr(word,' '); return html_buffer_append(a,out,word,end ? (size_t)(end-word) : strlen(word)) ? ASTER_OK : ASTER_NOMEM;
    }
    case CSS_COMPUTED_COLOR: {
        if (css_ok_space(v->keyword))
            return css_serialize_color_channels(a,v->keyword,v->modifier,v->data.color,out);
        const float *c=v->data.color; bool opaque=c[3]==1;
        status=put(a,out,opaque ? "rgb(" : "rgba(");
        for (unsigned i=0;i<(opaque ? 3u : 4u) && status==ASTER_OK;++i) {
            if (i) status=put(a,out,", ");
            double value=i==3 ? round(c[i]*1000000)/1000000 : round(c[i]*255);
            if (status==ASTER_OK) status=css_serialize_number(a,value,out);
        }
        return status==ASTER_OK ? put(a,out,")") : status;
    }
    case CSS_COMPUTED_TEXT:
        if(info->grammar==CSS_GRAMMAR_GRID_LINE){
            int n=(int)v->keyword-1000;
            if(v->modifier)status=put(a,out,"span ");
            if(n && !(n==1 && v->modifier) && status==ASTER_OK){status=css_serialize_number(a,n,out);if(status==ASTER_OK)status=put(a,out," ");}
            return status==ASTER_OK?css_serialize_identifier(a,(AsterStringView){v->data.text->data,v->data.text->length},out):status;
        }
        if(p==CSS_CONTENT)return css_serialize_string(a,(AsterStringView){v->data.text->data,v->data.text->length},out);
        return html_buffer_append(a,out,v->data.text->data,v->data.text->length) ? ASTER_OK : ASTER_NOMEM;
    case CSS_COMPUTED_CURRENT_COLOR: return css_value_serialize(s,CSS_COLOR,&s->values[CSS_COLOR],out);
    default: return ASTER_INVALID;
    }
}
static AsterStatus longhand(const CssComputed *s,CssProperty p,CssResolvedValue resolve,void *context,HtmlBuffer *out)
{
    if(css_logical_side(p))p=css_box_physical(p,css_computed_rtl(s));
#if SVG_ENABLE
    if(p>=CSS_SVG_PROPERTY_BEGIN && p<CSS_PHYSICAL_COUNT)return css_value_serialize(s,p,svg_style_value(s,p),out);
#endif
    if(p>=CSS_CORE_PROPERTY_COUNT && p<CSS_MOTION_PROPERTY_END)return css_motion_serialize(s->owner,s->motion?s->motion->values[p-CSS_CORE_PROPERTY_COUNT]:NULL,p,out);
    if(p>=CSS_MASK_IMAGE && p<=CSS_MASK_CLIP){
        const CssComputedValue *value=css_computed_value(s,p);
        if(value->kind!=CSS_COMPUTED_BACKGROUND)return put(s->owner,out,css_property_initial(p));
        return css_background_serialize(value->data.background,css_used_rgba(&s->values[CSS_COLOR],(float[4]){0}),out);
    }
#if ASTER_CSS3D_ENABLE
    if(p==CSS_PERSPECTIVE_ORIGIN){
        const CssComputedValue *pv=css_computed_value(s,p);
        double width=0,height=0;
        if(resolve && resolve(context,(CssProperty)CSS_RESOLVED_REFERENCE_WIDTH,&width) &&
           resolve(context,(CssProperty)CSS_RESOLVED_REFERENCE_HEIGHT,&height)){
            double px=pv->kind==CSS_COMPUTED_POSITION?css_position_resolve(&pv->data.position->value,0,width):0.5*width;
            double py=pv->kind==CSS_COMPUTED_POSITION?css_position_resolve(&pv->data.position->value,1,height):0.5*height;
            AsterStatus st=css_serialize_number(s->owner,fabs(px)<1e-12?0:px,out);
            if(st==ASTER_OK)st=put(s->owner,out,"px ");
            if(st==ASTER_OK)st=css_serialize_number(s->owner,fabs(py)<1e-12?0:py,out);
            return st==ASTER_OK?put(s->owner,out,"px"):st;
        }
        return pv->kind==CSS_COMPUTED_POSITION?css_position_serialize(s->owner,&pv->data.position->value,out):put(s->owner,out,"50% 50%");
    }
#endif
    if((p>=CSS_GRID_TEMPLATE_AREAS && p<=CSS_JUSTIFY_SELF) || (p>=CSS_TEXT_DECORATION_LINE && p<=CSS_SPARSE_END))
        return css_value_serialize(s,p,css_computed_value(s,p),out);
    const CssComputedValue *transform=&s->values[p];
    if(transform->kind==CSS_COMPUTED_TRANSFORM && p==CSS_TRANSLATE)return css_translate_serialize(s->owner,transform->data.transform,out);
    if(transform->kind==CSS_COMPUTED_TRANSFORM && p==CSS_ROTATE)return css_rotate_serialize(s->owner,transform->data.transform,out);
    if(transform->kind==CSS_COMPUTED_TRANSFORM && p==CSS_SCALE)return css_scale_serialize(s->owner,transform->data.transform,out);
    if(transform->kind==CSS_COMPUTED_TRANSFORM){double width=0,height=0;
        bool reference=resolve && resolve(context,(CssProperty)CSS_RESOLVED_REFERENCE_WIDTH,&width) && resolve(context,(CssProperty)CSS_RESOLVED_REFERENCE_HEIGHT,&height);
        return css_transform_serialize(s->owner,transform->data.transform,p==CSS_TRANSFORM_ORIGIN,reference,width,height,out);
    }
    double used;
    if (resolve && resolve(context,p,&used)) {
        AsterStatus status=css_serialize_number(s->owner,used==0 ? 0 : used,out); return status==ASTER_OK ? put(s->owner,out,"px") : status;
    }
    const CssComputedValue *v=&s->values[p];
    if(v->kind==CSS_COMPUTED_BACKGROUND){
        const CssBackgroundList *images=s->values[CSS_BACKGROUND_IMAGE].data.background;
        return css_background_serialize_layers(v->data.background,css_used_rgba(&s->values[CSS_COLOR], (float[4]){0}),images->count,out);
    }
    if (v->kind!=CSS_COMPUTED_PAIR) return css_value_serialize(s,p,v,out);
    HtmlBuffer parts[2]={0}; AsterStatus status=css_value_serialize(s,p,&v->data.pair->x,&parts[0]);
    if (status==ASTER_OK) status=css_value_serialize(s,p,&v->data.pair->y,&parts[1]);
    if (status==ASTER_OK) status=css_serialize_join(s->owner,parts,2,false,out);
    for (size_t i=0;i<2;++i) html_buffer_free(s->owner,&parts[i]); return status;
}
AsterStatus css_grid_definition_resolved(const CssComputed *style, CssProperty property,
    CssGridTrackResolver resolve, void *context, HtmlBuffer *out)
{
    if(property!=CSS_GRID && property!=CSS_GRID_TEMPLATE)return ASTER_INVALID;
    static const CssProperty longhands[]={CSS_GRID_TEMPLATE_ROWS,CSS_GRID_TEMPLATE_COLUMNS,
        CSS_GRID_TEMPLATE_AREAS,CSS_GRID_AUTO_FLOW,CSS_GRID_AUTO_ROWS,CSS_GRID_AUTO_COLUMNS};
    size_t count=property==CSS_GRID ? 6 : 3;
    HtmlBuffer parts[6]={0};
    AsterStatus status=ASTER_OK;
    for(size_t i=0;i<count && status==ASTER_OK;++i){
        status=i<2 && resolve ? resolve(context,longhands[i],&parts[i]) : ASTER_NOT_FOUND;
        if(status==ASTER_NOT_FOUND)
            status=longhand(style,longhands[i],NULL,NULL,&parts[i]);
    }
    if(status==ASTER_OK && property==CSS_GRID_TEMPLATE)
        status=css_grid_definition_join(style->owner,property,parts,out);
    else if(property==CSS_GRID){
        /* getComputedStyle exposes all six resolved longhands in this order. */
        for(size_t i=0;i<count && status==ASTER_OK;++i){
            if(i)status=put(style->owner,out," / ");
            if(status==ASTER_OK)status=put(style->owner,out,html_string(&parts[i]));
        }
    }
    for(size_t i=0;i<count;++i)html_buffer_free(style->owner,&parts[i]);
    return status;
}
bool css_computed_needs_layout(CssProperty p)
{
    if(css_logical_side(p))p=css_box_physical(p,false);
    if(p>=CSS_MARGIN_BLOCK && p<=CSS_INSET_INLINE)return true;
    if(p==CSS_GRID_TEMPLATE_COLUMNS || p==CSS_GRID_TEMPLATE_ROWS || p==CSS_GRID || p==CSS_GRID_TEMPLATE)return true;
    if (p==CSS_TRANSFORM || p==CSS_TRANSFORM_ORIGIN || p==CSS_WIDTH || p==CSS_HEIGHT || (p>=CSS_TOP && p<=CSS_PADDING_LEFT)) return true;
#if ASTER_CSS3D_ENABLE
    if (p==CSS_PERSPECTIVE_ORIGIN) return true;
#endif
    return p==CSS_MARGIN || p==CSS_PADDING || p==CSS_INSET;
}
AsterStatus css_computed_serialize(const CssComputed *s,AsterStringView name,CssResolvedValue resolve,void *context,HtmlBuffer *out)
{
    if (!s || !out) return ASTER_INVALID;
    CssProperty p=css_property_find(name);
    if (p==CSS_CUSTOM_PROPERTY) {
        const CssSyntax *value=css_variables_get(s->variables,name);
        return value && value->count ? css_serialize_tokens(s->owner,value,(CssRange){0,(uint32_t)value->count-1},false,true,out) : ASTER_OK;
    }
    if (p==CSS_UNKNOWN_PROPERTY || p==CSS_ALL) return ASTER_OK;
    if (p<CSS_LONGHAND_COUNT) return longhand(s,p,resolve,context,out);
    if(p==CSS_GRID || p==CSS_GRID_TEMPLATE)return css_grid_definition_resolved(s,p,NULL,NULL,out);
    CssProperty properties[CSS_LONGHAND_COUNT]; size_t count=css_property_longhands(p,properties);
    if (count>12) return ASTER_INVALID;
    HtmlBuffer parts[12]={0}; AsterStatus status=ASTER_OK;
    if (p==CSS_BORDER_RADIUS) {
        for (size_t i=0;i<4 && status==ASTER_OK;++i) {
            const CssComputedValue *v=&s->values[properties[i]];
            status=css_value_serialize(s,properties[i],v->kind==CSS_COMPUTED_PAIR ? &v->data.pair->x : v,&parts[i]);
            if (status==ASTER_OK) status=css_value_serialize(s,properties[i],v->kind==CSS_COMPUTED_PAIR ? &v->data.pair->y : v,&parts[i+4]);
        }
        bool same=true; for (size_t i=0;i<4;++i) same&=equal(&parts[i],&parts[i+4]);
        if (status==ASTER_OK) status=css_serialize_join(s->owner,parts,4,true,out);
        if (status==ASTER_OK && !same) { status=put(s->owner,out," / "); if (status==ASTER_OK) status=css_serialize_join(s->owner,parts+4,4,true,out); }
    } else {
        for (size_t i=0;i<count && status==ASTER_OK;++i) status=longhand(s,properties[i],resolve,context,&parts[i]);
        if(p==CSS_GRID_ROW || p==CSS_GRID_COLUMN || p==CSS_GRID_AREA){
            if(status==ASTER_OK)status=css_grid_join(s->owner,parts,count,out);
            for(size_t i=0;i<count;++i)html_buffer_free(s->owner,&parts[i]);return status;
        }
        if(p==CSS_FONT || p==CSS_BACKGROUND || p==CSS_MASK){
            if(status==ASTER_OK)status=p==CSS_FONT?css_serialize_font(s->owner,parts,true,out):p==CSS_BACKGROUND?css_background_join(s->owner,parts,true,out):css_mask_join(s->owner,parts,true,out);
            for(size_t i=0;i<12;++i)html_buffer_free(s->owner,&parts[i]);return status;}
        if (p==CSS_TRANSITION || p==CSS_ANIMATION) {
            if(status==ASTER_OK)status=css_motion_join(s->owner,p,parts,count,out);
            for(size_t i=0;i<12;++i)html_buffer_free(s->owner,&parts[i]);return status;
        }
        if (status==ASTER_OK && p==CSS_CONTAINER) {
            status=put(s->owner,out,html_string(&parts[0]));
            if (status==ASTER_OK && strcmp(html_string(&parts[1]),"normal")) {
                status=put(s->owner,out," / ");
                if (status==ASTER_OK) status=put(s->owner,out,html_string(&parts[1]));
            }
        } else if (status==ASTER_OK && p==CSS_TEXT_DECORATION) {
            size_t emit=count>3 && !strcmp(html_string(&parts[3]),"auto") ? 3 : count;
            status=css_serialize_join(s->owner,parts,emit,false,out);
        } else if (status==ASTER_OK && (p==CSS_BORDER || p==CSS_BORDER_BLOCK || p==CSS_BORDER_INLINE)) {
            size_t sides=count/3;bool uniform=true; for (size_t group=0;group<3;++group) for (size_t side=1;side<sides;++side) uniform&=equal(&parts[group*sides],&parts[group*sides+side]);
            if (uniform) { const HtmlBuffer border[]={parts[0],parts[sides],parts[2*sides]}; status=css_serialize_join(s->owner,border,3,false,out); }
        } else if (status==ASTER_OK) status=css_serialize_join(s->owner,parts,count,count==4,out);
    }
    for (size_t i=0;i<12;++i) html_buffer_free(s->owner,&parts[i]); return status;
}
