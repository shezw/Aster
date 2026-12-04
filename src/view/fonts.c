/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "fonts.h"
#include "font_family.h"
#include "internal.h"
#include "cutils.h"
#include "libunicode.h"
#include <math.h>
/* libunicode is the already-pinned QuickJS Unicode 17 C implementation. This
 * module calls only its allocation-free full case fold, not the JS runtime. */
typedef struct {
    HtmlBuffer name;
    uint32_t font;
    double weight,angle;
    ViewFontStyle style;
    bool generic;
} FontFace;
typedef struct {
    char family[256];
    double weight,angle;
    ViewFontStyle style;
    uint16_t family_len;
    uint8_t count;
    bool metrics,valid;
    uint32_t fonts[8];
} FontSelectCache;
struct ViewFonts { Aster *owner; AsterText *text; FontFace *faces; size_t count,capacity; ViewFontsLookup lookup;ViewFontsPending pending;void *lookup_context; bool local_demand; ViewFontFamilyCache families; FontSelectCache select_cache[32]; uint32_t select_epoch; };
AsterStatus view_font_fold(Aster *a,AsterStringView value,HtmlBuffer *out)
{
    for (size_t i=0;i<value.length;) {
        uint32_t cp=(unsigned char)value.data[i++]; unsigned need=0; uint32_t minimum=0;
        if (cp>=0xc2 && cp<=0xdf) { cp&=31; need=1; minimum=0x80; }
        else if (cp>=0xe0 && cp<=0xef) { cp&=15; need=2; minimum=0x800; }
        else if (cp>=0xf0 && cp<=0xf4) { cp&=7; need=3; minimum=0x10000; }
        else if (cp>=128) return ASTER_INVALID;
        if (need>value.length-i) return ASTER_INVALID;
        for (unsigned n=0;n<need;++n) {
            unsigned c=(unsigned char)value.data[i++]; if ((c&0xc0)!=0x80) return ASTER_INVALID;
            cp=(cp<<6)|(c&63);
        }
        if (cp<minimum || cp>0x10ffff || (cp>=0xd800 && cp<=0xdfff)) return ASTER_INVALID;
        uint32_t mapped[LRE_CC_RES_LEN_MAX]; int count=lre_case_conv(mapped,cp,2);
        for (int n=0;n<count;++n) if (!html_buffer_cp(a,out,mapped[n])) return ASTER_NOMEM;
    }
    return ASTER_OK;
}
AsterStatus view_fonts_create(Aster *a,AsterText *text,ViewFonts **out)
{
    if (out) *out=NULL;
    if (!a || !text || !out || a->text!=text) return ASTER_INVALID;
    if (a->closed) return ASTER_CLOSED;
    ViewFonts *set=aster_allocate(a,sizeof(*set)); if (!set) return ASTER_NOMEM;
    *set=(ViewFonts){.owner=a,.text=text}; *out=set; return ASTER_OK;
}
void view_fonts_destroy(ViewFonts *set)
{
    if (!set) return;
    view_font_families_clear(&set->families);
    for (size_t i=0;i<set->count;++i) html_buffer_free(set->owner,&set->faces[i].name);
    aster_free(set->owner,set->faces); aster_free(set->owner,set);
}
void view_fonts_trim_cache(ViewFonts *set)
{
    if(!set)return;
    view_font_families_clear(&set->families);
    memset(set->select_cache,0,sizeof(set->select_cache));
}
void view_fonts_invalidate_cache(ViewFonts *set)
{
    if(!set)return;
    memset(set->select_cache,0,sizeof(set->select_cache));
    ++set->select_epoch;
}
AsterStatus view_fonts_bind(ViewFonts *set,uint32_t font,AsterStringView family,bool generic,
    double weight,ViewFontStyle style,double angle)
{
    if (!set || !aster_text_font_present(set->text,font) || !family.data || !family.length ||
        !isfinite(weight) || weight<1 || weight>1000 || style<VIEW_FONT_NORMAL || style>VIEW_FONT_OBLIQUE ||
        !isfinite(angle) || angle< -90 || angle>90) return ASTER_INVALID;
    if (set->owner->closed) return ASTER_CLOSED;
    FontFace face={.font=font,.weight=weight,.angle=style==VIEW_FONT_OBLIQUE ? angle : 0,.style=style,.generic=generic};
    AsterStatus status=view_font_fold(set->owner,family,&face.name);
    if (status==ASTER_OK && set->count==set->capacity) {
        size_t next=set->capacity ? set->capacity*2 : 8;
        if (next<set->capacity || next>SIZE_MAX/sizeof(*set->faces)) status=ASTER_LIMIT;
        else {
            FontFace *faces=aster_reallocate(set->owner,set->faces,next*sizeof(*faces));
            if (!faces) status=ASTER_NOMEM; else { set->faces=faces; set->capacity=next; }
        }
    }
    if (status==ASTER_OK) { set->faces[set->count++]=face; view_fonts_invalidate_cache(set); }
    else html_buffer_free(set->owner,&face.name);
    return status;
}
double view_font_weight_distance(double want,double candidate)
{
    if (want>=400 && want<=500) return candidate>=want && candidate<=500 ? candidate-want :
        candidate<want ? 2000+want-candidate : 4000+candidate-500;
    if (want<400) return candidate<=want ? want-candidate : 2000+candidate-want;
    return candidate>=want ? candidate-want : 2000+want-candidate;
}
double view_font_style_distance(ViewFontStyle want,double angle,ViewFontStyle candidate,double candidate_angle)
{
    if (want==VIEW_FONT_NORMAL) {
        if (candidate==VIEW_FONT_NORMAL) return 0;
        if (candidate==VIEW_FONT_ITALIC) return 1000;
        return candidate_angle>=0 ? candidate_angle : 2000-candidate_angle;
    }
    if (want==VIEW_FONT_ITALIC) {
        if (candidate==VIEW_FONT_ITALIC) return 0;
        if (candidate==VIEW_FONT_NORMAL) return 3000;
        return candidate_angle>=11 ? 1000+candidate_angle-11 : candidate_angle>0 ? 2000+11-candidate_angle : 4000-candidate_angle;
    }
    if (candidate==VIEW_FONT_ITALIC) return angle<0 ? 4000 : 2000;
    double value=candidate_angle; if (angle<0) { angle=-angle; value=-value; }
    if (angle==value) return 0;
    if (value>0) {
        if (angle>=11) return value>angle ? value-angle : 1000+angle-value;
        return value<angle ? angle-value : 1000+value-angle;
    }
    return 3000-value;
}
void view_fonts_set_lookup(ViewFonts *set,ViewFontsLookup lookup,void *context)
{if(set){set->lookup=lookup;set->lookup_context=context;if(!lookup)set->pending=NULL;view_fonts_invalidate_cache(set);}}
void view_fonts_set_pending(ViewFonts *set,ViewFontsPending pending)
{if(set)set->pending=pending;}
void view_fonts_set_local_demand(ViewFonts *set,bool enabled)
{if(set)set->local_demand=enabled;}
bool view_fonts_needs_demand(ViewFonts *set,const CssComputed *style)
{
    if(!set || !set->lookup || !style || style->values[CSS_FONT_SIZE].data.number==0)return false;
    if(!set->pending)return true;
    ViewFontFamilies *families=NULL;
    if(view_font_families(set->owner,&set->families,css_computed_text(style,CSS_FONT_FAMILY),&families)!=ASTER_OK)return true;
    bool needed=false;
    for(size_t at=0;at<families->count;++at){
        const ViewFontFamily *part=&families->families[at];
        if(part->generic)continue;
        AsterStringView folded={html_string(&families->names)+part->offset,part->length};
        if(set->pending(set->lookup_context,folded)){needed=true;break;}
    }
    view_font_families_release(families);
    return needed;
}
static AsterStatus select_fonts(ViewFonts *set,const CssComputed *style,ViewFontRequest *request,bool metrics,uint32_t *out,size_t capacity,size_t *count)
{
    if (count) *count=0;
    if (!set || !style || style->owner!=set->owner || !out || !count) return ASTER_INVALID;
    if (set->owner->closed) return ASTER_CLOSED;
    size_t loaded=aster_text_font_count(set->text); if (!loaded) return ASTER_NOT_FOUND;
    if (capacity<loaded) return ASTER_LIMIT;
    const CssComputedValue *slant=&style->values[CSS_FONT_STYLE];
    ViewFontStyle wanted=slant->kind==CSS_COMPUTED_NUMBER ? VIEW_FONT_OBLIQUE :
        slant->keyword==1 ? VIEW_FONT_ITALIC :
        slant->keyword==2 ? VIEW_FONT_OBLIQUE : VIEW_FONT_NORMAL;
    double angle=slant->kind==CSS_COMPUTED_NUMBER ? slant->data.number : 14;
    double weight=style->values[CSS_FONT_WEIGHT].data.number;
    AsterStringView family=css_computed_text(style,CSS_FONT_FAMILY);
    FontSelectCache *cache_slot=NULL;
    if(!request && !set->local_demand && family.length<=sizeof(set->select_cache[0].family)){
        uint32_t h=2166136261u;
        for(size_t i=0;i<family.length;++i)h=(h^(unsigned char)family.data[i])*16777619u;
        unsigned slot=(unsigned)((h^(unsigned)weight^((unsigned)wanted<<3)^(unsigned)metrics)&31u);
        cache_slot=&set->select_cache[slot];
        if(cache_slot->valid && cache_slot->family_len==family.length &&
           (!family.length || !memcmp(cache_slot->family,family.data,family.length)) &&
           cache_slot->weight==weight && cache_slot->style==wanted &&
           cache_slot->angle==angle && cache_slot->metrics==metrics &&
           cache_slot->count<=capacity){
            bool ok=true;
            for(unsigned k=0;k<cache_slot->count;++k)
                if(!aster_text_font_present(set->text,cache_slot->fonts[k])){ok=false;break;}
            if(ok){
                memcpy(out,cache_slot->fonts,cache_slot->count*sizeof(uint32_t));
                *count=cache_slot->count;
                return ASTER_OK;
            }
            cache_slot->valid=false;
        }
    }
    ViewFontFamilies *families=NULL;
    AsterStatus status=view_font_families(set->owner,&set->families,family,&families);
    if(status!=ASTER_OK)return status;
    size_t selected=0;
    for(size_t at=0;at<families->count && status==ASTER_OK;++at){
        const ViewFontFamily *part=&families->families[at];bool generic=part->generic;
        AsterStringView folded={html_string(&families->names)+part->offset,part->length};
        bool declared=false;
        if(!generic && set->lookup){uint32_t web[32];size_t n=0;
            status=set->lookup(set->lookup_context,folded,weight,wanted,angle,request,metrics,web,32,&n,&declared);
            if(status!=ASTER_OK)break;
            for(size_t w=0;w<n;++w){size_t i=0;while(i<selected && out[i]!=web[w])++i;
                if(i==selected){if(selected==capacity){status=ASTER_LIMIT;break;}out[selected++]=web[w];}}
            if(status!=ASTER_OK)break;
        }
        FontFace *best=NULL; double best_style=INFINITY,best_weight=INFINITY;
        for (size_t i=0;!declared && i<set->count;++i) {
            FontFace *face=&set->faces[i];
            if (!aster_text_font_present(set->text,face->font) || face->generic!=generic || face->name.length!=folded.length || memcmp(face->name.data,folded.data,folded.length)) continue;
            double sd=view_font_style_distance(wanted,angle,face->style,face->angle),wd=view_font_weight_distance(weight,face->weight);
            /* Last rule wins ties among explicitly registered faces. */
            if (sd<best_style || (sd==best_style && wd<=best_weight)) { best=face; best_style=sd; best_weight=wd; }
        }
        if (best) {
            size_t i=0; while (i<selected && out[i]!=best->font) ++i;
            if (i==selected) {if(selected==capacity){status=ASTER_LIMIT;break;}out[selected++]=best->font;}
        }
        if(best && request){status=view_fonts_resolve_clusters(set,best->font,request);if(status!=ASTER_OK)break;}
        if(request){size_t i=0;while(i<request->count && request->clusters[i].resolved)++i;if(i==request->count)break;}
    }
    view_font_families_release(families);
    if (status==ASTER_OK) {
        if (!selected) {status=aster_text_font_at(set->text,0,out);if(status==ASTER_OK)selected=1;}
        *count=selected;
        if(status==ASTER_OK && cache_slot && selected<=8){
            cache_slot->family_len=(uint16_t)family.length;
            if(family.length)memcpy(cache_slot->family,family.data,family.length);
            cache_slot->weight=weight;
            cache_slot->angle=angle;
            cache_slot->style=wanted;
            cache_slot->metrics=metrics;
            cache_slot->count=(uint8_t)selected;
            memcpy(cache_slot->fonts,out,selected*sizeof(uint32_t));
            cache_slot->valid=true;
        }
    }
    return status;
}
AsterStatus view_fonts_select(ViewFonts *set,const CssComputed *style,uint32_t *out,size_t capacity,size_t *count)
{return select_fonts(set,style,NULL,false,out,capacity,count);}
bool view_fonts_has_resources(const ViewFonts *set) {return set && set->lookup;}
AsterStatus view_fonts_resolve_clusters(ViewFonts *set,uint32_t id,ViewFontRequest *request)
{
    for(size_t i=0;i<request->count;++i)if(!request->clusters[i].resolved){bool covered=request->metrics;
        AsterStringView text=request->clusters[i].text;
        AsterStatus status=request->metrics?ASTER_OK:aster_text_font_covers_text(set->text,id,text.data,text.length,&covered);
        if(status!=ASTER_OK)return status;request->clusters[i].resolved=covered;}
    return ASTER_OK;
}
typedef struct {ViewFonts *set;const char *text;ViewFontRequest request;size_t capacity;} Demand;
static AsterStatus cluster(void *context,uint32_t begin,uint32_t end)
{
    Demand *d=context;ViewFontRequest *r=&d->request;
    /* A paragraph's hard separators are not font glyphs. */
    if(end==begin+1 && (d->text[begin]=='\n' || d->text[begin]=='\r' || d->text[begin]=='\t'))return ASTER_OK;
    if(r->count==d->capacity){size_t next=d->capacity?d->capacity*2:16;
        if(next<d->capacity || next>SIZE_MAX/sizeof(*r->clusters))return ASTER_LIMIT;
        ViewFontCluster *p=aster_reallocate(d->set->owner,r->clusters,next*sizeof(*p));if(!p)return ASTER_NOMEM;
        r->clusters=p;d->capacity=next;}
    r->clusters[r->count++]=(ViewFontCluster){.text={d->text+begin,end-begin}};return ASTER_OK;
}
AsterStatus view_fonts_require_text(ViewFonts *set,const CssComputed *style,const char *text,size_t length)
{return view_fonts_text_visibility(set,style,text,length,NULL,0);}
void view_fonts_visibility_clear(ViewFonts *set,ViewFontVisibility *v)
{if(set && v){aster_free(set->owner,v->ranges);*v=(ViewFontVisibility){0};}}
static AsterStatus hidden_range(ViewFonts *set,ViewFontVisibility *v,uint32_t begin,uint32_t end)
{
    if(v->count && v->ranges[v->count-1].end==begin){v->ranges[v->count-1].end=end;return ASTER_OK;}
    if(v->count==v->capacity){size_t next=v->capacity?v->capacity*2:8;
        if(next<v->capacity || next>SIZE_MAX/sizeof(*v->ranges))return ASTER_LIMIT;
        TextHiddenRange *p=aster_reallocate(set->owner,v->ranges,next*sizeof(*p));if(!p)return ASTER_NOMEM;
        v->ranges=p;v->capacity=next;}
    v->ranges[v->count++]=(TextHiddenRange){begin,end};return ASTER_OK;
}
AsterStatus view_fonts_text_visibility(ViewFonts *set,const CssComputed *style,const char *text,size_t length,ViewFontVisibility *visibility,uint32_t offset)
{
    if(!set || !style || (!text && length))return ASTER_INVALID;
    if(length>UINT32_MAX-offset)return ASTER_LIMIT;
    if(!set->lookup || !length || style->values[CSS_FONT_SIZE].data.number==0)return ASTER_OK;
    if(!view_fonts_needs_demand(set,style))return ASTER_OK;
    Demand d={.set=set,.text=text};AsterStatus status=aster_text_graphemes(set->text,text,length,cluster,&d);
    if(status==ASTER_OK && d.request.count){uint32_t fonts[32];size_t count;
        status=select_fonts(set,style,&d.request,false,fonts,32,&count);}
    if(visibility)for(size_t i=0;i<d.request.count && status==ASTER_OK;++i)if(d.request.clusters[i].blocked){
        AsterStringView value=d.request.clusters[i].text;uint32_t begin=offset+(uint32_t)(value.data-text);
        status=hidden_range(set,visibility,begin,begin+(uint32_t)value.length);}
    aster_free(set->owner,d.request.clusters);return status;
}
AsterStatus view_fonts_layout(ViewFonts *set,const CssComputed *style,const char *text,size_t length,const AsterTextStyle *input,AsterTextLayout **out)
{
    if(out)*out=NULL;if(!input || !out)return ASTER_INVALID;
    if(!set)return ASTER_INVALID;
    if(!set->lookup)return aster_text_layout(set->text,text,length,input,out);
    ViewFontVisibility hidden={0};uint32_t fonts[32];AsterTextStyle actual=*input;
    AsterStatus status=view_fonts_text_visibility(set,style,text,length,&hidden,0);
    if(status==ASTER_OK)status=view_fonts_select(set,style,fonts,32,&actual.font_count);
    actual.fonts=fonts;
    if(status==ASTER_OK)status=aster_text_layout_spans_hidden(set->text,text,length,&actual,NULL,0,hidden.ranges,hidden.count,out);
    view_fonts_visibility_clear(set,&hidden);return status;
}
AsterStatus view_fonts_require_metrics(void *context,const CssComputed *style)
{
    ViewFonts *set=context;if(!set || !style)return ASTER_INVALID;if(!set->lookup || style->values[CSS_FONT_SIZE].data.number==0)return ASTER_OK;
    if(!view_fonts_needs_demand(set,style))return ASTER_OK;
    ViewFontCluster space={.text={" ",1}};ViewFontRequest request={.clusters=&space,.count=1,.metrics=true};
    uint32_t fonts[32];size_t count;return select_fonts(set,style,&request,true,fonts,32,&count);
}
AsterStatus view_fonts_local_demand(void *context,const CssComputed *style,const char *text,size_t length)
{
    ViewFonts *set=context;
    if(!set || !set->local_demand || !set->lookup || !style || !length || style->values[CSS_FONT_SIZE].data.number==0)return ASTER_OK;
    if(!view_fonts_needs_demand(set,style))return ASTER_OK;
    Demand d={.set=set,.text=text,.request={.local_only=true}};
    AsterStatus status=aster_text_graphemes(set->text,text,length,cluster,&d);
    if(status==ASTER_OK && d.request.count){uint32_t fonts[32];size_t count;
        status=select_fonts(set,style,&d.request,false,fonts,32,&count);}
    aster_free(set->owner,d.request.clusters);
    return status;
}
AsterStatus view_fonts_metrics(void *opaque,const CssComputed *style,CssFontMetrics *out)
{
    ViewFonts *set=opaque; uint32_t fonts[32]; size_t count=0;
    if (!out) return ASTER_INVALID;
    AsterStatus status=select_fonts(set,style,NULL,true,fonts,32,&count); AsterFontMetrics metrics;
    if (status==ASTER_OK) status=aster_text_font_metrics(set->text,fonts[0],(float)style->values[CSS_FONT_SIZE].data.number,&metrics);
    if (status==ASTER_OK) *out=(CssFontMetrics){metrics.ex,metrics.ch,metrics.cap,metrics.ic,
        roundf(metrics.ascent)+roundf(metrics.descent)+roundf(metrics.line_height-metrics.ascent-metrics.descent)};
    return status;
}
AsterStatus view_fonts_style(ViewFonts *set,const CssComputed *style,const char *language,
    uint32_t *fonts,size_t capacity,AsterTextStyle *out)
{
    if (!out) return ASTER_INVALID;
    size_t count=0; AsterStatus status=view_fonts_select(set,style,fonts,capacity,&count); if (status!=ASTER_OK) return status;
    *out=(AsterTextStyle){.size=(float)style->values[CSS_FONT_SIZE].data.number,
        .line_height=(float)style->used_line_height,.line_height_set=true,
        .direction=style->values[CSS_DIRECTION].keyword==1 ? ASTER_DIRECTION_RTL : ASTER_DIRECTION_LTR,
        .language=language,.fonts=fonts,.font_count=count,
        .synthetic_bold=style->values[CSS_FONT_WEIGHT].data.number>=600};
    return ASTER_OK;
}
