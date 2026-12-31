/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aspect_ratio.h"
#include "sparse_style.h"
#include "computed_value.h"
#include "computed_store.h"
#if SVG_ENABLE
#include "../svg/style.h"
#endif
#include "serialize.h"
#include "content.h"
#include "shadow.h"
#include "filter.h"
#include "background.h"
#include "grid_tracks.h"
#include "grid_areas.h"
#include "clip_shape.h"
#include "internal.h"
#include "dom_internal.h"
#include <math.h>
void css_value_retain(CssComputedValue *v)
{
    if(css_value_is_scalar(v->kind))return;
    if(v->kind==CSS_COMPUTED_POSITION){++v->data.position->references;return;}
    if(v->kind==CSS_COMPUTED_GRID_AREAS){++v->data.grid_areas->references;return;}
    if(v->kind==CSS_COMPUTED_GRID_TRACKS){++v->data.grid_tracks->references;return;}
    if(v->kind==CSS_COMPUTED_FILTER){++v->data.filter->references;return;}
    if(v->kind==CSS_COMPUTED_BACKGROUND){css_background_retain(v->data.background);return;}
    if(v->kind==CSS_COMPUTED_SHADOW){css_shadow_retain(v->data.shadow);return;}
    if(v->kind==CSS_COMPUTED_CLIP_SHAPE){css_clip_shape_retain(v->data.clip_shape);return;}
#if SVG_ENABLE
    if(v->kind==CSS_COMPUTED_PAINT){++v->data.paint->references;return;}
#endif
    if (v->kind==CSS_COMPUTED_TRANSFORM) css_transform_retain(v->data.transform);
    else if (v->kind==CSS_COMPUTED_LENGTH_BLEND) css_length_retain(&v->data.length);
    else if (v->kind==CSS_COMPUTED_EXPRESSION) css_numeric_retain(v->data.expression);
    else if (v->kind==CSS_COMPUTED_TEXT) ++v->data.text->references;
    else if (v->kind==CSS_COMPUTED_PAIR) ++v->data.pair->references;
}
void css_value_release(CssComputedValue *v)
{
    if(css_value_is_scalar(v->kind)){*v=(CssComputedValue){0};return;}
    if(v->kind==CSS_COMPUTED_POSITION){
        CssComputedPosition *position=v->data.position;
        if(!--position->references){css_position_clear(&position->value);aster_free(position->owner,position);}
        *v=(CssComputedValue){0};return;
    }
    if(v->kind==CSS_COMPUTED_GRID_AREAS){css_grid_areas_release(v->data.grid_areas);*v=(CssComputedValue){0};return;}
    if(v->kind==CSS_COMPUTED_GRID_TRACKS){css_grid_tracks_release(v->data.grid_tracks);*v=(CssComputedValue){0};return;}
    if(v->kind==CSS_COMPUTED_FILTER){
        CssFilterList *list=v->data.filter;if(!--list->references)aster_free(list->owner,list);
        *v=(CssComputedValue){0};return;
    }
    if(v->kind==CSS_COMPUTED_BACKGROUND){css_background_release(v->data.background);*v=(CssComputedValue){0};return;}
    if(v->kind==CSS_COMPUTED_SHADOW){css_shadow_release(v->data.shadow);*v=(CssComputedValue){0};return;}
    if(v->kind==CSS_COMPUTED_CLIP_SHAPE){css_clip_shape_release(v->data.clip_shape);*v=(CssComputedValue){0};return;}
#if SVG_ENABLE
    if(v->kind==CSS_COMPUTED_PAINT){svg_paint_release(v->data.paint);*v=(CssComputedValue){0};return;}
#endif
    if (v->kind==CSS_COMPUTED_TRANSFORM) css_transform_release(v->data.transform);
    else if (v->kind==CSS_COMPUTED_LENGTH_BLEND) css_length_release(&v->data.length);
    else if (v->kind==CSS_COMPUTED_EXPRESSION) css_numeric_release(v->data.expression);
    else if (v->kind==CSS_COMPUTED_TEXT) { CssComputedText *t=v->data.text; if (--t->references==0) aster_free(t->owner,t); }
    else if (v->kind==CSS_COMPUTED_PAIR) {
        CssComputedPair *p=v->data.pair; if (--p->references==0) { css_value_release(&p->x); css_value_release(&p->y); aster_free(p->owner,p); }
    }
    *v=(CssComputedValue){0};
}
enum { KW_INDEX_CAP = 768 };
uint16_t css_kw_start[CSS_LONGHAND_COUNT];
uint8_t css_kw_count[CSS_LONGHAND_COUNT];
CssKwEntry css_kw_entries[KW_INDEX_CAP];
bool css_kw_ready;
static uint8_t core_inherited_props[CSS_CORE_PROPERTY_COUNT];
static int8_t core_inherited_motion[CSS_CORE_PROPERTY_COUNT];
static uint8_t core_inherited_count;
void css_kw_init(void)
{
    uint16_t total=0;
    core_inherited_count=0;
    for(unsigned p=0;p<CSS_LONGHAND_COUNT;++p){
        css_kw_start[p]=total;
        uint8_t count=0;
        const char *text=css_property_info((CssProperty)p)->keywords;
        while(text && *text && total<KW_INDEX_CAP){
            const char *end=strchr(text,' ');
            size_t len=end?(size_t)(end-text):strlen(text);
            css_kw_entries[total]=(CssKwEntry){text,(uint8_t)len};
            ++total;++count;
            text=end?end+1:text+len;
        }
        css_kw_count[p]=count;
        if(p<CSS_CORE_PROPERTY_COUNT && css_property_inherited((CssProperty)p) &&
           p!=CSS_DISPLAY && !(p>=CSS_FONT_FAMILY && p<=CSS_LINE_HEIGHT)){
            core_inherited_props[core_inherited_count]=(uint8_t)p;
            core_inherited_motion[core_inherited_count]=(int8_t)css_motion_slot((CssProperty)p);
            ++core_inherited_count;
        }
    }
    css_kw_ready=true;
}
static inline AsterStringView word(CssProperty p,uint16_t index)
{
    if(!css_kw_ready)css_kw_init();
    if(p<CSS_LONGHAND_COUNT && index<css_kw_count[p]){
        const CssKwEntry *e=&css_kw_entries[css_kw_start[p]+index];
        return (AsterStringView){e->ptr,e->len};
    }
    return (AsterStringView){"",0};
}
const CssComputedValue *css_computed_value(const CssComputed *s,CssProperty p)
{
    if(!s)return NULL;
    if(p<CSS_CORE_PROPERTY_COUNT)return s->values+p;
    if(css_logical_side(p))p=css_box_physical(p,css_computed_rtl(s));
    if(p<CSS_CORE_PROPERTY_COUNT)return s->values+p;
    if(p>=CSS_GRID_TEMPLATE_AREAS && p<=CSS_SPARSE_END)return css_sparse_value(s,p);
#if SVG_ENABLE
    return svg_style_value(s,p);
#else
    return NULL;
#endif
}
bool css_computed_keyword_slow(const CssComputed *s,CssProperty p,const char *text)
{
    if(!s)return false;
    if(css_logical_side(p))p=css_box_physical(p,css_computed_rtl(s));
    const CssComputedValue *value=css_computed_value(s,p);
    if(!value || value->kind!=CSS_COMPUTED_KEYWORD)return false;
    if(!css_kw_ready)css_kw_init();
    if(p>=CSS_LONGHAND_COUNT || value->keyword>=css_kw_count[p])return false;
    const CssKwEntry *e=&css_kw_entries[css_kw_start[p]+value->keyword];
    size_t n=e->len;
    if(!n || e->ptr[0]!=text[0])return false;
    return strncmp(e->ptr,text,n)==0 && text[n]=='\0';
}
AsterStringView css_computed_text(const CssComputed *s,CssProperty p)
{
    if (!s || p>=CSS_CORE_PROPERTY_COUNT || s->values[p].kind!=CSS_COMPUTED_TEXT) return (AsterStringView){"",0};
    CssComputedText *t=s->values[p].data.text; return (AsterStringView){t->data,t->length};
}
static bool keyword(CssProperty p,const CssSyntax *s,CssRange r,CssComputedValue *out)
{
    if (r.end!=r.begin+1 || s->tokens[r.begin].kind!=CSS_IDENT) return false;
    AsterStringView text=css_text(s,s->tokens[r.begin].text);
    for (uint16_t i=0;;++i) {
        AsterStringView w=word(p,i); if (!w.length) return false;
        if (w.length!=text.length) continue;
        size_t n=0; for (;n<text.length;++n) { unsigned char c=(unsigned char)text.data[n]; if (c>='A' && c<='Z') c+=32; if (c!=(unsigned char)w.data[n]) break; }
        if (n==text.length) { *out=(CssComputedValue){.kind=CSS_COMPUTED_KEYWORD,.keyword=i}; return true; }
    }
}
static CssRange trim(const CssSyntax *s,CssRange r)
{ r.begin=css_space(s,r.begin,r.end); while (r.end>r.begin && s->tokens[r.end-1].kind==CSS_SPACE) --r.end; return r; }
static double finite_value(double value)
{ return isnan(value) ? 0 : fmax(-1e9,fmin(1e9,value)); }
static AsterStatus dimension(Aster *a,const CssSyntax *s,CssRange r,CssNumericType type,unsigned flags,const CssNumericContext *context,bool resolve_percent,CssComputedValue *out)
{
    CssNumeric n;
    if (!css_numeric(s,r,type,(flags&CSS_VALUE_PERCENTAGE)!=0,context,&n)) return ASTER_INVALID;
    if (n.percentage && !resolve_percent) {
        if (r.end==r.begin+1 && s->tokens[r.begin].kind==CSS_PERCENTAGE)
            *out=(CssComputedValue){.kind=CSS_COMPUTED_PERCENT,.data.number=s->tokens[r.begin].number/100};
        else {
            CssNumericExpression *expression; AsterStatus status=css_numeric_compile(a,s,r,type,true,context,&expression);
            if (status!=ASTER_OK) return status;
            *out=(CssComputedValue){.kind=CSS_COMPUTED_EXPRESSION,.data.expression=expression};
        }
    } else {
        double value=finite_value(n.value); if (flags&CSS_VALUE_NONNEGATIVE) value=fmax(0,value);
        *out=(CssComputedValue){.kind=CSS_COMPUTED_NUMBER,.data.number=value};
    }
    return ASTER_OK;
}
static AsterStatus text_value(Aster *a,const CssSyntax *s,CssRange r,const AsterNode *element,bool content,CssComputedValue *out)
{
    HtmlBuffer text={0}; AsterStatus status=content?css_content_compute(a,s,r,element,&text):css_serialize_family(a,s,r,&text);
    if (status==ASTER_OK) {
        CssComputedText *value=aster_allocate(a,sizeof(*value)+text.length+1);
        if (!value) status=ASTER_NOMEM;
        else {
            *value=(CssComputedText){.owner=a,.references=1,.length=text.length}; memcpy(value->data,html_string(&text),text.length+1);
            *out=(CssComputedValue){.kind=CSS_COMPUTED_TEXT,.data.text=value};
        }
    }
    html_buffer_free(a,&text); return status;
}
void css_computed_color(const CssColor *color,CssComputedValue *value)
{
    if (color->space==CSS_CURRENT_COLOR) {
        *value=(CssComputedValue){.kind=CSS_COMPUTED_CURRENT_COLOR};
    } else if (css_ok_space(color->space)) {
        *value=(CssComputedValue){.kind=CSS_COMPUTED_COLOR,.keyword=(uint16_t)color->space,.modifier=(uint16_t)color->missing};
        memcpy(value->data.color,color->c,sizeof(color->c));
        value->data.color[3]=color->alpha;
    } else {
        unsigned missing=color->space==CSS_SRGB ? color->missing : (color->missing&8)|((color->missing&7)==7?7:0);
        *value=(CssComputedValue){.kind=CSS_COMPUTED_COLOR,.modifier=(uint16_t)missing};
        css_color_rgba(color,NULL,value->data.color);
    }
}

const float *css_used_rgba(const CssComputedValue *value,float scratch[4])
{
    if (!css_ok_space(value->keyword)) return value->data.color;
    CssColor color={.space=(CssColorSpace)value->keyword,.alpha=value->data.color[3]};
    memcpy(color.c,value->data.color,sizeof(color.c));
    css_color_rgba(&color,NULL,scratch);
    return scratch;
}

AsterStatus css_value_convert(Aster *a,CssProperty p,const CssSyntax *s,CssRange r,CssRange second,const CssNumericContext *context,const AsterNode *element,CssComputedValue *out)
{
    r=trim(s,r); const CssPropertyInfo *info=css_property_info(p);
    if (keyword(p,s,r,out)) {
        if ((p>=CSS_BORDER_TOP_WIDTH && p<=CSS_BORDER_LEFT_WIDTH) || p==CSS_OUTLINE_WIDTH)
            *out=(CssComputedValue){.kind=CSS_COMPUTED_NUMBER,.data.number=1+out->keyword*2};
        else if (p==CSS_CONTAIN && out->keyword==1)
            out->modifier=CSS_CONTAIN_SIZE|CSS_CONTAIN_LAYOUT|CSS_CONTAIN_STYLE|CSS_CONTAIN_PAINT;
        else if (p==CSS_CONTAIN && out->keyword==2)
            out->modifier=CSS_CONTAIN_LAYOUT|CSS_CONTAIN_STYLE|CSS_CONTAIN_PAINT;
        return ASTER_OK;
    }
    switch (info->grammar) {
    case CSS_GRAMMAR_ASPECT_RATIO:{
        CssAspectRatio ratio;
        if(!css_aspect_ratio(s,r,context,&ratio))return ASTER_INVALID;
        *out=(CssComputedValue){.kind=CSS_COMPUTED_RATIO,.modifier=ratio.automatic,.data.ratio={ratio.parts[0],ratio.parts[1]}};
        return ASTER_OK;
    }
    case CSS_GRAMMAR_SCROLLBAR_GUTTER:
        if (!css_property_value_valid(p,s,r)) return ASTER_INVALID;
        *out=(CssComputedValue){.kind=CSS_COMPUTED_KEYWORD,.keyword=1,.modifier=1};
        return ASTER_OK;
    case CSS_GRAMMAR_TEXT_DECORATION_LINE:{
        if (!css_property_value_valid(p,s,r)) return ASTER_INVALID;
        unsigned mask=0;
        for(uint32_t i=r.begin;i<r.end;i=css_skip(s,i)){
            if(s->tokens[i].kind!=CSS_IDENT)continue;
            if(css_equal(s,s->tokens[i].text,"underline",true))mask|=CSS_TEXT_DECORATION_UNDERLINE;
            else if(css_equal(s,s->tokens[i].text,"overline",true))mask|=CSS_TEXT_DECORATION_OVERLINE;
            else if(css_equal(s,s->tokens[i].text,"line-through",true))mask|=CSS_TEXT_DECORATION_LINE_THROUGH;
        }
        *out=(CssComputedValue){.kind=CSS_COMPUTED_KEYWORD,.keyword=0,.modifier=(uint8_t)mask};
        return ASTER_OK;
    }
    case CSS_GRAMMAR_CONTAIN:{
        if (!css_property_value_valid(p,s,r)) return ASTER_INVALID;
        unsigned mask=0;
        for(uint32_t i=r.begin;i<r.end;i=css_skip(s,i)){
            if(s->tokens[i].kind!=CSS_IDENT)continue;
            if(css_equal(s,s->tokens[i].text,"size",true))mask|=CSS_CONTAIN_SIZE;
            else if(css_equal(s,s->tokens[i].text,"inline-size",true))mask|=CSS_CONTAIN_INLINE_SIZE;
            else if(css_equal(s,s->tokens[i].text,"layout",true))mask|=CSS_CONTAIN_LAYOUT;
            else if(css_equal(s,s->tokens[i].text,"style",true))mask|=CSS_CONTAIN_STYLE;
            else if(css_equal(s,s->tokens[i].text,"paint",true))mask|=CSS_CONTAIN_PAINT;
        }
        *out=(CssComputedValue){.kind=CSS_COMPUTED_KEYWORD,.keyword=0,.modifier=(uint16_t)mask};
        return ASTER_OK;
    }
    case CSS_GRAMMAR_COLOR_SCHEME:{
        if (!css_property_value_valid(p,s,r)) return ASTER_INVALID;
        unsigned mask=0;
        for(uint32_t i=r.begin;i<r.end;i=css_skip(s,i)){
            if(s->tokens[i].kind!=CSS_IDENT)continue;
            if(css_equal(s,s->tokens[i].text,"light",true))mask|=CSS_SCHEME_LIGHT;
            else if(css_equal(s,s->tokens[i].text,"dark",true)){
                if(!(mask&CSS_SCHEME_LIGHT))mask|=CSS_SCHEME_DARK_FIRST;
                mask|=CSS_SCHEME_DARK;
            } else if(css_equal(s,s->tokens[i].text,"only",true))mask|=CSS_SCHEME_ONLY;
        }
        *out=(CssComputedValue){.kind=CSS_COMPUTED_KEYWORD,.keyword=0,.modifier=(uint16_t)mask};
        return ASTER_OK;
    }
    case CSS_GRAMMAR_CONTAINER_NAME:{
        if (!css_property_value_valid(p,s,r)) return ASTER_INVALID;
        HtmlBuffer text={0};
        AsterStatus st=ASTER_OK;
        for(uint32_t i=r.begin;i<r.end && st==ASTER_OK;i=css_skip(s,i)){
            if(s->tokens[i].kind!=CSS_IDENT)continue;
            if(text.length && !html_buffer_append(a,&text," ",1)){st=ASTER_NOMEM;break;}
            AsterStringView name=css_text(s,s->tokens[i].text);
            if(!html_buffer_append(a,&text,name.data,name.length)){st=ASTER_NOMEM;break;}
        }
        if(st==ASTER_OK){
            CssComputedText *value=aster_allocate(a,sizeof(*value)+text.length+1);
            if(!value)st=ASTER_NOMEM;
            else{
                *value=(CssComputedText){.owner=a,.references=1,.length=text.length};
                memcpy(value->data,html_string(&text),text.length+1);
                *out=(CssComputedValue){.kind=CSS_COMPUTED_TEXT,.data.text=value};
            }
        }
        html_buffer_free(a,&text);
        return st;
    }
    case CSS_GRAMMAR_SCROLL_SNAP_TYPE:{
        if(!css_property_value_valid(p,s,r))return ASTER_INVALID;
        unsigned axis=CSS_SNAP_AXIS_NONE,strict=CSS_SNAP_STRICT_PROXIMITY;
        for(uint32_t i=r.begin;i<r.end;i=css_skip(s,i)){
            if(s->tokens[i].kind!=CSS_IDENT)continue;
            if(css_equal(s,s->tokens[i].text,"x",true))axis=CSS_SNAP_AXIS_X;
            else if(css_equal(s,s->tokens[i].text,"y",true))axis=CSS_SNAP_AXIS_Y;
            else if(css_equal(s,s->tokens[i].text,"block",true))axis=CSS_SNAP_AXIS_BLOCK;
            else if(css_equal(s,s->tokens[i].text,"inline",true))axis=CSS_SNAP_AXIS_INLINE;
            else if(css_equal(s,s->tokens[i].text,"both",true))axis=CSS_SNAP_AXIS_BOTH;
            else if(css_equal(s,s->tokens[i].text,"mandatory",true))strict=CSS_SNAP_STRICT_MANDATORY;
            else if(css_equal(s,s->tokens[i].text,"proximity",true))strict=CSS_SNAP_STRICT_PROXIMITY;
        }
        *out=(CssComputedValue){.kind=CSS_COMPUTED_KEYWORD,.keyword=0,.modifier=(uint16_t)(axis | (strict<<4))};
        return ASTER_OK;
    }
    case CSS_GRAMMAR_SCROLL_SNAP_ALIGN:{
        if(!css_property_value_valid(p,s,r))return ASTER_INVALID;
        unsigned vals[2]={0,0},n=0;
        for(uint32_t i=r.begin;i<r.end && n<2;i=css_skip(s,i)){
            if(s->tokens[i].kind!=CSS_IDENT)continue;
            unsigned v=CSS_SNAP_ALIGN_NONE;
            if(css_equal(s,s->tokens[i].text,"start",true))v=CSS_SNAP_ALIGN_START;
            else if(css_equal(s,s->tokens[i].text,"end",true))v=CSS_SNAP_ALIGN_END;
            else if(css_equal(s,s->tokens[i].text,"center",true))v=CSS_SNAP_ALIGN_CENTER;
            vals[n++]=v;
        }
        if(n==1)vals[1]=vals[0];
        *out=(CssComputedValue){.kind=CSS_COMPUTED_KEYWORD,.keyword=0,.modifier=(uint16_t)(vals[0] | (vals[1]<<4))};
        return ASTER_OK;
    }
    case CSS_GRAMMAR_CLIP_PATH:return css_clip_path_compute(a,s,r,context,out);
    case CSS_GRAMMAR_CLIP:return css_clip_rect_compute(a,s,r,context,out);
    case CSS_GRAMMAR_OBJECT_FIT:{
        CssObjectFit fit;
        if(!css_object_fit_pair(s,r,&fit))return ASTER_INVALID;
        *out=(CssComputedValue){.kind=CSS_COMPUTED_KEYWORD,.keyword=fit};
        return ASTER_OK;
    }
    case CSS_GRAMMAR_GRID_AREAS:{
        CssGridAreas *areas=NULL;AsterStatus st=css_grid_areas_compute(a,s,r,&areas);
        if(st==ASTER_OK)*out=(CssComputedValue){.kind=CSS_COMPUTED_GRID_AREAS,.data.grid_areas=areas};
        return st;
    }
    case CSS_GRAMMAR_GRID_TRACKS:{
        CssGridTracks *list=NULL;AsterStatus status=css_grid_tracks_compute(a,s,r,context,&list);
        if(status==ASTER_OK)*out=(CssComputedValue){.kind=CSS_COMPUTED_GRID_TRACKS,.data.grid_tracks=list};
        return status;
    }
    case CSS_GRAMMAR_GRID_LINE:{
        CssGridLine parsed;
        if(!css_grid_line(s,r,context,&parsed))return ASTER_INVALID;
        AsterStringView name=parsed.name;bool span=parsed.span;int line=parsed.number;
        if(name.length){
            CssComputedText *t=aster_allocate(a,sizeof(*t)+name.length+1);
            if(!t)return ASTER_NOMEM;
            *t=(CssComputedText){.owner=a,.references=1,.length=name.length};
            memcpy(t->data,name.data,name.length);t->data[name.length]=0;
            *out=(CssComputedValue){.kind=CSS_COMPUTED_TEXT,.keyword=(uint16_t)(line+1000),.modifier=span,.data.text=t};
            return ASTER_OK;
        }
        *out=(CssComputedValue){.kind=CSS_COMPUTED_NUMBER,.modifier=span,.data.number=line};return ASTER_OK;
    }
    case CSS_GRAMMAR_GRID_FLOW:{
        bool column=false;
        for(uint32_t i=r.begin;i<r.end;++i)if(s->tokens[i].kind==CSS_IDENT && css_equal(s,s->tokens[i].text,"column",true))column=true;
        *out=(CssComputedValue){.kind=CSS_COMPUTED_KEYWORD,.keyword=column?1:2,.modifier=column?1:0};return ASTER_OK;
    }
    case CSS_GRAMMAR_POSITION:{
        CssPosition position;
        AsterStatus status=(p==CSS_OBJECT_POSITION?css_object_position_parse:css_position_parse)(a,s,r,context,&position);
        if(status!=ASTER_OK)return status;
        CssComputedPosition *value=aster_allocate(a,sizeof(*value));
        if(!value){css_position_clear(&position);return ASTER_NOMEM;}
        *value=(CssComputedPosition){.owner=a,.references=1,.value=position};
        *out=(CssComputedValue){.kind=CSS_COMPUTED_POSITION,.data.position=value};
        return ASTER_OK;
    }
    case CSS_GRAMMAR_FILTER:{
        CssFilterList *list=NULL;AsterStatus status=css_filter_compute(a,s,r,context,&list);
        if(status==ASTER_OK)*out=(CssComputedValue){.kind=CSS_COMPUTED_FILTER,.data.filter=list};
        return status;
    }
    case CSS_GRAMMAR_BACKGROUND:{CssBackgroundList *list=NULL;AsterStatus status=css_background_compute(a,p,false,s,r,context,element,&list);
        if(status==ASTER_OK)*out=(CssComputedValue){.kind=CSS_COMPUTED_BACKGROUND,.data.background=list};return status;}
    case CSS_GRAMMAR_SHADOW:case CSS_GRAMMAR_TEXT_SHADOW:{
        CssShadowList *list=NULL;AsterStatus status=info->grammar==CSS_GRAMMAR_TEXT_SHADOW?
            css_text_shadow_compute(a,s,r,context,&list):css_shadow_compute(a,s,r,context,&list);
        if(status==ASTER_OK)*out=(CssComputedValue){.kind=CSS_COMPUTED_SHADOW,.data.shadow=list};return status;
    }
#if SVG_ENABLE
    case CSS_GRAMMAR_SVG_PAINT: case CSS_GRAMMAR_SVG_REFERENCE:{
        CssColor color;
        if(info->grammar==CSS_GRAMMAR_SVG_PAINT && css_color(s,r,&color))
            return css_value_convert(a,CSS_COLOR,s,r,second,context,element,out);
        SvgComputedPaint *paint=NULL;AsterStatus status=svg_paint_compute(a,s,r,info->grammar==CSS_GRAMMAR_SVG_REFERENCE,&paint);
        if(status==ASTER_OK)*out=(CssComputedValue){.kind=CSS_COMPUTED_PAINT,.data.paint=paint};return status;
    }
    case CSS_GRAMMAR_SVG_LENGTH:{
        CssNumeric number;
        if(css_numeric(s,r,CSS_NUMBER_VALUE,false,context,&number))
            return dimension(a,s,r,CSS_NUMBER_VALUE,info->flags&~CSS_VALUE_PERCENTAGE,context,false,out);
        return dimension(a,s,r,CSS_LENGTH_VALUE,info->flags,context,false,out);
    }
#endif
    case CSS_GRAMMAR_TRANSLATE: {
        CssTransformList *list=NULL;
        AsterStatus status=css_translate_compute(a,s,r,context,&list);
        if(status==ASTER_OK)*out=(CssComputedValue){.kind=CSS_COMPUTED_TRANSFORM,.data.transform=list};
        return status;
    }
    case CSS_GRAMMAR_ROTATE: {
        CssTransformList *list=NULL;
        AsterStatus status=css_rotate_compute(a,s,r,context,&list);
        if(status==ASTER_OK)*out=(CssComputedValue){.kind=CSS_COMPUTED_TRANSFORM,.data.transform=list};
        return status;
    }
    case CSS_GRAMMAR_SCALE: {
        CssTransformList *list=NULL;
        AsterStatus status=css_scale_compute(a,s,r,context,&list);
        if(status==ASTER_OK)*out=(CssComputedValue){.kind=CSS_COMPUTED_TRANSFORM,.data.transform=list};
        return status;
    }
    case CSS_GRAMMAR_TRANSFORM: case CSS_GRAMMAR_ORIGIN: {
        CssTransformList *list;AsterStatus status=css_transform_compute(a,s,r,info->grammar==CSS_GRAMMAR_ORIGIN,context,&list);
        if(status==ASTER_OK)*out=(CssComputedValue){.kind=CSS_COMPUTED_TRANSFORM,.data.transform=list};return status;
    }
    case CSS_GRAMMAR_COLOR: {
        CssColor color; if (!css_color_for_scheme(s,r,context && context->dark_scheme,&color)) return ASTER_INVALID;
        css_computed_color(&color,out);
        return ASTER_OK;
    }
    case CSS_GRAMMAR_LENGTH:
        return dimension(a,s,r,CSS_LENGTH_VALUE,info->flags,context,p==CSS_FONT_SIZE,out);
    case CSS_GRAMMAR_NUMBER: case CSS_GRAMMAR_INTEGER: case CSS_GRAMMAR_FONT_WEIGHT: {
        CssNumericType type=(info->flags&CSS_VALUE_PERCENTAGE)?CSS_NUMBER_OR_PERCENTAGE_VALUE:CSS_NUMBER_VALUE;
        AsterStatus status=dimension(a,s,r,type,info->flags,context,true,out);
        if (status==ASTER_OK && info->grammar==CSS_GRAMMAR_INTEGER) out->data.number=floor(out->data.number+.5);
        return status;
    }
    case CSS_GRAMMAR_LINE_HEIGHT: {
        CssNumeric n;
        if (css_numeric(s,r,CSS_NUMBER_VALUE,false,context,&n)) {
            *out=(CssComputedValue){.kind=CSS_COMPUTED_NUMBER,.modifier=1,.data.number=fmax(0,finite_value(n.value))}; return ASTER_OK;
        }
        return dimension(a,s,r,CSS_LENGTH_VALUE,info->flags,context,true,out);
    }
    case CSS_GRAMMAR_FONT_FAMILY: return text_value(a,s,r,element,false,out);
    case CSS_GRAMMAR_CONTENT: return text_value(a,s,r,element,true,out);
    case CSS_GRAMMAR_FONT_STYLE: {
        uint32_t end=css_skip(s,r.begin); CssRange angle={css_space(s,end,r.end),r.end};
        AsterStatus status=dimension(a,s,angle,CSS_ANGLE_VALUE,0,context,true,out);
        if (status==ASTER_OK) out->data.number=fmax(-90,fmin(90,out->data.number));
        return status;
    }
    case CSS_GRAMMAR_RADIUS: {
        if (second.begin==second.end) {
            uint32_t end=css_skip(s,r.begin); if (end>r.end) end=r.end;
            second=(CssRange){css_space(s,end,r.end),r.end}; r.end=end;
        }
        AsterStatus status=dimension(a,s,r,CSS_LENGTH_VALUE,info->flags,context,false,out);
        if (status!=ASTER_OK || second.begin==second.end) return status;
        CssComputedValue y={0}; status=dimension(a,s,second,CSS_LENGTH_VALUE,info->flags,context,false,&y);
        if (status!=ASTER_OK) { css_value_release(out); return status; }
        CssComputedPair *pair=aster_allocate(a,sizeof(*pair));
        if (!pair) { css_value_release(out); css_value_release(&y); return ASTER_NOMEM; }
        *pair=(CssComputedPair){.owner=a,.references=1,.x=*out,.y=y}; *out=(CssComputedValue){.kind=CSS_COMPUTED_PAIR,.data.pair=pair}; return ASTER_OK;
    }
    case CSS_GRAMMAR_ALIGN: {
        uint32_t end=css_skip(s,r.begin),next=css_space(s,end,r.end);
        if (!keyword(p,s,(CssRange){next,r.end},out)) return ASTER_INVALID;
        CssSpan prefix=s->tokens[r.begin].text;
        out->modifier=css_equal(s,prefix,"safe",true) ? 1 : css_equal(s,prefix,"unsafe",true) ? 2 : css_equal(s,prefix,"first",true) ? 3 : 4;
        return ASTER_OK;
    }
    default: return ASTER_INVALID;
    }
}
static double scalar_length(const CssComputedValue *v,double basis)
{
    if (v->kind==CSS_COMPUTED_NUMBER) return v->data.number;
    if (v->kind==CSS_COMPUTED_PERCENT) return v->data.number*basis;
    if (v->kind==CSS_COMPUTED_LENGTH_BLEND) return css_length_resolve(&v->data.length,basis);
    if (v->kind==CSS_COMPUTED_EXPRESSION) return css_numeric_evaluate(v->data.expression,basis);
    return NAN;
}
double css_computed_length(const CssComputed *s,CssProperty p,double basis,unsigned axis)
{
    const CssComputedValue *v=s?(p<CSS_CORE_PROPERTY_COUNT?s->values+p:css_computed_value(s,p)):NULL;
    if(!v)return NAN;
    if (v->kind==CSS_COMPUTED_KEYWORD) return NAN;
    if (v->kind==CSS_COMPUTED_NUMBER) {
        double value=v->data.number;
        return css_property_info(p)->flags&CSS_VALUE_NONNEGATIVE ? fmax(0,value) : value;
    }
    if (v->kind==CSS_COMPUTED_PAIR) v=axis ? &v->data.pair->y : &v->data.pair->x;
    if (v->kind==CSS_COMPUTED_KEYWORD) return NAN;
    double value=scalar_length(v,basis); if (isnan(basis) && isnan(value)) return NAN;
    value=finite_value(value); return css_property_info(p)->flags&CSS_VALUE_NONNEGATIVE ? fmax(0,value) : value;
}
static bool static_range_safe(const CssSyntax *s,CssRange r,bool allow_color_fn)
{
    for(uint32_t i=r.begin;i<r.end;++i){
        if(s->tokens[i].kind==CSS_FUNCTION){
            if(!allow_color_fn)return false;
            CssSpan fn=s->tokens[i].text;
            if(css_equal(s,fn,"var",true) || css_equal(s,fn,"env",true) || css_equal(s,fn,"light-dark",true))
                return false;
        }
    }
    return true;
}
void css_assignment_classify_static(Aster *owner,const CssSyntax *s,CssAssignment *a)
{
    if(!a || a->static_kind!=CSS_STATIC_NONE)return;
    a->static_kind=CSS_STATIC_DYNAMIC;
    if(a->pending || a->property>=CSS_CORE_PROPERTY_COUNT)return;
    if(a->literal){
        const char *init=css_property_initial(a->property);
        if(init && !strcmp(a->literal,init)){a->static_kind=CSS_STATIC_INITIAL;return;}
        const CssPropertyInfo *linfo=css_property_info(a->property);
        if(!linfo)return;
        if(!strcmp(a->literal,"0") || !strcmp(a->literal,"0px")){
            if(linfo->grammar==CSS_GRAMMAR_LENGTH || linfo->grammar==CSS_GRAMMAR_NUMBER ||
               linfo->grammar==CSS_GRAMMAR_INTEGER || linfo->grammar==CSS_GRAMMAR_RADIUS){
                a->static_kind=CSS_STATIC_NUMBER;a->static_data.number=0;return;
            }
        }
        if(linfo->grammar==CSS_GRAMMAR_COLOR){
            if(!strcmp(a->literal,"transparent")){
                a->static_kind=CSS_STATIC_COLOR;memset(a->static_data.color,0,sizeof(a->static_data.color));return;
            }
            if(!strcmp(a->literal,"currentcolor")){a->static_kind=CSS_STATIC_CURRENT_COLOR;return;}
        }
        if(!css_kw_ready)css_kw_init();
        size_t llen=strlen(a->literal);
        uint8_t kcnt=css_kw_count[a->property];
        for(uint16_t ki=0;ki<kcnt;++ki){
            const CssKwEntry *e=&css_kw_entries[css_kw_start[a->property]+ki];
            if(e->len==llen && !memcmp(e->ptr,a->literal,llen)){
                a->static_kind=CSS_STATIC_KEYWORD;a->static_keyword=ki;a->static_modifier=0;return;
            }
        }
        return;
    }
    if(!s)return;
    if(css_wide(s,a->value)!=CSS_WIDE_NONE)return;
    const CssPropertyInfo *info=css_property_info(a->property);
    if(!info)return;
    bool allow_color_fn=false;
    switch(info->grammar){
    case CSS_GRAMMAR_BACKGROUND: {
        if(a->property>=CSS_BACKGROUND_IMAGE && a->property<=CSS_BACKGROUND_CLIP && a->source==CSS_BACKGROUND){
            CssRange rem=a->value,part={0};bool last=false;
            if(css_background_next(s,&rem,&part,&last)==ASTER_OK && last){
                CssRange slots[CSS_BACKGROUND_SLOTS];
                if(css_background_layer(s,part,true,slots)){
                    CssRange slot=slots[a->property-CSS_BACKGROUND_IMAGE];
                    if(slot.begin==slot.end){
                        if(a->property==CSS_BACKGROUND_CLIP &&
                           slots[CSS_BACKGROUND_ORIGIN-CSS_BACKGROUND_IMAGE].begin!=slots[CSS_BACKGROUND_ORIGIN-CSS_BACKGROUND_IMAGE].end)
                            return;
                        a->static_kind=CSS_STATIC_INITIAL;return;
                    }
                    if(a->property==CSS_BACKGROUND_IMAGE){
                        CssRange tr=trim(s,slot);
                        if(tr.end==tr.begin+1 && s->tokens[tr.begin].kind==CSS_IDENT &&
                           css_equal(s,s->tokens[tr.begin].text,"none",true)){
                            a->static_kind=CSS_STATIC_INITIAL;return;
                        }
                    }
                }
            }
        }
        return;
    }
    case CSS_GRAMMAR_SHADOW:
    case CSS_GRAMMAR_TEXT_SHADOW:
    case CSS_GRAMMAR_TRANSFORM:
    case CSS_GRAMMAR_TRANSLATE:
    case CSS_GRAMMAR_ROTATE:
    case CSS_GRAMMAR_SCALE:
    case CSS_GRAMMAR_FILTER: {
        CssRange tr=trim(s,a->value);
        if(tr.end==tr.begin+1 && s->tokens[tr.begin].kind==CSS_IDENT &&
           css_equal(s,s->tokens[tr.begin].text,"none",true)){
            a->static_kind=CSS_STATIC_INITIAL;
        }
        return;
    }
    case CSS_GRAMMAR_KEYWORD:
    case CSS_GRAMMAR_ALIGN:
    case CSS_GRAMMAR_OBJECT_FIT:
    case CSS_GRAMMAR_GRID_FLOW:
    case CSS_GRAMMAR_TEXT_DECORATION_LINE:
    case CSS_GRAMMAR_CONTAIN:
    case CSS_GRAMMAR_SCROLLBAR_GUTTER:
        break;
    case CSS_GRAMMAR_COLOR:
        allow_color_fn=true;
        break;
    case CSS_GRAMMAR_LENGTH:
    case CSS_GRAMMAR_NUMBER:
    case CSS_GRAMMAR_INTEGER:
    case CSS_GRAMMAR_FONT_WEIGHT:
    case CSS_GRAMMAR_FONT_STYLE:
    case CSS_GRAMMAR_LINE_HEIGHT:
        break;
    case CSS_GRAMMAR_RADIUS: {
        if(a->second.begin!=a->second.end)return;
        CssRange tr=trim(s,a->value);
        if(tr.begin>=tr.end)return;
        uint32_t end=css_skip(s,tr.begin);
        if(end>tr.end)end=tr.end;
        if(css_space(s,end,tr.end)<tr.end)return;
        break;
    }
    default:
        return;
    }
    if(!static_range_safe(s,a->value,allow_color_fn))return;
    if(!css_kw_ready)css_kw_init();
    CssNumericContext c1={.viewport_width=1280,.viewport_height=720,.container_width=1280,.container_height=720,
        .font_size=16,.root_font_size=16,.ex=8,.ch=8,.cap=11,.ic=16,.line_height=19.2,.root_line_height=19.2,
        .percent_basis=16,.dark_scheme=false};
    CssNumericContext c2={.viewport_width=813,.viewport_height=519,.container_width=611,.container_height=409,
        .font_size=29,.root_font_size=23,.ex=15,.ch=14,.cap=19,.ic=29,.line_height=37.7,.root_line_height=29.9,
        .percent_basis=29,.dark_scheme=true};
    CssComputedValue v1={0},v2={0};
    if(css_value_convert(owner,a->property,s,a->value,a->second,&c1,NULL,&v1)!=ASTER_OK)return;
    if(css_value_convert(owner,a->property,s,a->value,a->second,&c2,NULL,&v2)!=ASTER_OK){
        css_value_release(&v1);return;
    }
    if(v1.kind==v2.kind && v1.keyword==v2.keyword && v1.modifier==v2.modifier){
        switch(v1.kind){
        case CSS_COMPUTED_KEYWORD:
            a->static_kind=CSS_STATIC_KEYWORD;
            a->static_keyword=v1.keyword;
            a->static_modifier=v1.modifier;
            break;
        case CSS_COMPUTED_NUMBER:
            if(v1.data.number==v2.data.number){
                a->static_kind=CSS_STATIC_NUMBER;
                a->static_keyword=v1.keyword;
                a->static_modifier=v1.modifier;
                a->static_data.number=v1.data.number;
            }
            break;
        case CSS_COMPUTED_PERCENT:
            if(v1.data.number==v2.data.number){
                a->static_kind=CSS_STATIC_PERCENT;
                a->static_data.number=v1.data.number;
            }
            break;
        case CSS_COMPUTED_COLOR:
            if(v1.keyword==0 && v1.modifier==0 &&
               !memcmp(v1.data.color,v2.data.color,sizeof(v1.data.color))){
                a->static_kind=CSS_STATIC_COLOR;
                memcpy(a->static_data.color,v1.data.color,sizeof(v1.data.color));
            }
            break;
        case CSS_COMPUTED_CURRENT_COLOR:
            a->static_kind=CSS_STATIC_CURRENT_COLOR;
            break;
        default:
            break;
        }
    }
    css_value_release(&v1);
    css_value_release(&v2);
}
static AsterStatus property(CssComputed *style,CssProperty p,const CssCascadeResult *cascade,const CssComputed *parent,const CssComputed *initial,const CssNumericContext *context,const AsterNode *element)
{
    CssComputedValue *value=css_computed_mutable_values(style)+p;
    const CssCascadedValue *v=cascade ? &cascade->values[p] : NULL;
    CssWide wide=v ? v->wide : parent && css_property_inherited(p) ? CSS_INHERIT : CSS_INITIAL;
    if (wide==CSS_INHERIT && parent) {
        if(p==CSS_VISIBILITY)style->inherits_visibility=true;
        else if(p==CSS_POINTER_EVENTS)style->inherits_pointer_events=true;
        int slot=css_motion_slot(p);if(slot>=0)style->animation_inherited|=(CssMotionMask)(1u<<slot);
        *value=parent->values[p];
        if(slot>=2 && (parent->animation_currentcolor&(1u<<slot)))*value=(CssComputedValue){.kind=CSS_COMPUTED_CURRENT_COLOR};
        css_value_retain(value);return ASTER_OK;
    }
    if (wide!=CSS_WIDE_NONE && initial) { *value=initial->values[p]; css_value_retain(value); return ASTER_OK; }
    if (wide==CSS_WIDE_NONE && v->assignment.static_kind>=CSS_STATIC_INITIAL && v->assignment.static_kind<=CSS_STATIC_CURRENT_COLOR) {
        switch (v->assignment.static_kind) {
        case CSS_STATIC_INITIAL:
            if (initial) { *value=initial->values[p]; css_value_retain(value); return ASTER_OK; }
            break;
        case CSS_STATIC_KEYWORD:
            *value=(CssComputedValue){.kind=CSS_COMPUTED_KEYWORD,.keyword=v->assignment.static_keyword,.modifier=v->assignment.static_modifier};
            return ASTER_OK;
        case CSS_STATIC_NUMBER:
            *value=(CssComputedValue){.kind=CSS_COMPUTED_NUMBER,.keyword=v->assignment.static_keyword,.modifier=v->assignment.static_modifier,.data.number=v->assignment.static_data.number};
            return ASTER_OK;
        case CSS_STATIC_PERCENT:
            *value=(CssComputedValue){.kind=CSS_COMPUTED_PERCENT,.data.number=v->assignment.static_data.number};
            return ASTER_OK;
        case CSS_STATIC_COLOR:
            *value=(CssComputedValue){.kind=CSS_COMPUTED_COLOR};
            memcpy(value->data.color,v->assignment.static_data.color,sizeof(value->data.color));
            return ASTER_OK;
        case CSS_STATIC_CURRENT_COLOR:
            *value=(CssComputedValue){.kind=CSS_COMPUTED_CURRENT_COLOR};
            return ASTER_OK;
        default: break;
        }
    }
    const char *literal=wide==CSS_WIDE_NONE ? v->assignment.literal : css_property_initial(p);
    const CssSyntax *source=v ? v->syntax : NULL; CssRange range=v ? v->assignment.value : (CssRange){0},second=v ? v->assignment.second : (CssRange){0};
    CssSyntax parsed={0}; AsterStatus status=ASTER_OK;
    if (literal) {
        status=css_tokenize(style->owner,literal,strlen(literal),false,&parsed); source=&parsed; range=(CssRange){0,parsed.count ? (uint32_t)parsed.count-1 : 0}; second=(CssRange){0};
    }
    if(status==ASTER_OK&&css_background_property(p)&&!literal&&v&&(v->assignment.source==CSS_BACKGROUND||v->assignment.source==CSS_MASK)){CssBackgroundList *list=NULL;
        status=css_background_compute(style->owner,p,true,source,range,context,element,&list);
        if(status==ASTER_OK)*value=(CssComputedValue){.kind=CSS_COMPUTED_BACKGROUND,.data.background=list};
    }else if (status==ASTER_OK) status=css_value_convert(style->owner,p,source,range,second,context,element,value);
    css_syntax_destroy(&parsed); return status;
}
static AsterStatus motion(CssComputed *style,const CssCascadeResult *cascade,const CssComputed *parent,const CssNumericContext *context)
{
    if(!cascade || !(cascade->non_core_mask & 1u))return ASTER_OK;
    for(CssProperty p=CSS_CORE_PROPERTY_COUNT;p<CSS_MOTION_PROPERTY_END;++p){
        const CssCascadedValue *v=&cascade->values[p];
        if(v->wide==CSS_INITIAL)continue;
        size_t index=(size_t)(p-CSS_CORE_PROPERTY_COUNT);
        CssMotionList *list=NULL;AsterStatus status=ASTER_OK;
        if(p==CSS_ANIMATION_NAME){
            if(v->wide==CSS_INHERIT && parent)style->animation_name_context=parent->animation_name_context;
            else if(v->wide==CSS_WIDE_NONE && v->specified)style->animation_name_context=v->context;
        }
        if(v->wide==CSS_INHERIT && parent && parent->motion){list=parent->motion->values[index];css_motion_retain(list);}
        else if(v->wide==CSS_WIDE_NONE && v->specified){
            CssSyntax parsed={0};const CssSyntax *source=v->syntax;CssRange r=v->assignment.value;
            if(v->assignment.literal){const char *text=v->assignment.literal;
                status=css_tokenize(style->owner,text,strlen(text),false,&parsed);source=&parsed;r=(CssRange){0,parsed.count?(uint32_t)parsed.count-1:0};}
            if(status==ASTER_OK)status=css_motion_compute(style->owner,p,v->assignment.literal?p:v->assignment.source,source,r,context,&list);
            css_syntax_destroy(&parsed);
        }
        if(status!=ASTER_OK)return status;
        if(!list)continue;
        if(!style->motion){style->motion=aster_allocate(style->owner,sizeof(*style->motion));
            if(!style->motion){css_motion_release(list);return ASTER_NOMEM;}*style->motion=(CssMotionStyle){0};}
        style->motion->values[index]=list;
    }
    return ASTER_OK;
}
static void font_keywords(CssComputed *s,const CssComputed *parent,double initial_size)
{
    CssComputedValue *values=css_computed_mutable_values(s);
    CssComputedValue *size=&values[CSS_FONT_SIZE],*weight=&values[CSS_FONT_WEIGHT];
    if (size->kind==CSS_COMPUTED_KEYWORD) {
        static const double pixels[]={9,10,13,16,18,24,32,48}; double inherited=parent ? parent->values[CSS_FONT_SIZE].data.number : initial_size;
        double value=size->keyword<8 ? pixels[size->keyword]*initial_size/16 : size->keyword==8 ? inherited/1.2 : inherited*1.2;
        *size=(CssComputedValue){.kind=CSS_COMPUTED_NUMBER,.data.number=value};
    }
    if (weight->kind==CSS_COMPUTED_KEYWORD) {
        double inherited=parent ? parent->values[CSS_FONT_WEIGHT].data.number : 400,value;
        if (weight->keyword<2) value=weight->keyword ? 700 : 400;
        else if (weight->keyword==2) value=inherited<350 ? 400 : inherited<550 ? 700 : fmax(900,inherited);
        else value=inherited<550 ? fmin(100,inherited) : inherited<750 ? 400 : 700;
        *weight=(CssComputedValue){.kind=CSS_COMPUTED_NUMBER,.data.number=value};
    } else weight->data.number=fmax(1,fmin(1000,weight->data.number));
}
static void metric_context(CssNumericContext *n,const CssFontMetrics *m,double size,double line_height)
{ n->font_size=size; n->ex=m->ex; n->ch=m->ch; n->cap=m->cap; n->ic=m->ic; n->line_height=line_height; }
static unsigned font_dependencies(const CssCascadeResult *cascade)
{
    unsigned dependencies=0;if(!cascade)return 0;
    for(uint16_t idx=0;idx<cascade->specified_count;++idx){
        CssProperty p=(CssProperty)cascade->specified_list[idx];
        const CssCascadedValue *v=&cascade->values[p];
        if(v->wide!=CSS_WIDE_NONE || !v->syntax || v->assignment.literal ||
           (v->assignment.static_kind>=CSS_STATIC_INITIAL && v->assignment.static_kind<=CSS_STATIC_CURRENT_COLOR))continue;
        const CssSyntax *s=v->syntax;CssRange r=v->assignment.value;
        for(uint32_t i=r.begin;i<r.end;++i)if(s->tokens[i].kind==CSS_DIMENSION){CssSpan unit=s->tokens[i].text;
            if(css_equal(s,unit,"rlh",true))dependencies|=4;
            else if(css_equal(s,unit,"lh",true))dependencies|=
                p==CSS_FONT_SIZE || p==CSS_LINE_HEIGHT?2:1;
            else if(css_equal(s,unit,"ex",true) || css_equal(s,unit,"ch",true) || css_equal(s,unit,"cap",true) ||
                css_equal(s,unit,"ic",true))dependencies|=p==CSS_FONT_SIZE?2:1;
        }
    }
    return dependencies;
}
static AsterStatus require_metrics(Aster *owner,const CssComputeEnvironment *env,const CssComputed *style)
{
    if(!style || !env->font_require)return ASTER_OK;
    ++owner->callback_depth;AsterStatus status=env->font_require(env->context,style);--owner->callback_depth;
    return owner->closed?ASTER_CLOSED:status;
}
static bool text_has_non_space(const char *data,size_t length)
{
    for(size_t i=0;i<length;++i){
        unsigned char c=(unsigned char)data[i];
        if(c!=' ' && c!='\t' && c!='\n' && c!='\r' && c!='\f')return true;
    }
    return false;
}
static AsterStatus demand_local_fonts(Aster *owner,const CssComputeEnvironment *env,const CssComputed *s,bool is_root)
{
    if(!env->font_local_demand || !env->element || !env->parent_rendered)return ASTER_OK;
    if(s->values[CSS_FONT_SIZE].data.number<=0 || s->values[CSS_DISPLAY].keyword==0)return ASTER_OK;
    const AsterNode *el=env->element;
    if(el->type!=ASTER_NODE_ELEMENT || !el->first)return ASTER_OK;
    bool is_inline=s->values[CSS_DISPLAY].keyword==1;
    bool found_direct=false;
    for(const AsterNode *child=el->first;child;child=child->next){
        if(child->type!=ASTER_NODE_TEXT || !child->data.length)continue;
        const char *text=html_string(&child->data);
        if(!text_has_non_space(text,child->data.length))continue;
        /* Cross-span combining marks on an inline element follow the previous
         * grapheme starter's font in layout; leave those for layout demand. */
        if(is_inline && el->prev && (unsigned char)text[0]>=0x80)continue;
        found_direct=true;
        ++owner->callback_depth;
        AsterStatus status=env->font_local_demand(env->context,s,text,child->data.length);
        --owner->callback_depth;
        if(owner->closed)return ASTER_CLOSED;
        if(status!=ASTER_OK)return status;
    }
    /* On the document root (<html>), pre-probe the first non-space text
     * descendants so local @font-face files activate before html computes its
     * root font metrics/line-height, avoiding a full-document 2nd style pass. */
    if(is_root && !found_direct){
        unsigned probed=0;
        for(const AsterNode *n=el->first;n && probed<8;){
            bool descend=true;
            if(n->type==ASTER_NODE_ELEMENT){
                if(dom_name_in(n,"head style script title meta link noscript template"))descend=false;
            }else if(n->type==ASTER_NODE_TEXT && n->data.length){
                const char *text=html_string(&n->data);
                if(text_has_non_space(text,n->data.length)){
                    ++probed;
                    ++owner->callback_depth;
                    AsterStatus status=env->font_local_demand(env->context,s,text,n->data.length);
                    --owner->callback_depth;
                    if(owner->closed)return ASTER_CLOSED;
                    if(status!=ASTER_OK)return status;
                }
            }
            if(descend && n->first)n=n->first;
            else{
                while(n!=el && !n->next)n=n->parent;
                n=(n==el)?NULL:n->next;
            }
        }
    }
    return ASTER_OK;
}
static bool aster_sv_eq(AsterStringView a,const char *b)
{
    size_t n=strlen(b);
    return a.length==n && memcmp(a.data,b,n)==0;
}
static const CssToken *aster_single_token(const CssSyntax *syn)
{
    if(!syn || syn->count<2)return NULL;
    uint32_t end=(uint32_t)syn->count-1;
    uint32_t at=css_space(syn,0,end);
    if(at>=end)return NULL;
    uint32_t next=css_space(syn,at+1,end);
    if(next!=end)return NULL;
    return &syn->tokens[at];
}
static bool aster_resolve_length_px(const CssSyntax *syn,const CssToken *tok,const CssNumericContext *ctx,double *px_out)
{
    if(!tok || !isfinite(tok->number) || tok->number<0)return false;
    if(tok->kind==CSS_NUMBER){
        if(tok->number==0.0){*px_out=0.0;return true;}
        return false;
    }
    if(tok->kind!=CSS_DIMENSION)return false;
    double v=tok->number;
    if(css_equal(syn,tok->text,"px",true)){*px_out=v;return true;}
    if(css_equal(syn,tok->text,"em",true)){*px_out=v*(ctx->font_size>0?ctx->font_size:16.0);return true;}
    if(css_equal(syn,tok->text,"rem",true)){*px_out=v*(ctx->root_font_size>0?ctx->root_font_size:16.0);return true;}
    if(css_equal(syn,tok->text,"vw",true)){*px_out=v*ctx->viewport_width*0.01;return true;}
    if(css_equal(syn,tok->text,"vh",true)){*px_out=v*ctx->viewport_height*0.01;return true;}
    if(css_equal(syn,tok->text,"pt",true)){*px_out=v*(96.0/72.0);return true;}
    if(css_equal(syn,tok->text,"pc",true)){*px_out=v*16.0;return true;}
    if(css_equal(syn,tok->text,"in",true)){*px_out=v*96.0;return true;}
    if(css_equal(syn,tok->text,"cm",true)){*px_out=v*(96.0/2.54);return true;}
    if(css_equal(syn,tok->text,"mm",true)){*px_out=v*(96.0/25.4);return true;}
    return false;
}
static void parse_aster_hints(const CssVariables *vars,const CssNumericContext *ctx,CssAsterHints *out)
{
    memset(out,0,sizeof(*out));
    size_t count=css_variables_own_count(vars);
    for(size_t i=0;i<count;++i){
        AsterStringView name={0};
        const CssSyntax *val=NULL;
        if(!css_variables_own_entry(vars,i,&name,&val))continue;
        if(name.length<9 || memcmp(name.data,"--aster-",8)!=0)continue;
        const CssToken *tok=aster_single_token(val);
        if(aster_sv_eq(name,"--aster-container")){
            if(tok && tok->kind==CSS_IDENT){
                if(css_equal(val,tok->text,"none",true))out->container=ASTER_CONTAINER_NONE;
                else if(css_equal(val,tok->text,"viewport",true))out->container=ASTER_CONTAINER_VIEWPORT;
                else if(css_equal(val,tok->text,"strip-x",true) || css_equal(val,tok->text,"xscroll",true))out->container=ASTER_CONTAINER_STRIP_X;
                else if(css_equal(val,tok->text,"strip-y",true) || css_equal(val,tok->text,"yscroll",true))out->container=ASTER_CONTAINER_STRIP_Y;
                else if(css_equal(val,tok->text,"boundary",true))out->container=ASTER_CONTAINER_BOUNDARY;
                else out->flags|=ASTER_HINT_INVALID;
            }else if(val)out->flags|=ASTER_HINT_INVALID;
        }else if(aster_sv_eq(name,"--aster-xscroll") || aster_sv_eq(name,"--aster-yscroll")){
            uint8_t axis=aster_sv_eq(name,"--aster-xscroll")?ASTER_CONTAINER_STRIP_X:ASTER_CONTAINER_STRIP_Y;
            if(tok && tok->kind==CSS_IDENT){
                if(css_equal(val,tok->text,"none",true)){
                    out->container=ASTER_CONTAINER_NONE;
                }else if(css_equal(val,tok->text,"auto",true)){
                    out->container=axis;
                }else if(css_equal(val,tok->text,"strict",true) || css_equal(val,tok->text,"snap",true)){
                    out->container=axis;
                    if(!(out->flags&ASTER_HINT_SCROLL_POLICY_EXPLICIT))
                        out->scroll_policy=ASTER_SCROLL_POLICY_SKIP_EFFECTS;
                }else out->flags|=ASTER_HINT_INVALID;
            }else if(val)out->flags|=ASTER_HINT_INVALID;
        }else if(aster_sv_eq(name,"--aster-item") || aster_sv_eq(name,"--aster-element")){
            if(tok && tok->kind==CSS_IDENT){
                if(css_equal(val,tok->text,"none",true))out->item=ASTER_ITEM_NONE;
                else if(css_equal(val,tok->text,"card",true))out->item=ASTER_ITEM_CARD;
                else if(css_equal(val,tok->text,"static",true))out->item=ASTER_ITEM_STATIC;
                else if(css_equal(val,tok->text,"page",true))out->layer=ASTER_LAYER_PAGE;
                else if(aster_sv_eq(name,"--aster-element") && css_equal(val,tok->text,"layer",true))
                    out->layer=ASTER_LAYER_FORCE;
                else out->flags|=ASTER_HINT_INVALID;
            }else if(val)out->flags|=ASTER_HINT_INVALID;
        }else if(aster_sv_eq(name,"--aster-scroll-policy")){
            if(tok && tok->kind==CSS_IDENT){
                if(css_equal(val,tok->text,"auto",true)){out->scroll_policy=ASTER_SCROLL_POLICY_AUTO;out->flags|=ASTER_HINT_SCROLL_POLICY_EXPLICIT;}
                else if(css_equal(val,tok->text,"skip-effects",true)){out->scroll_policy=ASTER_SCROLL_POLICY_SKIP_EFFECTS;out->flags|=ASTER_HINT_SCROLL_POLICY_EXPLICIT;}
                else if(css_equal(val,tok->text,"freeze-children",true)){out->scroll_policy=ASTER_SCROLL_POLICY_FREEZE_CHILDREN;out->flags|=ASTER_HINT_SCROLL_POLICY_EXPLICIT;}
                else out->flags|=ASTER_HINT_INVALID;
            }else if(val)out->flags|=ASTER_HINT_INVALID;
        }else if(aster_sv_eq(name,"--aster-layer")){
            if(tok && tok->kind==CSS_IDENT){
                if(css_equal(val,tok->text,"auto",true))out->layer=ASTER_LAYER_AUTO;
                else if(css_equal(val,tok->text,"force",true))out->layer=ASTER_LAYER_FORCE;
                else if(css_equal(val,tok->text,"none",true))out->layer=ASTER_LAYER_NONE;
                else if(css_equal(val,tok->text,"page",true))out->layer=ASTER_LAYER_PAGE;
                else out->flags|=ASTER_HINT_INVALID;
            }else if(val)out->flags|=ASTER_HINT_INVALID;
        }else if(aster_sv_eq(name,"--aster-isolation")){
            if(tok && tok->kind==CSS_IDENT){
                if(css_equal(val,tok->text,"none",true)){out->isolation=ASTER_ISOLATION_NONE;out->flags|=ASTER_HINT_ISOLATION_EXPLICIT;}
                else if(css_equal(val,tok->text,"layout",true)){out->isolation=ASTER_ISOLATION_LAYOUT;out->flags|=ASTER_HINT_ISOLATION_EXPLICIT;}
                else if(css_equal(val,tok->text,"paint",true)){out->isolation=ASTER_ISOLATION_PAINT;out->flags|=ASTER_HINT_ISOLATION_EXPLICIT;}
                else if(css_equal(val,tok->text,"strict",true)){out->isolation=ASTER_ISOLATION_STRICT;out->flags|=ASTER_HINT_ISOLATION_EXPLICIT;}
                else out->flags|=ASTER_HINT_INVALID;
            }else if(val)out->flags|=ASTER_HINT_INVALID;
        }else if(aster_sv_eq(name,"--aster-overscan")){
            double px=0.0;
            if(tok && tok->kind==CSS_NUMBER && (tok->flags&CSS_INTEGER) && isfinite(tok->number) && tok->number>=0.0){
                if(tok->number==0.0){out->overscan_mode=ASTER_OVERSCAN_PX;out->overscan=0.0f;}
                else{out->overscan_mode=ASTER_OVERSCAN_ITEMS;out->overscan=(float)fmin(tok->number,64.0);}
            }else if(aster_resolve_length_px(val,tok,ctx,&px)){
                out->overscan_mode=ASTER_OVERSCAN_PX;
                out->overscan=(float)fmin(px,65536.0);
            }else if(val)out->flags|=ASTER_HINT_INVALID;
        }else if(aster_sv_eq(name,"--aster-cache-budget")){
            if(tok && tok->kind==CSS_NUMBER && (tok->flags&CSS_INTEGER) && isfinite(tok->number) && tok->number>=1.0){
                out->budget_mode=ASTER_BUDGET_ITEMS;
                out->cache_budget=(uint32_t)fmin(tok->number,1024.0);
            }else if(tok && tok->kind==CSS_DIMENSION && isfinite(tok->number) && tok->number>0.0){
                double bytes=0.0;
                if(css_equal(val,tok->text,"b",true))bytes=tok->number;
                else if(css_equal(val,tok->text,"kb",true))bytes=tok->number*1024.0;
                else if(css_equal(val,tok->text,"mb",true))bytes=tok->number*1024.0*1024.0;
                if(bytes>=1.0){
                    out->budget_mode=ASTER_BUDGET_BYTES;
                    out->cache_budget=bytes>(double)UINT32_MAX?UINT32_MAX:(uint32_t)bytes;
                }else out->flags|=ASTER_HINT_INVALID;
            }else if(val)out->flags|=ASTER_HINT_INVALID;
        }else if(aster_sv_eq(name,"--aster-prefetch")){
            if(tok && tok->kind==CSS_IDENT && css_equal(val,tok->text,"sync",true)){
                out->prefetch=0;
            }else if(tok && tok->kind==CSS_NUMBER && (tok->flags&CSS_INTEGER) && isfinite(tok->number) && tok->number>=1.0){
                out->prefetch=(uint8_t)fmin(tok->number,255.0);
            }else if(val)out->flags|=ASTER_HINT_INVALID;
        }else if(aster_sv_eq(name,"--aster-surface")){
            if(tok && tok->kind==CSS_IDENT){
                if(css_equal(val,tok->text,"auto",true))out->surface=ASTER_SURFACE_AUTO;
                else if(css_equal(val,tok->text,"hw",true))out->surface=ASTER_SURFACE_HW;
                else if(css_equal(val,tok->text,"cpu",true))out->surface=ASTER_SURFACE_CPU;
                else out->flags|=ASTER_HINT_INVALID;
            }else if(val)out->flags|=ASTER_HINT_INVALID;
        }else if(aster_sv_eq(name,"--aster-scroll-trailing")){
            if(tok && tok->kind==CSS_IDENT){
                if(css_equal(val,tok->text,"none",true) || css_equal(val,tok->text,"off",true))out->scroll_trailing=0;
                else if(css_equal(val,tok->text,"auto",true) || css_equal(val,tok->text,"on",true) || css_equal(val,tok->text,"spring",true)){
                    out->scroll_trailing=1;out->trailing_stiffness=180.0f;out->trailing_damping=22.0f;
                }else if(css_equal(val,tok->text,"subtle",true)){
                    out->scroll_trailing=2;out->trailing_stiffness=280.0f;out->trailing_damping=28.0f;
                }else if(css_equal(val,tok->text,"strong",true) || css_equal(val,tok->text,"bouncy",true)){
                    out->scroll_trailing=3;out->trailing_stiffness=120.0f;out->trailing_damping=15.0f;
                }
            }else if(tok && tok->kind==CSS_NUMBER && isfinite(tok->number) && tok->number>0.0){
                out->scroll_trailing=1;
                out->trailing_stiffness=(float)fmax(30.0,fmin(1000.0,tok->number));
                out->trailing_damping=(float)(1.6*sqrt((double)out->trailing_stiffness));
            }
        }else if(aster_sv_eq(name,"--aster-scroll-effect")){
            if(tok && tok->kind==CSS_IDENT){
                if(css_equal(val,tok->text,"none",true))out->scroll_effect=ASTER_SCROLL_EFFECT_NONE;
                else if(css_equal(val,tok->text,"parallax",true)){out->scroll_effect=ASTER_SCROLL_EFFECT_PARALLAX;out->scroll_effect_factor=0.35f;}
                else if(css_equal(val,tok->text,"fade-in",true)){out->scroll_effect=ASTER_SCROLL_EFFECT_FADE_IN;out->scroll_effect_factor=1.0f;}
                else if(css_equal(val,tok->text,"scale-in",true)){out->scroll_effect=ASTER_SCROLL_EFFECT_SCALE_IN;out->scroll_effect_factor=0.88f;}
                else if(css_equal(val,tok->text,"shrink",true)){out->scroll_effect=ASTER_SCROLL_EFFECT_SHRINK;out->scroll_effect_factor=0.72f;}
            }else if(val){
                /* Support parallax(0.4) / scale-in(0.85) / shrink(0.7) function syntax. */
                uint32_t at=css_space(val,0,val->count?val->count-1:0);
                if(at<val->count && val->tokens[at].kind==CSS_FUNCTION){
                    const CssToken *fn=&val->tokens[at];
                    uint32_t arg=css_space(val,at+1,fn->match);
                    double num=0.35;
                    if(arg<fn->match && val->tokens[arg].kind==CSS_NUMBER && isfinite(val->tokens[arg].number))
                        num=val->tokens[arg].number;
                    if(css_equal(val,fn->text,"parallax",true)){
                        out->scroll_effect=ASTER_SCROLL_EFFECT_PARALLAX;
                        out->scroll_effect_factor=(float)fmax(-2.0,fmin(2.0,num));
                    }else if(css_equal(val,fn->text,"scale-in",true)){
                        out->scroll_effect=ASTER_SCROLL_EFFECT_SCALE_IN;
                        out->scroll_effect_factor=(float)fmax(0.1,fmin(2.0,num));
                    }else if(css_equal(val,fn->text,"shrink",true)){
                        out->scroll_effect=ASTER_SCROLL_EFFECT_SHRINK;
                        out->scroll_effect_factor=(float)fmax(0.2,fmin(1.0,num));
                    }else if(css_equal(val,fn->text,"fade-in",true)){
                        out->scroll_effect=ASTER_SCROLL_EFFECT_FADE_IN;
                        out->scroll_effect_factor=(float)fmax(0.0,fmin(1.0,num));
                    }
                }
            }
        }
    }
    if(out->container==ASTER_CONTAINER_BOUNDARY && !(out->flags&ASTER_HINT_ISOLATION_EXPLICIT))
        out->isolation=ASTER_ISOLATION_STRICT;
}
AsterStatus css_computed_create(Aster *owner,const CssCascadeResult *cascade,const CssComputed *parent,const CssComputed *initial,const CssComputeEnvironment *env,CssComputed **out)
{
    if (out) *out=NULL;
    if (!owner || !env || !out || (parent && parent->owner!=owner) || (initial && initial->owner!=owner)) return ASTER_INVALID;
    CssComputed *s=aster_allocate(owner,sizeof(*s)); if (!s) return ASTER_NOMEM;
    *s=(CssComputed){.owner=owner};AsterStatus allocated=css_computed_values_create(s);
    if(allocated!=ASTER_OK){aster_free(owner,s);return allocated;}
    CssComputedValue *values=css_computed_mutable_values(s);
    s->variables=cascade ? cascade->variables : NULL; css_variables_retain(s->variables);
    s->inherits_noninherited=cascade && cascade->inherits_noninherited;
    s->uses_variables=cascade && (cascade->substitutions!=NULL || cascade->variables!=(parent?parent->variables:NULL));
    double initial_size=env->initial_font_size>0 ? env->initial_font_size : 16, inherited_size=parent ? parent->values[CSS_FONT_SIZE].data.number : initial_size;
    CssFontMetrics parent_metrics=parent ? parent->metrics : (CssFontMetrics){initial_size*.5,initial_size*.5,initial_size*.7,initial_size,initial_size*1.2};
    double parent_line=parent ? parent->used_line_height : parent_metrics.normal_line_height;
    CssNumericContext context={.viewport_width=env->width,.viewport_height=env->height,
        .container_width=env->container_width>0?env->container_width:env->width,
        .container_height=env->container_height>0?env->container_height:env->height,
        .root_font_size=env->root_font_size>0 ? env->root_font_size : initial_size,.root_line_height=env->root_line_height>0 ? env->root_line_height : initial_size*1.2,
        .percent_basis=inherited_size}; metric_context(&context,&parent_metrics,inherited_size,parent_line);
    {
        unsigned scheme_mask=0;
        const CssCascadedValue *cv=cascade?&cascade->values[CSS_COLOR_SCHEME]:NULL;
        CssWide cw=cv?cv->wide:(parent?CSS_INHERIT:CSS_INITIAL);
        if(cw==CSS_INHERIT)scheme_mask=css_sparse_value(parent,CSS_COLOR_SCHEME)->modifier;
        else if(cw==CSS_WIDE_NONE && cv->syntax && !cv->assignment.literal){
            CssComputedValue tmp={0};
            if(css_value_convert(owner,CSS_COLOR_SCHEME,cv->syntax,cv->assignment.value,cv->assignment.second,&context,env->element,&tmp)==ASTER_OK)
                scheme_mask=tmp.modifier;
        }
        unsigned pair=scheme_mask&(CSS_SCHEME_LIGHT|CSS_SCHEME_DARK);
        context.dark_scheme=pair==CSS_SCHEME_DARK ? true : pair==CSS_SCHEME_LIGHT ? false : owner->config.prefers_dark_color_scheme;
    }
    if(!css_kw_ready)css_kw_init();
    _Static_assert(CSS_CORE_PROPERTY_COUNT<=128,"core property bitmask");
    unsigned dependencies=font_dependencies(cascade);AsterStatus status=ASTER_OK;
    if(dependencies&2)status=require_metrics(owner,env,parent);
    if(status==ASTER_OK && (dependencies&4))status=require_metrics(owner,env,env->root_style);
    bool rare_spec=false,inh_spec=false;
    if(initial){
        uint64_t spec[2]={0,0};
        spec[CSS_DISPLAY>>6]|=UINT64_C(1)<<(CSS_DISPLAY&63u);
        for(unsigned fp=CSS_FONT_FAMILY;fp<=CSS_LINE_HEIGHT;++fp)spec[fp>>6]|=UINT64_C(1)<<(fp&63u);
        if(cascade){
            for(uint16_t idx=0;idx<cascade->specified_count;++idx){
                unsigned cp=cascade->specified_list[idx];
                if(cp<CSS_CORE_PROPERTY_COUNT){
                    spec[cp>>6]|=UINT64_C(1)<<(cp&63u);
                    uint8_t grp=css_property_value_group((CssProperty)cp);
                    if(grp==CSS_VAL_GROUP_RARE)rare_spec=true;
                    else if(grp==CSS_VAL_GROUP_INHERITED)inh_spec=true;
                }
            }
        }
        memcpy(values,initial->values,sizeof(CssComputedValue)*CSS_CORE_PROPERTY_COUNT);
        if(parent){
            for(unsigned i=0;i<core_inherited_count;++i){
                unsigned p=core_inherited_props[i];
                if(spec[p>>6]&(UINT64_C(1)<<(p&63u)))continue;
                if(p==CSS_VISIBILITY)s->inherits_visibility=true;
                else if(p==CSS_POINTER_EVENTS)s->inherits_pointer_events=true;
                int slot=core_inherited_motion[i];
                if(slot>=0)s->animation_inherited|=(CssMotionMask)(1u<<slot);
                if(slot>=2 && (parent->animation_currentcolor&(1u<<slot)))
                    values[p]=(CssComputedValue){.kind=CSS_COMPUTED_CURRENT_COLOR};
                else
                    values[p]=parent->values[p];
            }
        }
        /* Retain non-specified refcounted entries; mark specified slots scalar for OOM-safe destroy. */
        uint64_t init_ns[2]={0,0},parent_ns[2]={0,0};
        if(css_computed_non_scalar_mask(initial,init_ns) &&
           (!parent || css_computed_non_scalar_mask(parent,parent_ns))){
            values[CSS_DISPLAY]=(CssComputedValue){.kind=CSS_COMPUTED_KEYWORD};
            for(unsigned fp=CSS_FONT_FAMILY;fp<=CSS_LINE_HEIGHT;++fp)
                values[fp]=(CssComputedValue){.kind=CSS_COMPUTED_KEYWORD};
            if(cascade){
                for(uint16_t idx=0;idx<cascade->specified_count;++idx){
                    unsigned cp=cascade->specified_list[idx];
                    if(cp<CSS_CORE_PROPERTY_COUNT)values[cp]=(CssComputedValue){.kind=CSS_COMPUTED_KEYWORD};
                }
            }
            for(unsigned w=0;w<2;++w){
                uint64_t m=(init_ns[w]|parent_ns[w]) & ~spec[w];
                while(m){
#if defined(__GNUC__) || defined(__clang__)
                    unsigned bit=(unsigned)__builtin_ctzll(m);
#else
                    unsigned bit=0;while(!((m>>bit)&1u))++bit;
#endif
                    m&=m-1;
                    unsigned p=w*64u+bit;
                    if(p<CSS_CORE_PROPERTY_COUNT && !css_value_is_scalar(values[p].kind))
                        css_value_retain(&values[p]);
                }
            }
        }else{
            for(unsigned p=0;p<CSS_CORE_PROPERTY_COUNT;++p){
                if(spec[p>>6]&(UINT64_C(1)<<(p&63u)))values[p]=(CssComputedValue){.kind=CSS_COMPUTED_KEYWORD};
                else if(!css_value_is_scalar(values[p].kind))css_value_retain(&values[p]);
            }
        }
    }
    static const CssProperty fonts[]={CSS_DISPLAY,CSS_FONT_FAMILY,CSS_FONT_WEIGHT,CSS_FONT_STYLE,CSS_FONT_SIZE};
    for (size_t i=0;i<5 && status==ASTER_OK;++i) status=property(s,fonts[i],cascade,parent,initial,&context,env->element);
    if (status==ASTER_OK) {
        font_keywords(s,parent,initial_size); double size=values[CSS_FONT_SIZE].data.number;
        s->metrics=(CssFontMetrics){size*.5,size*.5,size*.7,size,size*1.2};
        if(dependencies&1)status=require_metrics(owner,env,s);
        if(status==ASTER_OK)status=demand_local_fonts(owner,env,s,parent==NULL);
        if (status==ASTER_OK && env->font_metrics) {
            ++owner->callback_depth; status=env->font_metrics(env->context,s,&s->metrics); --owner->callback_depth;
            if (owner->closed) status=ASTER_CLOSED;
        }
        metric_context(&context,&s->metrics,size,parent_line); context.percent_basis=size;
        if (status==ASTER_OK) status=property(s,CSS_LINE_HEIGHT,cascade,parent,initial,&context,env->element);
        const CssComputedValue *line=&values[CSS_LINE_HEIGHT];
        s->used_line_height=line->kind==CSS_COMPUTED_KEYWORD ? s->metrics.normal_line_height : line->data.number*(line->modifier ? size : 1);
        context.line_height=s->used_line_height; context.percent_basis=1;
        if (!parent) { context.root_font_size=size; context.root_line_height=s->used_line_height; }
    }
    if(initial){
        if(cascade){
            for(uint16_t idx=0;idx<cascade->specified_count && status==ASTER_OK;++idx){
                CssProperty p=(CssProperty)cascade->specified_list[idx];
                if(p>=CSS_CORE_PROPERTY_COUNT || p==CSS_DISPLAY || (p>=CSS_FONT_FAMILY && p<=CSS_LINE_HEIGHT))continue;
                const CssCascadedValue *cv=&cascade->values[p];
                if(cv->wide==CSS_WIDE_NONE && cv->assignment.static_kind>=CSS_STATIC_INITIAL &&
                   cv->assignment.static_kind<=CSS_STATIC_CURRENT_COLOR){
                    CssComputedValue *dst=values+p;
                    switch(cv->assignment.static_kind){
                    case CSS_STATIC_INITIAL:
                        *dst=initial->values[p];css_value_retain(dst);continue;
                    case CSS_STATIC_KEYWORD:
                        *dst=(CssComputedValue){.kind=CSS_COMPUTED_KEYWORD,.keyword=cv->assignment.static_keyword,.modifier=cv->assignment.static_modifier};
                        continue;
                    case CSS_STATIC_NUMBER:
                        *dst=(CssComputedValue){.kind=CSS_COMPUTED_NUMBER,.keyword=cv->assignment.static_keyword,.modifier=cv->assignment.static_modifier,.data.number=cv->assignment.static_data.number};
                        continue;
                    case CSS_STATIC_PERCENT:
                        *dst=(CssComputedValue){.kind=CSS_COMPUTED_PERCENT,.data.number=cv->assignment.static_data.number};
                        continue;
                    case CSS_STATIC_COLOR:
                        *dst=(CssComputedValue){.kind=CSS_COMPUTED_COLOR};
                        memcpy(dst->data.color,cv->assignment.static_data.color,sizeof(dst->data.color));
                        continue;
                    case CSS_STATIC_CURRENT_COLOR:
                        *dst=(CssComputedValue){.kind=CSS_COMPUTED_CURRENT_COLOR};
                        continue;
                    default: break;
                    }
                }
                status=property(s,p,cascade,parent,initial,&context,env->element);
            }
        }
    }else{
        for (CssProperty p=0;p<CSS_CORE_PROPERTY_COUNT && status==ASTER_OK;++p) {
            if (p==CSS_DISPLAY || (p>=CSS_FONT_FAMILY && p<=CSS_LINE_HEIGHT)) continue;
            status=property(s,p,cascade,parent,initial,&context,env->element);
        }
    }
    if (status==ASTER_OK) status=motion(s,cascade,parent,&context);
    if(status==ASTER_OK)status=css_sparse_style_compute(s,cascade,parent,&context,env->element);
#if SVG_ENABLE
    s->svg_transform_specified=cascade && cascade->values[CSS_TRANSFORM].specified &&
        aster_node_namespace(env->element)==ASTER_NS_SVG;
    if(status==ASTER_OK)status=svg_style_compute(s,cascade,parent,&context);
#endif
    if(cascade && cascade->has_important)for(unsigned i=0;i<CSS_MOTION_VALUE_COUNT;++i)
        if(cascade->values[css_motion_property(i)].important)s->animation_important|=(CssMotionMask)(1u<<i);
    if (status!=ASTER_OK) { css_computed_destroy(s); return status; }
    CssComputedValue *color=&values[CSS_COLOR];
    if (color->kind==CSS_COMPUTED_CURRENT_COLOR){
        if(parent)s->animation_inherited|=(CssMotionMask)(1u<<css_motion_slot(CSS_COLOR));
        *color=parent ? parent->values[CSS_COLOR] : (CssComputedValue){.kind=CSS_COMPUTED_COLOR,.data.color={0,0,0,1}};
    }
    bool defaults=!cascade && !parent && !initial;
    if (!defaults) {
        if(values[CSS_OUTLINE_COLOR].kind==CSS_COMPUTED_KEYWORD && values[CSS_OUTLINE_STYLE].keyword!=1)
            values[CSS_OUTLINE_COLOR]=(CssComputedValue){.kind=CSS_COMPUTED_CURRENT_COLOR};
        static const CssProperty cc_props[]={
            CSS_BORDER_TOP_COLOR,CSS_BORDER_RIGHT_COLOR,CSS_BORDER_BOTTOM_COLOR,CSS_BORDER_LEFT_COLOR,CSS_BACKGROUND_COLOR
        };
        for(unsigned ci=0;ci<5;++ci){
            CssProperty p=cc_props[ci];
            if(values[p].kind==CSS_COMPUTED_CURRENT_COLOR){
                int slot=css_motion_slot(p);if(slot>=0)s->animation_currentcolor|=(CssMotionMask)(1u<<slot);values[p]=*color;
            }
        }
        CssComputedValue *width=&values[CSS_OUTLINE_WIDTH];
        if(width->kind==CSS_COMPUTED_NUMBER && width->data.number>0)
            width->data.number=fmax(1,floor(width->data.number));
        for (unsigned side=0;side<4;++side) {
            if (values[CSS_BORDER_TOP_STYLE+side].keyword<=1) /* none=0, hidden=1 */
                values[CSS_BORDER_TOP_WIDTH+side]=(CssComputedValue){.kind=CSS_COMPUTED_NUMBER};
        }
        values[CSS_OVERSCROLL_BEHAVIOR_INLINE]=values[CSS_OVERSCROLL_BEHAVIOR_X];
        values[CSS_OVERSCROLL_BEHAVIOR_BLOCK]=values[CSS_OVERSCROLL_BEHAVIOR_Y];
        unsigned x=values[CSS_OVERFLOW_X].keyword,y=values[CSS_OVERFLOW_Y].keyword;
        if (x==5) x=values[CSS_OVERFLOW_X].keyword=4; /* legacy overlay -> auto */
        if (y==5) y=values[CSS_OVERFLOW_Y].keyword=4;
        if ((x!=0 && x!=2) || (y!=0 && y!=2)) {
            if (x==0) values[CSS_OVERFLOW_X].keyword=4;
            if (y==0) values[CSS_OVERFLOW_Y].keyword=4;
        }
        unsigned disp=values[CSS_DISPLAY].keyword;
        if(disp==9){ /* contents */
            if(!parent){values[CSS_DISPLAY].keyword=2;disp=2;}
            else if(dom_name_in(env->element,"br wbr meter progress canvas embed object audio iframe img video frame frameset input textarea select"))
                {values[CSS_DISPLAY].keyword=0;disp=0;}
        }
        /* display ordinals: 0=none 1=inline 2=block 3=inline-block 4=flex 5=inline-flex 6=flow-root 7=grid 8=inline-grid 9=contents */
        s->blockifies_children=(disp==4 || disp==5 || disp==7 || disp==8 || (parent && parent->blockifies_children && disp==9));
        s->inline_before_blockification=(disp==1 || disp==3 || disp==5 || disp==8 || disp==CSS_DISPLAY_INLINE_TABLE);
        unsigned pos=values[CSS_POSITION].keyword;
        bool absolute=(pos==2 || pos==3); /* absolute=2, fixed=3 */
        if (absolute) values[CSS_FLOAT].keyword=0;
        if (!parent || absolute || values[CSS_FLOAT].keyword ||
            (parent && parent->blockifies_children)) {
            if(disp==CSS_DISPLAY_INLINE_TABLE)values[CSS_DISPLAY].keyword=CSS_DISPLAY_TABLE; /* inline-table becomes table */
            else if(disp>=CSS_DISPLAY_TABLE_ROW_GROUP && disp<=CSS_DISPLAY_TABLE_COLUMN_GROUP)values[CSS_DISPLAY].keyword=2;
            else if(disp==8)values[CSS_DISPLAY].keyword=7;
            else if (disp==1 || disp==3 || disp==5) values[CSS_DISPLAY].keyword=disp==5 ? 4 : 2;
        }
    }
    s->animation_effective_currentcolor=s->animation_currentcolor;
    values[CSS_OPACITY].data.number=fmax(0,fmin(1,values[CSS_OPACITY].data.number));
    if(defaults){
        css_computed_finalize_groups(s);
    }else if(initial){
        if(!rare_spec)css_computed_seed_groups(s,initial,1u<<CSS_VAL_GROUP_RARE);
        if(parent && !inh_spec && !parent->animation_currentcolor &&
           css_computed_value_equal(&values[CSS_FONT_SIZE],&parent->values[CSS_FONT_SIZE]) &&
           css_computed_value_equal(&values[CSS_LINE_HEIGHT],&parent->values[CSS_LINE_HEIGHT]) &&
           css_computed_value_equal(&values[CSS_FONT_WEIGHT],&parent->values[CSS_FONT_WEIGHT]) &&
           css_computed_value_equal(&values[CSS_FONT_STYLE],&parent->values[CSS_FONT_STYLE]) &&
           css_computed_value_equal(&values[CSS_FONT_FAMILY],&parent->values[CSS_FONT_FAMILY]))
            css_computed_seed_groups(s,parent,1u<<CSS_VAL_GROUP_INHERITED);
    }
    if(s->variables && (!parent || s->variables!=parent->variables)){
        CssNumericContext hint_ctx=context;
        metric_context(&hint_ctx,&s->metrics,values[CSS_FONT_SIZE].data.number,s->used_line_height);
        parse_aster_hints(s->variables,&hint_ctx,&s->aster);
    }
    *out=s; return ASTER_OK;
}
void css_computed_destroy(CssComputed *s)
{
    if (!s) return;
    css_sparse_style_release(s->sparse);
    css_computed_values_release(s);
    if(s->motion){for(size_t i=0;i<CSS_MOTION_PROPERTY_COUNT;++i)css_motion_release(s->motion->values[i]);aster_free(s->owner,s->motion);}
#if SVG_ENABLE
    svg_style_release(s->svg);
#endif
    css_variables_release(s->variables); aster_free(s->owner,s);
}

static CssNumericContext keyframe_context(const CssComputed *base,const CssComputeEnvironment *env)
{
    double initial=env->initial_font_size>0?env->initial_font_size:16;
    CssNumericContext context={.root_font_size=env->root_font_size>0?env->root_font_size:initial,
        .root_line_height=env->root_line_height>0?env->root_line_height:initial*1.2,
        .viewport_width=env->width,.viewport_height=env->height,.percent_basis=1};
    metric_context(&context,&base->metrics,base->values[CSS_FONT_SIZE].data.number,base->used_line_height);return context;
}
AsterStatus css_computed_keyframe(const CssCascadeResult *result,CssProperty p,const CssComputed *base,
    const CssComputed *parent,const CssComputed *initial,const CssComputeEnvironment *env,CssComputedValue *out,bool *inherited)
{
    if(!result || !base || !initial || !env || !out || css_motion_slot(p)<0)return ASTER_INVALID;
    *out=(CssComputedValue){0};if(inherited)*inherited=false;const CssCascadedValue *v=&result->values[p];if(!v->syntax && !v->specified)return ASTER_NOT_FOUND;
    if(v->wide!=CSS_WIDE_NONE){
        if(inherited)*inherited=v->wide==CSS_INHERIT;
        *out=v->wide==CSS_INHERIT && parent?parent->values[p]:initial->values[p];css_value_retain(out);
    }else{
        CssSyntax parsed={0};const CssSyntax *source=v->syntax;CssRange range=v->assignment.value,second=v->assignment.second;
        AsterStatus status=ASTER_OK;if(v->assignment.literal){const char *text=v->assignment.literal;
            status=css_tokenize(base->owner,text,strlen(text),false,&parsed);source=&parsed;range=(CssRange){0,parsed.count?(uint32_t)parsed.count-1:0};second=(CssRange){0};}
        CssNumericContext context=keyframe_context(base,env);
        if(status==ASTER_OK)status=css_value_convert(base->owner,p,source,range,second,&context,env->element,out);
        css_syntax_destroy(&parsed);if(status!=ASTER_OK)return status;
    }
    if(p==CSS_OPACITY)out->data.number=fmax(0,fmin(1,out->data.number));
    if(p==CSS_COLOR && out->kind==CSS_COMPUTED_CURRENT_COLOR){
        if(inherited)*inherited=true;
        *out=parent?parent->values[CSS_COLOR]:(CssComputedValue){.kind=CSS_COMPUTED_COLOR,.data.color={0,0,0,1}};
    }
    return ASTER_OK;
}
AsterStatus css_computed_keyframe_easing(const CssCascadeResult *result,const CssComputed *base,
    const CssComputed *parent,const CssComputeEnvironment *env,CssEasing fallback,CssEasing *out)
{
    if(!result || !base || !env || !out)return ASTER_INVALID;
    const CssCascadedValue *v=&result->values[CSS_ANIMATION_TIMING_FUNCTION];*out=fallback;
    if(!v->syntax && !v->specified)return ASTER_OK;
    if(v->wide!=CSS_WIDE_NONE){
        const CssMotionList *list=v->wide==CSS_INHERIT && parent && parent->motion?
            parent->motion->values[CSS_ANIMATION_TIMING_FUNCTION-CSS_CORE_PROPERTY_COUNT]:NULL;
        *out=css_motion_easing(list,0);return ASTER_OK;
    }
    CssSyntax parsed={0};const CssSyntax *source=v->syntax;CssRange range=v->assignment.value;AsterStatus status=ASTER_OK;
    if(v->assignment.literal){const char *text=v->assignment.literal;
        status=css_tokenize(base->owner,text,strlen(text),false,&parsed);source=&parsed;range=(CssRange){0,parsed.count?(uint32_t)parsed.count-1:0};}
    CssNumericContext context=keyframe_context(base,env);CssMotionList *list=NULL;
    if(status==ASTER_OK)status=css_motion_compute(base->owner,CSS_ANIMATION_TIMING_FUNCTION,CSS_ANIMATION_TIMING_FUNCTION,source,range,&context,&list);
    if(status==ASTER_OK)*out=css_motion_easing(list,0);
    css_motion_release(list);css_syntax_destroy(&parsed);return status;
}
