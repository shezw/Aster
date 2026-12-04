/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "grid_definition.h"
#include "aspect_ratio.h"
#include "block_internal.h"
#include "serialize.h"
#include "transform.h"
#include "motion.h"
#include "capabilities.h"
#include "shadow.h"
#include "filter.h"
#include "background.h"
#include "grid_tracks.h"
#include "grid_areas.h"
#include <math.h>
static AsterStatus put(Aster *a,HtmlBuffer *b,const char *s)
{ return html_buffer_append(a,b,s,strlen(s)) ? ASTER_OK : ASTER_NOMEM; }
static bool equal(const HtmlBuffer *a,const HtmlBuffer *b)
{ return a->length==b->length && (!a->length || !memcmp(a->data,b->data,a->length)); }
static AsterStatus rgba(Aster *a,const CssColor *color,HtmlBuffer *out)
{
    float current[4]={0,0,0,1},values[4]; css_color_rgba(color,current,values);
    AsterStatus status=put(a,out,values[3]==1 ? "rgb(" : "rgba("); size_t count=values[3]==1 ? 3 : 4;
    for (size_t i=0;i<count && status==ASTER_OK;++i) {
        if (i) status=put(a,out,", ");
        double number=values[i]*(i==3 ? 1 : 255); if (fabs(number-round(number))<1e-4) number=round(number);
        else number=round(number*1000000)/1000000;
        if (status==ASTER_OK) status=css_serialize_number(a,number,out);
    }
    return status==ASTER_OK ? put(a,out,")") : status;
}
static AsterStatus value(Aster *a,CssProperty p,const CssSyntax *s,CssRange range,bool pending,HtmlBuffer *out)
{
    range.begin=css_space(s,range.begin,range.end); while (range.end>range.begin && s->tokens[range.end-1].kind==CSS_SPACE) --range.end;
    if (range.begin==range.end) return ASTER_OK;
    if (p<CSS_LONGHAND_COUNT && !pending && !css_wide(s,range)) {
        const CssPropertyInfo *info=css_property_info(p); const CssToken *first=&s->tokens[range.begin];
        if(info->grammar==CSS_GRAMMAR_ASPECT_RATIO){
            CssAspectRatio ratio;
            if(css_aspect_ratio(s,range,NULL,&ratio))return css_aspect_ratio_serialize(a,ratio.parts,ratio.automatic,s,ratio.source,out);
        }
        if(info->grammar==CSS_GRAMMAR_POSITION)return css_position_specified(a,s,range,out);
        if(p==CSS_SCROLLBAR_GUTTER && range.end>range.begin+1)return put(a,out,"stable both-edges");
        if(p==CSS_TEXT_DECORATION_LINE){
            static const char *const lines[8]={
                "none","underline","overline","underline overline",
                "line-through","underline line-through","overline line-through","underline overline line-through"
            };
            unsigned mask=0;
            for(uint32_t i=range.begin;i<range.end;i=css_skip(s,i)){
                if(s->tokens[i].kind!=CSS_IDENT)continue;
                if(css_equal(s,s->tokens[i].text,"underline",true))mask|=1;
                else if(css_equal(s,s->tokens[i].text,"overline",true))mask|=2;
                else if(css_equal(s,s->tokens[i].text,"line-through",true))mask|=4;
            }
            return put(a,out,lines[mask]);
        }
        if(p==CSS_OBJECT_FIT){
            CssObjectFit fit;
            if(css_object_fit_pair(s,range,&fit))return put(a,out,fit==CSS_FIT_COVER_SCALE_DOWN?"cover scale-down":"scale-down");
        }
        if(info->grammar==CSS_GRAMMAR_GRID_AREAS)return css_grid_areas_specified(a,s,range,out);
        if(info->grammar==CSS_GRAMMAR_GRID_LINE)return css_grid_line_specified(a,s,range,out);
        if(info->grammar==CSS_GRAMMAR_GRID_FLOW)return css_grid_flow_specified(a,s,range,out);
        if(info->grammar==CSS_GRAMMAR_GRID_TRACKS)return css_grid_track_text(a,s,range,out);
        if(info->grammar==CSS_GRAMMAR_SHADOW)return css_shadow_specified(a,s,range,out);
        if(info->grammar==CSS_GRAMMAR_FILTER)return css_filter_specified(a,s,range,out);
        if(info->grammar==CSS_GRAMMAR_TEXT_SHADOW)return css_text_shadow_specified(a,s,range,out);
        if (info->grammar==CSS_GRAMMAR_TRANSFORM || info->grammar==CSS_GRAMMAR_ORIGIN) return css_transform_specified(a,s,range,info->grammar==CSS_GRAMMAR_ORIGIN,out);
        if (info->grammar==CSS_GRAMMAR_FONT_FAMILY) return css_serialize_family(a,s,range,out);
        if (info->grammar==CSS_GRAMMAR_COLOR && first->kind!=CSS_IDENT &&
            !(first->kind==CSS_FUNCTION && css_equal(s,first->text,"light-dark",true))) {
            CssColor color;
            if (css_color(s,range,&color)) {
                if (css_ok_space(color.space)) {
                    float channels[]={color.c[0],color.c[1],color.c[2],color.alpha};
                    return css_serialize_color_channels(a,color.space,color.missing,channels,out);
                }
                if (!color.missing) return rgba(a,&color,out);
            }
        }
        if ((info->grammar==CSS_GRAMMAR_LENGTH || info->grammar==CSS_GRAMMAR_RADIUS) &&
            range.end==range.begin+1 && first->kind==CSS_NUMBER && first->number==0) return put(a,out,"0px");
    }
    return css_serialize_tokens(a,s,range,!pending && p!=CSS_FONT_FAMILY && p!=CSS_CONTENT,false,out);
}
AsterStatus css_entry_serialize(const CssDeclarationBlock *b,const CssBlockEntry *entry,bool original_pending,HtmlBuffer *out)
{
    const CssSyntax *s=&entry->arena->syntax; const CssAssignment *assignment=&entry->assignment; CssProperty p=assignment->property;
    if (p==CSS_CUSTOM_PROPERTY) {
        /* Preserve authored custom-value spelling/comments. For implicit EOF
         * closures use token serialization so following declarations stay safe. */
        bool raw=true;
        for (uint32_t i=assignment->value.begin;i<assignment->value.end;++i)
            if ((s->tokens[i].flags&CSS_EOF_ERROR) || (css_open(s->tokens[i].kind) && s->tokens[i].match==s->count-1)) raw=false;
        if (!raw) return css_serialize_tokens(b->owner,s,assignment->value,false,true,out);
        AsterStatus status=html_buffer_append(b->owner,out,html_string(&s->input)+entry->raw_custom.offset,entry->raw_custom.length) ? ASTER_OK : ASTER_NOMEM;
        /* A trailing unclosed comment was consumed without a token. */
        uint32_t begin=assignment->value.end>assignment->value.begin ? s->tokens[assignment->value.end-1].end : entry->raw_custom.offset;
        size_t end=(size_t)entry->raw_custom.offset+entry->raw_custom.length; bool comment=false;
        for (size_t i=begin;i+1<end;++i) {
            if (!comment && s->input.data[i]=='/' && s->input.data[i+1]=='*') { comment=true; ++i; }
            else if (comment && s->input.data[i]=='*' && s->input.data[i+1]=='/') { comment=false; ++i; }
        }
        return status==ASTER_OK && comment ? put(b->owner,out,"*/") : status;
    }
    if (assignment->literal) return put(b->owner,out,assignment->source==CSS_OUTLINE ? "initial" : assignment->literal);
    if (assignment->pending && assignment->source>=CSS_LONGHAND_COUNT && !original_pending) return ASTER_OK;
    if(css_background_property(p)&&!assignment->pending&&!css_wide(s,assignment->value))return css_background_specified(b->owner,s,assignment,out);
    if (p>=CSS_CORE_PROPERTY_COUNT && p<CSS_MOTION_PROPERTY_END && !assignment->pending && !css_wide(s,assignment->value))
        return css_motion_specified(b->owner,s,assignment,out);
    AsterStatus status=value(b->owner,p,s,assignment->value,assignment->pending,out);
    if (status==ASTER_OK && assignment->second.begin<assignment->second.end) {
        status=put(b->owner,out," ");
        if (status==ASTER_OK) status=value(b->owner,p,s,assignment->second,false,out);
    }
    return status;
}
static AsterStatus shorthand(const CssDeclarationBlock *b,CssProperty p,const CssProperty *properties,size_t count,HtmlBuffer *out)
{
    size_t indexes[CSS_LONGHAND_COUNT]; bool important=false,pending=false; const CssBlockEntry *first=NULL;
    for (size_t i=0;i<count;++i) {
        indexes[i]=css_block_find(b,properties[i],(AsterStringView){0}); if (indexes[i]==SIZE_MAX) return ASTER_OK;
        const CssBlockEntry *entry=&b->entries[indexes[i]];
        if (!i) { important=entry->important; first=entry; }
        if (entry->important!=important) return ASTER_OK;
        pending|=entry->assignment.pending;
    }
    if (pending) {
        for (size_t i=0;i<count;++i) {
            const CssBlockEntry *entry=&b->entries[indexes[i]];
            if (!entry->assignment.pending || entry->assignment.source!=p || entry->arena!=first->arena ||
                entry->assignment.value.begin!=first->assignment.value.begin || entry->assignment.value.end!=first->assignment.value.end) return ASTER_OK;
        }
        return css_entry_serialize(b,first,true,out);
    }
    CssWide wide=first->assignment.literal ? CSS_WIDE_NONE : css_wide(&first->arena->syntax,first->assignment.value);
    bool any_wide=false,all_wide=true;
    for (size_t i=0;i<count;++i) {
        const CssBlockEntry *entry=&b->entries[indexes[i]];
        CssWide next=entry->assignment.literal ? CSS_WIDE_NONE : css_wide(&entry->arena->syntax,entry->assignment.value);
        any_wide|=next!=CSS_WIDE_NONE; all_wide&=next==wide;
    }
    if (any_wide) return all_wide ? css_entry_serialize(b,first,false,out) : ASTER_OK;
    if (p==CSS_ALL) return ASTER_OK;
    HtmlBuffer parts[12]={0}; AsterStatus status=ASTER_OK;
    if (count>12) return ASTER_INVALID;
    for (size_t i=0;i<count && status==ASTER_OK;++i) status=css_entry_serialize(b,&b->entries[indexes[i]],false,&parts[i]);
    if (status==ASTER_OK) {
        if(p==CSS_TEXT_DECORATION){
            bool wrote=false;
            bool other_nondefault=strcmp(html_string(&parts[1]),"solid") ||
                strcmp(html_string(&parts[2]),"currentcolor") ||
                (count>3 && strcmp(html_string(&parts[3]),"auto"));
            for(size_t i=0;i<count && status==ASTER_OK;++i){
                const char *part=html_string(&parts[i]);
                if((i==1 && !strcmp(part,"solid")) || (i==2 && !strcmp(part,"currentcolor")) || (i==3 && !strcmp(part,"auto")))continue;
                if(i==0 && !strcmp(part,"none") && other_nondefault)continue;
                if(wrote)status=put(b->owner,out," ");
                if(status==ASTER_OK)status=put(b->owner,out,part);
                wrote=true;
            }
            if(!wrote && status==ASTER_OK)status=put(b->owner,out,"none");
        }
        else if(p==CSS_CONTAINER){
            status=put(b->owner,out,html_string(&parts[0]));
            if(status==ASTER_OK && strcmp(html_string(&parts[1]),"normal")){
                status=put(b->owner,out," / ");
                if(status==ASTER_OK)status=put(b->owner,out,html_string(&parts[1]));
            }
        }
        else if(p==CSS_OUTLINE){
            bool wrote=false;
            for(size_t i=0;i<count && status==ASTER_OK;++i){
                if(!strcmp(html_string(&parts[i]),"initial"))continue;
                if(i==2 && !strcmp(html_string(&parts[1]),"auto") && !strcmp(html_string(&parts[2]),"auto"))continue;
                if(wrote)status=put(b->owner,out," ");
                if(status==ASTER_OK)status=put(b->owner,out,html_string(&parts[i]));
                wrote=true;
            }
            if(!wrote)status=put(b->owner,out,"initial");
        }
        else if(p==CSS_FONT)status=css_serialize_font(b->owner,parts,false,out);
        else if(p==CSS_GRID || p==CSS_GRID_TEMPLATE)status=css_grid_definition_join(b->owner,p,parts,out);
        else if(p==CSS_GRID_ROW || p==CSS_GRID_COLUMN || p==CSS_GRID_AREA)
            status=css_grid_join(b->owner,parts,count,out);
        else if(p==CSS_BACKGROUND)status=css_background_join(b->owner,parts,false,out);
        else if(p==CSS_MASK)status=css_mask_join(b->owner,parts,false,out);
        else if (p==CSS_TRANSITION || p==CSS_ANIMATION) status=css_motion_join(b->owner,p,parts,count,out);
        else if (p==CSS_BORDER || p==CSS_BORDER_BLOCK || p==CSS_BORDER_INLINE ||
                 (p>=CSS_BORDER_TOP && p<=CSS_BORDER_LEFT) ||
                 (p>=CSS_BORDER_BLOCK_START && p<=CSS_BORDER_INLINE_END)) {
            size_t sides=count/3;bool uniform=true;
            for (size_t group=0;group<3;++group) for (size_t side=1;side<sides;++side) uniform&=equal(&parts[group*sides],&parts[group*sides+side]);
            if (uniform) {
                static const char *const defaults[3]={"medium","none","currentcolor"};
                bool wrote=false;
                for (size_t group=0;group<3 && status==ASTER_OK;++group) {
                    const char *part=html_string(&parts[group*sides]);
                    if (!strcmp(part,defaults[group])) continue;
                    if (wrote) status=put(b->owner,out," ");
                    if (status==ASTER_OK) status=put(b->owner,out,part);
                    wrote=true;
                }
                if (!wrote && status==ASTER_OK) {
                    const char *fallback="none";
                    for (size_t group=0;group<3;++group)
                        if (!b->entries[indexes[group*sides]].assignment.literal) { fallback=html_string(&parts[group*sides]); break; }
                    status=put(b->owner,out,fallback);
                }
            }
        } else if (p==CSS_BORDER_RADIUS) {
            HtmlBuffer horizontal[4]={0},vertical[4]={0};
            for (size_t i=0;i<4 && status==ASTER_OK;++i) {
                const CssBlockEntry *e=&b->entries[indexes[i]]; const CssSyntax *s=&e->arena->syntax;
                CssRange x=e->assignment.value,y=e->assignment.second;
                if (e->assignment.literal) {
                    status=put(b->owner,&horizontal[i],e->assignment.literal);
                    if (status==ASTER_OK) status=put(b->owner,&vertical[i],e->assignment.literal);
                    continue;
                }
                if (y.begin==y.end) { uint32_t end=css_skip(s,x.begin); if (end>x.end) end=x.end; y=(CssRange){css_space(s,end,x.end),x.end}; x.end=end; }
                if (y.begin==y.end) y=x;
                status=value(b->owner,e->assignment.property,s,x,false,&horizontal[i]);
                if (status==ASTER_OK) status=value(b->owner,e->assignment.property,s,y,false,&vertical[i]);
            }
            bool equal_axes=true; for (size_t i=0;i<4;++i) equal_axes&=equal(&horizontal[i],&vertical[i]);
            if (status==ASTER_OK) status=css_serialize_join(b->owner,horizontal,4,true,out);
            if (status==ASTER_OK && !equal_axes) { status=put(b->owner,out," / "); if (status==ASTER_OK) status=css_serialize_join(b->owner,vertical,4,true,out); }
            for (size_t i=0;i<4;++i) { html_buffer_free(b->owner,&horizontal[i]); html_buffer_free(b->owner,&vertical[i]); }
        } else {
            bool four=p==CSS_MARGIN || p==CSS_PADDING || p==CSS_SCROLL_MARGIN || p==CSS_SCROLL_PADDING ||
                p==CSS_INSET || p==CSS_BORDER_WIDTH || p==CSS_BORDER_STYLE || p==CSS_BORDER_COLOR;
            status=css_serialize_join(b->owner,parts,count,four,out);
        }
    }
    for (size_t i=0;i<12;++i) html_buffer_free(b->owner,&parts[i]); return status;
}
AsterStatus css_block_value(const CssDeclarationBlock *b,AsterStringView name,HtmlBuffer *out)
{
    if (!b || !out) return ASTER_INVALID;
    CssProperty p=css_property_find(name);
    if (!css_property_supported(p)) return ASTER_OK;
    if (p>=CSS_LONGHAND_COUNT && p<CSS_PROPERTY_COUNT) {
        CssProperty properties[CSS_LONGHAND_COUNT]; size_t count=css_supported_longhands(p,properties);
        return shorthand(b,p,properties,count,out);
    }
    size_t index=css_block_find(b,p,name); return index==SIZE_MAX ? ASTER_OK : css_entry_serialize(b,&b->entries[index],false,out);
}
AsterStatus css_block_serialize(const CssDeclarationBlock *b,HtmlBuffer *out)
{
    if (!b || !out) return ASTER_INVALID;
    bool done[CSS_LONGHAND_COUNT]={false}; AsterStatus status=ASTER_OK;
    /* Most-longhands first, then canonical shorthand preference. */
    static const CssProperty preferred[]={CSS_ALL,CSS_BORDER,CSS_GRID,CSS_GRID_TEMPLATE,CSS_FONT,CSS_BACKGROUND,CSS_OUTLINE,CSS_TEXT_DECORATION,CSS_BORDER_COLOR,CSS_BORDER_RADIUS,CSS_BORDER_STYLE,CSS_BORDER_WIDTH,
        CSS_INSET,CSS_MARGIN,CSS_PADDING,CSS_SCROLL_MARGIN,CSS_SCROLL_PADDING,CSS_BORDER_BOTTOM,CSS_BORDER_LEFT,CSS_BORDER_RIGHT,CSS_BORDER_TOP,CSS_FLEX,CSS_FLEX_FLOW,CSS_PLACE_CONTENT,CSS_PLACE_ITEMS,CSS_PLACE_SELF,CSS_CONTAINER,CSS_GAP,CSS_OVERFLOW,CSS_OVERSCROLL_BEHAVIOR,CSS_ANIMATION,CSS_TRANSITION,
        CSS_BORDER_BLOCK,CSS_BORDER_INLINE,CSS_BORDER_BLOCK_START,CSS_BORDER_BLOCK_END,CSS_BORDER_INLINE_START,CSS_BORDER_INLINE_END,
        CSS_MARGIN_BLOCK,CSS_MARGIN_INLINE,CSS_PADDING_BLOCK,CSS_PADDING_INLINE,CSS_INSET_BLOCK,CSS_INSET_INLINE,
        CSS_BORDER_BLOCK_WIDTH,CSS_BORDER_INLINE_WIDTH,CSS_BORDER_BLOCK_STYLE,CSS_BORDER_INLINE_STYLE,CSS_BORDER_BLOCK_COLOR,CSS_BORDER_INLINE_COLOR};
    for (size_t i=0;i<b->count && status==ASTER_OK;++i) {
        const CssBlockEntry *entry=&b->entries[i]; CssProperty p=entry->assignment.property;
        if (p<CSS_LONGHAND_COUNT && done[p]) continue;
        HtmlBuffer value={0}; AsterStringView name=css_block_item(b,i); bool combined=false;
        if (p<CSS_LONGHAND_COUNT) for (size_t n=0;n<sizeof(preferred)/sizeof(*preferred);++n) {
            if(preferred[n]!=CSS_ALL && css_logical_side(p)!=(preferred[n]>=CSS_MARGIN_BLOCK))continue;
            CssProperty targets[CSS_LONGHAND_COUNT]; size_t count=css_supported_longhands(preferred[n],targets); bool contains=false,available=true;
            for (size_t j=0;j<count;++j) { contains|=targets[j]==p; available&=!done[targets[j]]; }
            if (!contains || !available) continue;
            status=shorthand(b,preferred[n],targets,count,&value); if (status!=ASTER_OK) break;
            if (!value.length) continue;
            /* Moving a later member into this shorthand must preserve its
             * order relative to every intervening member of the other mapping. */
            for(size_t j=0;preferred[n]!=CSS_ALL && j<count && available;++j){
                size_t k=css_block_find(b,targets[j],(AsterStringView){0});
                for(size_t t=i+1;t<k && available;++t)
                    if(css_mapping_conflict(targets[j],b->entries[t].assignment.property))available=false;
            }
            if(!available){html_buffer_free(b->owner,&value);value=(HtmlBuffer){0};continue;}
            const char *s=css_property_name(preferred[n]); name=(AsterStringView){s,strlen(s)};
            for (size_t j=0;j<count;++j) done[targets[j]]=true;
            combined=true; break;
        }
        if (status==ASTER_OK && !combined) { status=css_entry_serialize(b,entry,false,&value); if (p<CSS_LONGHAND_COUNT) done[p]=true; }
        if (status==ASTER_OK && out->length) status=put(b->owner,out," ");
        if (status==ASTER_OK) status=css_serialize_identifier(b->owner,name,out);
        if (status==ASTER_OK) status=put(b->owner,out,": ");
        if (status==ASTER_OK && !html_buffer_append(b->owner,out,html_string(&value),value.length)) status=ASTER_NOMEM;
        if (status==ASTER_OK && entry->important) status=put(b->owner,out," !important");
        if (status==ASTER_OK) status=put(b->owner,out,";");
        html_buffer_free(b->owner,&value);
    }
    return status;
}
