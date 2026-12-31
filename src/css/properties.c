/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "grid_definition.h"
#include "aspect_ratio.h"
#include "properties.h"
#include "transform.h"
#include "motion.h"
#include "variables.h"
#include "content.h"
#include "shadow.h"
#include "filter.h"
#include "background.h"
#include "grid_tracks.h"
#include "grid_areas.h"
#include "clip_shape.h"
#if SVG_ENABLE
#include "../svg/style.h"
#endif
#include <math.h>
enum { PERCENT=1,NONNEG=2,INHERITED=4 };
static const CssPropertyInfo properties[]={
#define P(id,name,initial,grammar,flags,keywords) {name,initial,keywords,CSS_GRAMMAR_##grammar,flags},
#include "properties.def"
#undef P
};
const CssPropertyInfo *css_property_info(CssProperty p) { return p<CSS_LONGHAND_COUNT ? &properties[p] : NULL; }
static const char *const shorthands[]={
#define S(id,name) name,
#include "shorthands.def"
#undef S
};
/* Groups in the registry run block-start, block-end, inline-start, inline-end.
 * Horizontal-tb layout has one physical computed value for each mapped side. */
_Static_assert(CSS_LOGICAL_SIDE_COUNT==30 && CSS_BORDER_INLINE_COLOR-CSS_MARGIN_BLOCK==11,
    "keep flow-relative property families aligned with their axis shorthands");
enum {
#define P(id,name,initial,grammar,flags,keywords) CSS_KW_BYTES_##id = sizeof(keywords),
#include "properties.def"
#undef P
};
_Static_assert(
    CSS_KW_BYTES_DISPLAY==sizeof("none inline block inline-block flex inline-flex flow-root grid inline-grid contents table inline-table table-row-group table-header-group table-footer-group table-row table-cell table-caption table-column table-column-group list-item") &&
    CSS_KW_BYTES_POSITION==sizeof("static relative absolute fixed sticky") &&
    CSS_KW_BYTES_BOX_SIZING==sizeof("content-box border-box") &&
    CSS_KW_BYTES_WIDTH==sizeof("auto min-content max-content fit-content") &&
    CSS_KW_BYTES_HEIGHT==sizeof("auto min-content max-content fit-content") &&
    CSS_KW_BYTES_MIN_WIDTH==sizeof("auto min-content max-content fit-content") &&
    CSS_KW_BYTES_MIN_HEIGHT==sizeof("auto min-content max-content fit-content") &&
    CSS_KW_BYTES_MAX_WIDTH==sizeof("none min-content max-content fit-content") &&
    CSS_KW_BYTES_MAX_HEIGHT==sizeof("none min-content max-content fit-content") &&
    CSS_KW_BYTES_OVERFLOW_X==sizeof("visible hidden clip scroll auto overlay") &&
    CSS_KW_BYTES_OVERFLOW_Y==sizeof("visible hidden clip scroll auto overlay") &&
    CSS_KW_BYTES_FLEX_BASIS==sizeof("auto content min-content max-content fit-content") &&
    CSS_KW_BYTES_FLEX_DIRECTION==sizeof("row row-reverse column column-reverse") &&
    CSS_KW_BYTES_FLEX_WRAP==sizeof("nowrap wrap wrap-reverse") &&
    CSS_KW_BYTES_JUSTIFY_CONTENT==sizeof("normal start end flex-start flex-end center left right space-between space-around space-evenly stretch") &&
    CSS_KW_BYTES_ALIGN_ITEMS==sizeof("normal stretch start end center flex-start flex-end self-start self-end baseline") &&
    CSS_KW_BYTES_ALIGN_SELF==sizeof("auto normal stretch start end center flex-start flex-end self-start self-end baseline") &&
    CSS_KW_BYTES_ALIGN_CONTENT==sizeof("normal start end flex-start flex-end center space-between space-around space-evenly stretch baseline") &&
    CSS_KW_BYTES_TEXT_ALIGN==sizeof("start end left right center justify match-parent") &&
    CSS_KW_BYTES_TEXT_OVERFLOW==sizeof("clip ellipsis") &&
    CSS_KW_BYTES_TEXT_TRANSFORM==sizeof("none capitalize uppercase lowercase") &&
    CSS_KW_BYTES_WHITE_SPACE==sizeof("normal pre nowrap pre-wrap pre-line break-spaces") &&
    CSS_KW_BYTES_DIRECTION==sizeof("ltr rtl") &&
    CSS_KW_BYTES_VERTICAL_ALIGN==sizeof("baseline sub super top text-top middle bottom text-bottom") &&
    CSS_KW_BYTES_Z_INDEX==sizeof("auto") &&
    CSS_KW_BYTES_LINE_HEIGHT==sizeof("normal"),
    "hot layout keyword ordinals in computed.h / src/view must stay aligned with properties.def");
CssProperty css_box_physical(CssProperty p,bool rtl)
{
    if(!css_logical_side(p))return css_overscroll_physical(p);
    if(p>=CSS_INLINE_SIZE && p<=CSS_MAX_BLOCK_SIZE)
        return (CssProperty)(CSS_WIDTH+(p-CSS_INLINE_SIZE));
    static const CssProperty first[]={CSS_MARGIN_TOP,CSS_PADDING_TOP,CSS_TOP,
        CSS_BORDER_TOP_WIDTH,CSS_BORDER_TOP_STYLE,CSS_BORDER_TOP_COLOR};
    static const unsigned sides[][4]={{0,2,3,1},{0,2,1,3}};
    unsigned i=p-CSS_PHYSICAL_COUNT;
    return (CssProperty)(first[i/4]+sides[rtl][i%4]);
}
bool css_mapping_conflict(CssProperty a,CssProperty b)
{
    if(css_logical_side(a)!=css_logical_side(b)){
        CssProperty logical=css_logical_side(a)?a:b, physical=css_logical_side(a)?b:a;
        if(logical>=CSS_INLINE_SIZE && logical<=CSS_MAX_BLOCK_SIZE)
            return physical==css_box_physical(logical,false);
        CssProperty top=css_box_physical((CssProperty)(logical-(logical-CSS_PHYSICAL_COUNT)%4),false);
        return physical>=top && physical<top+4;
    }
    return a!=b && css_overscroll_physical(a)==css_overscroll_physical(b);
}
static bool equal(AsterStringView view,const char *name)
{
    size_t i=0; for (;i<view.length && name[i];++i) { unsigned char c=(unsigned char)view.data[i]; if (c>='A' && c<='Z') c+=32; if (c!=(unsigned char)name[i]) return false; }
    return i==view.length && !name[i];
}
const CssPropertyAlias css_property_aliases[]={
    {CSS_APPEARANCE,"-webkit-appearance","webkitAppearance"},
    {CSS_USER_SELECT,"-webkit-user-select","webkitUserSelect"},
    {CSS_MASK,"-webkit-mask","webkitMask"},
    {CSS_MASK_IMAGE,"-webkit-mask-image","webkitMaskImage"},
    {CSS_MASK_POSITION,"-webkit-mask-position","webkitMaskPosition"},
    {CSS_MASK_SIZE,"-webkit-mask-size","webkitMaskSize"},
    {CSS_MASK_REPEAT,"-webkit-mask-repeat","webkitMaskRepeat"},
    {CSS_MASK_ORIGIN,"-webkit-mask-origin","webkitMaskOrigin"},
    {CSS_MASK_CLIP,"-webkit-mask-clip","webkitMaskClip"},
    {CSS_GAP,"grid-gap","gridGap"},
    {CSS_ROW_GAP,"grid-row-gap","gridRowGap"},
    {CSS_COLUMN_GAP,"grid-column-gap","gridColumnGap"},
    {CSS_UNKNOWN_PROPERTY,NULL,NULL}
};
static uint32_t prop_hash_view(AsterStringView s)
{
    uint32_t h=2166136261u;
    for(size_t i=0;i<s.length;++i){
        unsigned char c=(unsigned char)s.data[i];
        if(c>='A' && c<='Z')c+=32;
        h=(h^c)*16777619u;
    }
    return h;
}
static uint32_t prop_hash_cstr(const char *s)
{
    uint32_t h=2166136261u;
    for(;*s;++s){
        unsigned char c=(unsigned char)*s;
        if(c>='A' && c<='Z')c+=32;
        h=(h^c)*16777619u;
    }
    return h;
}
enum { PROP_HASH_SIZE = 512, PROP_HASH_MASK = PROP_HASH_SIZE - 1 };
typedef struct { const char *name; uint16_t prop; uint16_t len; } PropHashSlot;
static PropHashSlot prop_hash_table[PROP_HASH_SIZE];
static bool prop_hash_ready;
static void prop_hash_insert(const char *name,CssProperty prop)
{
    uint32_t slot=prop_hash_cstr(name)&PROP_HASH_MASK;
    while(prop_hash_table[slot].name)slot=(slot+1)&PROP_HASH_MASK;
    prop_hash_table[slot]=(PropHashSlot){name,(uint16_t)prop,(uint16_t)strlen(name)};
}
static void prop_hash_init(void)
{
    for(unsigned i=0;i<CSS_LONGHAND_COUNT;++i)prop_hash_insert(properties[i].name,(CssProperty)i);
    for(unsigned i=0;i<CSS_PROPERTY_COUNT-CSS_LONGHAND_COUNT;++i)prop_hash_insert(shorthands[i],(CssProperty)(CSS_LONGHAND_COUNT+i));
    for(const CssPropertyAlias *a=css_property_aliases;a->css_name;++a)prop_hash_insert(a->css_name,a->property);
    prop_hash_ready=true;
}
CssProperty css_property_find(AsterStringView name)
{
    if (name.length>2 && name.data[0]=='-' && name.data[1]=='-') return CSS_CUSTOM_PROPERTY;
    if (!name.length) return CSS_UNKNOWN_PROPERTY;
    if (!prop_hash_ready) prop_hash_init();
    uint32_t slot=prop_hash_view(name)&PROP_HASH_MASK;
    for(;;){
        const PropHashSlot *e=&prop_hash_table[slot];
        if(!e->name)return CSS_UNKNOWN_PROPERTY;
        if(e->len==name.length && equal(name,e->name))return (CssProperty)e->prop;
        slot=(slot+1)&PROP_HASH_MASK;
    }
}
const char *css_property_name(CssProperty p)
{ return p<CSS_LONGHAND_COUNT ? properties[p].name : p<CSS_PROPERTY_COUNT ? shorthands[p-CSS_LONGHAND_COUNT] : ""; }
const char *css_property_initial(CssProperty p) { return p<CSS_LONGHAND_COUNT ? properties[p].initial : ""; }
bool css_property_inherited(CssProperty p) { return p<CSS_LONGHAND_COUNT && (properties[p].flags&INHERITED); }
static CssRange trim(const CssSyntax *s,CssRange r)
{ r.begin=css_space(s,r.begin,r.end); while (r.end>r.begin && s->tokens[r.end-1].kind==CSS_SPACE) --r.end; return r; }
static bool ident(const CssSyntax *s,CssRange r,const char *text)
{ return r.end==r.begin+1 && s->tokens[r.begin].kind==CSS_IDENT && css_equal(s,s->tokens[r.begin].text,text,true); }
CssWide css_wide(const CssSyntax *s,CssRange r)
{
    static const char *const names[]={"initial","inherit","unset","revert","revert-layer"}; r=trim(s,r);
    for (unsigned i=0;i<5;++i) if (ident(s,r,names[i])) return (CssWide)(i+1);
    return CSS_WIDE_NONE;
}
static bool keyword(const CssSyntax *s,CssRange r,const char *list)
{
    if (r.end!=r.begin+1 || s->tokens[r.begin].kind!=CSS_IDENT) return false;
    AsterStringView name=css_text(s,s->tokens[r.begin].text);
    for (const char *at=list;*at;) {
        const char *end=strchr(at,' '); size_t n=end ? (size_t)(end-at) : strlen(at);
        if (name.length==n) {
            size_t i=0; for (;i<n;++i) { unsigned char c=(unsigned char)name.data[i]; if (c>='A' && c<='Z') c+=32; if (c!=(unsigned char)at[i]) break; }
            if (i==n) return true;
        }
        at+=n; if (*at) ++at;
    }
    return false;
}
static size_t components(const CssSyntax *s,CssRange r,CssRange *out,size_t capacity)
{
    size_t count=0; uint32_t at=css_space(s,r.begin,r.end);
    while (at<r.end) {
        if (count==capacity) return capacity+1;
        uint32_t end=css_skip(s,at); if (end>r.end) end=r.end;
        out[count++]=(CssRange){at,end}; at=css_space(s,end,r.end);
    }
    return count;
}
static const CssNumericContext validation_context={.font_size=16,.root_font_size=16,.ex=8,.ch=8,.cap=12,.ic=16,
        .line_height=19.2,.root_line_height=19.2,.viewport_width=800,.viewport_height=480,.percent_basis=100};
static bool numeric(const CssSyntax *s,CssRange r,CssNumericType type,unsigned flags,CssNumeric *out)
{
    if (!css_numeric(s,r,type,(flags&PERCENT)!=0,&validation_context,out)) return false;
    /* Out-of-range math is clamped at computed/used-value time, not discarded. */
    return !(flags&NONNEG) || out->math || out->value>=0;
}
static bool family(const CssSyntax *s,CssRange r)
{
    uint32_t at=r.begin;
    while (at<r.end) {
        unsigned count=0; bool quoted=false; CssRange first={0};
        while (at<r.end && s->tokens[at].kind!=CSS_COMMA) {
            CssTokenKind k=s->tokens[at].kind;
            if (k==CSS_SPACE) { ++at; continue; }
            if (k!=CSS_IDENT && k!=CSS_STRING) return false;
            if (!count) first=(CssRange){at,at+1};
            if ((count && k==CSS_STRING) || quoted) return false;
            quoted=k==CSS_STRING; ++count; ++at;
        }
        if (!count || (!quoted && count==1 && (css_wide(s,first) || keyword(s,first,"default")))) return false;
        if (count>1 && keyword(s,first,"serif sans-serif monospace cursive fantasy system-ui ui-serif ui-sans-serif ui-monospace ui-rounded emoji math fangsong")) return false;
        if (at<r.end && css_space(s,++at,r.end)==r.end) return false;
    }
    return true;
}
static unsigned decoration_line_bit(const CssSyntax *s,CssRange r)
{
    if(ident(s,r,"underline"))return 1;
    if(ident(s,r,"overline"))return 2;
    if(ident(s,r,"line-through"))return 4;
    return 0;
}
static bool decoration_line_valid(const CssSyntax *s,CssRange r)
{
    CssRange parts[3]; size_t count=components(s,r,parts,3);
    if(!count || count>3)return false;
    unsigned mask=0;
    for(size_t i=0;i<count;++i){
        unsigned bit=decoration_line_bit(s,parts[i]);
        if(!bit || (mask&bit))return false;
        mask|=bit;
    }
    return mask!=0;
}
static bool contain_valid(const CssSyntax *s,CssRange r)
{
    CssRange parts[5]; size_t count=components(s,r,parts,5);
    if(!count || count>4)return false;
    unsigned mask=0;
    for(size_t i=0;i<count;++i){
        unsigned bit=ident(s,parts[i],"size")?1:ident(s,parts[i],"inline-size")?2:
            ident(s,parts[i],"layout")?4:ident(s,parts[i],"style")?8:ident(s,parts[i],"paint")?16:0;
        if(!bit || (mask&bit))return false;
        mask|=bit;
    }
    return mask && !((mask&1) && (mask&2));
}
static bool color_scheme_valid(const CssSyntax *s,CssRange r)
{
    CssRange parts[4]; size_t count=components(s,r,parts,4);
    if(!count || count>3)return false;
    bool has_light=false,has_dark=false,has_only=false;
    for(size_t i=0;i<count;++i){
        if(ident(s,parts[i],"light")){ if(has_light)return false; has_light=true; }
        else if(ident(s,parts[i],"dark")){ if(has_dark)return false; has_dark=true; }
        else if(ident(s,parts[i],"only")){ if(has_only || (i>0 && i+1<count))return false; has_only=true; }
        else return false;
    }
    return has_light || has_dark;
}
static bool container_name_valid(const CssSyntax *s,CssRange r)
{
    uint32_t at=css_space(s,r.begin,r.end); size_t count=0;
    while(at<r.end){
        const CssToken *t=&s->tokens[at];
        if(t->kind!=CSS_IDENT)return false;
        CssRange one={at,at+1};
        if(css_wide(s,one) || keyword(s,one,"none and not or"))return false;
        ++count; at=css_space(s,at+1,r.end);
    }
    return count>0;
}
static bool scroll_snap_type_valid(const CssSyntax *s,CssRange r)
{
    CssRange parts[3]; size_t count=components(s,r,parts,3);
    if(!count || count>2)return false;
    if(!keyword(s,parts[0],"x y block inline both"))return false;
    return count==1 || keyword(s,parts[1],"mandatory proximity");
}
static bool scroll_snap_align_valid(const CssSyntax *s,CssRange r)
{
    CssRange parts[3]; size_t count=components(s,r,parts,3);
    if(!count || count>2)return false;
    for(size_t i=0;i<count;++i)if(!keyword(s,parts[i],"none start end center"))return false;
    return true;
}
static bool valid(CssProperty id,const CssSyntax *s,CssRange r)
{
    const CssPropertyInfo *p=&properties[id]; r=trim(s,r);
    if (r.begin==r.end) return false;
    if (keyword(s,r,p->keywords)) return true;
    CssNumeric n; CssRange parts[3]; size_t count;
    switch (p->grammar) {
    case CSS_GRAMMAR_ASPECT_RATIO:return css_aspect_ratio(s,r,&validation_context,NULL);
    case CSS_GRAMMAR_TEXT_DECORATION_LINE:return decoration_line_valid(s,r);
    case CSS_GRAMMAR_CONTAIN:return contain_valid(s,r);
    case CSS_GRAMMAR_COLOR_SCHEME:return color_scheme_valid(s,r);
    case CSS_GRAMMAR_CONTAINER_NAME:return container_name_valid(s,r);
    case CSS_GRAMMAR_SCROLL_SNAP_TYPE:return scroll_snap_type_valid(s,r);
    case CSS_GRAMMAR_SCROLL_SNAP_ALIGN:return scroll_snap_align_valid(s,r);
    case CSS_GRAMMAR_CLIP_PATH:return css_clip_path_valid(s,r);
    case CSS_GRAMMAR_CLIP:return css_clip_rect_valid(s,r);
    case CSS_GRAMMAR_SCROLLBAR_GUTTER:
        count=components(s,r,parts,2);
        return count==2 && ((ident(s,parts[0],"stable") && ident(s,parts[1],"both-edges")) ||
                            (ident(s,parts[0],"both-edges") && ident(s,parts[1],"stable")));
    case CSS_GRAMMAR_GRID_AREAS:return css_grid_areas_valid(s,r);
    case CSS_GRAMMAR_GRID_TRACKS:
        if(id==CSS_GRID_AUTO_COLUMNS || id==CSS_GRID_AUTO_ROWS)
            for(uint32_t at=r.begin;at<r.end;at=css_skip(s,at))
                if(s->tokens[at].kind==CSS_OPEN_SQUARE || (s->tokens[at].kind==CSS_FUNCTION && css_equal(s,s->tokens[at].text,"repeat",true)))return false;
        return css_grid_tracks_valid(s,r);
    case CSS_GRAMMAR_GRID_LINE:{CssGridLine line;return css_grid_line(s,r,NULL,&line);}
    case CSS_GRAMMAR_GRID_FLOW:
        count=components(s,r,parts,2);
        return count==2 && ((keyword(s,parts[0],"row column") && ident(s,parts[1],"dense")) ||
            (ident(s,parts[0],"dense") && keyword(s,parts[1],"row column")));
    case CSS_GRAMMAR_POSITION:return (id==CSS_OBJECT_POSITION?css_object_position_parse:css_position_parse)(NULL,s,r,&validation_context,NULL)==ASTER_OK;
    case CSS_GRAMMAR_OBJECT_FIT:return css_object_fit_pair(s,r,NULL);
    case CSS_GRAMMAR_BACKGROUND:return css_background_valid(id,s,r);
    case CSS_GRAMMAR_FILTER:return css_filter_valid(s,r);
    case CSS_GRAMMAR_SHADOW:return css_shadow_valid(s,r);
    case CSS_GRAMMAR_TEXT_SHADOW:return css_text_shadow_valid(s,r);
#if SVG_ENABLE
    case CSS_GRAMMAR_SVG_PAINT:case CSS_GRAMMAR_SVG_REFERENCE:return svg_paint_valid(s,r,p->grammar==CSS_GRAMMAR_SVG_REFERENCE);
    case CSS_GRAMMAR_SVG_LENGTH:return numeric(s,r,CSS_LENGTH_VALUE,p->flags,&n) || numeric(s,r,CSS_NUMBER_VALUE,p->flags&~PERCENT,&n);
#endif
    case CSS_GRAMMAR_CONTENT:return css_content_valid(s,r);
    case CSS_GRAMMAR_MOTION: return css_motion_valid(id,s,r);
    case CSS_GRAMMAR_TRANSLATE:return css_translate_valid(s,r);
    case CSS_GRAMMAR_ROTATE:return css_rotate_valid(s,r);
    case CSS_GRAMMAR_SCALE:return css_scale_valid(s,r);
    case CSS_GRAMMAR_TRANSFORM: case CSS_GRAMMAR_ORIGIN:return css_transform_valid(s,r,p->grammar==CSS_GRAMMAR_ORIGIN);
    case CSS_GRAMMAR_KEYWORD: return false;
    case CSS_GRAMMAR_COLOR: { CssColor c; return css_color(s,r,&c); }
    case CSS_GRAMMAR_LENGTH: return numeric(s,r,CSS_LENGTH_VALUE,p->flags,&n);
    case CSS_GRAMMAR_NUMBER:
        /* <number> | <percentage> has no percentage hint. In particular,
         * opacity accepts each type, but calc(50% + .1) is invalid. */
        return numeric(s,r,(p->flags&PERCENT)?CSS_NUMBER_OR_PERCENTAGE_VALUE:CSS_NUMBER_VALUE,p->flags,&n);
    case CSS_GRAMMAR_INTEGER:
        if (!numeric(s,r,CSS_NUMBER_VALUE,p->flags,&n)) return false;
        return n.math || (s->tokens[r.begin].flags&CSS_INTEGER)!=0;
    case CSS_GRAMMAR_RADIUS:
        count=components(s,r,parts,2);
        if (!count || count>2) return false;
        for (size_t i=0;i<count;++i) if (!numeric(s,parts[i],CSS_LENGTH_VALUE,p->flags,&n)) return false;
        return true;
    case CSS_GRAMMAR_ALIGN:
        count=components(s,r,parts,2); if (count!=2) return false;
        if (keyword(s,parts[0],"safe unsafe")) return keyword(s,parts[1],"start end center flex-start flex-end self-start self-end left right") && keyword(s,parts[1],p->keywords);
        return id!=CSS_JUSTIFY_CONTENT && keyword(s,parts[0],"first last") && ident(s,parts[1],"baseline");
    case CSS_GRAMMAR_FONT_FAMILY: return family(s,r);
    case CSS_GRAMMAR_FONT_WEIGHT:
        return numeric(s,r,CSS_NUMBER_VALUE,NONNEG,&n) && (n.math || (n.value>=1 && n.value<=1000));
    case CSS_GRAMMAR_FONT_STYLE:
        count=components(s,r,parts,2);
        return count==2 && ident(s,parts[0],"oblique") && numeric(s,parts[1],CSS_ANGLE_VALUE,0,&n) && (n.math || (n.value>=-90 && n.value<=90));
    case CSS_GRAMMAR_LINE_HEIGHT: return numeric(s,r,CSS_NUMBER_VALUE,NONNEG,&n) || numeric(s,r,CSS_LENGTH_VALUE,PERCENT|NONNEG,&n);
    }
    return false;
}
static void add(CssExpansion *out,CssProperty property,CssProperty source,CssRange r,const char *literal)
{ out->entries[out->count++]=(CssAssignment){.property=property,.source=source,.value=r,.literal=literal}; }
static void reset(CssExpansion *out,CssProperty property,CssProperty source)
{ add(out,property,source,(CssRange){0},properties[property].initial); }
static bool font_word(const CssSyntax *s,CssRange r,const char *value)
{return r.end==r.begin+1 && s->tokens[r.begin].kind==CSS_IDENT && css_equal(s,s->tokens[r.begin].text,value,true);}
bool css_font_expansion(const CssSyntax *s,CssRange all,CssAssignment out[5])
{
    const CssProperty properties[]={CSS_FONT_STYLE,CSS_FONT_WEIGHT,CSS_FONT_SIZE,CSS_LINE_HEIGHT,CSS_FONT_FAMILY};
    for(unsigned i=0;i<5;++i)out[i]=(CssAssignment){.property=properties[i],.source=CSS_FONT,.literal=css_property_initial(properties[i])};
    uint32_t at=css_space(s,all.begin,all.end);bool style=false,weight=false;unsigned normal=0;
    while(at<all.end){uint32_t end=css_skip(s,at);if(end>all.end)return false;CssRange r={at,end};
        if(css_property_value_valid(CSS_FONT_SIZE,s,r)){
            out[2].value=r;out[2].literal=NULL;at=css_space(s,end,all.end);break;
        }
        if(font_word(s,r,"normal")){if(++normal+(unsigned)style+(unsigned)weight>4)return false;}
        else if(!style && css_property_value_valid(CSS_FONT_STYLE,s,r)){
            if(font_word(s,r,"oblique")){uint32_t next=css_space(s,end,all.end);
                if(next<all.end){uint32_t stop=css_skip(s,next);CssRange extended={at,stop};
                    if(stop<=all.end && css_property_value_valid(CSS_FONT_STYLE,s,extended)){r=extended;end=stop;}}
            }
            out[0].value=r;out[0].literal=NULL;style=true;
        }else if(!weight && css_property_value_valid(CSS_FONT_WEIGHT,s,r)){out[1].value=r;out[1].literal=NULL;weight=true;}
        else return false;
        if(normal+(unsigned)style+(unsigned)weight>4)return false;at=css_space(s,end,all.end);
    }
    if(out[2].literal || at>=all.end)return false;
    if(s->tokens[at].kind==CSS_DELIM && css_equal(s,s->tokens[at].text,"/",false)){
        at=css_space(s,at+1,all.end);if(at>=all.end)return false;uint32_t end=css_skip(s,at);
        if(end>all.end || !css_property_value_valid(CSS_LINE_HEIGHT,s,(CssRange){at,end}))return false;
        out[3].value=(CssRange){at,end};out[3].literal=NULL;at=css_space(s,end,all.end);
    }
    if(at>=all.end || !css_property_value_valid(CSS_FONT_FAMILY,s,(CssRange){at,all.end}))return false;
    out[4].value=(CssRange){at,all.end};out[4].literal=NULL;return true;
}
static void targets(CssProperty p,CssExpansion *out)
{
    if (p<CSS_LONGHAND_COUNT) { reset(out,p,p); return; }
    if (p==CSS_ALL) {
        for (CssProperty i=0;i<CSS_LONGHAND_COUNT;++i) if (i!=CSS_DIRECTION && i!=CSS_UNICODE_BIDI) reset(out,i,p);
    } else if(p>=CSS_MARGIN_BLOCK && p<=CSS_BORDER_INLINE_COLOR){
        CssProperty start=(CssProperty)(CSS_PHYSICAL_COUNT+2*(p-CSS_MARGIN_BLOCK));
        reset(out,start,p);reset(out,(CssProperty)(start+1),p);
    } else if(p>=CSS_BORDER_BLOCK_START && p<=CSS_BORDER_INLINE){
        unsigned side=p<=CSS_BORDER_INLINE_END?(unsigned)(p-CSS_BORDER_BLOCK_START):2u*(p-CSS_BORDER_BLOCK);
        unsigned count=p<=CSS_BORDER_INLINE_END?1u:2u;
        for(unsigned i=0;i<3;++i)for(unsigned j=0;j<count;++j)
            reset(out,(CssProperty)(CSS_BORDER_BLOCK_START_WIDTH+i*4+side+j),p);
    } else if (p==CSS_BORDER) {
        for (CssProperty i=CSS_BORDER_TOP_WIDTH;i<=CSS_BORDER_LEFT_COLOR;++i) reset(out,i,p);
    } else if (p>=CSS_BORDER_TOP && p<=CSS_BORDER_LEFT) {
        unsigned side=(unsigned)(p-CSS_BORDER_TOP);
        reset(out,(CssProperty)(CSS_BORDER_TOP_WIDTH+side),p); reset(out,(CssProperty)(CSS_BORDER_TOP_STYLE+side),p); reset(out,(CssProperty)(CSS_BORDER_TOP_COLOR+side),p);
    } else if (p==CSS_OUTLINE) {
        reset(out,CSS_OUTLINE_WIDTH,p);
        reset(out,CSS_OUTLINE_STYLE,p);
        reset(out,CSS_OUTLINE_COLOR,p);
    } else if (p==CSS_TEXT_DECORATION) {
        reset(out,CSS_TEXT_DECORATION_LINE,p);
        reset(out,CSS_TEXT_DECORATION_STYLE,p);
        reset(out,CSS_TEXT_DECORATION_COLOR,p);
        reset(out,CSS_TEXT_DECORATION_THICKNESS,p);
    } else if (p==CSS_FONT) {
        const CssProperty parts[]={CSS_FONT_STYLE,CSS_FONT_WEIGHT,CSS_FONT_SIZE,CSS_LINE_HEIGHT,CSS_FONT_FAMILY};
        for (size_t i=0;i<5;++i) reset(out,parts[i],p);
    } else if (p==CSS_FLEX) {
        reset(out,CSS_FLEX_GROW,p); reset(out,CSS_FLEX_SHRINK,p); reset(out,CSS_FLEX_BASIS,p);
    } else if (p==CSS_FLEX_FLOW) { reset(out,CSS_FLEX_DIRECTION,p); reset(out,CSS_FLEX_WRAP,p); }
    else if (p==CSS_PLACE_CONTENT) { reset(out,CSS_ALIGN_CONTENT,p); reset(out,CSS_JUSTIFY_CONTENT,p); }
    else if (p==CSS_PLACE_ITEMS) { reset(out,CSS_ALIGN_ITEMS,p); reset(out,CSS_JUSTIFY_ITEMS,p); }
    else if (p==CSS_PLACE_SELF) { reset(out,CSS_ALIGN_SELF,p); reset(out,CSS_JUSTIFY_SELF,p); }
    else if (p==CSS_CONTAINER) { reset(out,CSS_CONTAINER_NAME,p); reset(out,CSS_CONTAINER_TYPE,p); }
    else if(p==CSS_GRID || p==CSS_GRID_TEMPLATE){
        reset(out,CSS_GRID_TEMPLATE_ROWS,p);reset(out,CSS_GRID_TEMPLATE_COLUMNS,p);reset(out,CSS_GRID_TEMPLATE_AREAS,p);
        if(p==CSS_GRID){reset(out,CSS_GRID_AUTO_FLOW,p);reset(out,CSS_GRID_AUTO_ROWS,p);reset(out,CSS_GRID_AUTO_COLUMNS,p);}
    }
    else if(p==CSS_GRID_AREA){
        reset(out,CSS_GRID_ROW_START,p);reset(out,CSS_GRID_COLUMN_START,p);reset(out,CSS_GRID_ROW_END,p);reset(out,CSS_GRID_COLUMN_END,p);
    }
    else if(p==CSS_GRID_ROW || p==CSS_GRID_COLUMN){
        CssProperty start=p==CSS_GRID_ROW?CSS_GRID_ROW_START:CSS_GRID_COLUMN_START;
        reset(out,start,p);reset(out,(CssProperty)(start+1),p);
    }
    else if (p==CSS_GAP) { reset(out,CSS_ROW_GAP,p); reset(out,CSS_COLUMN_GAP,p); }
    else if (p==CSS_OVERSCROLL_BEHAVIOR) { reset(out,CSS_OVERSCROLL_BEHAVIOR_X,p); reset(out,CSS_OVERSCROLL_BEHAVIOR_Y,p); }
    else if (p==CSS_OVERFLOW) { reset(out,CSS_OVERFLOW_X,p); reset(out,CSS_OVERFLOW_Y,p); }
    else if (p==CSS_BACKGROUND) {
        for(CssProperty i=CSS_BACKGROUND_IMAGE;i<=CSS_BACKGROUND_CLIP;++i)reset(out,i,p);
        reset(out,CSS_BACKGROUND_COLOR,p);
    }
    else if (p==CSS_MASK) {
        for(CssProperty i=CSS_MASK_IMAGE;i<=CSS_MASK_CLIP;++i)reset(out,i,p);
    }
    else if (p==CSS_TRANSITION || p==CSS_ANIMATION) {
        CssProperty first=p==CSS_TRANSITION?CSS_TRANSITION_PROPERTY:CSS_ANIMATION_NAME;
        CssProperty end=p==CSS_TRANSITION?CSS_ANIMATION_NAME:CSS_MOTION_PROPERTY_END;
        for (CssProperty i=first;i<end;++i) reset(out,i,p);
    }
    else {
        CssProperty first=p==CSS_SCROLL_MARGIN ? CSS_SCROLL_MARGIN_TOP : p==CSS_SCROLL_PADDING ? CSS_SCROLL_PADDING_TOP :
            p==CSS_MARGIN ? CSS_MARGIN_TOP : p==CSS_PADDING ? CSS_PADDING_TOP : p==CSS_INSET ? CSS_TOP :
            p==CSS_BORDER_WIDTH ? CSS_BORDER_TOP_WIDTH : p==CSS_BORDER_STYLE ? CSS_BORDER_TOP_STYLE :
            p==CSS_BORDER_COLOR ? CSS_BORDER_TOP_COLOR : CSS_BORDER_TOP_LEFT_RADIUS;
        for (unsigned i=0;i<4;++i) reset(out,(CssProperty)(first+i),p);
    }
}
bool css_property_value_valid(CssProperty p,const CssSyntax *s,CssRange r)
{return p<CSS_LONGHAND_COUNT && valid(p,s,trim(s,r));}
static void assign(CssExpansion *out,size_t index,CssRange r)
{ out->entries[index].value=r; out->entries[index].literal=NULL; }
size_t css_property_longhands(CssProperty p,CssProperty out[CSS_LONGHAND_COUNT])
{
    if (p>=CSS_PROPERTY_COUNT) return 0;
    if (p<CSS_LONGHAND_COUNT) { out[0]=p; return 1; }
    CssExpansion expanded={0}; targets(p,&expanded);
    for (size_t i=0;i<expanded.count;++i) out[i]=expanded.entries[i].property;
    return expanded.count;
}
static bool sides(CssProperty p,const CssSyntax *s,CssRange r,CssExpansion *out)
{
    CssRange parts[4]; size_t count=components(s,r,parts,4); if (!count || count>4) return false;
    for (size_t i=0;i<count;++i) if (!valid(out->entries[0].property,s,parts[i])) return false;
    (void)p;
    for (size_t i=0;i<out->count;++i) assign(out,i,parts[i<count ? i : i==3 && count>1 ? 1 : 0]);
    return true;
}
bool css_expand(CssProperty p,const CssSyntax *s,CssRange r,CssExpansion *out)
{
    *out=(CssExpansion){0}; if (p>=CSS_PROPERTY_COUNT) return false;
    r=trim(s,r); if (r.begin==r.end) return false;
    bool vars=false; if (!css_variable_value(s,r,&vars)) return false;
    targets(p,out);
    if (css_wide(s,r) || vars) {
        for (size_t i=0;i<out->count;++i) { assign(out,i,r); out->entries[i].pending=vars; }
        return true;
    }
    if (p<CSS_LONGHAND_COUNT) { assign(out,0,r); return valid(p,s,r); }
    if (p==CSS_ALL) return false;
    if(p==CSS_GRID || p==CSS_GRID_TEMPLATE)return css_grid_definition_expand(p,s,r,out);
    if(p==CSS_GRID_ROW || p==CSS_GRID_COLUMN || p==CSS_GRID_AREA){
        size_t used=0;
        for(uint32_t at=r.begin;;){
            if(used==out->count)return false;
            uint32_t end=at;
            while(end<r.end && !(s->tokens[end].kind==CSS_DELIM && css_equal(s,s->tokens[end].text,"/",false)))end=css_skip(s,end);
            CssRange component=trim(s,(CssRange){at,end});
            if(!valid(out->entries[used].property,s,component))return false;
            assign(out,used++,component);
            if(end==r.end)break;
            at=end+1;
        }
        for(;used<out->count;++used){
            CssRange source=out->entries[used==3?1:0].value;
            if(source.end==source.begin+1 && css_grid_ident(s,source.begin))assign(out,used,source);
        }
        return true;
    }
    if (p==CSS_FONT) return css_font_expansion(s,r,out->entries);
    if(p==CSS_BACKGROUND){CssRange color;if(!css_background_shorthand(s,r,&color))return false;
        for(size_t i=0;i<7;++i)assign(out,i,r);if(color.end>color.begin)assign(out,7,color);return true;}
    if(p==CSS_MASK){if(!css_mask_shorthand(s,r))return false;
        for(size_t i=0;i<6;++i)assign(out,i,r);return true;}
    if (p==CSS_TRANSITION || p==CSS_ANIMATION) {
        if (!css_motion_shorthand_valid(p,s,r)) return false;
        /* Every longhand projects from one shared comma-list token range. */
        for (size_t i=0;i<out->count;++i) assign(out,i,r);
        return true;
    }
    if (p>=CSS_MARGIN && p<=CSS_BORDER_COLOR) return sides(p,s,r,out);
    CssRange parts[8]; size_t count;
    if (p==CSS_BORDER_RADIUS) {
        uint32_t slash=r.end;
        for (uint32_t i=r.begin;i<r.end;i=css_skip(s,i)) if (s->tokens[i].kind==CSS_DELIM && css_equal(s,s->tokens[i].text,"/",false)) { slash=i; break; }
        if (!sides(p,s,(CssRange){r.begin,slash},out)) return false;
        if (slash==r.end) return true;
        CssExpansion second=*out;
        if (!sides(p,s,(CssRange){slash+1,r.end},&second)) return false;
        for (size_t i=0;i<4;++i) out->entries[i].second=second.entries[i].value;
        return true;
    }
    if ((p>=CSS_MARGIN_BLOCK && p<=CSS_BORDER_INLINE_COLOR) || p==CSS_GAP || p==CSS_OVERFLOW || p==CSS_OVERSCROLL_BEHAVIOR)
        return components(s,r,parts,2)<=2 && sides(p,s,r,out);
    count=components(s,r,parts,8); if (!count || count>8) return false;
    if (p==CSS_CONTAINER) {
        uint32_t slash=r.end;
        for (uint32_t i=r.begin;i<r.end;i=css_skip(s,i))
            if (s->tokens[i].kind==CSS_DELIM && css_equal(s,s->tokens[i].text,"/",false)) { slash=i; break; }
        CssRange name_r=trim(s,(CssRange){r.begin,slash});
        if (!valid(CSS_CONTAINER_NAME,s,name_r)) return false;
        assign(out,0,name_r);
        if (slash<r.end) {
            CssRange type_r=trim(s,(CssRange){slash+1,r.end});
            if (!valid(CSS_CONTAINER_TYPE,s,type_r)) return false;
            assign(out,1,type_r);
        }
        return true;
    }
    if (p==CSS_PLACE_CONTENT || p==CSS_PLACE_ITEMS || p==CSS_PLACE_SELF) {
        CssRange values[2]; size_t values_count=0;
        for (size_t i=0;i<count;) {
            if (values_count==2) return false;
            CssRange next=parts[i];
            if (i+1<count && keyword(s,parts[i],"safe unsafe first last")) {
                next=(CssRange){parts[i].begin,parts[i+1].end}; i+=2;
            } else ++i;
            values[values_count++]=next;
        }
        if (!values_count || !valid(out->entries[0].property,s,values[0])) return false;
        assign(out,0,values[0]);
        if (values_count==2) {
            if (!valid(out->entries[1].property,s,values[1])) return false;
            assign(out,1,values[1]);
        } else if (valid(out->entries[1].property,s,values[0])) {
            assign(out,1,values[0]);
        } else if (p==CSS_PLACE_CONTENT) {
            out->entries[1].literal="start";
        } else return false;
        return true;
    }
    if (p==CSS_TEXT_DECORATION) {
        static const char *const line_literals[8]={
            "none","underline","overline","underline overline",
            "line-through","underline line-through","overline line-through","underline overline line-through"
        };
        unsigned line_mask=0; bool line_none=false,has_style=false,has_color=false,has_thickness=false;
        for (size_t i=0;i<count;++i) {
            unsigned bit=decoration_line_bit(s,parts[i]);
            if (bit) { if (line_none || (line_mask&bit)) return false; line_mask|=bit; }
            else if (ident(s,parts[i],"none")) { if (line_none || line_mask) return false; line_none=true; }
            else if (!has_style && valid(CSS_TEXT_DECORATION_STYLE,s,parts[i])) { assign(out,1,parts[i]); has_style=true; }
            else if (!has_color && valid(CSS_TEXT_DECORATION_COLOR,s,parts[i])) { assign(out,2,parts[i]); has_color=true; }
            else if (!has_thickness && valid(CSS_TEXT_DECORATION_THICKNESS,s,parts[i])) { assign(out,3,parts[i]); has_thickness=true; }
            else return false;
        }
        if (line_mask) out->entries[0].literal=line_literals[line_mask];
        else if (line_none) out->entries[0].literal="none";
        return true;
    }
    if (p==CSS_FLEX_FLOW || p==CSS_OUTLINE) {
        bool used[3]={false};
        size_t auto_values=0;CssRange auto_range={0};
        for (size_t i=0;i<count;++i) {
            if(p==CSS_OUTLINE && ident(s,parts[i],"auto")){++auto_values;auto_range=parts[i];continue;}
            size_t j; for (j=0;j<out->count;++j) if (!used[j] && valid(out->entries[j].property,s,parts[i])) break;
            if (j==out->count) return false;
            assign(out,j,parts[i]); used[j]=true;
        }
        if(auto_values==1 && !used[1] && !used[2]){
            assign(out,1,auto_range);assign(out,2,auto_range);return true;
        }
        for(size_t i=1;auto_values && i<out->count;++i)if(!used[i]){
            assign(out,i,auto_range);--auto_values;
        }
        if(auto_values)return false;
        return true;
    }
    if ((p>=CSS_BORDER && p<=CSS_BORDER_LEFT) || (p>=CSS_BORDER_BLOCK_START && p<=CSS_BORDER_INLINE)) {
        bool used[3]={false,false,false}; CssRange values[3]={0};
        CssProperty kinds[]={CSS_BORDER_TOP_WIDTH,CSS_BORDER_TOP_STYLE,CSS_BORDER_TOP_COLOR};
        for (size_t i=0;i<count;++i) {
            size_t j; for (j=0;j<3;++j) if (!used[j] && valid(kinds[j],s,parts[i])) break;
            if (j==3) return false;
            used[j]=true; values[j]=parts[i];
        }
        for (size_t i=0;i<out->count;++i) {
            unsigned kind=(unsigned)(css_box_physical(out->entries[i].property,false)-CSS_BORDER_TOP_WIDTH)/4;
            if (used[kind]) assign(out,i,values[kind]);
        }
        return true;
    }
    if (p==CSS_FLEX) {
        if (ident(s,r,"none")) { out->entries[0].literal="0"; out->entries[1].literal="0"; return true; }
        out->entries[0].literal="1"; out->entries[1].literal="1"; out->entries[2].literal="0%";
        bool basis=false,number=false;
        for (size_t i=0;i<count;++i) {
            if (!number && valid(CSS_FLEX_GROW,s,parts[i])) {
                assign(out,0,parts[i]); number=true;
                if (i+1<count && valid(CSS_FLEX_SHRINK,s,parts[i+1])) assign(out,1,parts[++i]);
            } else if (!basis && valid(CSS_FLEX_BASIS,s,parts[i])) { basis=true; assign(out,2,parts[i]); }
            else return false;
        }
        return true;
    }
    return false;
}
