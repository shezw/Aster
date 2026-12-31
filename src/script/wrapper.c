/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "qjs_modules.h"
static void finalize(JSRuntime *rt,JSValue value)
{
    AsterScript *rt_owner=JS_GetRuntimeOpaque(rt);
    ScriptNode *b=script_binding(rt_owner,value);
    if (!b) return;
    AsterScript *s=b->script;
    if (b->prev) b->prev->next=b->next; else s->nodes=b->next;
    if (b->next) b->next->prev=b->prev;
    else s->nodes_tail=b->prev;
    if(b->node->script_flags & DOM_MEDIA_ELEMENT)script_playback_free(rt,b);
    if(b->node->script_flags & DOM_TRACK_ELEMENT)JS_FreeValueRT(rt,((ScriptTrackElement *)b)->track);
    if(b->node->canvas)canvas_paint_observe(b->node->canvas,(CanvasStateObserver){0});
    script_custom_node_free(b);
    script_intersection_node_free(b);
    script_resize_node_free(b);
    script_observer_node_free(b);
    b->node->binding=NULL; aster_node_release(b->node);
    for (size_t i=0;i<SCRIPT_NODE_EDGES;++i) JS_FreeValueRT(rt,b->edges[i]);
    aster_qjs_free_traced(rt,b->listeners);
    aster_qjs_free_traced(rt,b->state);
    JS_FreeValueRT(rt,b->style);
    JS_FreeValueRT(rt,b->class_list);
    JS_FreeValueRT(rt,b->attrs);
    JS_FreeValueRT(rt,b->dataset);
    JS_FreeValueRT(rt,b->child_nodes);
    JS_FreeValueRT(rt,b->children);
    aster_free(s->owner,b);
    if (s->hotpath.wrappers_live) --s->hotpath.wrappers_live;
    if (s->hotpath_enabled) ++s->hotpath.wrappers_freed;
}
static void trace(JSRuntime *rt,JSValueConst value,JS_MarkFunc *mark)
{
    AsterScript *rt_owner=JS_GetRuntimeOpaque(rt);
    ScriptNode *b=script_binding(rt_owner,value);
    if (b) {
        for (size_t i=0;i<SCRIPT_NODE_EDGES;++i) JS_MarkValue(rt,b->edges[i],mark);
        JS_MarkValue(rt,b->listeners,mark);
        JS_MarkValue(rt,b->state,mark);
        JS_MarkValue(rt,b->style,mark);
        JS_MarkValue(rt,b->class_list,mark);
        JS_MarkValue(rt,b->attrs,mark);
        JS_MarkValue(rt,b->dataset,mark);
        JS_MarkValue(rt,b->child_nodes,mark);
        JS_MarkValue(rt,b->children,mark);
        if(b->node->script_flags & DOM_MEDIA_ELEMENT)script_playback_mark(rt,b,mark);
        if(b->node->script_flags & DOM_TRACK_ELEMENT)JS_MarkValue(rt,((ScriptTrackElement *)b)->track,mark);
        script_custom_node_mark(rt,b,mark);
        script_observer_node_mark(rt,b,mark);
        script_resize_node_mark(rt,b,mark);
        script_intersection_node_mark(rt,b,mark);
    }
}
void script_node_class(AsterScript *s,JSClassDef *out)
{ (void)s; *out=(JSClassDef){.class_name="Node",.finalizer=finalize,.gc_mark=trace}; }
void script_exotic_node_class(AsterScript *s,JSClassDef *out)
{ (void)s; *out=(JSClassDef){.class_name="Node",.finalizer=finalize,.gc_mark=trace,.exotic=&script_node_exotic}; }
AsterNode *script_node(JSContext *ctx,JSValueConst value)
{
    ScriptNode *b=script_binding2(ctx,value);
    return b ? b->node : NULL;
}
/* Queued wrappers keep their JS identity even if another dirty wrapper drops
 * its last old edge before the new owner installs its reference. */
void script_binding_changed(void *opaque)
{
    ScriptNode *b=opaque;
    AsterScript *s=b->script;
    if (b->pending_next || s->pending_tail==b) return;
    b->hold=JS_DupValue(s->context,b->weak);
    if (s->pending_tail) s->pending_tail->pending_next=b;
    else s->pending=b;
    s->pending_tail=b;
}
enum { HTML_PROTO_HASH_SIZE = 128, HTML_PROTO_HASH_MASK = HTML_PROTO_HASH_SIZE - 1 };
typedef struct { const char *tag; uint8_t len; uint8_t proto; } HtmlProtoSlot;
static HtmlProtoSlot html_proto_table[HTML_PROTO_HASH_SIZE];
static bool html_proto_ready;
static uint32_t tag_hash(const char *s,size_t len)
{
    uint32_t h=2166136261u;
    for(size_t i=0;i<len;++i)h=(h^(unsigned char)s[i])*16777619u;
    return h;
}
static void html_proto_init(void)
{
    static const struct { const char *tag; uint8_t proto; } entries[]={
        {"input",15},{"textarea",16},{"form",17},{"button",18},{"label",19},
        {"select",20},{"option",21},{"optgroup",22},{"img",24},{"canvas",SCRIPT_CANVAS},
        {"progress",SCRIPT_PROGRESS},{"output",SCRIPT_OUTPUT},{"li",SCRIPT_LI},
        {"audio",SCRIPT_AUDIO},{"video",SCRIPT_VIDEO},{"track",SCRIPT_TRACK},
        {"picture",SCRIPT_PICTURE},{"source",SCRIPT_SOURCE},{"br",SCRIPT_BR},
        {"h1",SCRIPT_HEADING},{"h2",SCRIPT_HEADING},{"h3",SCRIPT_HEADING},
        {"h4",SCRIPT_HEADING},{"h5",SCRIPT_HEADING},{"h6",SCRIPT_HEADING},
        {"a",SCRIPT_ANCHOR},{"area",SCRIPT_AREA},{"fieldset",SCRIPT_FIELDSET},
        {"base",SCRIPT_BASE},{"link",SCRIPT_LINK},{"body",SCRIPT_BODY},
        {"frameset",SCRIPT_FRAMESET},{"div",SCRIPT_DIV},{"details",SCRIPT_DETAILS},
        {"dialog",SCRIPT_DIALOG},{"iframe",SCRIPT_IFRAME},{"style",SCRIPT_STYLE},
        {"meta",SCRIPT_META},{"script",SCRIPT_SCRIPT},{"slot",SCRIPT_SLOT},
        {"embed",SCRIPT_EMBED},{"object",SCRIPT_OBJECT},{"html",SCRIPT_HTML},
        {"head",SCRIPT_HEAD},{"title",SCRIPT_TITLE},{"span",SCRIPT_SPAN},
        {"p",SCRIPT_PARAGRAPH},{"pre",SCRIPT_PRE},{"ul",SCRIPT_ULIST},
        {"ol",SCRIPT_OLIST},{"dl",SCRIPT_DLIST},{"hr",SCRIPT_HR},
        {"blockquote",SCRIPT_QUOTE},{"q",SCRIPT_QUOTE},{"time",SCRIPT_TIME},
        {"data",SCRIPT_DATA},{"ins",SCRIPT_MOD},{"del",SCRIPT_MOD},
        {"meter",SCRIPT_METER},{"menu",SCRIPT_MENU},{"datalist",SCRIPT_DATALIST},
        {"legend",SCRIPT_LEGEND},{"table",SCRIPT_TABLE},
        {"thead",SCRIPT_TABLE_SECTION},{"tbody",SCRIPT_TABLE_SECTION},{"tfoot",SCRIPT_TABLE_SECTION},
        {"tr",SCRIPT_TABLE_ROW},{"td",SCRIPT_TABLE_CELL},{"th",SCRIPT_TABLE_CELL},
        {"caption",SCRIPT_TABLE_CAPTION},{"col",SCRIPT_TABLE_COL},{"colgroup",SCRIPT_TABLE_COL},
        {"map",SCRIPT_MAP}
    };
    for(size_t i=0;i<sizeof(entries)/sizeof(entries[0]);++i){
        size_t len=strlen(entries[i].tag);
        uint32_t slot=tag_hash(entries[i].tag,len)&HTML_PROTO_HASH_MASK;
        while(html_proto_table[slot].tag)slot=(slot+1)&HTML_PROTO_HASH_MASK;
        html_proto_table[slot]=(HtmlProtoSlot){entries[i].tag,(uint8_t)len,entries[i].proto};
    }
    html_proto_ready=true;
}
static unsigned html_element_prototype(const AsterNode *node,unsigned fallback)
{
    if(!html_proto_ready)html_proto_init();
    const char *name=html_string(&node->name);
    size_t len=node->name.length;
    uint32_t slot=tag_hash(name,len)&HTML_PROTO_HASH_MASK;
    for(;;){
        const HtmlProtoSlot *e=&html_proto_table[slot];
        if(!e->tag)return fallback;
        if(e->len==len && !memcmp(e->tag,name,len))return e->proto;
        slot=(slot+1)&HTML_PROTO_HASH_MASK;
    }
}
static ScriptNode *ensure(AsterScript *s,AsterNode *node,JSValue *owned)
{
    if (!node) return NULL;
    if (node->binding) {
        ScriptNode *b=node->binding;
        if (owned) { b->exposed=true; *owned=JS_DupValue(s->context,b->weak); }
        return b;
    }
    node->document->binding_owner=s;node->document->control_selection=script_control_selection;
    node->document->toggle_or_close_task=script_toggle_or_close_task;
    ScriptNode *b=node->script_flags & DOM_MEDIA_ELEMENT ? script_playback_node(s) :
        aster_allocate(s->owner,node->script_flags & DOM_TRACK_ELEMENT ? sizeof(ScriptTrackElement) : sizeof(*b));
    if (!b) { JS_ThrowOutOfMemory(s->context); return NULL; }
    if(node->script_flags & DOM_TRACK_ELEMENT)((ScriptTrackElement *)b)->track=JS_UNDEFINED;
    *b=(ScriptNode){.script=s,.node=node,.weak=JS_UNDEFINED,.hold=JS_UNDEFINED,.activity=JS_UNDEFINED,.listeners=JS_UNDEFINED,.state=JS_UNDEFINED,.style=JS_UNDEFINED,.class_list=JS_UNDEFINED,.attrs=JS_UNDEFINED,.dataset=JS_UNDEFINED,.child_nodes=JS_UNDEFINED,.children=JS_UNDEFINED};
    for (size_t i=0;i<SCRIPT_NODE_EDGES;++i) b->edges[i]=JS_NULL;
    unsigned prototype=0;
    switch (node->type) {
    case ASTER_NODE_ATTRIBUTE: prototype=23; break;
    case ASTER_NODE_DOCUMENT: prototype=node->document->xml_interface ? 13 : 1; break;
    case ASTER_NODE_FRAGMENT: prototype=dom_shadow_host(node)?SCRIPT_SHADOW_ROOT:2; break;
    case ASTER_NODE_ELEMENT:
        if(node->ns==ASTER_NS_HTML)
            prototype=node->template_content ? 7 : html_element_prototype(node,4);
        else if(node->ns==ASTER_NS_SVG)
#if SVG_ENABLE
            prototype=script_svg_prototype(node);
#else
            prototype=5;
#endif
        else prototype=node->ns==ASTER_NS_MATHML ? 6 : 3;
        break;
    case ASTER_NODE_CDATA: prototype=14; break;
    case ASTER_NODE_TEXT: prototype=9; break;
    case ASTER_NODE_COMMENT: prototype=10; break;
    case ASTER_NODE_PI: prototype=11; break;
    case ASTER_NODE_DOCTYPE: prototype=12; break;
    }
    bool exotic = node->type==ASTER_NODE_DOCUMENT || (node->dom_flags & (DOM_TAG_FORM | DOM_TAG_SELECT))!=0;
    JSValue value=JS_NewObjectProtoClass(s->context,s->prototypes[prototype],exotic?s->exotic_node_class:s->node_class);
    if (JS_IsException(value)) { aster_free(s->owner,b); return NULL; }
    if(node->type==ASTER_NODE_DOCUMENT){
        JSAtom key=JS_NewAtom(s->context,"location");
        int ok=key?JS_DefinePropertyGetSet(s->context,value,key,JS_DupValue(s->context,s->location_get),
                      JS_DupValue(s->context,s->location_set),JS_PROP_ENUMERABLE):-1;
        JS_FreeAtom(s->context,key);
        if(ok<0){JS_FreeValue(s->context,value);aster_free(s->owner,b);return NULL;}
    }
    if (aster_node_retain(node)!=ASTER_OK) {
        JS_FreeValue(s->context,value); aster_free(s->owner,b);
        JS_ThrowInternalError(s->context,"DOM retain overflow"); return NULL;
    }
    b->weak=value; b->exposed=(owned!=NULL); node->binding=b; JS_SetOpaque(value,b);
    ++s->hotpath.wrappers_live;
    if (s->hotpath_enabled) ++s->hotpath.wrappers_created;
    /* Append: the graph walk below also visits wrappers created during the walk. */
    if (!s->nodes) s->nodes=b;
    else { s->nodes_tail->next=b; b->prev=s->nodes_tail; }
    s->nodes_tail=b;
    if (owned && !node->parent && !node->first && !node->prev && !node->next &&
        !node->template_content && !node->template_host && !node->shadow &&
        !node->form_owner && !node->attribute_count && !node->image &&
        node->type!=ASTER_NODE_DOCUMENT && node->document->root->binding) {
        ScriptNode *doc_b=node->document->root->binding;
        b->edges[7]=JS_DupValue(s->context,doc_b->weak);
        ++s->owner->binding_visits;
        *owned=value;
        return b;
    }
    script_binding_changed(b);
    if (owned) *owned=value;
    else JS_FreeValue(s->context,value);
    return b;
}
static AsterStatus sync_graph(AsterScript *s)
{
    /* Keep the whole changed component pinned until every incoming edge
     * exists. This matters when recovering a half-built detached cycle. */
    for (ScriptNode *b=s->pending;b;b=b->pending_next) {
        ++s->owner->binding_visits;
        AsterNode *n=b->node;
        AsterNode *links[SCRIPT_NODE_EDGES-1]={n->parent,n->first,n->last,n->prev,n->next,n->template_content?n->template_content:dom_shadow_root(n),n->template_host?n->template_host:dom_shadow_host(n),
            n->type==ASTER_NODE_DOCUMENT ? (n->document->template_document ? n->document->template_document->root : NULL) : n->document->root,n->form_owner};
        for (size_t i=0;i<SCRIPT_NODE_EDGES-1;++i) {
            if (!links[i] || (links[i]->slot_managed && !links[i]->binding)) {
                if (!JS_IsNull(b->edges[i])) { JS_FreeValue(s->context,b->edges[i]); b->edges[i]=JS_NULL; }
                continue;
            }
            ScriptNode *other=ensure(s,links[i],NULL);
            if (!other) return ASTER_NOMEM;
            if (JS_VALUE_GET_TAG(b->edges[i])==JS_VALUE_GET_TAG(other->weak) &&
                JS_VALUE_GET_PTR(b->edges[i])==JS_VALUE_GET_PTR(other->weak)) continue;
            JSValue value=JS_DupValue(s->context,other->weak);
            JS_FreeValue(s->context,b->edges[i]); b->edges[i]=value;
        }
        if(n->attribute_count || !JS_IsNull(b->edges[SCRIPT_NODE_EDGES-1])){
            JSValue attrs=JS_NULL;uint32_t count=0;
            for(size_t i=0;i<n->attribute_count;++i)if(n->attributes[i].node){
                if(JS_IsNull(attrs)){attrs=JS_NewArray(s->context);if(JS_IsException(attrs))return ASTER_NOMEM;}
                ScriptNode *other=ensure(s,n->attributes[i].node,NULL);
                if(!other||JS_SetPropertyUint32(s->context,attrs,count++,JS_DupValue(s->context,other->weak))<0){JS_FreeValue(s->context,attrs);return ASTER_NOMEM;}
            }
            if(!JS_IsNull(attrs) || !JS_IsNull(b->edges[SCRIPT_NODE_EDGES-1])){
                JS_FreeValue(s->context,b->edges[SCRIPT_NODE_EDGES-1]);b->edges[SCRIPT_NODE_EDGES-1]=attrs;
            }
        }
    }
    while (s->pending) {
        ScriptNode *b=s->pending;
        s->pending=b->pending_next;
        if (!s->pending) s->pending_tail=NULL;
        b->pending_next=NULL;
        if(dom_image_active(b->node)){
            if(JS_IsUndefined(b->activity))b->activity=JS_DupValue(s->context,b->weak);
        }else {JSValue activity=b->activity;b->activity=JS_UNDEFINED;JS_FreeValue(s->context,activity);}
        JSValue hold=b->hold; b->hold=JS_UNDEFINED;
        JS_FreeValue(s->context,hold);
    }
    return ASTER_OK;
}
static void pin(AsterScript *s)
{
    for (ScriptNode *b=s->nodes;b;b=b->next)
        if (JS_IsUndefined(b->hold)) b->hold=JS_DupValue(s->context,b->weak);
}
void script_collect_documents(AsterScript *s,bool teardown)
{
    s->gc_nodes=0; dom_collect_managed(s->owner);
    s->collected_revision=s->owner->document_revision;
    s->owner->dom_roots_changed=false;
    for (AsterDocument *d=s->owner->documents;d;d=d->next) {
        if (d->binding_owner!=s && d!=s->document) continue;
        if (teardown) { d->binding_owner=NULL; d->control_selection=NULL; d->toggle_or_close_task=NULL; d->script_created=false; }
        s->gc_nodes+=d->node_count;
    }
}
void script_safepoint(AsterScript *s)
{
    size_t nodes=0,detached=0;
    if (s->owner->documents==s->document && !s->document->next) {
        nodes=s->document->node_count;
        detached=s->document->detached_nodes;
    } else {
        for (AsterDocument *d=s->owner->documents;d;d=d->next)
            if (d==s->document || d->binding_owner==s) {
                nodes+=d->node_count;
                detached+=d->detached_nodes;
            }
    }
    if (nodes<=s->gc_nodes+32) return;
    size_t grown=nodes-s->gc_nodes;
    AsterMemoryStats mem=aster_memory_stats(s->owner);
    bool mem_pressure=false;
    if (mem.limit_bytes!=SIZE_MAX && mem.limit_bytes>mem.reserved_bytes) {
        size_t budget=mem.limit_bytes-mem.reserved_bytes;
        mem_pressure=mem.live_bytes>=budget-(budget>>2) && grown>32;
    }
    /* detached_nodes counts detached subtree roots (parent == NULL), not
     * descendants inside detached subtrees. A detached subtree of K >= 5
     * nodes only increments detached by 1 while inflating nodes by K, so
     * comparing detached against live/4 can never fire. Trigger GC when
     * detached roots exist and node count has grown past the live baseline. */
    size_t growth_limit=s->gc_nodes>>1;
    if (growth_limit<128) growth_limit=128;
    if (growth_limit>512) growth_limit=512;
    bool orphan_pressure=detached>0 && (grown>=growth_limit || (detached>=64 && grown>64));
    if (mem_pressure || orphan_pressure) {
        uint64_t gc0=s->hotpath_enabled?aster_now_ns(s->owner):0;
        s->qjs_alloc_since_gc=0;
        JS_RunGC(s->runtime); script_collect_documents(s,false);
        if(gc0){++s->hotpath.gc_cnt;s->hotpath.gc_ns+=aster_now_ns(s->owner)-gc0;}
    }
}
AsterStatus script_sync(AsterScript *s)
{
    if (s->synchronizing || !s->pending) return ASTER_OK;
    s->synchronizing=true;
    struct AsterUpdateProbe *probe=s->owner->update_probe;
    uint64_t start=(probe || s->hotpath_enabled)?aster_now_ns(s->owner):0;
    AsterStatus status=sync_graph(s);
    if(probe || s->hotpath_enabled){
        uint64_t dt=aster_now_ns(s->owner)-start;
        if(probe)probe->binding_ns+=dt;
        if(s->hotpath_enabled){++s->hotpath.sync_graph_cnt;s->hotpath.sync_graph_ns+=dt;}
    }
    s->synchronizing=false;
    if (status==ASTER_OK) script_safepoint(s);
    return status;
}
JSValue script_wrap_pending(AsterScript *s,AsterNode *n)
{
    if (!n) return JS_NULL;
    JSValue out=JS_UNDEFINED;
    if (!ensure(s,n,&out)) return JS_EXCEPTION;
    return out;
}
JSValue script_wrap(AsterScript *s,AsterNode *n)
{
    JSValue result=script_wrap_pending(s,n);
    if(!n || JS_IsException(result))return result;
    if (script_sync(s)!=ASTER_OK) {
        JS_FreeValue(s->context,result);
        return JS_EXCEPTION;
    }
    return result;
}

/* Image requests keep detached elements and their handlers alive. Drop these
 * external roots before destroying the realm; pin all wrappers during release. */
void script_release_activity(AsterScript *s)
{
    aster_qjs_prepare_teardown(s->context);
    pin(s);
    for(ScriptNode *b=s->nodes;b;b=b->next){JSValue value=b->activity;b->activity=JS_UNDEFINED;JS_FreeValue(s->context,value);}
    for(ScriptNode *b=s->nodes;b;){ScriptNode *next=b->next;JSValue value=b->hold;b->hold=JS_UNDEFINED;JS_FreeValue(s->context,value);b=next;}
}
#if ENABLE_IFRAME
/* Detach all remaining DOM wrappers owned by a shared-runtime child context
 * before freeing AsterScript, preventing dangling b->script pointers if a
 * same-origin parent still holds a JS reference to a child DOM node. */
void script_detach_all_wrappers(AsterScript *s)
{
    if (!s || !s->runtime) return;
    JSRuntime *rt = s->runtime;
    while (s->nodes) {
        ScriptNode *b = s->nodes;
        s->nodes = b->next;
        if (b->next) b->next->prev = NULL;
        else s->nodes_tail = NULL;
        JS_SetOpaque(b->weak, NULL);
        if (b->node) {
            if (b->node->script_flags & DOM_MEDIA_ELEMENT) script_playback_free(rt, b);
            if (b->node->script_flags & DOM_TRACK_ELEMENT) JS_FreeValueRT(rt, ((ScriptTrackElement *)b)->track);
            if (b->node->canvas) canvas_paint_observe(b->node->canvas, (CanvasStateObserver){0});
            b->node->binding = NULL;
            aster_node_release(b->node);
        }
        script_custom_node_free(b);
        script_intersection_node_free(b);
        script_resize_node_free(b);
        script_observer_node_free(b);
        for (size_t i = 0; i < SCRIPT_NODE_EDGES; ++i) JS_FreeValueRT(rt, b->edges[i]);
        aster_qjs_free_traced(rt, b->listeners);
        aster_qjs_free_traced(rt, b->state);
        JS_FreeValueRT(rt, b->style);
        JS_FreeValueRT(rt, b->class_list);
        JS_FreeValueRT(rt, b->attrs);
        JS_FreeValueRT(rt, b->dataset);
        JS_FreeValueRT(rt, b->child_nodes);
        JS_FreeValueRT(rt, b->children);
        aster_free(s->owner, b);
        if (s->hotpath.wrappers_live) --s->hotpath.wrappers_live;
    }
    s->pending = s->pending_tail = NULL;
}
#endif
