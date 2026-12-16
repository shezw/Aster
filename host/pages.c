/* Aster | Top-level document contexts in the desktop host | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "pages.h"
#include "aster/selector.h"
#include "../src/view/related.h"
#include <string.h>
#if defined(ASTER_NETWORK_HOST)
#include "network.h"
#endif
#if defined(ASTER_EMB_DEMO)
#include "aster/emb_mock.h"
#endif

AsterStatus host_page_install(HostPageSetup *setup,Aster *owner)
{
    AsterStatus status=ASTER_OK;
#if defined(ASTER_NETWORK_HOST)
    uint64_t timeout_ms=(setup->config.memory_limit==SIZE_MAX)?30000u:15000u;
    status=host_network_install_ex(owner,setup->network,setup->ca,setup->connect_proxy,setup->proxy_bypass_loopback,
                                   (AsterPosixDnsProfile)setup->dns_profile,timeout_ms,&setup->config);
#endif
#if defined(ASTER_EMB_DEMO)
    if(status==ASTER_OK && setup->mock_emb)status=aster_emb_mock_install(owner,1000000);
#endif
    return status==ASTER_OK?aster_mount(owner,setup->app):status;
}

/* POSIX file, clock and entropy callbacks are context independent. A child
 * allocates out of the original application's arena, including its instance
 * header. Nesting never creates another independent budget allowance. */
static void *child_allocate(void *context,size_t bytes)
{
    HostPageSetup *setup=context;
    return aster_allocate(setup->budget_owner,bytes);
}
static void child_free(void *context,void *data)
{
    HostPageSetup *setup=context;
    aster_free(setup->budget_owner,data);
}
static void child_wake(void *context)
{
    HostPageSetup *setup=context;
    if(setup->config.platform.wake)setup->config.platform.wake(setup->display);
}
static void entry_loaded(AsterDocument *document,AsterStatus status,void *opaque)
{
    (void)document;
    HostPage *page=opaque;
    page->entry_status=status;
    page->entry_done=true;
}
static AsterStatus queue_navigation(void *opaque,const AsterResourceLoadOptions *source)
{
    HostPage *page=opaque;
    if(page->discarding)return ASTER_OK;
    size_t length=strlen(source->url)+1;
    size_t base_size=source->base?strlen(source->base)+1:0;
    bool shared=source->referrer && source->referrer==source->base;
    size_t ref_size=source->referrer && !shared?strlen(source->referrer)+1:0;
    if(base_size>SIZE_MAX-length || ref_size>SIZE_MAX-length-base_size)return ASTER_LIMIT;
    char *url=aster_allocate(page->setup->budget_owner,length+base_size+ref_size);
    if(!url)return ASTER_NOMEM;
    memcpy(url,source->url,length);
    if(base_size)memcpy(url+length,source->base,base_size);
    if(ref_size)memcpy(url+length+base_size,source->referrer,ref_size);
    aster_free(page->setup->budget_owner,page->url);
    page->url=url;page->source=*source;
    page->source.url=url;page->source.base=base_size?url+length:NULL;
    page->source.referrer=shared?page->source.base:ref_size?url+length+base_size:NULL;
    return ASTER_OK;
}
static HostPage *find_id(HostPage *source,uint32_t id)
{
    for(HostPage *p=source->setup->active;p;p=p->previous){
        if(p->id==id)return p;
        if(p->pending && p->pending->id==id)return p->pending;
    }
    return NULL;
}
static uint32_t opener_id(void *context,uint32_t id)
{
    HostPage *p=find_id(context,id);
    return p?p->opener_id:0;
}
static bool window_closed(void *context,uint32_t id)
{
    HostPage *p=find_id(context,id);
    return !p || p->closing;
}
static void close_id(void *context,uint32_t id)
{
    HostPage *p=find_id(context,id);
    if(p && p->previous && !p->discarding)p->closing=true;
}
static void disown(void *context){((HostPage *)context)->opener_id=0;}
static bool blank_target(AsterStringView name)
{
    static const char blank[]="_blank";
    if(name.length!=sizeof(blank)-1)return false;
    for(size_t i=0;i<name.length;++i){
        char c=name.data[i];
        if(c>='A' && c<='Z')c=(char)(c+('a'-'A'));
        if(c!=blank[i])return false;
    }
    return true;
}
static bool same_name(HostPage *p,HostPage *source,AsterStringView name)
{
    return p && !p->closing && !p->discarding && p->group==source->group && p->name.length==name.length &&
           !memcmp(p->name.data,name.data,name.length);
}
static AsterStatus reserve_context(HostPage *child)
{
    HostPageSetup *setup=child->setup;
    AsterConfig config=setup->config;
    if(child->graphics.device_pixel_ratio>0)config.platform.device_pixel_ratio=child->graphics.device_pixel_ratio;
    config.platform.context=setup;
    config.platform.allocate=child_allocate;
    config.platform.deallocate=child_free;
    config.platform.wake=child_wake;
    config.reserved_bytes=0; /* Root already accounts for the reservation. */
    AsterStatus status=aster_create(&config,&child->owner);
    if(status==ASTER_OK)status=aster_script_share_local_storage(child->owner,child->previous->owner);
    if(status==ASTER_OK && child->opener_id)status=aster_script_copy_session_storage(child->owner,child->previous->owner);
    return status;
}
static void clear_incoming(HostPage *page)
{
    dom_navigation_dispose(&page->incoming);
    aster_free(page->setup->budget_owner,page->incoming_url);
    page->incoming_url=NULL;
}
static void free_child(HostPage *child)
{
    HostPageSetup *setup=child->setup;
    clear_incoming(child);
    aster_free(setup->budget_owner,child->url);
    if(child->owner){
        aster_close(child->owner);
        if(aster_memory_stats(child->owner).live_blocks!=1)setup->cleanup_failed=true;
        if(aster_destroy(child->owner)!=ASTER_OK)setup->cleanup_failed=true;
    }
    aster_free(setup->budget_owner,child);
}
static AsterStatus request_window(void *context,const AsterTargetNavigation *request,uint32_t *id)
{
    HostPage *source=context;
    HostPageSetup *setup=source->setup;
    *id=0;
    if(source->discarding)return ASTER_OK;
    AsterStringView name=request->target;
    if(request->noopener || blank_target(name))name=(AsterStringView){0};
    if(name.length){
        for(HostPage *p=setup->active;p;p=p->previous){
            HostPage *found=same_name(p,source,name)?p:same_name(p->pending,source,name)?p->pending:NULL;
            if(found){
                AsterStatus st=request->source.url?queue_navigation(found,&request->source):ASTER_OK;
                if(st==ASTER_OK)*id=found->id;
                return st;
            }
        }
    }
    if(source->pending || !aster_document_consume_user_activation(source->document)){
        if(source->trace)fprintf(stderr,"new window declined: %s\n",
            source->pending?"another open is pending":"no transient user activation");
        return ASTER_OK;
    }
    if(setup->last_id==UINT32_MAX || name.length>SIZE_MAX-sizeof(HostPage))return ASTER_LIMIT;
    HostPage *child=aster_allocate(setup->budget_owner,sizeof(*child)+name.length);
    if(!child)return ASTER_NOMEM;
    *child=(HostPage){.previous=source,.setup=setup,.graphics=source->graphics,.js=source->js,
        .trace=source->trace,.id=++setup->last_id,.opener_id=request->noopener?0:source->id};
    child->group=request->noopener?child->id:source->group;
    if(name.length){
        memcpy(child+1,name.data,name.length);
        child->name=(AsterStringView){(const char *)(child+1),name.length};
    }
    AsterResourceLoadOptions destination=request->source;
    if(!destination.url)destination.url="about:blank";
    AsterStatus st=queue_navigation(child,&destination);
    if(st==ASTER_OK)st=reserve_context(child);
    if(st!=ASTER_OK){free_child(child);return st;}
    source->pending=child;*id=child->id;
    return ASTER_OK;
}
static AsterStatus queue_target(void *opaque,const AsterTargetNavigation *request)
{
    uint32_t ignored;
    return request_window(opaque,request,&ignored);
}
static void request_close(void *opaque)
{
    HostPage *page=opaque;
    if(page->previous && !page->discarding)page->closing=true;
}
static AsterStatus history_key(void *context,const AsterInput *e,bool *handled)
{
    uint32_t mods=e->modifiers&(ASTER_MOD_SHIFT|ASTER_MOD_CONTROL|ASTER_MOD_ALT|ASTER_MOD_META);
    HostPage *page=context;
#ifdef __APPLE__
    const uint32_t close_modifier=ASTER_MOD_META;
#else
    const uint32_t close_modifier=ASTER_MOD_CONTROL;
#endif
    if(page->previous && mods==close_modifier && (!strcmp(e->key,"w") || !strcmp(e->key,"W"))){
        *handled=true;
        if(!e->repeat)page->closing=true;
        return ASTER_OK;
    }
    int direction=0;
    if(!mods && !strcmp(e->key,"BrowserBack"))direction=-1;
    if(!mods && !strcmp(e->key,"BrowserForward"))direction=1;
#ifdef __APPLE__
    if(mods==ASTER_MOD_META && !strcmp(e->key,"["))direction=-1;
    if(mods==ASTER_MOD_META && !strcmp(e->key,"]"))direction=1;
#else
    if(mods==ASTER_MOD_ALT && !strcmp(e->key,"ArrowLeft"))direction=-1;
    if(mods==ASTER_MOD_ALT && !strcmp(e->key,"ArrowRight"))direction=1;
#endif
    *handled=direction!=0;
    return direction && !e->repeat ? aster_document_history_go(page->document,direction) : ASTER_OK;
}
AsterStatus host_page_create(HostPage *page)
{
    if(!page->id){page->id=++page->setup->last_id;page->group=page->id;}
    page->setup->active=page;
    AsterStatus status=page->document?ASTER_OK:aster_document_create(page->owner,&page->document);
    if(status==ASTER_OK){
        AsterNavigationHost host={.context=page,.open=queue_target,.close=request_close};
        AsterWindowHost windows={.context=page,.self=page->id,.open=request_window,
            .opener=opener_id,.closed=window_closed,.close=close_id,.disown=disown};
        aster_document_set_navigation_host(page->document,&host);
        aster_document_set_window_host(page->document,&windows);
        aster_document_set_navigation_handler(page->document,queue_navigation,page);
        status=aster_document_set_visibility(page->document,!page->setup->display->hidden);
        if(status==ASTER_OK)status=aster_script_create(page->document,&page->js,&page->script);
    }
    if(status==ASTER_OK)status=aster_view_create(page->document,&page->graphics,&page->view);
    if(status==ASTER_OK)aster_view_set_key_default(page->view,history_key,page);
    return status;
}
static AsterStatus wait_entry(HostPage *page,HostDisplay *host,bool headless,const bool *ready,bool supersedable)
{
    while(!*ready && !host->quit){
        if(supersedable && (page->url || page->closing))return ASTER_CANCELLED;
        uint64_t delay=UINT64_MAX;
        AsterStatus status=ASTER_OK;
        if(page->setup && page->setup->wait_tick){
            page->setup->wait_tick(page->setup->wait_tick_ctx,true);
        }else{
#ifndef ASTER_MEDITATION_ONLY
            if(!headless){bool activity;status=aster_sdl_poll(host,&activity);}
#endif
        }
        if(status==ASTER_OK){
            bool use_turn=page->setup && page->setup->use_turn_budget;
            if(!headless || use_turn){
                AsterTurnBudget tb;
                aster_turn_budget_init(&tb);
                tb.max_tasks=256;
                tb.max_microtasks=page->setup?page->setup->turn_max_microtasks:0;
                uint64_t budget=(page->setup && page->setup->turn_budget_ns)?page->setup->turn_budget_ns:HOST_TURN_BUDGET_NS;
                uint64_t interval=aster_get_frame_interval_ns(page->owner);
                if(interval!=UINT64_MAX && interval/2<budget)budget=interval/2;
                tb.time_budget_ns=budget;
                AsterTurnReport tr={0};
                (void)aster_pump_turn(page->owner,&tb,&tr);
                status=tr.status;
                delay=tr.next_delay_ns;
            }else{
                status=aster_pump_for(page->owner,256,UINT64_MAX,&delay);
            }
        }
        if(status!=ASTER_OK)return status;
        if(!*ready && !host->quit){
            if(delay>16000000)delay=16000000;
            if(delay){
                if(page->setup && page->setup->wait_sleep)
                    page->setup->wait_sleep(page->setup->wait_tick_ctx,delay);
                else
                    host_sleep_ns(delay);
            }
        }
    }
    return supersedable && (host->quit || page->url || page->closing)?ASTER_CANCELLED:ASTER_OK;
}
static AsterStatus finish_entry(HostPage *page,HostDisplay *host,bool headless,AsterStatus status)
{
    if(status==ASTER_OK)status=wait_entry(page,host,headless,&page->entry_done,false);
    if(status==ASTER_OK && page->entry_done){
        status=page->entry_status;
        if(status==ASTER_OK && !host->quit)status=aster_document_reveal_fragment(page->document);
    }
    return status;
}
AsterStatus host_page_load(HostPage *page,HostDisplay *host,bool headless,const AsterResourceLoadOptions *source)
{
    if(!strcmp(source->url,"about:blank"))return dom_navigation_blank(page->document,source);
    page->entry_done=false;page->entry_status=ASTER_OK;
    AsterStatus status=aster_document_load_async(page->document,source,NULL,entry_loaded,page);
    status=finish_entry(page,host,headless,status);
    if(status==ASTER_NO_DOCUMENT)return dom_navigation_blank(page->document,source);
    return status;
}
static void display_config(HostPage *page,AsterDrawTarget target)
{
#ifndef ASTER_MEDITATION_ONLY
    HostDisplay *host=page->setup->display;
    page->graphics.width=host && host->window?host->logical_width:target.width;
    page->graphics.height=host && host->window?host->logical_height:target.height;
    if(host && host->window)page->graphics.device_pixel_ratio=host->device_pixel_ratio;
#else
    page->graphics.width=target.width;page->graphics.height=target.height;
#endif
}
static AsterStatus replace_document(HostPage *page,AsterDrawTarget target,const char *url)
{
    AsterDocument *next=NULL;
    AsterStatus status=aster_document_create(page->owner,&next);
    if(status==ASTER_OK){
        page->discarding=true;
        status=aster_document_set_visibility(page->document,false);
    }
    if(status==ASTER_OK)status=aster_document_transfer_history(page->document,next,url);
    if(status==ASTER_OK)status=aster_view_destroy(page->view);
    if(status==ASTER_OK){page->view=NULL;status=aster_script_destroy(page->script);}
    if(status==ASTER_OK){page->script=NULL;status=aster_document_destroy(page->document);}
    if(status==ASTER_OK){
        page->document=next;next=NULL;page->discarding=false;
        display_config(page,target);
        status=host_page_create(page);
        if(status==ASTER_OK && page->setup && page->setup->on_page_rebound)
            page->setup->on_page_rebound(page->setup->wait_tick_ctx,page);
    }
    if(next)aster_document_destroy(next);
    return status;
}

static void drop_child(HostPage **active,bool restore)
{
    HostPage *child=*active;
    HostPage *parent=child->previous;
    child->discarding=true;
    if(child->script && aster_document_set_visibility(child->document,false)!=ASTER_OK)
        child->setup->cleanup_failed=true;
    *active=parent;parent->setup->active=parent;
    parent->setup->display->owner=parent->owner;
    parent->setup->display->exposed=true;
    if(child->pending)free_child(child->pending);
    free_child(child);
    if(restore && aster_document_set_visibility(parent->document,!parent->setup->display->hidden)!=ASTER_OK)
        parent->setup->cleanup_failed=true;
}

void host_page_close_children(HostPage **active)
{
    /* Dismiss the whole stack without briefly presenting its covered pages. */
    while((*active)->previous)drop_child(active,false);
    HostPage *root=*active;
    root->discarding=true;
    clear_incoming(root);
    if(root->script && aster_document_set_visibility(root->document,false)!=ASTER_OK)
        root->setup->cleanup_failed=true;
    if(root->pending){
        free_child(root->pending);
        root->pending=NULL;
    }
}

static AsterStatus open_child(HostPage **active,HostDisplay *host,bool headless,
                              AsterDrawTarget target,HostPage *child,const AsterResourceLoadOptions *source)
{
    HostPage *parent=*active;
    HostPageSetup *setup=parent->setup;
    display_config(child,target);
    view_share_presentation(child->owner,parent->view);
    AsterStatus status=host_page_install(setup,child->owner);
    if(status==ASTER_OK)status=host_page_create(child);
    *active=child;
    if(status==ASTER_OK){
        host->owner=child->owner;
        status=host_page_load(child,host,headless,source);
    }
    if(status==ASTER_OK)status=aster_document_set_visibility(parent->document,false);
    if(status!=ASTER_OK)drop_child(active,true);
    return status;
}

static AsterNode *next_in_document(AsterNode *node)
{
    AsterNode *next=aster_node_first_child(node);
    while(!next && node){next=aster_node_next_sibling(node);node=aster_node_parent(node);}
    return next;
}
void host_page_trace(HostPage *page)
{
    if(!page->document)return;
    char *url=NULL;
    if(aster_document_current_url(page->document,&url)==ASTER_OK){
        fprintf(stderr,"document-url %s\n",url);
        aster_free(page->owner,url);
    }
#if defined(ASTER_NETWORK_HOST)
    AsterNetStats stats=aster_network_stats(page->owner);
    fprintf(stderr,"network-file-cache hits=%llu decoded=%llu validated=%llu\n",
        (unsigned long long)stats.file_cache_hits,(unsigned long long)stats.file_cache_body_bytes,
        (unsigned long long)aster_network_validated_cache_hits(page->owner));
#endif
    fprintf(stderr,"document nodes=%zu",aster_document_node_count(page->document));
#if defined(ASTER_NETWORK_HOST)
    fprintf(stderr," received=%llu",(unsigned long long)stats.received_bytes);
#endif
    fputs(" title=",stderr);
    AsterNode *node=aster_document_node(page->document);
    while(node){
        if(aster_node_type(node)==ASTER_NODE_ELEMENT && aster_node_namespace(node)==ASTER_NS_HTML && !strcmp(aster_node_name(node),"title")){
            size_t limit=256;
            for(AsterNode *n=aster_node_first_child(node);n && limit;n=aster_node_next_sibling(n)){
                if(aster_node_type(n)!=ASTER_NODE_TEXT)continue;
                AsterStringView s=aster_node_data(n);
                for(size_t i=0;i<s.length && limit;++i,--limit){
                    unsigned char c=(unsigned char)s.data[i];fputc(c<32 || c==127?' ':c,stderr);
                }
            }
            break;
        }
        node=next_in_document(node);
    }
    fputc('\n',stderr);
}
/* One line per matching on-screen box. Text is a bounded prefix of the
 * subtree's textContent, not an assertion that every glyph was painted. */
static void trace_box_text(AsterNode *root)
{
    size_t left=512;
    AsterNode *n=aster_node_first_child(root);
    while(n && left){
        if(aster_node_type(n)==ASTER_NODE_TEXT){
            AsterStringView text=aster_node_data(n);
            for(size_t i=0;i<text.length && left;++i,--left){
                unsigned char c=(unsigned char)text.data[i];
                fputc(c<32 || c==127?' ':c,stderr);
            }
        }
        AsterNode *child=aster_node_first_child(n);
        if(child){n=child;continue;}
        while(n!=root && !aster_node_next_sibling(n))n=aster_node_parent(n);
        n=n==root?NULL:aster_node_next_sibling(n);
    }
}
static AsterNode *next_inspected(AsterNode *n)
{
    AsterNode *root=aster_node_open_shadow_root(n);
    if(root)return root;
    if(aster_node_first_child(n))return aster_node_first_child(n);
    while(n){
        AsterNode *host=aster_shadow_root_host(n);
        if(host){
            n=host;
            if(aster_node_first_child(n))return aster_node_first_child(n);
        }else{
            if(aster_node_next_sibling(n))return aster_node_next_sibling(n);
            n=aster_node_parent(n);
        }
    }
    return NULL;
}
static AsterStatus box_hit(AsterView *view,AsterNode *target,int x,int y,bool *matched)
{
    AsterNode *hit=NULL;
    AsterStatus status=aster_view_hit_test(view,x,y,&hit);
    while(hit && hit!=target)hit=aster_node_parent(hit)?aster_node_parent(hit):aster_shadow_root_host(hit);
    *matched=hit!=NULL;return status;
}
static AsterStatus inspect_boxes(HostPage *page,const char *query,AsterDrawTarget target,int *point)
{
    if(!page->view || !page->document)return ASTER_INVALID;
#ifndef ASTER_MEDITATION_ONLY
    const HostDisplay *display=page->setup->display;
    uint32_t width=display && display->window?display->logical_width:target.width;
    uint32_t height=display && display->window?display->logical_height:target.height;
#else
    uint32_t width=target.width,height=target.height;
#endif
    if(point)point[0]=-1;
    AsterSelector *selector=NULL;
    AsterStatus status=aster_selector_compile(page->owner,query,strlen(query),&selector);
    if(status!=ASTER_OK)return status;
    AsterNode *root=aster_document_node(page->document);
    AsterSelectorContext context={.scope=root};
    for(AsterNode *n=root;status==ASTER_OK && n;n=next_inspected(n)){
        if(aster_node_type(n)!=ASTER_NODE_ELEMENT)continue;
        bool selected=false;status=aster_selector_test(selector,n,&context,&selected);
        if(status!=ASTER_OK)break;
        if(!selected)continue;
        AsterRect r;
        status=aster_view_node_rect(page->view,n,&r);
        if(status==ASTER_NOT_FOUND){status=ASTER_OK;continue;}
        if(status!=ASTER_OK)break;
        if(r.width<=0 || r.height<=0 || r.x+r.width<=0 || r.y+r.height<=0 ||
           r.x>=width || r.y>=height)continue;
        /* Report the actual pixel tested. A clipped or covered control may
         * have an actionable visible edge even when its center is covered. */
        static const double fractions[][2]={
            {.5,.5},{.5,.15},{.5,.85},{.15,.5},{.85,.5},{.15,.15},{.85,.15},{.15,.85},{.85,.85}
        };
        bool center=false,matched=false;int point_x=-1,point_y=-1;
        for(size_t i=0;!matched && status==ASTER_OK && i<sizeof(fractions)/sizeof(fractions[0]);++i){
            double x=r.x+r.width*fractions[i][0],y=r.y+r.height*fractions[i][1];
            if(!(x>=0 && y>=0 && x<width && y<height))continue;
            int px=(int)x,py=(int)y;
            status=box_hit(page->view,n,px,py,&matched);
            if(i==0)center=matched;
            if(matched){point_x=px;point_y=py;}
        }
        if(point){
            if(matched){point[0]=point_x;point[1]=point_y;break;}
            continue;
        }
        fprintf(stderr,"window-box tag=%s x=%.9g y=%.9g w=%.9g h=%.9g center-hit=%d point=%d,%d text=",
                aster_node_name(n),r.x,r.y,r.width,r.height,center,point_x,point_y);
        trace_box_text(n);fputc('\n',stderr);
    }
    aster_selector_destroy(selector);
    return status==ASTER_OK && point && point[0]<0?ASTER_NOT_FOUND:status;
}
AsterStatus host_page_trace_boxes(HostPage *page,const char *query,AsterDrawTarget target)
{return inspect_boxes(page,query,target,NULL);}
AsterStatus host_page_click_point(HostPage *page,const char *query,AsterDrawTarget target,int point[2])
{return inspect_boxes(page,query,target,point);}
void host_page_trace_images(HostPage *page)
{
    if(!page->document)return;
    size_t count=0;
    AsterNode *node=aster_document_node(page->document);
    while(node){
        if(aster_node_type(node)==ASTER_NODE_ELEMENT && aster_node_namespace(node)==ASTER_NS_HTML &&
           !strcmp(aster_node_name(node),"img")){
            ++count;
            AsterStringView src=aster_node_attribute(node,"src",NULL);
            size_t length=0;
            size_t limit=src.length>5 && !memcmp(src.data,"data:",5)?5:512;
            while(length<src.length && length<limit && src.data[length]!='?' && src.data[length]!='#' &&
                  (unsigned char)src.data[length]>=32)++length;
            fprintf(stderr,"image element=%zu src=%.*s\n",count,(int)length,length?src.data:"");
        }
        node=next_in_document(node);
    }
    fprintf(stderr,"document image elements=%zu\n",count);
}
bool host_page_has_work(const HostPage *page)
{
    return page->closing || page->pending || page->url || page->incoming.ready;
}
AsterStatus host_page_dispatch(HostPage **active,HostDisplay *host,bool headless,AsterDrawTarget target,bool wait_for_response)
{
    HostPage *page=*active;
    if(page->closing && page->previous){
        if(page->trace)fputs("context closed; restored source document\n",stderr);
        drop_child(active,true);
        if((*active)->trace){
            AsterMemoryStats stats=aster_memory_stats((*active)->setup->budget_owner);
            fprintf(stderr,"restored application bytes=%zu blocks=%zu\n",stats.live_bytes,stats.live_blocks);
        }
        return ASTER_OK;
    }
    HostPage *child=page->pending;
    page->pending=NULL;
    if(child && child->closing){
        free_child(child);
        child=NULL;
    }
    HostPage *request=child?child:page;
    char *url=request->url;
    AsterResourceLoadOptions source=request->source;
    bool linked=child && child->opener_id;
    request->url=NULL;request->source=(AsterResourceLoadOptions){0};
    bool opening=child!=NULL,recoverable=opening;
    AsterStatus status=ASTER_OK;
    if(child)status=open_child(active,host,headless,target,child,&source);
    else{
        if(url){
            clear_incoming(page);
            page->incoming_url=url;
            status=dom_navigation_prepare(page->owner,&source,&page->incoming);
        }
        if(!page->incoming_url)return ASTER_OK;
        recoverable=status!=ASTER_OK;
        if(status==ASTER_OK && !page->incoming.ready){
            if(!wait_for_response)return ASTER_OK;
            status=wait_entry(page,host,headless,&page->incoming.ready,true);
            recoverable=status==ASTER_CANCELLED;
        }
        if(status==ASTER_OK){
            status=page->incoming.status;
            recoverable=status!=ASTER_OK;
        }
        url=page->incoming_url;page->incoming_url=NULL;
        if(status==ASTER_OK){
            status=replace_document(page,target,url);
            if(status==ASTER_OK){
                page->entry_done=false;page->entry_status=ASTER_OK;
                status=dom_navigation_consume(page->document,&page->incoming,entry_loaded,page);
                status=finish_entry(page,host,headless,status);
            }
        }
        dom_navigation_dispose(&page->incoming);
    }
    if(page->trace || status!=ASTER_OK)
        fprintf(stderr,"navigation status=%s target=%.*s context=%s\n",aster_status_string(status),
                (int)strcspn(url,"?#"),url,opening?(linked?"auxiliary":"isolated"):"current");
    if(status==ASTER_UNSUPPORTED){
#if !(NET_ENABLE && HTTP_ENABLE)
        if(!strncmp(url,"https://",8) || !strncmp(url,"http://",7))
            fputs("navigation: build with NET_ENABLE and HTTP_ENABLE (also TLS_ENABLE for HTTPS)\n",stderr);
#elif !TLS_ENABLE
        if(!strncmp(url,"https://",8))fputs("navigation: HTTPS requires TLS_ENABLE\n",stderr);
#endif
    }
    if(page->trace && status==ASTER_OK)host_page_trace(*active);
    aster_free(page->setup->budget_owner,url);
    host->exposed=true;
    return recoverable?ASTER_OK:status;
}
