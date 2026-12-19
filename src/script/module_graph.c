/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "../resource/resource_internal.h"
#include "script_internal.h"
#include "../resource/data_url.h"
#include "qjs_modules.h"
enum {
    MODULE_LIMIT_CONSTRAINED = 256,
    MODULE_LIMIT_DESKTOP = 4096,
    MODULE_DOWNLOADS_CONSTRAINED = 2,
    MODULE_DOWNLOADS_DESKTOP = 16,
    MODULE_BUCKETS = 64
};
typedef enum { MODULE_NEW,MODULE_FETCHING,MODULE_COMPILED,MODULE_FAILED } ModuleState;
typedef struct { char *name; ScriptModuleType type; } PreloadEntry;
typedef struct ModuleJob {
    struct ModuleJob *next;
    ScriptModule *root;
    JSValue resolve,reject;
    bool dynamic;
} ModuleJob;
typedef struct ModuleLink {
    struct ModuleLink *next;
    AsterNode *node;
    ScriptModule *module;
} ModuleLink;
struct ScriptModule {
    ScriptModule *next,*hash_next,*referring;
    ScriptModuleGraph *graph;
    ModuleLink *waiting; /* Tail of a FIFO ring of link elements waiting on this response. */
    AsterReferrerPolicy referrer_policy;
    ScriptModuleType type;
    bool credentials,preloaded,preload_only;
    HtmlBuffer key,base,integrity;
    ScriptModule **dependencies;
    PreloadEntry *preload_entries; /* Resolved imports of a hinted module, until its first real import. */
    size_t count,users;
    JSValue compiled,error;
    AsterResourceLoad *download;
    uint64_t retry_deadline,visit;
    AsterStatus status;
    ModuleState state;
    bool fetch_failed;
};
struct ScriptModuleGraph {
    AsterScript *script;
    ScriptModule *first,*last;
    ScriptModule *buckets[MODULE_BUCKETS];
    ModuleJob *jobs;
    ModuleLink *ready;
    AsterDeferred link_delivery;
    size_t count,active;
    uint64_t serial,visit,retry;
    bool driving,settling,unused_failures;
};
static void drive(ScriptModuleGraph *);
static void settle(ScriptModuleGraph *);
static size_t module_limit(const Aster *a)
{return (!MCU_OPTIMIZE && aster_budget_tier(a)==ASTER_BUDGET_TIER_DESKTOP)?MODULE_LIMIT_DESKTOP:MODULE_LIMIT_CONSTRAINED;}
static size_t module_downloads(const Aster *a)
{return (!MCU_OPTIMIZE && aster_budget_tier(a)==ASTER_BUDGET_TIER_DESKTOP)?MODULE_DOWNLOADS_DESKTOP:MODULE_DOWNLOADS_CONSTRAINED;}
static size_t bucket_index(const char *key,ScriptModuleType type)
{
    uint32_t h=2166136261u^(uint32_t)type;
    for(const unsigned char *p=(const unsigned char *)key;*p;++p)h=(h^*p)*16777619u;
    return h&(MODULE_BUCKETS-1u);
}
static void bucket_unlink(ScriptModuleGraph *g,ScriptModule *m)
{
    ScriptModule **slot=&g->buckets[bucket_index(html_string(&m->key),m->type)];
    while(*slot){if(*slot==m){*slot=m->hash_next;m->hash_next=NULL;return;}slot=&(*slot)->hash_next;}
}
static bool remote(const char *name)
{return !strncmp(name,"http://",7) || !strncmp(name,"https://",8);}
static ScriptModule *find_typed(AsterScript *s,const char *key,ScriptModuleType type)
{
    if(!s->module_graph)return NULL;
    for(ScriptModule *m=s->module_graph->buckets[bucket_index(key,type)];m;m=m->hash_next)
        if(!m->fetch_failed && m->type==type && !strcmp(html_string(&m->key),key))return m;
    return NULL;
}
static ScriptModule *find(AsterScript *s,const char *key)
{return find_typed(s,key,SCRIPT_MODULE_JS);}
const char *script_module_base(AsterScript *s,const char *name)
{ScriptModule *m=find(s,name);return m?html_string(&m->base):name;}
JSModuleDef *script_module_cached_typed(AsterScript *s,const char *name,ScriptModuleType type)
{
    ScriptModule *m=find_typed(s,name,type);
    if(m && m->state==MODULE_COMPILED)return JS_VALUE_GET_PTR(m->compiled);
    JS_ThrowTypeError(s->context,"Module graph is not prepared: %s",name);return NULL;
}
JSModuleDef *script_module_cached(AsterScript *s,const char *name)
{return script_module_cached_typed(s,name,SCRIPT_MODULE_JS);}
static ScriptModuleGraph *graph(AsterScript *s)
{
    if(!s->module_graph){
        s->module_graph=aster_allocate(s->owner,sizeof(*s->module_graph));
        if(s->module_graph)*s->module_graph=(ScriptModuleGraph){.script=s};
    }
    return s->module_graph;
}
/* Failed responses leave the module map. In-flight consumers still own their
 * original outcome while a new request for the same URL can be admitted. */
void script_module_release(ScriptModule *m)
{
    if(m && !--m->users && m->fetch_failed)m->graph->unused_failures=true;
}
static void clear_preload_names(ScriptModule *m)
{
    if(!m->preload_entries)return;
    Aster *a=m->graph->script->owner;
    for(size_t i=0;i<m->count;++i)aster_free(a,m->preload_entries[i].name);
    aster_free(a,m->preload_entries);m->preload_entries=NULL;
}
static void free_module(ScriptModuleGraph *g,ScriptModule *m)
{
    Aster *a=g->script->owner;
    JS_FreeValue(g->script->context,m->compiled);JS_FreeValue(g->script->context,m->error);
    html_buffer_free(a,&m->integrity);html_buffer_free(a,&m->key);html_buffer_free(a,&m->base);
    clear_preload_names(m);aster_free(a,m->dependencies);aster_free(a,m);
}
static void collect_failed(ScriptModuleGraph *g)
{
    if(!g->unused_failures || g->driving || g->settling)return;
    g->unused_failures=false;
    ScriptModule **slot=&g->first;
    g->last=NULL;
    while(*slot){
        ScriptModule *m=*slot;
        if(m->fetch_failed && !m->users){
            bucket_unlink(g,m);
            *slot=m->next;--g->count;free_module(g,m);
        }else{g->last=m;slot=&m->next;}
    }
}
static void append_link(ModuleLink **tail,ModuleLink *link)
{
    link->next=*tail?(*tail)->next:link;
    if(*tail)(*tail)->next=link;
    *tail=link;
}
static ModuleLink *take_link(ModuleLink **tail)
{
    ModuleLink *head=(*tail)->next;
    if(head==*tail)*tail=NULL;
    else (*tail)->next=head->next;
    return head;
}
static void deliver_link(Aster *owner,void *context)
{
    ScriptModuleGraph *g=context;
    ModuleLink *link=take_link(&g->ready);
    if(g->ready)(void)aster_defer(owner,&g->link_delivery,deliver_link,g);
    AsterNode *node=link->node;
    bool loaded=link->module && !link->module->fetch_failed && link->module->status!=ASTER_NOMEM;
    script_module_release(link->module);aster_free(owner,link);
    if(node->document==g->script->document)
        aster_script_dispatch_event(g->script,node,loaded?"load":"error",false,false,NULL);
    aster_node_release(node);
}
static void complete_links(ScriptModule *m)
{
    if(!m->waiting || (m->state!=MODULE_COMPILED && m->state!=MODULE_FAILED))return;
    ScriptModuleGraph *g=m->graph;
    if(g->ready){
        ModuleLink *head=g->ready->next;
        g->ready->next=m->waiting->next;
        m->waiting->next=head;
    }
    g->ready=m->waiting;m->waiting=NULL;
    if(!g->link_delivery.queued_in)(void)aster_defer(g->script->owner,&g->link_delivery,deliver_link,g);
}
AsterStatus script_module_link_event(AsterScript *s,AsterNode *node,ScriptModule *module)
{
    ScriptModuleGraph *g=graph(s);if(!g)return ASTER_NOMEM;
    ModuleLink *link=aster_allocate(s->owner,sizeof(*link));if(!link)return ASTER_NOMEM;
    AsterStatus status=aster_node_retain(node);
    if(status!=ASTER_OK){aster_free(s->owner,link);return status;}
    *link=(ModuleLink){.node=node,.module=module};
    if(module){
        ++module->users;append_link(&module->waiting,link);
        complete_links(module);
    }else{
        append_link(&g->ready,link);
        if(!g->link_delivery.queued_in)(void)aster_defer(s->owner,&g->link_delivery,deliver_link,g);
    }
    return ASTER_OK;
}
static void discard_links(Aster *owner,ModuleLink **tail)
{
    while(*tail){ModuleLink *link=take_link(tail);script_module_release(link->module);aster_node_release(link->node);aster_free(owner,link);}
}
static AsterStatus new_module(ScriptModuleGraph *g,const char *key,const char *base,bool external,ScriptModuleType type,ScriptModuleFetch options,ScriptModule *referring,ScriptModule **out)
{
    Aster *a=g->script->owner;
    if(g->count>=module_limit(a))return ASTER_LIMIT;
    ScriptModule *m=aster_allocate(a,sizeof(*m));if(!m)return ASTER_NOMEM;
    *m=(ScriptModule){.graph=g,.compiled=JS_UNDEFINED,.error=JS_UNDEFINED,.referring=referring,.type=type,
        .credentials=options.credentials,.referrer_policy=options.referrer_policy,.preloaded=options.preload,.preload_only=options.preload};
    if(!html_buffer_append(a,&m->key,key,strlen(key)) || !html_buffer_append(a,&m->base,base,strlen(base))){
        html_buffer_free(a,&m->key);html_buffer_free(a,&m->base);aster_free(a,m);return ASTER_NOMEM;
    }
    AsterStatus status=ASTER_OK;
    if(external){
        if(options.integrity.data){
            if(options.integrity.length && !html_buffer_append(a,&m->integrity,options.integrity.data,options.integrity.length))status=ASTER_NOMEM;
        }else status=script_module_integrity(g->script,key,&m->integrity);
    }
    if(status!=ASTER_OK){
        html_buffer_free(a,&m->integrity);html_buffer_free(a,&m->key);html_buffer_free(a,&m->base);
        aster_free(a,m);return status;
    }
    size_t h=bucket_index(html_string(&m->key),m->type);
    m->hash_next=g->buckets[h];g->buckets[h]=m;
    if(g->last)g->last->next=m;else g->first=m;g->last=m;++g->count;*out=m;return ASTER_OK;
}
static void fail(ScriptModule *m,AsterStatus status,bool exception)
{
    AsterScript *s=m->graph->script;m->state=MODULE_FAILED;m->status=status;
    if(!exception)JS_ThrowTypeError(s->context,"Module %s: %s",html_string(&m->key),aster_status_string(status));
    JS_FreeValue(s->context,m->error);m->error=JS_GetException(s->context);
    complete_links(m);
}
static void fetch_failed(ScriptModule *m,AsterStatus status)
{m->fetch_failed=true;if(!m->users)m->graph->unused_failures=true;fail(m,status,false);}
static AsterStatus exception_status(AsterScript *s,uint64_t failures)
{return s->owner->memory.allocation_failures!=failures?ASTER_NOMEM:s->interrupted?ASTER_LIMIT:ASTER_INVALID;}
static void demand(ScriptModule *);
static AsterStatus bind_request(ScriptModule *m,size_t index,const char *name,ScriptModuleType type)
{
    ScriptModule *child=find_typed(m->graph->script,name,type);
    if(!child){
        ScriptModuleFetch options={.credentials=m->credentials,.referrer_policy=m->referrer_policy};
        AsterStatus status=new_module(m->graph,name,name,true,type,options,m,&child);
        if(status!=ASTER_OK)return status;
    }
    m->dependencies[index]=child;++child->users;demand(child);
    return ASTER_OK;
}
/* Validate specifiers when compiling a hint. Fetch descendants only when
 * the application requests the graph, using those same resolved names. */
static void demand(ScriptModule *m)
{
    if(!m->preload_only)return;
    m->preload_only=false;
    if(m->state!=MODULE_COMPILED || !m->preload_entries)return;
    m->dependencies=aster_allocate(m->graph->script->owner,m->count*sizeof(*m->dependencies));
    if(!m->dependencies){fail(m,ASTER_NOMEM,false);clear_preload_names(m);return;}
    for(size_t i=0;i<m->count;++i){
        AsterStatus status=bind_request(m,i,m->preload_entries[i].name,m->preload_entries[i].type);
        if(status!=ASTER_OK){fail(m,status,false);break;}
    }
    clear_preload_names(m);
}
static void compile(ScriptModule *m,const char *source,size_t length)
{
    AsterScript *s=m->graph->script;Aster *a=s->owner;JSContext *ctx=s->context;
    if(m->integrity.length){
        AsterStringView metadata={html_string(&m->integrity),m->integrity.length};
        AsterStatus status=script_verify_integrity(metadata,(const unsigned char *)source,length);
        html_buffer_free(a,&m->integrity);
        if(status!=ASTER_OK){fetch_failed(m,status);return;}
    }
    if(length>=3 && !memcmp(source,"\xef\xbb\xbf",3)){source+=3;length-=3;}
    uint64_t failures=a->memory.allocation_failures;script_enter(s);
    if(m->type==SCRIPT_MODULE_JSON){
        JSValue parsed=JS_ParseJSON(ctx,source,length,html_string(&m->key));
        if(JS_IsException(parsed)){fail(m,exception_status(s,failures),true);goto done;}
        m->compiled=aster_qjs_new_json_module(ctx,html_string(&m->key),parsed);
        if(JS_IsException(m->compiled)){m->compiled=JS_UNDEFINED;fail(m,exception_status(s,failures),true);goto done;}
        m->state=MODULE_COMPILED;complete_links(m);goto done;
    }
    m->compiled=JS_Eval(ctx,source,length,html_string(&m->key),
        JS_EVAL_TYPE_MODULE|JS_EVAL_FLAG_COMPILE_ONLY|ASTER_QJS_MODULE_UNRESOLVED);
    if(JS_IsException(m->compiled)){m->compiled=JS_UNDEFINED;fail(m,exception_status(s,failures),true);goto done;}
    JSValue meta=JS_GetImportMeta(ctx,JS_VALUE_GET_PTR(m->compiled));
    int status=JS_IsException(meta)?-1:script_module_meta(s,meta,html_string(&m->base));
    JS_FreeValue(ctx,meta);if(status<0){fail(m,exception_status(s,failures),true);goto done;}
    int count=aster_qjs_module_request_count(m->compiled);m->count=(size_t)count;
    if(count && m->preload_only){
        m->preload_entries=aster_allocate(a,(size_t)count*sizeof(*m->preload_entries));
        if(!m->preload_entries){fail(m,ASTER_NOMEM,false);goto done;}
        memset(m->preload_entries,0,(size_t)count*sizeof(*m->preload_entries));
    }else if(count){
        m->dependencies=aster_allocate(a,(size_t)count*sizeof(*m->dependencies));
        if(!m->dependencies){fail(m,ASTER_NOMEM,false);goto done;}
    }
    for(int i=0;i<count;++i){
        JSValue attrs=aster_qjs_module_request_attributes(ctx,m->compiled,(unsigned)i);
        int req_type=JS_IsException(attrs)?-1:script_parse_module_type(ctx,attrs);
        JS_FreeValue(ctx,attrs);
        if(req_type<0){fail(m,exception_status(s,failures),true);goto done;}
        JSValue value=aster_qjs_module_request(ctx,m->compiled,(unsigned)i);const char *request=JS_IsException(value)?NULL:JS_ToCString(ctx,value);
        HtmlBuffer name={0};AsterStatus result=request?script_module_url(s,html_string(&m->base),request,&name):ASTER_NOMEM;
        JS_FreeCString(ctx,request);JS_FreeValue(ctx,value);
        if(result==ASTER_OK){
            if(m->preload_only){m->preload_entries[i]=(PreloadEntry){.name=name.data,.type=(ScriptModuleType)req_type};name=(HtmlBuffer){0};}
            else result=bind_request(m,(size_t)i,html_string(&name),(ScriptModuleType)req_type);
        }
        html_buffer_free(a,&name);
        if(result!=ASTER_OK){fail(m,result,false);goto done;}
    }
    m->state=MODULE_COMPILED;complete_links(m);
done:script_leave(s);
}
/* Network bodies and the public evaluate API take length-delimited input.
 * QuickJS also requires an accessible NUL at source[length]. */
static void compile_bytes(ScriptModule *m,const char *bytes,size_t length)
{
    HtmlBuffer code={0};Aster *a=m->graph->script->owner;
    if(html_buffer_append(a,&code,bytes,length))compile(m,html_string(&code),length);
    else fail(m,ASTER_NOMEM,false);
    html_buffer_free(a,&code);
}
static void retry(Aster *a,void *context)
{(void)a;ScriptModuleGraph *g=context;g->retry=0;drive(g);settle(g);}
static void queue_retry(ScriptModuleGraph *g)
{
    if(g->retry)return;
    AsterStatus status=aster_timer_start(g->script->owner,1000000,0,retry,g,&g->retry);
    if(status!=ASTER_OK)for(ScriptModule *m=g->first;m;m=m->next)if(m->state==MODULE_NEW)fail(m,status,false);
}
static void downloaded(Aster *a,const AsterResourceLoadResult *result,void *context)
{
    ScriptModule *m=context;ScriptModuleGraph *g=m->graph;AsterScript *s=g->script;
    AsterReferrerPolicy policy=resource_response_policy(m->download);
    if(policy!=ASTER_REFERRER_DEFAULT)m->referrer_policy=policy;
    aster_resource_load_release(m->download);m->download=NULL;--g->active;
    if(result->status==ASTER_BUSY){m->state=MODULE_NEW;queue_retry(g);return;}
    const char *type=result->content_type;
    AsterStringView mime=type?web_mime_essence(type,strlen(type)):(AsterStringView){0};
    bool mime_ok=type && (m->type==SCRIPT_MODULE_JSON?script_json_mime(mime):script_javascript_mime(mime));
    if(result->status!=ASTER_OK)fetch_failed(m,result->status);
    else if(!mime_ok)fetch_failed(m,ASTER_UNSUPPORTED);
    else {
        HtmlBuffer base={0};bool ok=html_buffer_append(a,&base,result->url,strlen(result->url));
        const char *fragment=strchr(html_string(&m->key),'#');
        if(ok && fragment && !strchr(html_string(&base),'#'))ok=html_buffer_append(a,&base,fragment,strlen(fragment));
        if(!ok){html_buffer_free(a,&base);fail(m,ASTER_NOMEM,false);}
        else {html_buffer_free(a,&m->base);m->base=base;compile_bytes(m,(const char *)result->data,result->length);}
    }
    drive(g);settle(g);
    if(!a->closed && s->document->resources_complete){AsterStatus status=s->document->resources_complete(s);
        if(status!=ASTER_OK && status!=ASTER_INVALID && a->task_error==ASTER_OK)a->task_error=status;}
}
static void drive(ScriptModuleGraph *g)
{
    if(g->driving || g->script->owner->closed)return;g->driving=true;
    AsterScript *s=g->script;Aster *a=s->owner;
    for(ScriptModule *m=g->first;m;m=m->next){
        if(m->state!=MODULE_NEW)continue;
        const char *name=html_string(&m->key);
        if(remote(name)){
            if(g->retry || g->active>=module_downloads(a))continue;
            uint64_t now=aster_now_ns(a);
            if(!m->retry_deadline){
                uint64_t span=aster_budget_tier(a)==ASTER_BUDGET_TIER_DESKTOP ? UINT64_C(30000000000) : UINT64_C(15000000000);
                m->retry_deadline=UINT64_MAX-now<span?UINT64_MAX:now+span;
            }
            if(now>=m->retry_deadline){fetch_failed(m,ASTER_TIMEOUT);continue;}
            AsterResourceLoadOptions options={.url=name,.referrer_policy=m->referrer_policy,
                .referrer=m->referring?html_string(&m->referring->base):s->document->address,
                .remote_initiator=remote(html_string(&s->document->source_path))};
            AsterStatus status=dom_load_subresource(s->document,&options,m->preloaded?"link":"script",downloaded,m,&m->download);
            if(status==ASTER_BUSY){queue_retry(g);continue;}
            if(status!=ASTER_OK){fetch_failed(m,status);continue;}
            resource_set_cors(m->download,m->credentials);
            m->state=MODULE_FETCHING;++g->active;
        }else if(!strncmp(name,"data:",5)){
            HtmlBuffer code={0};AsterStringView type={0};
            AsterStatus status=web_data_url_decode(a,name,&code,&type);
            bool mime_ok=m->type==SCRIPT_MODULE_JSON?script_json_mime(type):script_javascript_mime(type);
            if(status==ASTER_OK && !mime_ok)status=ASTER_UNSUPPORTED;
            if(status==ASTER_OK)compile(m,html_string(&code),code.length);
            else fetch_failed(m,status);
            html_buffer_free(a,&code);
        }else if(!strncmp(name,"blob:",5)){
            const unsigned char *data=NULL;size_t length=0;AsterStringView type={0};
            AsterStatus status=script_blob_url_lookup(s,name,&data,&length,&type);
            AsterStringView mime=type.length?web_mime_essence(type.data,type.length):(AsterStringView){0};
            bool mime_ok=type.length && (m->type==SCRIPT_MODULE_JSON?script_json_mime(mime):script_javascript_mime(mime));
            if(status==ASTER_OK && !mime_ok)status=ASTER_UNSUPPORTED;
            if(status==ASTER_OK)compile_bytes(m,(const char *)data,length);
            else fetch_failed(m,status);
        }else{
            size_t end=strcspn(name,"?#");char saved=m->key.data[end];m->key.data[end]=0;
            unsigned char *bytes=NULL;size_t size=0;AsterStatus status=aster_resource_read_all(a,m->key.data,a->memory.limit_bytes,&bytes,&size);m->key.data[end]=saved;
            if(status==ASTER_OK)compile(m,(const char *)bytes,size);else fetch_failed(m,status);aster_free(a,bytes);
        }
    }
    g->driving=false;
}
static ScriptModule *visit(ScriptModule *m,uint64_t serial,bool *ready)
{
    if(m->visit==serial)return NULL;m->visit=serial;
    if(m->state==MODULE_FAILED)return m;
    if(m->state!=MODULE_COMPILED || m->preload_only){*ready=false;return NULL;}
    for(size_t i=0;i<m->count;++i){ScriptModule *failed=visit(m->dependencies[i],serial,ready);if(failed)return failed;}
    return NULL;
}
AsterStatus script_module_status(ScriptModule *m,bool *ready)
{
    *ready=true;ScriptModuleGraph *g=m->graph;ScriptModule *failed=visit(m,++g->visit,ready);
    return failed?failed->status:ASTER_OK;
}
const char *script_module_failed_resource(ScriptModule *m)
{
    bool ready=true;ScriptModule *failed=visit(m,++m->graph->visit,&ready);
    return failed && failed->fetch_failed?html_string(&failed->key):NULL;
}
static JSValue evaluate(ScriptModule *root,bool namespace)
{
    ScriptModuleGraph *g=root->graph;AsterScript *s=g->script;JSContext *ctx=s->context;bool ready=true;
    uint64_t serial=++g->visit;ScriptModule *failed=visit(root,serial,&ready);
    if(failed)return JS_Throw(ctx,JS_DupValue(ctx,failed->error));
    if(!ready)return JS_ThrowTypeError(ctx,"Module graph is still loading");
    for(ScriptModule *m=g->first;m;m=m->next)if(m->visit==serial){
        for(size_t i=0;i<m->count;++i)if(aster_qjs_module_bind(m->compiled,(unsigned)i,m->dependencies[i]->compiled)<0)return JS_ThrowInternalError(ctx,"module dependency binding");
        if(aster_qjs_module_ready(m->compiled)<0)return JS_ThrowInternalError(ctx,"module graph readiness");
    }
    uint64_t failures=s->owner->memory.allocation_failures;script_enter(s);
    JSValue result=JS_EvalFunction(ctx,JS_DupValue(ctx,root->compiled));
    if(JS_IsException(result)){
        AsterStatus status=exception_status(s,failures);fail(root,status,true);
        /* A failed allocation can leave QuickJS closure creation partially
         * committed. Never re-enter those records; a fresh realm can reload. */
        if(status==ASTER_NOMEM)for(ScriptModule *m=g->first;m;m=m->next)if(m!=root && m->visit==serial){
            m->state=MODULE_FAILED;m->status=status;JS_FreeValue(ctx,m->error);m->error=JS_DupValue(ctx,root->error);}
        result=JS_Throw(ctx,JS_DupValue(ctx,root->error));
    }
    else if(namespace){JSValue mapped=aster_qjs_module_namespace_promise(ctx,root->compiled,result);JS_FreeValue(ctx,result);result=mapped;}
    script_leave(s);return result;
}
JSValue script_module_evaluate(ScriptModule *root)
{return evaluate(root,false);}
static AsterStatus prepare_module(AsterScript *s,const char *name,const char *source,size_t size,bool external,
                                  ScriptModuleType type,ScriptModuleFetch options,ScriptModule *referring,ScriptModule **out)
{
    *out=NULL;ScriptModuleGraph *g=graph(s);if(!g)return ASTER_NOMEM;
    collect_failed(g);
    ScriptModule *m=external?find_typed(s,name,type):NULL;AsterStatus status=ASTER_OK;
    if(!m){
        char key[64];const char *identity=name;
        if(!external){snprintf(key,sizeof(key),"aster:inline-module:%llu",(unsigned long long)++g->serial);identity=key;}
        status=new_module(g,identity,name,external,type,options,referring,&m);if(status!=ASTER_OK)return status;
        if(!external)compile_bytes(m,source,size);
    }
    ++m->users;if(!options.preload)demand(m);
    drive(g);*out=m;return ASTER_OK;
}
AsterStatus script_module_prepare_element(AsterScript *s,const char *name,const char *source,size_t size,bool external,
                                          ScriptModuleFetch options,ScriptModule **out)
{
    return prepare_module(s,name,source,size,external,SCRIPT_MODULE_JS,options,NULL,out);
}
AsterStatus script_module_prepare(AsterScript *s,const char *name,const char *source,size_t size,bool external,ScriptModule **out)
{
    return script_module_prepare_element(s,name,source,size,external,(ScriptModuleFetch){.referrer_policy=s->document->outgoing_policy},out);
}
static void free_job(ScriptModuleGraph *g,ModuleJob *job)
{script_module_release(job->root);JS_FreeValue(g->script->context,job->resolve);JS_FreeValue(g->script->context,job->reject);aster_free(g->script->owner,job);}
static void settle(ScriptModuleGraph *g)
{
    if(g->settling || g->script->owner->closed)return;g->settling=true;
    AsterScript *s=g->script;ModuleJob **slot=&g->jobs;
    while(*slot && !s->owner->closed){
        ModuleJob *job=*slot;bool ready;AsterStatus status=script_module_status(job->root,&ready);
        if(status==ASTER_OK && !ready){slot=&job->next;continue;}*slot=job->next;
        script_enter(s);JSValue value=evaluate(job->root,job->dynamic);
        if(job->dynamic){
            bool exception=JS_IsException(value);if(exception)value=JS_GetException(s->context);
            JSValue result=JS_Call(s->context,exception?job->reject:job->resolve,JS_UNDEFINED,1,(JSValueConst *)&value);
            if(JS_IsException(result))script_report_exception(s);JS_FreeValue(s->context,result);
        }else if(JS_IsException(value))script_report_exception(s);
        else if(script_track_module(s,value)<0)script_report_exception(s);
        JS_FreeValue(s->context,value);script_leave(s);free_job(g,job);
    }
    g->settling=false;
}
AsterStatus script_module_submit(AsterScript *s,const char *name,const char *source,size_t size)
{
    ScriptModule *root;AsterStatus status=script_module_prepare(s,name,source,size,false,&root);if(status!=ASTER_OK)return status;
    bool ready;status=script_module_status(root,&ready);
    if(ready || status!=ASTER_OK){
        uint64_t failures=s->owner->memory.allocation_failures;JSValue value=script_module_evaluate(root);
        if(JS_IsException(value)){if(status==ASTER_OK)status=exception_status(s,failures);script_report_exception(s);}
        else if(script_track_module(s,value)<0){status=ASTER_NOMEM;script_report_exception(s);}
        JS_FreeValue(s->context,value);script_module_release(root);return status;
    }
    ModuleJob *job=aster_allocate(s->owner,sizeof(*job));if(!job){script_module_release(root);return ASTER_NOMEM;}
    *job=(ModuleJob){.next=s->module_graph->jobs,.root=root,.resolve=JS_UNDEFINED,.reject=JS_UNDEFINED};s->module_graph->jobs=job;return ASTER_OK;
}
static void dynamic_import(JSContext *ctx,const char *base,const char *request,JSValueConst attrs,JSValueConst functions[2],void *context)
{
    AsterScript *s=script_context(ctx);
    if(!s)s=context;
    HtmlBuffer name={0};ScriptModule *root=NULL;
    int req_type=script_parse_module_type(ctx,attrs);
    if(req_type<0){
        JSValue error=JS_GetException(ctx);
        JSValue result=JS_Call(ctx,functions[1],JS_UNDEFINED,1,(JSValueConst *)&error);
        JS_FreeValue(ctx,result);JS_FreeValue(ctx,error);return;
    }
    ScriptModule *referring=find(s,base);
    ScriptModuleFetch options={.credentials=referring && referring->credentials,
        .referrer_policy=referring?referring->referrer_policy:s->document->outgoing_policy};
    AsterStatus status=script_module_url(s,referring?html_string(&referring->base):base,request,&name);
    if(status==ASTER_OK)status=prepare_module(s,html_string(&name),NULL,0,true,(ScriptModuleType)req_type,options,referring,&root);
    html_buffer_free(s->owner,&name);ModuleJob *job=NULL;
    if(status==ASTER_OK){job=aster_allocate(s->owner,sizeof(*job));if(!job)status=ASTER_NOMEM;}
    if(status!=ASTER_OK){script_module_release(root);script_status(ctx,status);JSValue error=JS_GetException(ctx);
        JSValue result=JS_Call(ctx,functions[1],JS_UNDEFINED,1,(JSValueConst *)&error);JS_FreeValue(ctx,result);JS_FreeValue(ctx,error);return;}
    *job=(ModuleJob){.next=s->module_graph->jobs,.root=root,.resolve=JS_DupValue(ctx,functions[0]),.reject=JS_DupValue(ctx,functions[1]),.dynamic=true};
    s->module_graph->jobs=job;settle(s->module_graph);
}
void script_module_graph_init(AsterScript *s)
{
#if ENABLE_IFRAME
    if(!s->shared_runtime)
#endif
        aster_qjs_set_dynamic_import(s->runtime,dynamic_import,s);
}
void script_module_graph_cancel(AsterScript *s)
{
    ScriptModuleGraph *g=s->module_graph;if(!g)return;aster_timer_cancel(s->owner,g->retry);g->retry=0;
    aster_deferred_cancel(s->owner,&g->link_delivery);discard_links(s->owner,&g->ready);
    for(ScriptModule *m=g->first;m;m=m->next)discard_links(s->owner,&m->waiting);
    for(ScriptModule *m=g->first;m;m=m->next)if(m->state==MODULE_NEW || m->state==MODULE_FETCHING){
        aster_resource_load_release(m->download);m->download=NULL;fail(m,ASTER_CANCELLED,false);}
    g->active=0;
    while(g->jobs){ModuleJob *job=g->jobs;g->jobs=job->next;free_job(g,job);}
}
void script_module_graph_destroy(AsterScript *s)
{
#if ENABLE_IFRAME
    if(!s->shared_runtime)
#endif
        aster_qjs_set_dynamic_import(s->runtime,NULL,NULL);
    ScriptModuleGraph *g=s->module_graph;if(!g)return;
    script_module_graph_cancel(s);
    while(g->first){ScriptModule *m=g->first;g->first=m->next;free_module(g,m);}
    aster_free(s->owner,g);s->module_graph=NULL;
}
