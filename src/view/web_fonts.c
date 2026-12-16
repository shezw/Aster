/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "../resource/resource_internal.h"
#include "../resource/data_url.h"
#include "view_internal.h"
#include "web_fonts.h"
#include "font_registry.h"
#include "font_shorthand.h"
#include "document_style_internal.h"
#include "font_family.h"
#include "../text/unicode.h"
#include <math.h>
typedef struct WebFont {
    struct WebFont *next;
    ViewWebFonts *set;
    CssFontObject *object;
    HtmlBuffer folded;
    AsterResourceLoad *download;
    size_t source;
    uint64_t seen,deadline,display_started,missed_pass;
    uint32_t id,order;
    bool requested,failed,blocking,attached,explicit_load;
} WebFont;
struct ViewWebFonts {
    AsterView *view;
    WebFont *first;
    uint64_t generation,retry,revision,now,display_timer,display_due,pass_id;
    size_t count,active_downloads,download_limit,unloaded_local;
    uint32_t order;
    bool in_style,allow_local_demand,needs_rebuild;
};
static AsterStatus activate(WebFont *);
static AsterStatus schedule_display(ViewWebFonts *);
static void changed(ViewWebFonts *s)
{s->view->dirty=true;css_document_style_invalidate(s->view->styles);}
static bool remote(const char *url)
{return !strncmp(url,"http://",7) || !strncmp(url,"https://",8);}
static size_t font_download_limit(const Aster *a)
{
#if MCU_OPTIMIZE
    (void)a;
    return 1u;
#else
    return aster_memory_stats(a).limit_bytes>16u*1024u*1024u?4u:1u;
#endif
}
static bool is_local_source(const WebFont *f)
{
    if(f->download || f->id!=UINT32_MAX || f->failed)return false;
    if(f->object->binary_source)return true;
    Aster *a=f->set->view->owner;
    const HtmlBuffer *base=f->object->sheet?&f->object->sheet->base:&f->object->base;
    for(size_t k=f->source;k<f->object->face.source_count;++k){
        const CssFontSource *source=&f->object->face.sources[k];
        if(source->local)continue;
        HtmlBuffer url={0};
        AsterStringView raw={html_string(&source->value),source->value.length};
        AsterStatus inline_st=web_data_url_name(a,raw,&url);
        if(inline_st!=ASTER_NOT_FOUND){html_buffer_free(a,&url);return inline_st==ASTER_OK;}
        AsterStatus st=dom_resource_name(a,html_string(base),html_string(&source->value),&url);
        bool local=st==ASTER_OK && !remote(html_string(&url));
        html_buffer_free(a,&url);
        return local;
    }
    return false;
}
static void sync_local_demand_flag(ViewWebFonts *s)
{
    size_t local=0;
    if(s->in_style && s->allow_local_demand){
        for(WebFont *f=s->first;f;f=f->next)
            if(f->attached && f->object->face.valid && is_local_source(f))++local;
    }
    s->unloaded_local=local;
    view_fonts_set_local_demand(s->view->fonts,local!=0);
}
static void report(ViewWebFonts *s,AsterStatus status)
{if(status!=ASTER_OK && s->view->owner->task_error==ASTER_OK)s->view->owner->task_error=status;}
static void fail_load(WebFont *font)
{
    bool was_open=!font->failed && font->id==UINT32_MAX;
    font->failed=true;css_font_state(font->object,FONT_ERROR);
    if(was_open && font->set->in_style && font->set->allow_local_demand)sync_local_demand_flag(font->set);
}
static bool advance_display(WebFont *f)
{
    if(f->explicit_load || !f->requested || f->id!=UINT32_MAX || f->failed)return false;
    ViewWebFonts *s=f->set;uint64_t elapsed=s->now>=f->display_started?s->now-f->display_started:0;
    bool blocking=(f->object->face.display==CSS_FONT_BLOCK && elapsed<UINT64_C(3000000000)) ||
        (f->object->face.display==CSS_FONT_FALLBACK && elapsed<UINT64_C(100000000));
    bool changed=blocking!=f->blocking;f->blocking=blocking;
    if(f->object->face.display==CSS_FONT_FALLBACK && elapsed>=UINT64_C(3100000000)){
        fail_load(f);changed=true;
        if(f->download){aster_resource_load_release(f->download);f->download=NULL;--s->active_downloads;}
    }
    return changed;
}
static void display_tick(Aster *a,void *context)
{
    ViewWebFonts *s=context;s->display_timer=s->display_due=0;s->now=aster_now_ns(a);bool dirty=false;
    for(WebFont *f=s->first;f;f=f->next)dirty|=advance_display(f);
    if(dirty)changed(s);report(s,schedule_display(s));
}
static AsterStatus schedule_display(ViewWebFonts *s)
{
    uint64_t due=UINT64_MAX;bool needed=false;
    for(WebFont *f=s->first;f;f=f->next)if(!f->explicit_load && f->requested && f->id==UINT32_MAX && !f->failed){
        uint64_t delay=f->object->face.display==CSS_FONT_BLOCK && f->blocking?UINT64_C(3000000000):
            f->object->face.display==CSS_FONT_FALLBACK?(f->blocking?UINT64_C(100000000):UINT64_C(3100000000)):0;
        if(!delay)continue;
        uint64_t end=f->display_started>UINT64_MAX-delay?UINT64_MAX:f->display_started+delay;
        if(end<due)due=end;needed=true;
    }
    if(!needed){aster_timer_cancel(s->view->owner,s->display_timer);s->display_timer=s->display_due=0;return ASTER_OK;}
    if(s->display_timer && s->display_due<=due)return ASTER_OK;
    uint64_t timer=0,now=aster_now_ns(s->view->owner);
    AsterStatus status=aster_timer_start(s->view->owner,due>now?due-now:0,0,display_tick,s,&timer);
    if(status==ASTER_OK){aster_timer_cancel(s->view->owner,s->display_timer);s->display_timer=timer;s->display_due=due;}
    return status;
}
static void retry(Aster *a,void *context)
{
    ViewWebFonts *s=context;s->retry=0;s->now=aster_now_ns(a);
    bool invalidate=false;
    for(WebFont *f=s->first;f && !a->closed;f=f->next)if(f->requested && !f->download && f->id==UINT32_MAX && !f->failed){
        bool blocking=f->blocking;
        AsterStatus status=activate(f);
        if(status!=ASTER_OK){if(f->explicit_load)fail_load(f);report(s,status);}
        /* Waiting for the shared download slot preserves font selection,
         * metrics and ink. A display-phase change still updates the view. */
        if(status!=ASTER_OK || f->failed || f->id!=UINT32_MAX || f->blocking!=blocking)invalidate=true;
    }
    report(s,schedule_display(s));
    if(invalidate)changed(s);
}
static AsterStatus queue(ViewWebFonts *s)
{return s->retry?ASTER_OK:aster_timer_start(s->view->owner,1000000,0,retry,s,&s->retry);}
static void wake_waiting(ViewWebFonts *s)
{
    Aster *a=s->view->owner;
    if(a->closed)return;
    for(WebFont *w=s->first;w;w=w->next){
        if(w->requested && !w->download && w->id==UINT32_MAX && !w->failed){
            aster_timer_cancel(a,s->retry);s->retry=0;
            report(s,aster_timer_start(a,0,0,retry,s,&s->retry));
            return;
        }
    }
}
static AsterStatus install(WebFont *f,const char *path,const unsigned char *bytes,size_t length)
{
    /* Public text and CSS descriptors keep independent types. This bounded
     * temporary array is charged to the runtime instead of a 2 KiB stack. */
    Aster *a=f->set->view->owner;AsterFontRange *ranges=NULL;
    if(f->object->face.range_count){ranges=aster_allocate(a,f->object->face.range_count*sizeof(*ranges));if(!ranges)return ASTER_NOMEM;
        for(size_t i=0;i<f->object->face.range_count;++i)ranges[i]=(AsterFontRange){f->object->face.ranges[i].first,f->object->face.ranges[i].last};}
    AsterFontOptions options={.ranges=ranges,.range_count=f->object->face.range_count,.fallback=false};
    AsterStatus status=path?aster_text_add_font_source(f->set->view->text,path,&options,&f->id):
        aster_text_add_font_memory(f->set->view->text,bytes,length,&options,&f->id);
    aster_free(a,ranges);
    if(status==ASTER_OK){
        ++f->set->revision;
        view_fonts_invalidate_cache(f->set->view->fonts);
        if(!f->set->in_style || f->missed_pass==f->set->pass_id)f->set->needs_rebuild=true;
        css_font_state(f->object,FONT_LOADED);
        if(f->set->in_style && f->set->allow_local_demand)sync_local_demand_flag(f->set);
    }
    return status;
}
typedef struct {CssFontObject *object;bool active;} ActiveFont;
static AsterStatus active_font(CssFontObject *object,void *context)
{ActiveFont *check=context;if(check->object==object)check->active=true;return ASTER_OK;}
static void membership(WebFont *f,bool attached)
{
    if(f->attached!=attached && f->id!=UINT32_MAX){++f->set->revision;view_fonts_invalidate_cache(f->set->view->fonts);}
    f->attached=attached;
}
static void downloaded(Aster *a,const AsterResourceLoadResult *result,void *context)
{
    WebFont *f=context;ViewWebFonts *s=f->set;s->now=aster_now_ns(a);
    aster_resource_load_release(f->download);f->download=NULL;--s->active_downloads;
    advance_display(f);
    if(f->failed){wake_waiting(s);report(s,schedule_display(s));changed(s);return;}
    /* Native DOM mutation can remove/disable a rule before the next view
     * update. Do not install a stale download or report its resource error. */
    ActiveFont check={.object=f->object};AsterStatus status=css_fonts_visit(s->view->styles,active_font,&check);
    if(status!=ASTER_OK){if(f->explicit_load)fail_load(f);wake_waiting(s);report(s,status);changed(s);return;}
    membership(f,check.active);
    if(!check.active && !f->explicit_load){fail_load(f);wake_waiting(s);changed(s);return;}
    status=result->status;
    if(status==ASTER_BUSY){status=queue(s);report(s,status);if(status!=ASTER_OK)changed(s);return;}
    bool install_limit=false;
    if(status==ASTER_OK){status=install(f,NULL,result->data,result->length);install_limit=status==ASTER_LIMIT;}
    if(status==ASTER_NOMEM || install_limit){
        if(install_limit || f->explicit_load)fail_load(f);wake_waiting(s);report(s,status);changed(s);return;
    }
    /* A transfer-size limit rejects this source, just like corrupt data; it
     * must not trigger unbounded downloads of the same oversized file. */
    if(status!=ASTER_OK){++f->source;f->deadline=0;status=activate(f);}
    if(status!=ASTER_OK && f->explicit_load)fail_load(f);
    if(!a->closed){wake_waiting(s);report(s,status);report(s,schedule_display(s));changed(s);}
}
static AsterStatus activate(WebFont *f)
{
    ViewWebFonts *s=f->set;Aster *a=s->view->owner;
    if(f->download || f->id!=UINT32_MAX || f->failed)return ASTER_OK;
    if(!f->requested){
        f->requested=true;f->display_started=s->now;css_font_state(f->object,FONT_LOADING);
    }
    advance_display(f);if(f->failed)return ASTER_OK;
    if(f->object->binary_source){
        AsterStatus status=install(f,NULL,(const unsigned char *)f->object->binary.data,f->object->binary.length);
        if(status!=ASTER_OK)fail_load(f);
        return status==ASTER_NOMEM || status==ASTER_LIMIT?status:ASTER_OK;
    }
    const HtmlBuffer *base=f->object->sheet?&f->object->sheet->base:&f->object->base;
    for(;f->source<f->object->face.source_count;++f->source,f->deadline=0){
        CssFontSource *source=&f->object->face.sources[f->source];
        /* There is no platform installed-font database in Aster. local()
         * currently follows the unavailable-source path to the next URL. */
        if(source->local)continue;
        HtmlBuffer url={0};
        AsterStringView raw={html_string(&source->value),source->value.length};
        AsterStatus status=web_data_url_name(a,raw,&url);
        if(status!=ASTER_NOT_FOUND){
            if(status==ASTER_OK){
                HtmlBuffer bytes={0};AsterStringView type={0};
                status=web_data_url_decode(a,html_string(&url),&bytes,&type);
                if(status==ASTER_OK && bytes.length>s->download_limit)status=ASTER_CORRUPT;
                if(status==ASTER_OK)status=bytes.length?install(f,NULL,(const unsigned char *)bytes.data,bytes.length):ASTER_CORRUPT;
                html_buffer_free(a,&bytes);
            }
        }else{
            status=dom_resource_name(a,html_string(base),html_string(&source->value),&url);
            if(status==ASTER_OK && remote(html_string(&url))){
                /* Optional never delays the first paint for remote fonts. There
                 * is no shared download cache; try only synchronous sources. */
                if(!f->explicit_load && f->object->face.display==CSS_FONT_OPTIONAL){html_buffer_free(a,&url);continue;}
                uint64_t now=aster_now_ns(a);if(!f->deadline)f->deadline=now>UINT64_MAX-UINT64_C(15000000000)?UINT64_MAX:now+UINT64_C(15000000000);
                if(now>=f->deadline)status=ASTER_TIMEOUT;
                else if(s->active_downloads>=font_download_limit(a))status=ASTER_BUSY;
                else {AsterResourceLoadOptions options={.url=html_string(&url),.referrer=html_string(base),
                        .max_bytes=s->download_limit,.timeout_ns=f->deadline-now,.remote_initiator=remote(html_string(base))};
                    status=dom_load_subresource(s->view->document,&options,"css",downloaded,f,&f->download);
                    if(status==ASTER_OK)++s->active_downloads;
                    else if(status==ASTER_LIMIT)status=ASTER_BUSY;}
            }else if(status==ASTER_OK){
                size_t end=strcspn(html_string(&url),"?#");url.data[end]=0;status=install(f,url.data,NULL,0);
            }
        }
        html_buffer_free(a,&url);
        if(status==ASTER_NOMEM || status==ASTER_LIMIT)return status;
        if(status==ASTER_BUSY){status=queue(s);return status==ASTER_OK?schedule_display(s):status;}
        if(status==ASTER_OK)return schedule_display(s);
        /* Missing/corrupt/unsupported/denied sources follow the declared list. */
    }
    fail_load(f);return schedule_display(s);
}
static double clamp(double value,const double range[2])
{return fmin(fmax(value,range[0]),range[1]);}
static void rank(const CssFontFace *f,double weight,ViewFontStyle style,double angle,double out[3])
{
    double stretch=clamp(100,f->stretch);out[0]=stretch<=100?100-stretch:1000+stretch-100;
    out[1]=view_font_style_distance(style,angle,(ViewFontStyle)f->style,clamp(style==VIEW_FONT_NORMAL?0:style==VIEW_FONT_ITALIC?14:angle,f->angle));
    out[2]=view_font_weight_distance(weight,clamp(weight,f->weight));
}
static int compare(const double a[3],const double b[3])
{for(unsigned i=0;i<3;++i)if(a[i]!=b[i])return a[i]<b[i]?-1:1;return 0;}
static bool matches(const WebFont *f,AsterStringView family)
{return f->attached && f->object->face.valid && f->folded.length==family.length && !memcmp(html_string(&f->folded),family.data,family.length);}
static bool in_range(const CssFontFace *face,uint32_t cp)
{
    if(!face->range_count)return true;
    for(size_t i=0;i<face->range_count;++i)if(cp>=face->ranges[i].first && cp<=face->ranges[i].last)return true;
    return false;
}
static void range_match(const CssFontFace *face,AsterStringView text,bool *any,bool *all)
{
    *any=false;*all=true;
    for(size_t at=0;at<text.length;){uint32_t cp;
        at+=aster_text_decode((const unsigned char *)text.data+at,text.length-at,&cp);
        if(aster_text_ignorable(cp))continue;
        bool allowed=in_range(face,cp);*any|=allowed;*all&=allowed;
    }
}
static uint64_t face_order(const WebFont *font)
{
    uint32_t layer=font->object->connected?font->object->layer:UINT32_MAX;
    return ((uint64_t)layer<<32)|font->order;
}
static AsterStatus lookup(void *context,AsterStringView family,double weight,ViewFontStyle style,double angle,
    ViewFontRequest *request,bool metrics,uint32_t *out,size_t capacity,size_t *count,bool *declared)
{
    ViewWebFonts *s=context;*count=0;*declared=false;double best[3]={INFINITY,INFINITY,INFINITY};
    for(WebFont *f=s->first;f;f=f->next)if(matches(f,family)){
        *declared=true;double value[3];rank(&f->object->face,weight,style,angle,value);if(compare(value,best)<0)memcpy(best,value,sizeof(best));}
    /* Later matching rules take precedence per character; retain all matching
     * faces so disjoint unicode-range declarations form one composite font. */
    uint64_t before=UINT64_MAX;
    for(;;){WebFont *next=NULL;
        for(WebFont *f=s->first;f;f=f->next)if(face_order(f)<before && (!next || face_order(f)>face_order(next)) && matches(f,family)){
            double value[3];rank(&f->object->face,weight,style,angle,value);if(!compare(value,best))next=f;}
        if(!next)break;before=face_order(next);if(metrics && !in_range(&next->object->face,0x20))continue;
        bool needed=false;
        if(request)for(size_t i=0;i<request->count;++i)if(!request->clusters[i].resolved){bool any,all;
            range_match(&next->object->face,request->clusters[i].text,&any,&all);needed|=any;}
        bool local_only=request && request->local_only;
        bool should_activate=needed && (!local_only || is_local_source(next));
        if(!should_activate && !local_only && s->in_style && next->id==UINT32_MAX && !next->failed)
            next->missed_pass=s->pass_id;
        AsterStatus status=should_activate?activate(next):ASTER_OK;if(status!=ASTER_OK)return status;
        if(next->id!=UINT32_MAX){
            if(*count==capacity)return ASTER_LIMIT;out[(*count)++]=next->id;
            if(request){status=view_fonts_resolve_clusters(s->view->fonts,next->id,request);if(status!=ASTER_OK)return status;}
        }else if(request && needed && !local_only && !next->failed){
            /* Keep later downloadable fallbacks idle while this earlier
             * candidate can cover the whole cluster. Recheck its cmap after
             * loading; a missing glyph will then demand the next candidate. */
            for(size_t i=0;i<request->count;++i)if(!request->clusters[i].resolved){bool any,all;
                range_match(&next->object->face,request->clusters[i].text,&any,&all);if(all){request->clusters[i].resolved=true;
                    request->clusters[i].blocked=next->blocking && !request->metrics;}}
        }
    }
    return ASTER_OK;
}
static void release(WebFont *f)
{
    ViewWebFonts *s=f->set;Aster *a=s->view->owner;
    if(f->download){aster_resource_load_release(f->download);--s->active_downloads;}
    if(f->object->state==FONT_LOADING)css_font_state(f->object,FONT_ERROR);
    if(f->id!=UINT32_MAX && !a->closed)report(s,aster_text_remove_font(s->view->text,f->id));
    css_font_release(f->object);html_buffer_free(a,&f->folded);aster_free(a,f);--s->count;
}
static AsterStatus resource(ViewWebFonts *s,CssFontObject *object,WebFont **out)
{
    for(WebFont *f=s->first;f;f=f->next)if(f->object==object){*out=f;return ASTER_OK;}
    if(s->count>=256)return ASTER_LIMIT;
    Aster *a=s->view->owner;WebFont *f=aster_allocate(a,sizeof(*f));if(!f)return ASTER_NOMEM;
    *f=(WebFont){.set=s,.object=object,.id=UINT32_MAX,.failed=object->state==FONT_ERROR};
    AsterStatus status=view_font_fold(a,(AsterStringView){html_string(&object->face.family),object->face.family.length},&f->folded);
    if(status!=ASTER_OK){html_buffer_free(a,&f->folded);aster_free(a,f);return status;}
    css_font_retain(object);++s->count;f->next=s->first;s->first=f;*out=f;return ASTER_OK;
}
static AsterStatus visit(CssFontObject *object,void *context)
{
    ViewWebFonts *s=context;WebFont *f=NULL;AsterStatus status=resource(s,object,&f);
    if(status==ASTER_OK){f->seen=s->generation;f->order=s->order++;membership(f,true);}
    return status;
}
AsterStatus view_font_request(void *opaque,CssFontObject *object)
{
    AsterView *view=opaque;ViewWebFonts *s=view->web_fonts;WebFont *f=NULL;ActiveFont check={.object=object};
    AsterStatus status=css_fonts_visit(view->styles,active_font,&check);
    if(status==ASTER_OK)status=resource(s,object,&f);
    if(status==ASTER_OK){
        f->explicit_load=true;s->now=aster_now_ns(view->owner);
        if(!f->requested){f->requested=true;f->display_started=s->now;css_font_state(object,FONT_LOADING);}
        membership(f,check.active);status=queue(s);changed(s);
    }
    return status;
}
typedef struct {ViewWebFonts *set;WebFont **entries;size_t count,capacity;} FontCandidates;
static AsterStatus candidate(CssFontObject *object,void *opaque)
{
    FontCandidates *c=opaque;
    if(c->count==c->capacity){
        size_t next=c->capacity?2*c->capacity:8;
        if(next>SIZE_MAX/sizeof(*c->entries))return ASTER_LIMIT;
        WebFont **items=aster_reallocate(c->set->view->owner,c->entries,next*sizeof(*items));
        if(!items)return ASTER_NOMEM;c->entries=items;c->capacity=next;
    }
    WebFont *f;AsterStatus status=resource(c->set,object,&f);
    if(status==ASTER_OK)c->entries[c->count++]=f;
    return status;
}
AsterStatus view_font_match(void *opaque,AsterStringView shorthand,AsterStringView text,CssFontVisitor visitor,void *context)
{
    AsterView *v=opaque;CssComputed *style=NULL;
    AsterStatus status=css_canvas_font(v->owner,shorthand,NULL,v->styles->initial,&v->styles->environment,&style);
    if(status!=ASTER_OK)return status;
    ViewFontFamilyCache cache={0};ViewFontFamilies *families=NULL;
    status=view_font_families(v->owner,&cache,css_computed_text(style,CSS_FONT_FAMILY),&families);
    FontCandidates c={.set=v->web_fonts};
    if(status==ASTER_OK)status=css_fonts_visit(v->styles,candidate,&c);
    const CssComputedValue *slant=&style->values[CSS_FONT_STYLE];
    ViewFontStyle wanted=slant->kind==CSS_COMPUTED_NUMBER || css_computed_keyword(style,CSS_FONT_STYLE,"oblique")?VIEW_FONT_OBLIQUE:
        css_computed_keyword(style,CSS_FONT_STYLE,"italic")?VIEW_FONT_ITALIC:VIEW_FONT_NORMAL;
    double angle=slant->kind==CSS_COMPUTED_NUMBER?slant->data.number:14,weight=style->values[CSS_FONT_WEIGHT].data.number;
    for(size_t n=0;status==ASTER_OK && n<families->count;++n){
        ViewFontFamily part=families->families[n];if(part.generic)continue;
        const char *name=html_string(&families->names)+part.offset;double best[3]={INFINITY,INFINITY,INFINITY};
        for(unsigned pass=0;pass<2;++pass)for(size_t j=0;j<c.count && status==ASTER_OK;++j){
            WebFont *f=c.entries[j];if(!f || f->folded.length!=part.length || memcmp(html_string(&f->folded),name,part.length))continue;
            double value[3];rank(&f->object->face,weight,wanted,angle,value);
            if(!pass){if(compare(value,best)<0)memcpy(best,value,sizeof(best));continue;}
            if(compare(value,best))continue;
            for(size_t at=0;at<text.length;){
                uint32_t cp;at+=aster_text_decode((const unsigned char *)text.data+at,text.length-at,&cp);
                if(in_range(&f->object->face,cp)){status=visitor(f->object,context);break;}
            }
            c.entries[j]=NULL;
        }
    }
    aster_free(v->owner,c.entries);view_font_families_release(families);view_font_families_clear(&cache);css_computed_destroy(style);return status;
}
AsterStatus view_web_fonts_create(AsterView *v,size_t limit,ViewWebFonts **out)
{
    ViewWebFonts *s=aster_allocate(v->owner,sizeof(*s));if(!s)return ASTER_NOMEM;
    *s=(ViewWebFonts){.view=v,.download_limit=limit?limit:2u*1024u*1024u};*out=s;
    return ASTER_OK;
}
static bool has_pending(void *context,AsterStringView folded)
{
    ViewWebFonts *s=context;
    for(WebFont *f=s->first;f;f=f->next)
        if(f->id==UINT32_MAX && !f->failed && matches(f,folded))return true;
    return false;
}
AsterStatus view_web_fonts_sync(ViewWebFonts *s)
{
    ++s->generation;s->order=0;s->now=aster_now_ns(s->view->owner);
    AsterStatus status=css_fonts_visit(s->view->styles,visit,s);if(status!=ASTER_OK)return status;
    for(WebFont **p=&s->first;*p;){
        WebFont *f=*p;
        if(f->seen!=s->generation){
            membership(f,false);
            if((!f->explicit_load || f->object->state!=FONT_LOADING) && f->object->references==1){
                if(f->id!=UINT32_MAX)view_text_image_cache_clear(s->view);
                *p=f->next;release(f);continue;
            }
        }
        p=&f->next;
    }
    for(WebFont *f=s->first;f;f=f->next)if(advance_display(f))changed(s);
    view_fonts_set_lookup(s->view->fonts,s->count?lookup:NULL,s);
    view_fonts_set_pending(s->view->fonts,s->count?has_pending:NULL);
    return schedule_display(s);
}
void view_web_fonts_begin_pass(ViewWebFonts *s,bool allow_local_demand)
{
    if(!s)return;
    ++s->pass_id;
    s->in_style=true;
    s->allow_local_demand=allow_local_demand;
    s->needs_rebuild=false;
    sync_local_demand_flag(s);
}
void view_web_fonts_end_style(ViewWebFonts *s)
{
    if(!s)return;
    s->in_style=false;
    s->allow_local_demand=false;
    s->unloaded_local=0;
    view_fonts_set_local_demand(s->view->fonts,false);
}
bool view_web_fonts_needs_rebuild(const ViewWebFonts *s) {return s && s->needs_rebuild;}
uint64_t view_web_fonts_revision(const ViewWebFonts *s) {return s?s->revision:0;}
void view_web_fonts_destroy(ViewWebFonts *s)
{
    if(!s)return;view_fonts_set_lookup(s->view->fonts,NULL,NULL);aster_timer_cancel(s->view->owner,s->retry);
    aster_timer_cancel(s->view->owner,s->display_timer);
    while(s->first){WebFont *f=s->first;s->first=f->next;release(f);}aster_free(s->view->owner,s);
}
