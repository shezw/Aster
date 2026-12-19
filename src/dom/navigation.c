/* Aster | A S T E R | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "dom_internal.h"
#include "../resource/web_url.h"
#include "../resource/resource_internal.h"
#if ENABLE_IFRAME
#include "iframe.h"
#endif

typedef struct {
    size_t refs;
    char *address,*referrer;
    AsterReferrerPolicy policy;
} HistoryDocument;
typedef struct HistoryEntry {
    struct HistoryEntry *prev,*next;
    HistoryDocument *group;
    char *address_override;
    uint8_t *state;
    size_t state_size;
    double x,y;
    bool has_fragment,manual_scroll;
    char fragment[];
} HistoryEntry;
typedef struct HistoryMove {
    struct HistoryMove *next;
    int32_t delta;
} HistoryMove;
typedef struct HashNotice {
    struct HashNotice *next;
    AsterDeferred task;
    AsterDocument *document;
    char *before,*after;
} HashNotice;
typedef struct DomHistory {
    HistoryEntry *current,*requested;
    bool restore_position;
    uint32_t length;
    HistoryMove *moves,*tail;
    AsterDeferred traversal;
    HashNotice *notices;
    uint64_t serial, state_revision;
} DomHistory;

static AsterNode *next_node(AsterNode *n,AsterNode *root)
{
    if(n->first)return n->first;
    while(n!=root&&!n->next)n=n->parent;
    return n==root?NULL:n->next;
}
static bool equal(AsterStringView s,const char *p,size_t n)
{return s.length==n && !memcmp(s.data,p,n);}
static bool keyword(AsterStringView s,const char *p)
{
    if(s.length!=strlen(p))return false;
    for(size_t i=0;i<s.length;++i)if(html_lower((unsigned char)s.data[i])!=(unsigned char)p[i])return false;
    return true;
}
/* ID wins over named anchors even if the named anchor is earlier in tree order. */
AsterNode *dom_fragment_element(AsterDocument *d,const char *p,size_t size)
{
    if(!size)return NULL;
    AsterNode *named=NULL;
    for(AsterNode *n=d->root->first;n;n=next_node(n,d->root)){
        if(n->type!=ASTER_NODE_ELEMENT)continue;
        if(equal(dom_control_attr(n,"id",NULL),p,size))return n;
        if(!named && dom_is(n,"a") && equal(dom_control_attr(n,"name",NULL),p,size))named=n;
    }
    return named;
}
static int digit(unsigned c)
{
    if(c>='0' && c<='9')return (int)(c-'0');
    c=html_lower(c);
    return c>='a' && c<='f'?(int)(c-'a'+10):-1;
}
/* Decode the byte sequence as UTF-8, replacing maximal ill-formed subparts. */
static bool decode_utf8(Aster *a,HtmlBuffer *out,const HtmlBuffer *bytes)
{
    for(size_t i=0;i<bytes->length;){
        size_t start=i;unsigned lead=(unsigned char)bytes->data[i++];
        if(lead<128){if(!html_buffer_append(a,out,bytes->data+start,1))return false;continue;}
        unsigned count=lead>=0xc2&&lead<=0xdf?1:lead>=0xe0&&lead<=0xef?2:lead>=0xf0&&lead<=0xf4?3:0;
        unsigned low=lead==0xe0?0xa0:lead==0xf0?0x90:0x80;
        unsigned high=lead==0xed?0x9f:lead==0xf4?0x8f:0xbf;
        unsigned used=0;
        while(used<count && i<bytes->length){
            unsigned b=(unsigned char)bytes->data[i];
            if(b<low || b>high)break;
            ++i;++used;low=0x80;high=0xbf;
        }
        if(!count || used!=count){if(!html_buffer_cp(a,out,0xfffd))return false;}
        else if(!html_buffer_append(a,out,bytes->data+start,i-start))return false;
    }
    return true;
}
static AsterStatus target(AsterDocument *d,const char *fragment,AsterNode **element,bool *top,HtmlBuffer *name)
{
    size_t length=fragment?strlen(fragment):0;
    *top=fragment && !length;
    *element=dom_fragment_element(d,fragment,length);
    if(!*element && length && strchr(fragment,'%')){
        HtmlBuffer decoded={0};
        for(size_t i=0;i<length;++i){
            char c=fragment[i];
            if(c=='%' && i+2<length){
                int a=digit((unsigned char)fragment[i+1]),b=digit((unsigned char)fragment[i+2]);
                if(a>=0&&b>=0){c=(char)((a<<4)|b);i+=2;}
            }
            if(!html_buffer_append(d->owner,&decoded,&c,1)){
                html_buffer_free(d->owner,&decoded);return ASTER_NOMEM;
            }
        }
        bool ok=decode_utf8(d->owner,name,&decoded);
        html_buffer_free(d->owner,&decoded);
        if(!ok)return ASTER_NOMEM;
        *element=dom_fragment_element(d,html_string(name),name->length);
    }
    else if(length&&!html_buffer_append(d->owner,name,fragment,length))return ASTER_NOMEM;
    if(!*element && fragment)*top=*top || keyword((AsterStringView){html_string(name),name->length},"top");
    return ASTER_OK;
}
static void install_target(AsterDocument *d,HtmlBuffer *name)
{
    html_buffer_free(d->owner,&d->fragment);d->fragment=*name;dom_changed(d);
}
static HistoryDocument *new_group(Aster *a,const char *url)
{
    HistoryDocument *group=aster_allocate(a,sizeof(*group));
    if(!group)return NULL;
    *group=(HistoryDocument){0};
    size_t n=strcspn(url,"#");group->address=aster_allocate(a,n+1);
    if(!group->address){aster_free(a,group);return NULL;}
    memcpy(group->address,url,n);group->address[n]=0;group->refs=1;return group;
}
static void drop_group(Aster *a,HistoryDocument *g)
{ if(!--g->refs){aster_free(a,g->referrer);aster_free(a,g->address);aster_free(a,g);} }
static void drop_entry(Aster *a,DomHistory *h,HistoryEntry *entry)
{
    if(h->requested==entry)h->requested=NULL;
    aster_free(a,entry->state);aster_free(a,entry->address_override);
    drop_group(a,entry->group);aster_free(a,entry);
}
static const char *entry_address(const HistoryEntry *entry)
{return entry->address_override?entry->address_override:entry->group->address;}
static char *copy_address(Aster *a,const char *url)
{
    size_t n=strcspn(url,"#");
    char *copy=aster_allocate(a,n+1);
    if(copy){memcpy(copy,url,n);copy[n]=0;}
    return copy;
}
static HistoryEntry *new_entry(Aster *a,HistoryDocument *group,const char *address,const char *fragment)
{
    size_t size=fragment?strlen(fragment):0;
    if(size>=SIZE_MAX-sizeof(HistoryEntry))return NULL;
    HistoryEntry *entry=aster_allocate(a,sizeof(*entry)+size+1);
    if(entry){
        *entry=(HistoryEntry){.group=group,.has_fragment=fragment!=NULL};
        if(address && strcmp(address,group->address)){
            entry->address_override=copy_address(a,address);
            if(!entry->address_override){aster_free(a,entry);return NULL;}
        }
        ++group->refs;memcpy(entry->fragment,fragment?fragment:"",size+1);
    }
    return entry;
}
static DomHistory *history(AsterDocument *d)
{
    if(d->history)return d->history;
    DomHistory *h=aster_allocate(d->owner,sizeof(*h));if(!h)return NULL;
    HistoryDocument *group=new_group(d->owner,d->address?d->address:"about:blank");
    if(!group){aster_free(d->owner,h);return NULL;}
    HistoryEntry *entry=new_entry(d->owner,group,NULL,d->fragment.length?html_string(&d->fragment):NULL);
    drop_group(d->owner,group);
    if(!entry){aster_free(d->owner,h);return NULL;}
    *h=(DomHistory){.current=entry,.length=1};d->history=h;return h;
}
uint32_t dom_history_length(const AsterDocument *d)
{return d->history?d->history->length:1;}
static AsterStatus entry_url(AsterDocument *d,const HistoryEntry *e,char **out)
{
    const char *url=e?entry_address(e):d->address?d->address:"about:blank";
    size_t base=strlen(url),tail=e&&e->has_fragment?strlen(e->fragment)+1:0;
    if(tail>=SIZE_MAX-base)return ASTER_LIMIT;
    *out=aster_allocate(d->owner,base+tail+1);
    if(!*out)return ASTER_NOMEM;
    memcpy(*out,url,base+1);
    if(tail){(*out)[base]='#';memcpy(*out+base+1,e->fragment,tail);}
    return ASTER_OK;
}
static void free_notice(Aster *a,HashNotice *n)
{
    aster_free(a,n->before);aster_free(a,n->after);aster_free(a,n);
}
static void hash_change(Aster *a,void *context)
{
    HashNotice *n=context;AsterDocument *d=n->document;
    HashNotice **slot=&d->history->notices;
    while(*slot!=n)slot=&(*slot)->next;
    *slot=n->next;
    DomUIEvent event={.kind=DOM_UI_HASH_CHANGE,.old_url={n->before,strlen(n->before)},.new_url=n->after};
    if(d->script_ui_event)d->script_ui_event(d->script,NULL,"hashchange",&event,NULL);
    free_notice(a,n);
}
static AsterStatus queue_notice(AsterDocument *d,const HistoryEntry *old,const HistoryEntry *next)
{
    if(!d->script_ui_event)return ASTER_OK;
    HashNotice *n=aster_allocate(d->owner,sizeof(*n));if(!n)return ASTER_NOMEM;
    *n=(HashNotice){.document=d,.next=d->history->notices};
    AsterStatus status=entry_url(d,old,&n->before);
    if(status==ASTER_OK)status=entry_url(d,next,&n->after);
    if(status==ASTER_OK)status=aster_defer(d->owner,&n->task,hash_change,n);
    if(status==ASTER_OK)d->history->notices=n;else free_notice(d->owner,n);
    return status;
}
static AsterStatus pop_state(AsterDocument *d,bool checkpoints)
{
    DomUIEvent e={.kind=DOM_UI_POP_STATE,.script_initiated=!checkpoints};
    return d->script_ui_event?d->script_ui_event(d->script,NULL,"popstate",&e,NULL):ASTER_OK;
}
static void cancel_tasks(AsterDocument *d,DomHistory *h)
{
    aster_deferred_cancel(d->owner,&h->traversal);
    while(h->notices){
        HashNotice *n=h->notices;h->notices=n->next;
        aster_deferred_cancel(d->owner,&n->task);free_notice(d->owner,n);
    }
    while(h->moves){HistoryMove *m=h->moves;h->moves=m->next;aster_free(d->owner,m);}
    h->tail=NULL;
}
void dom_history_destroy(AsterDocument *d)
{
    DomHistory *h=d->history;if(!h)return;
    cancel_tasks(d,h);
    HistoryEntry *entry=h->current;while(entry->prev)entry=entry->prev;
    while(entry){HistoryEntry *next=entry->next;drop_entry(d->owner,h,entry);entry=next;}
    aster_free(d->owner,h);d->history=NULL;
}
static void save_position(AsterDocument *d,HistoryEntry *e)
{
    if(d->view_history_position)d->view_history_position(d->view,&e->x,&e->y);
}
static void commit_entry(Aster *a,DomHistory *h,HistoryEntry *entry,bool replace)
{
    HistoryEntry *old=h->current;
    if(entry->group==old->group)entry->manual_scroll=old->manual_scroll;
    if(replace){
        entry->next=old->next;entry->prev=old->prev;
        if(entry->next)entry->next->prev=entry;
        if(entry->prev)entry->prev->next=entry;
        drop_entry(a,h,old);
    }else{
        while(old->next){
            HistoryEntry *discard=old->next;old->next=discard->next;
            drop_entry(a,h,discard);--h->length;
        }
        old->next=entry;entry->prev=old;++h->length;
    }
    h->current=entry;++h->state_revision;
}
const uint8_t *dom_history_state(const AsterDocument *d,size_t *size,uint64_t *revision)
{
    DomHistory *h=d->history;
    *revision=h?h->state_revision:0;*size=h?h->current->state_size:0;
    return h?h->current->state:NULL;
}
bool dom_history_manual_scroll(const AsterDocument *d)
{return d->history && d->history->current->manual_scroll;}
AsterStatus dom_history_set_manual_scroll(AsterDocument *d,bool manual)
{
    DomHistory *h=history(d);if(!h)return ASTER_NOMEM;
    h->current->manual_scroll=manual;return ASTER_OK;
}
AsterStatus dom_history_update(AsterDocument *d,bool replace,const char *url,
                               const uint8_t *state,size_t size)
{
    if(d->owner->closed)return ASTER_CLOSED;
    DomHistory *h=history(d);if(!h)return ASTER_NOMEM;
    if(!replace && h->length==UINT32_MAX)return ASTER_LIMIT;
    HistoryEntry *old=h->current;
    const char *hash=url?strchr(url,'#'):NULL;
    const char *fragment=url?(hash?hash+1:NULL):(old->has_fragment?old->fragment:NULL);
    char *address=url?copy_address(d->owner,url):NULL;
    if(url && !address)return ASTER_NOMEM;
    HistoryEntry *entry=new_entry(d->owner,old->group,address?address:entry_address(old),fragment);
    if(!entry){aster_free(d->owner,address);return ASTER_NOMEM;}
    entry->state=aster_allocate(d->owner,size);
    if(!entry->state){drop_entry(d->owner,h,entry);aster_free(d->owner,address);return ASTER_NOMEM;}
    if(!replace)save_position(d,old);
    memcpy(entry->state,state,size);entry->state_size=size;
    entry->x=old->x;entry->y=old->y;
    commit_entry(d->owner,h,entry,replace);
    if(address){aster_free(d->owner,d->address);d->address=address;}
    ++h->serial;
    return ASTER_OK;
}
static AsterStatus fragment_nav(AsterDocument *d,const char *fragment,bool initial,bool replace,bool checkpoints)
{
    DomHistory *h=history(d);if(!h)return ASTER_NOMEM;
    HistoryEntry *old=h->current,*entry=NULL;
    bool same=old->has_fragment && !strcmp(old->fragment,fragment);
    if(!same){
        if(!initial && !replace && h->length==UINT32_MAX)return ASTER_LIMIT;
        entry=new_entry(d->owner,old->group,entry_address(old),fragment);if(!entry)return ASTER_NOMEM;
    }
    if(!initial)save_position(d,old);
    AsterNode *node=NULL;bool top=false;HtmlBuffer name={0};
    AsterStatus status=target(d,fragment,&node,&top,&name);
    if(status==ASTER_OK && entry && !initial)status=queue_notice(d,old,entry);
    if(status!=ASTER_OK){if(entry)drop_entry(d->owner,h,entry);html_buffer_free(d->owner,&name);return status;}
    if(!initial)h->restore_position=false;
    install_target(d,&name);
    if(entry)commit_entry(d->owner,h,entry,initial || replace);
    uint64_t serial=++h->serial;
    if(node)status=aster_node_retain(node);
    if(status!=ASTER_OK)return status;
    if(!same && !initial)status=pop_state(d,checkpoints);
    if(status==ASTER_OK && serial==h->serial)status=dom_details_reveal(node);
    if(status==ASTER_OK && serial==h->serial && d->view_fragment && (node||top))
        status=d->view_fragment(d->view,node);
    aster_node_release(node);return status;
}
AsterStatus aster_document_scroll_to_fragment(AsterDocument *d,const char *encoded)
{
    if(!d || !encoded)return ASTER_INVALID;
    if(d->owner->closed)return ASTER_CLOSED;
    return fragment_nav(d,encoded,true,true,false);
}
void aster_document_set_navigation_host(AsterDocument *d,const AsterNavigationHost *host)
{
    if(d)d->navigation_host=host?*host:(AsterNavigationHost){0};
}
void dom_notify_activation(AsterDocument *d)
{
    d->ever_activated=true;
    d->history_activation=true;
    if(d->next_close_group && d->allowed_close_groups<SIZE_MAX)++d->allowed_close_groups;
    d->next_close_group=false;
    const uint64_t duration=UINT64_C(5000000000);
    uint64_t now=aster_now_ns(d->owner);
    d->activation_expires=now>UINT64_MAX-duration?UINT64_MAX:now+duration;
}
bool dom_transient_activation(const AsterDocument *d)
{
    return d && d->activation_expires && aster_now_ns(d->owner)<d->activation_expires;
}
bool aster_document_consume_user_activation(AsterDocument *d)
{
    if(!dom_transient_activation(d))return false;
    d->activation_expires=0;
    return true;
}
static bool current_target(AsterStringView name)
{
    return !name.length || keyword(name,"_self") || keyword(name,"_parent") || keyword(name,"_top");
}
static bool rel_token(AsterStringView rel,const char *word)
{
    for(size_t i=0;i<rel.length;){
        while(i<rel.length && html_space((unsigned char)rel.data[i]))++i;
        size_t start=i;
        while(i<rel.length && !html_space((unsigned char)rel.data[i]))++i;
        if(keyword((AsterStringView){rel.data+start,i-start},word))return true;
    }
    return false;
}
void aster_document_set_window_host(AsterDocument *d,const AsterWindowHost *host)
{
    if(d)d->window_host=host?*host:(AsterWindowHost){0};
}
AsterStatus dom_navigation_source(AsterDocument *d,const char *url,bool remote,AsterResourceLoadOptions *source)
{
    bool from_remote=!strncmp(html_string(&d->source_path),"https://",8)||!strncmp(html_string(&d->source_path),"http://",7);
    if(remote && (!d->owner->config.policy.network||!d->owner->config.policy.remote_resources))return ASTER_DENIED;
    if(!remote && url && strcmp(url,"about:blank")
#if ENABLE_IFRAME
       && !((d->iframes || d->host_iframe) && !strncmp(url,"data:",5))
#endif
       && (!d->owner->config.policy.local_files||(from_remote&&!d->owner->config.policy.remote_to_local)))return ASTER_DENIED;
    const char *base=d->address && !strcmp(d->address,"about:blank")?dom_resource_path(d):d->address;
    *source=(AsterResourceLoadOptions){.url=url,.base=base,.remote_initiator=from_remote,
        .referrer=base,.referrer_policy=d->outgoing_policy};
    return ASTER_OK;
}
static AsterStatus request_navigation(AsterDocument *d,const char *url,bool remote,AsterStringView name,
                                      AsterNode *element,const HistoryDocument *history,bool noreferrer)
{
    AsterResourceLoadOptions source;
    AsterStatus allowed=dom_navigation_source(d,url,remote,&source);
    if(allowed!=ASTER_OK)return allowed;
    AsterStringView rel=element?dom_control_attr(element,"rel",NULL):(AsterStringView){0};
    noreferrer|=rel_token(rel,"noreferrer");
    if(history){source.referrer=history->referrer;source.referrer_policy=history->policy;}
    if(dom_is(element,"a") || dom_is(element,"area")){
        AsterStringView attr=dom_control_attr(element,"referrerpolicy",NULL);
        AsterReferrerPolicy policy=resource_referrer_policy(attr.data,attr.length);
        if(policy!=ASTER_REFERRER_DEFAULT)source.referrer_policy=policy;
    }
    if(noreferrer)source.referrer_policy=ASTER_REFERRER_NONE;
#if ENABLE_IFRAME
    {
        AsterStatus iframe_st=ASTER_OK;
        if(dom_iframe_route_navigation(d,url,remote,name,element,noreferrer,&iframe_st))
            return iframe_st;
    }
#endif
    if(current_target(name)){
        AsterStatus st=d->navigation?d->navigation(d->navigation_context,&source):ASTER_OK;
        if(st==ASTER_OK){
            d->queued_replace=d->replace_navigation;d->queued_reload=false;
            if(d->history)d->history->requested=NULL;
        }
        return st;
    }
    if(!d->navigation_host.open)return ASTER_OK;
    AsterTargetNavigation target_request={.source=source,.target=name,.noreferrer=noreferrer,
        .noopener=noreferrer || rel_token(rel,"noopener") || (keyword(name,"_blank") && !rel_token(rel,"opener"))};
    return d->navigation_host.open(d->navigation_host.context,&target_request);
}
AsterStatus dom_request_navigation(AsterDocument *d,const char *url,bool remote,AsterStringView name,AsterNode *element)
{return request_navigation(d,url,remote,name,element,NULL,false);}

static void traverse(Aster *owner,void *context)
{
    AsterDocument *d=context;DomHistory *h=d->history;HistoryMove *move=h->moves;
    h->moves=move->next;if(!h->moves)h->tail=NULL;
    int32_t delta=move->delta;aster_free(owner,move);
    if(h->moves)(void)aster_defer(owner,&h->traversal,traverse,d);
    HistoryEntry *dest=h->current;
    while(dest && delta>0){dest=dest->next;--delta;}
    while(dest && delta<0){dest=dest->prev;++delta;}
    if(!dest || dest==h->current)return;
    if(dest->group!=h->current->group){
        char *url=NULL;
        if(entry_url(d,dest,&url)!=ASTER_OK)return;
        bool is_remote=!strncmp(url,"http://",7) || !strncmp(url,"https://",8);
        AsterStatus st=request_navigation(d,url,is_remote,(AsterStringView){0},NULL,dest->group,false);
        aster_free(owner,url);
        if(st==ASTER_OK)h->requested=dest;
        return;
    }
    save_position(d,h->current);
    AsterNode *node=NULL;bool top=false;HtmlBuffer name={0};
    const char *address=entry_address(dest);
    char *copy=NULL;
    if(strcmp(address,entry_address(h->current))){
        copy=copy_address(owner,address);if(!copy)return;
    }
    bool changed=dest->has_fragment!=h->current->has_fragment || strcmp(dest->fragment,h->current->fragment);
    if(target(d,dest->has_fragment?dest->fragment:NULL,&node,&top,&name)!=ASTER_OK ||
       (changed && queue_notice(d,h->current,dest)!=ASTER_OK)){
        html_buffer_free(owner,&name);aster_free(owner,copy);return;
    }
    if(copy){aster_free(owner,d->address);d->address=copy;}
    install_target(d,&name);
    h->current=dest;++h->state_revision;
    uint64_t serial=++h->serial;
    if(pop_state(d,true)==ASTER_OK && serial==h->serial && !dest->manual_scroll && d->view_scroll_to)
        (void)d->view_scroll_to(d->view,NULL,dest->x,dest->y);
}
AsterStatus aster_document_history_go(AsterDocument *d,int32_t delta)
{
    if(!d)return ASTER_INVALID;
    if(d->owner->closed)return ASTER_CLOSED;
    if(!delta)return dom_location_write(d,LOC_RELOAD,"");
    if(!d->history)return ASTER_OK;
    DomHistory *h=d->history;
    HistoryMove *move=aster_allocate(d->owner,sizeof(*move));if(!move)return ASTER_NOMEM;
    *move=(HistoryMove){.delta=delta};
    if(h->tail)h->tail->next=move;
    else{
        AsterStatus status=aster_defer(d->owner,&h->traversal,traverse,d);
        if(status!=ASTER_OK){aster_free(d->owner,move);return status;}
        h->moves=move;
    }
    h->tail=move;return ASTER_OK;
}
/* One context keeps compact navigation entries across realm replacement.
 * Store URLs and scroll offsets; the departing DOM and JS heap can be freed. */
AsterStatus aster_document_transfer_history(AsterDocument *old,AsterDocument *next,const char *url)
{
    if(!old || !next || !url || old==next || old->owner!=next->owner || next->history)return ASTER_INVALID;
    DomHistory *h=history(old);if(!h)return ASTER_NOMEM;
    save_position(old,h->current);
    HistoryDocument *departing=h->current->group;
    if(old->referrer && (!departing->referrer || strcmp(departing->referrer,old->referrer))){
        char *copy=copy_address(old->owner,old->referrer);if(!copy)return ASTER_NOMEM;
        aster_free(old->owner,departing->referrer);departing->referrer=copy;
    }else if(!old->referrer){aster_free(old->owner,departing->referrer);departing->referrer=NULL;}
    departing->policy=old->incoming_policy;
    HistoryEntry *entry=h->requested;
    bool traverse=entry!=NULL;
    if(!entry){
        if(!old->queued_replace && h->length==UINT32_MAX)return ASTER_LIMIT;
        HistoryDocument *group=new_group(old->owner,url);if(!group)return ASTER_NOMEM;
        const char *hash=strchr(url,'#');
        entry=new_entry(old->owner,group,NULL,hash?hash+1:NULL);drop_group(old->owner,group);
        if(!entry)return ASTER_NOMEM;
        commit_entry(old->owner,h,entry,old->queued_replace);
    }
    cancel_tasks(old,h);h->current=entry;h->requested=NULL;h->restore_position=traverse;
    old->history=NULL;next->history=h;
    next->reload_load=old->queued_reload;next->history_traversal_load=traverse && !next->reload_load;
    return ASTER_OK;
}
static AsterStringView first_base(AsterDocument *d,const char *attr)
{
    for(AsterNode *n=d->root->first;n;n=next_node(n,d->root))if(dom_is(n,"base")){
        bool has;AsterStringView value=dom_control_attr(n,attr,&has);if(has)return value;
    }
    return (AsterStringView){0};
}
static AsterStatus encode_fragment(Aster *a,HtmlBuffer *out,const char *p,bool trim)
{
    static const char hex[]="0123456789ABCDEF";
    size_t length=strlen(p);
    while(trim && length && (unsigned char)p[length-1]<=32)--length;
    for(size_t i=0;i<length;++i){
        unsigned char c=(unsigned char)p[i];
        if(c=='\t'||c=='\n'||c=='\r')continue;
        if(c<=32||c>=127||c=='"'||c=='<'||c=='>'||c=='`'){
            char bytes[]={'%',hex[c>>4],hex[c&15]};
            if(!html_buffer_append(a,out,bytes,3))return ASTER_NOMEM;
        }else if(!html_buffer_append(a,out,p+i,1))return ASTER_NOMEM;
    }
    return ASTER_OK;
}
const char *dom_address_fragment(const AsterDocument *d)
{
    const HistoryEntry *entry=d->history?d->history->current:NULL;
    return entry && entry->has_fragment?entry->fragment:NULL;
}
AsterStatus dom_set_context_origin(AsterDocument *d,const char *address,const char *host)
{
    bool secure=address && (!strncmp(address,"file://",7) || !strncmp(address,"https://",8) ||
        (!strncmp(address,"http://",7) && host && resource_loopback_host(host,strlen(host))));
    if(secure==d->secure_context)return ASTER_OK;
    AsterStatus st=d->script_secure_context?d->script_secure_context(d->script,secure):ASTER_OK;
    if(st==ASTER_OK)d->secure_context=secure;
    return st;
}
AsterStatus dom_address_install(AsterDocument *d,const char *source,const char *fragment)
{
    bool remote;char *address=NULL;
    AsterStatus st=ASTER_OK;
    if(!strcmp(source,"about:blank")
#if ENABLE_IFRAME
       || !strcmp(source,"about:srcdoc") || !strncmp(source,"data:",5)
#endif
    ){
        address=copy_address(d->owner,source);
        if(!address)return ASTER_NOMEM;
    }else st=aster_resource_resolve(d->owner,NULL,source,&address,&remote);
    if(st!=ASTER_OK)return st;
    char *origin=NULL;
    st=dom_origin_from_url(d->owner,address,&origin);
    if(st!=ASTER_OK){aster_free(d->owner,address);return st;}
    char *override=NULL;
    if(d->history && strcmp(address,entry_address(d->history->current))){
        override=copy_address(d->owner,address);
        if(!override)st=ASTER_NOMEM;
    }
    if(st==ASTER_OK)st=dom_set_context_origin(d,address,origin);
    if(st!=ASTER_OK){aster_free(d->owner,override);aster_free(d->owner,origin);aster_free(d->owner,address);return st;}
    if(override){
        aster_free(d->owner,d->history->current->address_override);d->history->current->address_override=override;
    }
    aster_free(d->owner,d->origin_host);d->origin_host=origin;
    aster_free(d->owner,d->address);d->address=address;
    if(!fragment)return ASTER_OK;
    HtmlBuffer encoded={0};
    st=encode_fragment(d->owner,&encoded,fragment,true);
    if(st==ASTER_OK)st=fragment_nav(d,html_string(&encoded),true,true,false);
    html_buffer_free(d->owner,&encoded);return st;
}
AsterStatus aster_document_reveal_fragment(AsterDocument *d)
{
    if(!d)return ASTER_INVALID;
    if(d->history && d->history->restore_position){
        d->history->restore_position=false;
        if(d->history->current->manual_scroll)return ASTER_OK;
        if(d->view_scroll_to)return d->view_scroll_to(d->view,NULL,d->history->current->x,d->history->current->y);
    }
    const char *fragment=dom_address_fragment(d);
    if(!fragment)return ASTER_OK;
    AsterNode *node=NULL;bool top=false;HtmlBuffer name={0};
    AsterStatus st=target(d,fragment,&node,&top,&name);
    if(st==ASTER_OK)st=dom_details_reveal(node);
    if(st==ASTER_OK && d->view_fragment && (node||top))st=d->view_fragment(d->view,node);
    html_buffer_free(d->owner,&name);return st;
}
AsterStatus dom_address_resolve(AsterDocument *d,const char *base,const char *ref,bool trim,HtmlBuffer *out)
{
    char *resolved=NULL;bool remote;
    bool blank=!strncmp(ref,"about:blank",11) && (!ref[11] || ref[11]=='#');
    bool blank_base=!strncmp(base,"about:blank",11) && (!base[11]||base[11]=='#');
    AsterStatus st;
    if(blank || (blank_base && (*ref=='#' || !*ref)))
        st=html_buffer_append(d->owner,out,"about:blank",11)?ASTER_OK:ASTER_NOMEM;
    else{
        st=aster_resource_resolve(d->owner,base,ref,&resolved,&remote);
        if(st==ASTER_OK && !html_buffer_append(d->owner,out,resolved,strlen(resolved)))st=ASTER_NOMEM;
    }
    aster_free(d->owner,resolved);
    const char *hash=strchr(ref,'#');
    if(st==ASTER_OK && hash){
        if(!html_buffer_append(d->owner,out,"#",1))return ASTER_NOMEM;
        st=encode_fragment(d->owner,out,hash+1,trim);
    }
    return st;
}
AsterStatus dom_address_fallback(AsterDocument *d,HtmlBuffer *out)
{
    if(d->address && !strncmp(d->address,"about:blank",11) && d->source_path.length)
        return html_buffer_append(d->owner,out,d->source_path.data,d->source_path.length)?ASTER_OK:ASTER_NOMEM;
    return dom_location_read(d,LOC_HREF,out);
}
static AsterStatus freeze_base(AsterDocument *d,AsterStringView ref,HtmlBuffer *out)
{
    HtmlBuffer fallback={0};
    WebUrl base={0},url={0};
    Aster *a=d->owner;
    AsterStatus st=dom_address_fallback(d,&fallback);
    if(st==ASTER_OK) st=web_url_parse(a,html_string(&fallback),fallback.length,NULL,&base);
    if(st==ASTER_OK) st=web_url_parse(a,ref.data,ref.length,&base,&url);
    if(st==ASTER_OK && strcmp(html_string(&url.scheme),"data") && strcmp(html_string(&url.scheme),"javascript"))
        st=web_url_read(a,&url,WEB_HREF,out);
    else if(st==ASTER_OK || st==ASTER_INVALID)
        st=html_buffer_append(a,out,html_string(&fallback),fallback.length)?ASTER_OK:ASTER_NOMEM;
    web_url_free(a,&url);web_url_free(a,&base);html_buffer_free(a,&fallback);
    return st;
}
/* A connected meta element sets the current document policy at processing time.
 * Removal does not rewind the policy. Template and shadow trees are separate roots. */
void dom_meta_referrer_changed(AsterNode *n,bool subtree)
{
    AsterDocument *d=n->document;
    if(dom_tree_root(n,false)!=d->root)return;
    for(AsterNode *m=n;m;m=subtree?next_node(m,n):NULL){
        if(!dom_is(m,"meta") || !keyword(dom_control_attr(m,"name",NULL),"referrer"))continue;
        AsterStringView value=dom_control_attr(m,"content",NULL);
        AsterReferrerPolicy policy=resource_referrer_policy(value.data,value.length);
        if(keyword(value,"never"))policy=ASTER_REFERRER_NONE;
        else if(keyword(value,"always"))policy=ASTER_REFERRER_UNSAFE_URL;
        else if(keyword(value,"default"))policy=ASTER_REFERRER_STRICT_ORIGIN_WHEN_CROSS;
        else if(keyword(value,"origin-when-crossorigin"))policy=ASTER_REFERRER_ORIGIN_WHEN_CROSS;
        if(policy!=ASTER_REFERRER_DEFAULT)d->outgoing_policy=policy;
    }
}
/* Only insertions/removals of a subtree containing a base or a change to
 * base[href] can select a new first base. No scan on ordinary text/leaf
 * updates. The frozen URL survives pushState until the element changes. */
void dom_base_changed(AsterNode *subtree,bool attribute)
{
    AsterDocument *d=subtree->document;
    if(!attribute){
        AsterNode *n=subtree;
        while(n && !dom_is(n,"base"))n=next_node(n,subtree);
        if(!n)return;
    }
    AsterNode *first=NULL;
    AsterStringView raw={0};
    for(AsterNode *n=d->root->first;n;n=next_node(n,d->root)){
        if(!dom_is(n,"base"))continue;
        bool present;raw=dom_control_attr(n,"href",&present);
        if(present){first=n;break;}
    }
    if(first==d->base_element && !(attribute && first==subtree))return;
    d->base_element=first;
    html_buffer_clear(&d->frozen_base);
    d->frozen_base_status=first?freeze_base(d,raw,&d->frozen_base):ASTER_OK;
}
AsterStatus dom_address_base(AsterDocument *d,HtmlBuffer *out)
{
    if(!d->base_element){
        if(d->clone_base)return html_buffer_append(d->owner,out,d->clone_base,strlen(d->clone_base))?ASTER_OK:ASTER_NOMEM;
        return dom_address_fallback(d,out);
    }
    if(d->frozen_base_status!=ASTER_OK)return d->frozen_base_status;
    return html_buffer_append(d->owner,out,d->frozen_base.data,d->frozen_base.length)?ASTER_OK:ASTER_NOMEM;
}
AsterStatus dom_address_navigate(AsterDocument *d,const char *url,bool replace,bool force_load,bool noreferrer)
{
    const char *current=d->address?d->address:"about:blank",*hash=strchr(url,'#');
    if(d->ready_state!=2 && aster_now_ns(d->owner)>=d->activation_expires)replace=true;
    if(!force_load && hash && (size_t)(hash-url)==strlen(current) && !memcmp(url,current,(size_t)(hash-url)))
        return fragment_nav(d,hash+1,false,replace,false);
    bool remote=!strncmp(url,"https://",8) || !strncmp(url,"http://",7);
    if(!remote && strncmp(url,"file:///",8)
#if ENABLE_IFRAME
       && !(d->host_iframe && (!strncmp(url,"data:",5) || !strcmp(url,"about:blank")))
#endif
    )return ASTER_UNSUPPORTED;
    d->replace_navigation=replace || force_load;
    AsterStatus st=request_navigation(d,url,remote,(AsterStringView){0},NULL,NULL,noreferrer);
    if(st==ASTER_OK && force_load){
        d->queued_reload=true;
        if(d->history)d->history->requested=d->history->current;
    }
    d->replace_navigation=false;return st;
}
AsterStringView dom_navigation_target(AsterDocument *d,AsterStringView name)
{
    if(!name.data && d->base_elements)name=first_base(d,"target");
    if(name.length && memchr(name.data,'<',name.length) &&
       (memchr(name.data,'\n',name.length) || memchr(name.data,'\r',name.length) ||
        memchr(name.data,'\t',name.length)))return (AsterStringView){"_blank",6};
    return name;
}
AsterStatus dom_follow_link(AsterNode *link,bool checkpoints)
{
    AsterDocument *d=link->document;
    if(d->inert_template||d->script_created)return ASTER_OK;
    bool has=false;
    AsterStringView ref=dom_control_attr(link,"href",&has);if(!has||memchr(ref.data,0,ref.length))return ASTER_OK;
    (void)dom_control_attr(link,"download",&has);if(has)return ASTER_OK;
    AsterStringView name=dom_control_attr(link,"target",&has);
    AsterStringView target_name=dom_navigation_target(d,has?name:(AsterStringView){0});
    const char *source=d->address?d->address:d->source_path.length?html_string(&d->source_path):"index.html";
    char *current=NULL,*dest=NULL;bool remote=false;
    AsterStatus st=ASTER_OK;
#if ENABLE_IFRAME
    if(!strcmp(source,"about:blank") || !strcmp(source,"about:srcdoc") || !strncmp(source,"data:",5)){
        current=copy_address(d->owner,source);
        if(!current)st=ASTER_NOMEM;
    }else
#endif
    st=aster_resource_resolve(d->owner,NULL,source,&current,&remote);
    if(st==ASTER_OK && d->base_element)st=d->frozen_base_status;
    bool data_ref=false;
#if ENABLE_IFRAME
    if(st==ASTER_OK && (d->iframes || d->host_iframe) &&
       (!strncmp(ref.data,"data:",5) || !strcmp(ref.data,"about:blank"))){
        dest=aster_allocate(d->owner,ref.length+1);
        if(!dest)st=ASTER_NOMEM;
        else{memcpy(dest,ref.data,ref.length);dest[ref.length]=0;remote=false;data_ref=!strncmp(ref.data,"data:",5);}
    }else
#endif
    if(st==ASTER_OK)st=aster_resource_resolve(d->owner,d->base_element?html_string(&d->frozen_base):current,ref.data,&dest,&remote);
    const char *fragment=data_ref?NULL:strchr(ref.data,'#');
    HtmlBuffer encoded={0};
    if(st==ASTER_OK && fragment)st=encode_fragment(d->owner,&encoded,fragment+1,true);
    if(st==ASTER_OK && current_target(target_name) && fragment && !strcmp(current,dest))st=fragment_nav(d,html_string(&encoded),false,false,checkpoints);
    else if(st==ASTER_OK){
        HtmlBuffer url={0};
        if(!html_buffer_append(d->owner,&url,dest,strlen(dest))||
           (fragment&&(!html_buffer_append(d->owner,&url,"#",1)||
                       !html_buffer_append(d->owner,&url,html_string(&encoded),encoded.length))))st=ASTER_NOMEM;
        else st=dom_request_navigation(d,html_string(&url),remote,target_name,link);
        html_buffer_free(d->owner,&url);
    }else if(st==ASTER_INVALID || st==ASTER_UNSUPPORTED)st=ASTER_OK;
    html_buffer_free(d->owner,&encoded);aster_free(d->owner,current);aster_free(d->owner,dest);
    return st;
}
