/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "../resource/resource_internal.h"
#include "script_internal.h"
#include "../resource/data_url.h"
#include "document_style.h"
#if ENABLE_IFRAME
#include "../dom/iframe.h"
#endif
typedef enum { SOURCE_BLOCKING,SOURCE_ASYNC,SOURCE_DEFERRED,SOURCE_ORDERED } SourceMode;
struct ScriptSource {
    ScriptSource *next;
    AsterScript *script;
    AsterNode *node;
    HtmlBuffer code, name, integrity;
    AsterScriptBytecode bytecode;
    AsterResourceLoad *download;
    ScriptModule *module_record;
    AsterHTMLParser *parser;
    AsterStatus status;
    SourceMode mode;
    uint32_t line_offset,column_offset;
    uint64_t task;
    bool module, external,ready,import_map,muted,resource_limited;
};
static bool has(AsterNode *n,const char *name)
{ bool present; aster_node_attribute(n,name,&present); return present; }
static AsterStringView trim(AsterStringView value)
{
    while (value.length && html_space((unsigned char)value.data[0])) { ++value.data; --value.length; }
    while (value.length && html_space((unsigned char)value.data[value.length-1])) --value.length;
    return value;
}
static bool type_equal(AsterStringView value,const char *name)
{
    if (value.length!=strlen(name)) return false;
    for (size_t i=0;i<value.length;++i) if (html_lower((unsigned char)value.data[i])!=(unsigned char)name[i]) return false;
    return true;
}
static ScriptModuleFetch module_options(AsterNode *node,bool preload)
{
    bool present;
    AsterStringView integrity=aster_node_attribute(node,"integrity",&present);
    AsterStringView policy=aster_node_attribute(node,"referrerpolicy",NULL);
    AsterReferrerPolicy referrer=resource_referrer_policy(policy.data,policy.length);
    return (ScriptModuleFetch){.preload=preload,
        .integrity=present?integrity:(AsterStringView){0},
        .referrer_policy=referrer?referrer:node->document->outgoing_policy,
        .credentials=type_equal(aster_node_attribute(node,"crossorigin",NULL),"use-credentials")};
}
static bool classic_type(AsterStringView value,bool language)
{
    static const char *const text[]={"javascript","ecmascript","javascript1.0","javascript1.1",
        "javascript1.2","javascript1.3","javascript1.4","javascript1.5","jscript","livescript","x-ecmascript","x-javascript"};
    if(!language){
        if(value.length>=12 && type_equal((AsterStringView){value.data,12},"application/")){
            value.data+=12;value.length-=12;
            return type_equal(value,"javascript") || type_equal(value,"ecmascript") ||
                   type_equal(value,"x-javascript") || type_equal(value,"x-ecmascript");
        }
        if(value.length<5 || !type_equal((AsterStringView){value.data,5},"text/"))return false;
        value.data+=5;value.length-=5;
    }
    for(size_t i=0;i<sizeof(text)/sizeof(text[0]);++i)if(type_equal(value,text[i]))return true;
    return false;
}
bool script_javascript_mime(AsterStringView type)
{
    return classic_type(type,false);
}
static bool blocked_classic_mime(AsterStringView type)
{
    const char *slash=type.data?memchr(type.data,'/',type.length):NULL;
    if(!slash)return false;
    AsterStringView family={type.data,(size_t)(slash-type.data)};
    return type_equal(family,"audio") || type_equal(family,"image") ||
           type_equal(family,"video") || type_equal(type,"text/csv");
}
static void free_source(ScriptSource *source)
{
    Aster *a=source->script->owner;
    aster_resource_load_release(source->download);aster_timer_cancel(a,source->task);
    script_module_release(source->module_record);
    html_buffer_free(a,&source->integrity);
    aster_node_release(source->node); html_buffer_free(a,&source->code); html_buffer_free(a,&source->name);
    aster_free(a,source);
}
static void report(Aster *,AsterStatus);
static bool ready_to_complete(AsterScript *s)
{
    return s->document_finished && !s->pending_script_finish && !s->async_scripts && !s->executing_async && !s->ordered &&
        !s->draining_ordered && !s->document->pending_images && !s->playback_delays &&
        !css_document_resources_pending(s->document,false) && s->document->ready_state!=2;
}
static AsterStatus dispatch_complete(AsterScript *s)
{
    if(s->document->finish_fragment){
        AsterStatus status=s->document->finish_fragment(s->document->view);
        if(status!=ASTER_OK)return status;
    }
    s->document->ready_state=2;
    script_navigation_phase(s,NAV_COMPLETE);
    AsterStatus status=aster_script_dispatch_event(s,s->document->root,"readystatechange",false,false,NULL);
    if (status==ASTER_OK){
        script_navigation_phase(s,NAV_LOAD_START);
        status=script_window_load(s);
        script_navigation_phase(s,NAV_LOAD_END);
    }
#if ENABLE_IFRAME
    if (s->document->host_iframe)
        dom_iframe_fire_load(s->document->host_iframe);
#endif
    return status;
}
static void run_complete(Aster *owner,void *opaque)
{
    AsterScript *s=opaque;
    s->load_task=0;
    if(!owner->closed && ready_to_complete(s))report(owner,dispatch_complete(s));
}
static AsterStatus schedule_complete(AsterScript *s)
{
    if(s->load_task || s->document->ready_state==2)return ASTER_OK;
    return aster_timer_start(s->owner,0,0,run_complete,s,&s->load_task);
}
static AsterStatus complete(void *opaque)
{
    AsterScript *s=opaque;
    if(s->owner->closed)return ASTER_CLOSED;
    return ready_to_complete(s)?schedule_complete(s):ASTER_OK;
}
/* Identify the failed resource without logging URL credentials, query strings
 * or inline data. The caller may be reporting allocation failure. */
static void log_source_failure(ScriptSource *source,const char *resource)
{
    const char *status=aster_status_string(source->status);
    const char *path=resource?resource:html_string(&source->name);
    if(!strncmp(path,"https://",8) || !strncmp(path,"http://",7)){
        path=strstr(path,"://")+3;path+=strcspn(path,"/?#");
    }else if(strchr(path,':'))path="";
    size_t length=strcspn(path,"?#");
    if(!length){script_log(source->script,true,status,strlen(status));return;}
    char text[320];
    int count=snprintf(text,sizeof(text),"%s load %.*s: %s",source->module?"module":"script",
                       (int)(length>240?240:length),path,status);
    if(count>0)script_log(source->script,true,text,strlen(text));
}
static AsterStatus execute_ex(ScriptSource *source,AsterHTMLParser *parser,bool *out_yielded)
{
    if (out_yielded) *out_yielded=false;
    AsterScript *s=source->script;
    /* HTML: abort when the node left its preparation-time document. */
    if (source->node->document!=s->document) return ASTER_OK;
    const char *failed_resource=source->status!=ASTER_OK && source->module_record?
        script_module_failed_resource(source->module_record):NULL;
    if(source->status!=ASTER_OK && (!source->module_record || failed_resource ||
        source->status==ASTER_NOMEM || source->status==ASTER_LIMIT)){
        if(!source->import_map)log_source_failure(source,failed_resource);
        if(!s->owner->closed)aster_script_dispatch_event(s,source->node,"error",false,false,NULL);
        /* A per-file byte limit fails this fetch. VM and graph limits still
         * propagate to the host. Subsequent parser scripts can run normally. */
        if(source->status==ASTER_NOMEM || (source->status==ASTER_LIMIT && !source->resource_limited && !failed_resource))
            return source->status;
        return s->owner->closed?ASTER_CLOSED:ASTER_OK;
    }
    AsterNode *previous_node=s->document->current_script;
    AsterHTMLParser *previous_parser=s->parser;
    s->document->current_script=source->module || dom_shadow_host(dom_tree_root(source->node,false)) ? NULL : source->node;
    s->parser=parser;
    AsterStatus status;
    if(source->module){
        status=script_sync(s);
        if(status==ASTER_OK){
            uint64_t failures=s->owner->memory.allocation_failures;script_enter(s);
            JSValue result=script_module_evaluate(source->module_record);
            if(!JS_IsException(result) && script_track_module(s,result)<0){JS_FreeValue(s->context,result);result=JS_EXCEPTION;}
            status=JS_IsException(result)?(s->owner->memory.allocation_failures!=failures?ASTER_NOMEM:s->interrupted?ASTER_LIMIT:ASTER_INVALID):ASTER_OK;
            if(status!=ASTER_OK)script_report_exception(s);JS_FreeValue(s->context,result);script_leave(s);
        }
    }else status=script_evaluate_classic(s,html_string(&source->code),source->code.length,
                    html_string(&source->name),source->bytecode,source->muted,source->line_offset,source->column_offset);
    s->document->current_script=previous_node; s->parser=previous_parser;
    if (!s->executing && !s->owner->closed) {
        AsterStatus jobs=(!parser && out_yielded && s->owner->turn_ctx)
            ? script_checkpoint_turn(s) : aster_script_checkpoint(s);
        if (jobs!=ASTER_OK && jobs!=ASTER_INVALID) status=jobs;
        if (!parser && out_yielded && aster_turn_yielded(s->owner)) {
            /* Microtask checkpoint yielded mid-turn: hold the source so its
             * load/error event fires strictly after microtasks finish. */
            s->pending_script_finish=source;
            s->pending_script_failed=status!=ASTER_OK && status!=ASTER_INVALID;
            *out_yielded=true;
            return ASTER_OK;
        }
    }
    if (!s->owner->closed) {
        /* Script syntax/link/runtime errors are reported execution errors,
         * not failed fetches. Only external scripts receive a load event;
         * an inline module does not acquire one by finishing evaluation. */
        bool failed=status!=ASTER_OK && status!=ASTER_INVALID;
        if(failed && (source->external || source->module))
            aster_script_dispatch_event(s,source->node,"error",false,false,NULL);
        else if(source->external)
            aster_script_dispatch_event(s,source->node,"load",false,false,NULL);
    }
    /* JS exceptions are reported and do not abort document construction. */
    return status==ASTER_INVALID ? ASTER_OK : status;
}
static AsterStatus execute(ScriptSource *source,AsterHTMLParser *parser)
{
    return execute_ex(source,parser,NULL);
}
static void report(Aster *a,AsterStatus status)
{if(a->task_error==ASTER_OK && status!=ASTER_OK && status!=ASTER_CLOSED && status!=ASTER_CANCELLED)a->task_error=status;}
static void unlink_source(ScriptSource **slot,ScriptSource *source)
{while(*slot && *slot!=source)slot=&(*slot)->next;if(*slot)*slot=source->next;}
static AsterStatus drain_deferred(AsterScript *s);
static AsterStatus resource_progress(void *opaque);
static void resume_loading(Aster *owner,void *opaque)
{
    AsterScript *s=opaque;
    if (!owner->closed) report(owner,resource_progress(s));
}
static void schedule_loading_resume(AsterScript *s)
{
    if (!s->owner->closed && !s->loading_resume.queued_in)
        (void)aster_defer(s->owner,&s->loading_resume,resume_loading,s);
}
static AsterStatus flush_pending_finish(AsterScript *s)
{
    ScriptSource *source=s->pending_script_finish;
    if (!source) return ASTER_OK;
    bool failed=s->pending_script_failed;
    s->pending_script_finish=NULL;
    s->pending_script_failed=false;
    if (!s->owner->closed) {
        if (failed && (source->external || source->module))
            aster_script_dispatch_event(s,source->node,"error",false,false,NULL);
        else if (source->external)
            aster_script_dispatch_event(s,source->node,"load",false,false,NULL);
    }
    free_source(source);
    return s->owner->closed ? ASTER_CLOSED : ASTER_OK;
}
static void async_ready(Aster *a,void *opaque)
{
    ScriptSource *source=opaque; AsterScript *s=source->script;source->task=0;
    unlink_source(&s->async_scripts,source);
    bool previous=s->executing_async;s->executing_async=true;
    bool yielded=false;
    report(a,execute_ex(source,NULL,&yielded));
    if (!yielded) free_source(source);
    s->executing_async=previous;
    if (!s->owner->closed && !yielded) report(a,complete(s));
}
static AsterStatus schedule_ordered(AsterScript *s);
static void run_ordered(Aster *owner,void *context)
{
    ScriptSource *source=context;AsterScript *s=source->script;
    source->task=0;s->draining_ordered=true;
    /* Drain already-ready entries in this task, yielding between scripts when
     * a host turn budget is exhausted so input and rendering stay responsive. */
    while (!owner->closed && !s->pending_script_finish && s->ordered && s->ordered->ready) {
        source=s->ordered;s->ordered=source->next;
        if(!s->ordered)s->ordered_tail=NULL;
        bool yielded=false;
        AsterStatus status=execute_ex(source,NULL,&yielded);
        if (!yielded) free_source(source);
        report(owner,status);
        if(status!=ASTER_OK || yielded || aster_turn_budget_exhausted(owner))break;
    }
    s->draining_ordered=false;
    if(!owner->closed && !s->pending_script_finish){report(owner,schedule_ordered(s));report(owner,complete(s));}
}
static AsterStatus schedule_ordered(AsterScript *s)
{
    ScriptSource *head=s->ordered;
    if(s->draining_ordered || !head || !head->ready || head->task)return ASTER_OK;
    return aster_timer_start(s->owner,0,0,run_ordered,head,&head->task);
}
static void drop_blocked(void *context)
{ScriptSource *source=context;unlink_source(&source->script->blocking_scripts,source);free_source(source);}
static AsterStatus run_blocked(void *context,AsterHTMLParser *parser)
{
    ScriptSource *source=context;unlink_source(&source->script->blocking_scripts,source);
    AsterStatus status=execute(source,parser);free_source(source);return status;
}
static void source_ready(Aster *a,ScriptSource *source)
{
    source->ready=true;
    if(source->mode==SOURCE_ASYNC)async_ready(a,source);
    else if(source->mode==SOURCE_ORDERED)report(a,schedule_ordered(source->script));
    else report(a,resource_progress(source->script));
}
static AsterStatus verify_classic(ScriptSource *source,const unsigned char *bytes,size_t size)
{
    if(!source->integrity.length)return ASTER_OK;
    AsterStringView metadata={source->integrity.data,source->integrity.length};
    AsterStatus status=source->muted?ASTER_DENIED:script_verify_integrity(metadata,bytes,size);
    html_buffer_free(source->script->owner,&source->integrity);
    return status;
}
static void read_data_script(Aster *a,void *context)
{
    ScriptSource *source=context;
    source->task=0;
    AsterStringView type={0};
    source->status=web_data_url_decode(a,html_string(&source->name),&source->code,&type);
    source->resource_limited=source->status==ASTER_LIMIT;
    if(source->status==ASTER_OK && blocked_classic_mime(type))source->status=ASTER_UNSUPPORTED;
    if(source->status==ASTER_OK)
        source->status=verify_classic(source,(const unsigned char *)html_string(&source->code),source->code.length);
    source_ready(a,source);
}
static bool append_utf8_lossy(Aster *a,HtmlBuffer *out,const unsigned char *bytes,size_t len);
static void read_blob_script(Aster *a,void *context)
{
    ScriptSource *source=context;
    source->task=0;
    const unsigned char *data=NULL;size_t length=0;AsterStringView type={0};
    source->status=script_blob_url_lookup(source->script,html_string(&source->name),&data,&length,&type);
    if(source->status==ASTER_OK && type.length && blocked_classic_mime(web_mime_essence(type.data,type.length)))
        source->status=ASTER_UNSUPPORTED;
    if(source->status==ASTER_OK)source->status=verify_classic(source,data,length);
    if(source->status==ASTER_OK && length && !append_utf8_lossy(a,&source->code,data,length))
        source->status=ASTER_NOMEM;
    source_ready(a,source);
}
static size_t valid_utf8_len(const unsigned char *bytes,size_t len,size_t pos)
{
    unsigned char b0=bytes[pos];
    if(b0<0x80)return 1;
    if(b0>=0xc2 && b0<=0xdf){
        if(pos+1<len && bytes[pos+1]>=0x80 && bytes[pos+1]<=0xbf)return 2;
        return 0;
    }
    if(b0>=0xe0 && b0<=0xef){
        unsigned char lo=b0==0xe0?0xa0:0x80,hi=b0==0xed?0x9f:0xbf;
        if(pos+2<len && bytes[pos+1]>=lo && bytes[pos+1]<=hi && bytes[pos+2]>=0x80 && bytes[pos+2]<=0xbf)return 3;
        return 0;
    }
    if(b0>=0xf0 && b0<=0xf4){
        unsigned char lo=b0==0xf0?0x90:0x80,hi=b0==0xf4?0x8f:0xbf;
        if(pos+3<len && bytes[pos+1]>=lo && bytes[pos+1]<=hi &&
           bytes[pos+2]>=0x80 && bytes[pos+2]<=0xbf && bytes[pos+3]>=0x80 && bytes[pos+3]<=0xbf)return 4;
        return 0;
    }
    return 0;
}
static bool append_utf8_lossy(Aster *a,HtmlBuffer *out,const unsigned char *bytes,size_t len)
{
    size_t run_start=0,i=0;
    while(i<len){
        size_t step=valid_utf8_len(bytes,len,i);
        if(step){i+=step;continue;}
        if(i>run_start && !html_buffer_append(a,out,(const char *)(bytes+run_start),i-run_start))return false;
        if(!html_buffer_append(a,out,"\xef\xbf\xbd",3))return false;
        ++i;
        run_start=i;
    }
    if(run_start<len && !html_buffer_append(a,out,(const char *)(bytes+run_start),len-run_start))return false;
    return true;
}
static void downloaded(Aster *a,const AsterResourceLoadResult *result,void *context)
{
    ScriptSource *source=context;
    source->muted=!resource_origin_clean(source->download);
    const char *fragment=resource_navigation_fragment(source->download);
    source->status=result->status;
    source->resource_limited=result->status==ASTER_LIMIT;
    const char *type=result->content_type;
    if(source->status==ASTER_OK && type && blocked_classic_mime(web_mime_essence(type,strlen(type))))
        source->status=ASTER_UNSUPPORTED;
    if(source->status==ASTER_OK)source->status=verify_classic(source,result->data,result->length);
    if(source->status==ASTER_OK){
        html_buffer_clear(&source->name);
        if(!html_buffer_append(a,&source->name,result->url,strlen(result->url)) ||
           (fragment && (!html_buffer_cp(a,&source->name,'#') || !html_buffer_append(a,&source->name,fragment,strlen(fragment)))) ||
           !append_utf8_lossy(a,&source->code,result->data,result->length))source->status=ASTER_NOMEM;
    }
    aster_resource_load_release(source->download);source->download=NULL;
    source_ready(a,source);
}
static AsterStatus prepare(void *opaque,AsterHTMLParser *parser,AsterNode *node)
{
    AsterScript *s=opaque;
    /* A parser script can inspect mutations made since the previous script.
     * Drain pending jobs before preparation when the JS stack is empty. */
    if(parser && !s->executing && JS_IsJobPending(s->runtime)){
        AsterStatus status=aster_node_retain(node);
        if(status!=ASTER_OK)return status;
        status=script_drain_jobs(s);
        aster_node_release(node);
        if(status!=ASTER_OK && status!=ASTER_INVALID)return status;
    }
    if(node->script_flags & DOM_SCRIPT_STARTED)return ASTER_OK;
    if(parser){
        node->script_flags &= ~DOM_SCRIPT_PARSER;
        if(!has(node,"async"))node->script_flags |= DOM_SCRIPT_FORCE_ASYNC;
    }
    if(dom_tree_root(node,true)!=s->document->root)return ASTER_OK;
    bool external,typed;
    AsterStringView src=aster_node_attribute(node,"src",&external);
    if(!external){
        AsterNode *c=node->first;
        while(c && (!(c->type==ASTER_NODE_TEXT || c->type==ASTER_NODE_CDATA) || !c->data.length))c=c->next;
        if(!c)return ASTER_OK;
    }
    AsterStringView type=aster_node_attribute(node,"type",&typed);
    if(!typed)type=aster_node_attribute(node,"language",NULL);
    bool classic=!type.length;
    bool map=typed && type_equal(type,"importmap");
    if(typed)type=trim(type);
    bool module=typed && type_equal(type,"module");
    if(!classic && !module && !map && !classic_type(type,!typed))return ASTER_OK;
    node->script_flags |= DOM_SCRIPT_STARTED;
    if(parser)node->script_flags &= ~DOM_SCRIPT_FORCE_ASYNC;
    if (!module && !map && has(node,"nomodule")) return ASTER_OK;
    if (!module && !map && has(node,"for") && has(node,"event")){
        AsterStringView target=trim(aster_node_attribute(node,"for",NULL)),event=trim(aster_node_attribute(node,"event",NULL));
        if(!type_equal(target,"window") || (!type_equal(event,"onload") && !type_equal(event,"onload()")))return ASTER_OK;
    }
    AsterStatus resources=map?ASTER_OK:css_document_resources_update(s->document);if(resources!=ASTER_OK)return resources;
    ScriptSource *source=aster_allocate(s->owner,sizeof(*source)); if (!source) return ASTER_NOMEM;
    *source=(ScriptSource){.script=s,.node=node,.module=module,.import_map=map,.external=external,.ready=true}; aster_node_retain(node);
    if(external || module){
        if(has(node,"async") || (node->script_flags & DOM_SCRIPT_FORCE_ASYNC))source->mode=SOURCE_ASYNC;
        else if(!parser)source->mode=SOURCE_ORDERED;
        else if(module || has(node,"defer"))source->mode=SOURCE_DEFERRED;
    }
    const char *base=dom_resource_path(s->document);
    HtmlBuffer address={0};
    bool has_base=s->document->base_element || s->document->clone_base;
    AsterStatus status=has_base?dom_address_base(s->document,&address):ASTER_OK;
    if (map && external){
        source->mode=SOURCE_ASYNC;
        status=ASTER_INVALID;
    } else if (source->external) {
        if (!trim(src).length || memchr(src.data,0,src.length)) status=ASTER_INVALID;
        AsterStringView integrity=aster_node_attribute(node,"integrity",NULL);
        if(status==ASTER_OK && !module && integrity.length &&
           !html_buffer_append(s->owner,&source->integrity,integrity.data,integrity.length))status=ASTER_NOMEM;
        if(status==ASTER_OK)
            status=script_element_url(s,base,has_base?html_string(&address):NULL,src,&source->name);
        bool remote=status==ASTER_OK && (!strncmp(source->name.data,"http://",7) || !strncmp(source->name.data,"https://",8));
        if(!module && status==ASTER_OK && !strncmp(source->name.data,"data:",5)){
            source->ready=false;
            status=aster_timer_start(s->owner,0,0,read_data_script,source,&source->task);
        }else if(!module && status==ASTER_OK && !strncmp(source->name.data,"blob:",5)){
            source->ready=false;
            status=aster_timer_start(s->owner,0,0,read_blob_script,source,&source->task);
        }else if(!module && remote){
                AsterStringView ref_attr=aster_node_attribute(node,"referrerpolicy",NULL);
                AsterResourceLoadOptions options={.url=source->name.data,
                    .referrer_policy=resource_referrer_policy(ref_attr.data,ref_attr.length),
                    .remote_initiator=!strncmp(base,"http://",7) || !strncmp(base,"https://",8)};
                status=dom_load_subresource(s->document,&options,"script",downloaded,source,&source->download);source->ready=false;
                bool cors;AsterStringView mode=aster_node_attribute(node,"crossorigin",&cors);
                if(status==ASTER_OK)status=resource_track_navigation_fragment(source->download,source->name.data);
                if(status==ASTER_OK && cors)resource_set_cors(source->download,type_equal(mode,"use-credentials"));
        }else if(!module){
        unsigned char *bytes=NULL; size_t length=0; HtmlBuffer path={0};
        if (status==ASTER_OK && !html_buffer_append(s->owner,&path,source->name.data,strcspn(source->name.data,"?#"))) status=ASTER_NOMEM;
        if (status==ASTER_OK) status=aster_resource_read_all(s->owner,path.data,s->owner->memory.limit_bytes,&bytes,&length);
        if(status==ASTER_OK)status=verify_classic(source,bytes,length);
        if (status==ASTER_OK && s->config.lookup_classic)
            source->bytecode=s->config.lookup_classic(s->config.context,html_string(&source->name),bytes,length);
        if (status==ASTER_OK && !source->bytecode.data &&
            !html_buffer_append(s->owner,&source->code,(const char *)bytes,length)) status=ASTER_NOMEM;
        html_buffer_free(s->owner,&path); aster_free(s->owner,bytes);
        }
    } else {
        if(parser)html_parser_script_offsets(parser,&source->line_offset,&source->column_offset);
        const char *identity=(module || map) && has_base?html_string(&address):base;
        if (status==ASTER_OK && !html_buffer_append(s->owner,&source->name,identity,strlen(identity))) status=ASTER_NOMEM;
        for (AsterNode *c=node->first;c && status==ASTER_OK;c=c->next)
            if ((c->type==ASTER_NODE_TEXT || c->type==ASTER_NODE_CDATA) && !html_buffer_append(s->owner,&source->code,html_string(&c->data),c->data.length)) status=ASTER_NOMEM;
    }
    html_buffer_free(s->owner,&address);
    if(map && !external){
        if(status==ASTER_OK)status=script_register_import_map(s,html_string(&source->name),&source->code);
        free_source(source);
        return status==ASTER_INVALID?ASTER_OK:status;
    }
    if(module && status==ASTER_OK){
        status=script_module_prepare_element(s,html_string(&source->name),html_string(&source->code),source->code.length,source->external,module_options(node,false),&source->module_record);
        if(status==ASTER_OK){source->status=script_module_status(source->module_record,&source->ready);if(source->status!=ASTER_OK)source->ready=true;}
        html_buffer_free(s->owner,&source->code);
    }
    if (status!=ASTER_OK) {
        if(status==ASTER_NOMEM || status==ASTER_LIMIT){free_source(source);return status;}
        source->status=status;source->ready=true;
        /* Empty or unparseable src queues an error. A blocked parser must
         * observe a completed resource failure before the next script runs. */
        if (parser && source->mode==SOURCE_BLOCKING && status!=ASTER_INVALID) {
            status=execute(source,parser);free_source(source);return status;
        }
        if(source->mode!=SOURCE_ORDERED)source->mode=SOURCE_ASYNC;
    }
    if (source->mode==SOURCE_ASYNC) {
        if(source->ready)status=aster_timer_start(s->owner,0,0,async_ready,source,&source->task);
        if (status!=ASTER_OK) { free_source(source); return status; }
        source->next=s->async_scripts; s->async_scripts=source;
    } else if(source->mode==SOURCE_ORDERED){
        ScriptSource *previous=s->ordered_tail;
        if(previous)previous->next=source;else s->ordered=source;
        s->ordered_tail=source;
        status=schedule_ordered(s);
        if(status!=ASTER_OK){unlink_source(&s->ordered,source);s->ordered_tail=previous;free_source(source);}
    } else if (source->mode==SOURCE_DEFERRED) {
        if (s->deferred_tail) s->deferred_tail->next=source; else s->deferred=source;
        s->deferred_tail=source;
    } else if(parser && (!source->ready || css_document_resources_pending(s->document,true))){
        source->parser=parser;status=html_parser_suspend(parser,run_blocked,drop_blocked,source);
        if(status!=ASTER_OK){free_source(source);return status;}
        source->next=s->blocking_scripts;s->blocking_scripts=source;
    } else { status=execute(source,parser); free_source(source); }
    return status;
}
static AsterStatus drain_deferred(AsterScript *s)
{
    if(!s->parsing_finished || s->draining_scripts || s->document_finished || s->pending_script_finish)return ASTER_OK;
    s->draining_scripts=true;AsterStatus status=ASTER_OK;
    bool ran_any=false;
    while (s->deferred && s->deferred->ready && !css_document_resources_pending(s->document,true) && status==ASTER_OK) {
        ScriptSource *source=s->deferred; s->deferred=source->next;
        if (!s->deferred) s->deferred_tail=NULL;
        bool yielded=false;
        status=execute_ex(source,NULL,&yielded);
        ran_any=true;
        if (yielded) {
            s->draining_scripts=false;
            return ASTER_OK;
        }
        free_source(source);
        if (status==ASTER_OK && s->deferred && s->deferred->ready && aster_turn_budget_exhausted(s->owner)) {
            schedule_loading_resume(s);
            s->draining_scripts=false;
            return ASTER_OK;
        }
    }
    if (status!=ASTER_OK || s->deferred){s->draining_scripts=false;return status;}
    if (ran_any && aster_turn_budget_exhausted(s->owner)) {
        schedule_loading_resume(s);
        s->draining_scripts=false;
        return ASTER_OK;
    }
    script_navigation_phase(s,NAV_DCL_START);
    status=aster_script_dispatch_event(s,s->document->root,"DOMContentLoaded",true,false,NULL);
    script_navigation_phase(s,NAV_DCL_END);
    s->document_finished=true;
    if (status==ASTER_OK) {
        AsterStatus jobs=s->owner->turn_ctx ? script_checkpoint_turn(s) : aster_script_checkpoint(s);
        if (jobs!=ASTER_OK && jobs!=ASTER_INVALID) status=jobs;
    }
    /* Give already queued script tasks their turn before attempting load.
     * If any resources still delay it, their completion wakes the same path. */
    if (status==ASTER_OK && !aster_turn_yielded(s->owner)) status=schedule_complete(s);
    s->draining_scripts=false;
    return status;
}
static AsterStatus finish(void *opaque,AsterHTMLParser *parser)
{
    (void)parser;AsterScript *s=opaque;
    AsterStatus resources=css_document_resources_update(s->document);if(resources!=ASTER_OK)return resources;
    s->parsing_finished=true;s->document->ready_state=1;
    script_navigation_phase(s,NAV_INTERACTIVE);
    AsterStatus status=aster_script_dispatch_event(s,s->document->root,"readystatechange",false,false,NULL);
    return status==ASTER_OK?drain_deferred(s):status;
}
static void cancel_sources(void *opaque)
{
    AsterScript *s=opaque;aster_timer_cancel(s->owner,s->load_task);s->load_task=0;
    aster_deferred_cancel(s->owner,&s->loading_resume);
    if (s->pending_script_finish) { free_source(s->pending_script_finish); s->pending_script_finish=NULL; s->pending_script_failed=false; }
    while(s->blocking_scripts)html_parser_abort_script(s->blocking_scripts->parser);
    while(s->deferred){ScriptSource *source=s->deferred;s->deferred=source->next;free_source(source);}
    s->deferred_tail=NULL;
    while(s->ordered){ScriptSource *source=s->ordered;s->ordered=source->next;free_source(source);}s->ordered_tail=NULL;
    while(s->async_scripts){ScriptSource *source=s->async_scripts;s->async_scripts=source->next;free_source(source);}
}
static void abort_loading(void *opaque)
{AsterScript *s=opaque;css_document_resources_cancel(s->document);cancel_sources(s);script_module_graph_cancel(s);}
static void refresh_modules(ScriptSource *source)
{
    for(;source;source=source->next)if(source->module_record){
        source->status=script_module_status(source->module_record,&source->ready);
        if(source->status!=ASTER_OK)source->ready=true;
    }
}
static AsterStatus resource_progress(void *opaque)
{
    AsterScript *s=opaque;AsterStatus status=css_document_resources_update(s->document);
    if(status!=ASTER_OK || s->executing || s->loading_progress || s->checkpoint_pending)return status;
    s->loading_progress=true;
    if (s->pending_script_finish) {
        status=flush_pending_finish(s);
        if (status!=ASTER_OK) { s->loading_progress=false; return status; }
        if (aster_turn_budget_exhausted(s->owner)) {
            schedule_loading_resume(s);
            s->loading_progress=false;
            return ASTER_OK;
        }
    }
    refresh_modules(s->deferred);refresh_modules(s->async_scripts);refresh_modules(s->ordered);
    status=schedule_ordered(s);
    while(status==ASTER_OK && !s->pending_script_finish){ScriptSource *source=s->async_scripts;
        while(source && (!source->module_record || !source->ready || source->task))source=source->next;
        if(!source || s->owner->closed)break;
        if (aster_turn_budget_exhausted(s->owner)) { schedule_loading_resume(s); break; }
        async_ready(s->owner,source);
        if (aster_turn_budget_exhausted(s->owner)) { schedule_loading_resume(s); break; }
    }
    while(status==ASTER_OK && !s->pending_script_finish && s->blocking_scripts && s->blocking_scripts->ready && !css_document_resources_pending(s->document,true)){
        if (aster_turn_budget_exhausted(s->owner)) { schedule_loading_resume(s); break; }
        status=html_parser_resume_script(s->blocking_scripts->parser);
    }
    if(status==ASTER_OK && !s->pending_script_finish && !aster_turn_budget_exhausted(s->owner))status=drain_deferred(s);
    else if(status==ASTER_OK && !s->pending_script_finish && s->parsing_finished && !s->document_finished)schedule_loading_resume(s);
    if(status==ASTER_OK && !s->pending_script_finish)status=complete(s);
    s->loading_progress=false;return status;
}
/* Unsupported typed modules must not occupy the JavaScript module-map entry.
 * Unknown as keywords are in no state and default to script for modulepreload. */
static bool preload_javascript(AsterStringView as)
{
    static const char *const other[]={"fetch","font","image","track","json","style","text"};
    for(size_t i=0;i<sizeof(other)/sizeof(*other);++i)if(type_equal(as,other[i]))return false;
    return true;
}
static AsterStatus link_media_matches(const AsterDocument *document,AsterStringView media,bool *matches)
{
    if(!media.length){*matches=true;return ASTER_OK;}
    CssSyntax query={0};
    AsterStatus status=css_tokenize(document->owner,media.data,media.length,false,&query);
    if(status==ASTER_OK)*matches=css_document_media_matches(document,&query);
    css_syntax_destroy(&query);return status;
}
static AsterStatus prepare_link(AsterScript *s,AsterNode *node)
{
    if(dom_tree_root(node,true)!=s->document->root || !dom_modulepreload_rel(aster_node_attribute(node,"rel",NULL)))
        return ASTER_OK;
    AsterStringView href=aster_node_attribute(node,"href",NULL);
    if(!href.length)return ASTER_OK;
    bool applicable=false;
    AsterStatus status=link_media_matches(s->document,aster_node_attribute(node,"media",NULL),&applicable);
    if(status!=ASTER_OK || !applicable)return status;
    if(!preload_javascript(aster_node_attribute(node,"as",NULL)))return script_module_link_event(s,node,NULL);
    HtmlBuffer url={0},address={0};
    bool has_base=s->document->base_element || s->document->clone_base;
    status=has_base?dom_address_base(s->document,&address):ASTER_OK;
    if(status==ASTER_OK)status=memchr(href.data,0,href.length)?ASTER_INVALID:
        script_element_url(s,dom_resource_path(s->document),has_base?html_string(&address):NULL,href,&url);
    ScriptModule *module=NULL;
    if(status==ASTER_OK)
        status=script_module_prepare_element(s,html_string(&url),NULL,0,true,module_options(node,true),&module);
    html_buffer_free(s->owner,&url);html_buffer_free(s->owner,&address);
    if(status==ASTER_INVALID)return ASTER_OK;
    if(status==ASTER_NOMEM || status==ASTER_CLOSED)return status;
    status=script_module_link_event(s,node,module);
    script_module_release(module);return status;
}
/* Snapshot eligible shadow-including descendants before running author code.
 * One inserted script uses only stack space. Ordinary subtrees never enter here. */
typedef struct {AsterNode *local[8],**nodes;size_t count,capacity;} ScriptCandidates;
static AsterStatus candidate(Aster *owner,ScriptCandidates *list,AsterNode *n)
{
    if(n->script_flags & DOM_LINK_ELEMENT){
        if(!dom_modulepreload_rel(aster_node_attribute(n,"rel",NULL)))return ASTER_OK;
    }else if(!(n->script_flags & DOM_SCRIPT_ELEMENT) || (n->script_flags & (DOM_SCRIPT_STARTED|DOM_SCRIPT_PARSER)))
        return ASTER_OK;
    if(list->count==list->capacity){
        if(list->capacity>SIZE_MAX/2/sizeof(*list->nodes))return ASTER_LIMIT;
        size_t capacity=list->capacity*2;
        AsterNode **nodes=aster_allocate(owner,capacity*sizeof(*nodes));if(!nodes)return ASTER_NOMEM;
        memcpy(nodes,list->nodes,list->count*sizeof(*nodes));
        if(list->nodes!=list->local)aster_free(owner,list->nodes);
        list->nodes=nodes;list->capacity=capacity;
    }
    AsterStatus status=aster_node_retain(n);
    if(status==ASTER_OK)list->nodes[list->count++]=n;
    return status;
}
static AsterNode *next_candidate(AsterNode *root,AsterNode *n)
{
    if(n->script_flags & DOM_SCRIPT_TREE){
        AsterNode *shadow=dom_shadow_root(n);
        if(shadow && (shadow->script_flags & DOM_SCRIPT_TREE))return shadow;
        if(n->first)return n->first;
    }
    while(n!=root){
        AsterNode *host=dom_shadow_host(n);
        if(host){n=host;if(n->first)return n->first;}
        else{if(n->next)return n->next;n=n->parent;}
    }
    return NULL;
}
static AsterStatus connected_scripts(void *opaque,AsterNode *parent,AsterNode *first,AsterNode *last)
{
    AsterScript *s=opaque;
    if(dom_tree_root(parent,true)!=s->document->root)return ASTER_OK;
    ScriptCandidates list={.capacity=8};list.nodes=list.local;
    AsterStatus status=first && (parent->script_flags & DOM_LINK_ELEMENT)?ASTER_OK:candidate(s->owner,&list,parent);
    for(AsterNode *root=first;root && status==ASTER_OK;root=root->next){
        if(root->script_flags & DOM_SCRIPT_TREE)
            for(AsterNode *n=root;n && status==ASTER_OK;n=next_candidate(root,n))status=candidate(s->owner,&list,n);
        if(root==last)break;
    }
    for(size_t i=0;i<list.count;++i){
        AsterNode *item=list.nodes[i];
        if(status==ASTER_OK)status=(item->script_flags & DOM_LINK_ELEMENT)?prepare_link(s,item):prepare(s,NULL,item);
        aster_node_release(list.nodes[i]);
    }
    if(list.nodes!=list.local)aster_free(s->owner,list.nodes);
    return status;
}
void script_loading_init(AsterScript *s)
{ s->document->link_media_matches=link_media_matches; s->document->script_element=prepare; s->document->script_connected=connected_scripts; s->document->script_finish=finish;s->document->resources_complete=resource_progress;s->document->script_abort=abort_loading; }
void script_loading_destroy(AsterScript *s)
{
    s->document->resources_complete=NULL;s->document->script_connected=NULL;s->document->link_media_matches=NULL;
    aster_document_load_cancel(s->document);cancel_sources(s);
}

AsterStatus script_loading_checkpoint(AsterScript *s)
{
    s->document->image_completion_pending=false;return resource_progress(s);
}
