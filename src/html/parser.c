/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "tree_internal.h"
/* The implied line feed is consumed by the pre element. A leading LF in
 * the response remains part of the author's text. */
AsterStatus html_parser_begin_plain_text(AsterHTMLParser *p)
{
    static const char opening[]="<pre>\n";
    p->document->mode=ASTER_NO_QUIRKS;
    p->mode=HM_BEFORE_HTML;
    AsterStatus st=aster_html_parser_feed(p,opening,sizeof(opening)-1,false);
    if(st==ASTER_OK)p->tokenizer.state=HT_PLAINTEXT;
    return st;
}
void html_parser_script_offsets(const AsterHTMLParser *p,uint32_t *line,uint32_t *column)
{
    *line=p->script_line_offset;
    *column=p->script_column_offset;
}
static void tokenizer_error(void *context,const char *code,size_t line,size_t col)
{
    AsterHTMLParser *p=context; ++p->errors;
    if (p->options.error) p->options.error(p->options.context,code,line,col);
}
static AsterStatus token(HtmlTokenizer *t,const HtmlToken *k,void *context)
{
    AsterHTMLParser *p=context;
    if (p->skip_newline) { p->skip_newline=false; if (k->type==HTML_CHARACTER && k->character==10) return ASTER_OK; }
    p->acknowledged=false;
    bool consumed=false, force_html=false;
    size_t turns=0, limit=p->open.count+p->template_count+32;
    while (!consumed && p->status==ASTER_OK) {
        if (++turns>limit) { p->status=ASTER_CORRUPT; break; }
        if (force_html || tree_use_html(p,k)) consumed=tree_html(p,k,p->mode);
        else { consumed=tree_foreign(p,k); force_html=!consumed; }
    }
    if (k->type==HTML_START_TAG && k->self_closing && !p->acknowledged) tree_error(p,"non-void-html-element-start-tag-with-trailing-solidus");
    AsterNode *adjusted=p->open.count==1 && p->context ? p->context : current(p);
    t->cdata_allowed=adjusted && adjusted->ns!=ASTER_NS_HTML;
    if (p->complete && p->context && p->open.count) {
        AsterNode *root=p->open.items[0];
        while (root->first) dom_insert(p->result,root->first,NULL);
    }
    if (p->pending_script) {
        AsterNode *script=p->pending_script; p->pending_script=NULL;
        if (p->document->script_element) {
            HtmlWriteFrame frame={t->input_position,p->script_frames}; p->script_frames=&frame;
            aster_node_retain(script);
            AsterStatus status=p->document->script_element(p->document->script,p,script);
            aster_node_release(script); p->script_frames=frame.prev;
            if (status!=ASTER_OK) p->status=status;
        }
    }
    if (p->complete && p->status==ASTER_OK) p->status=dom_controls_flush(p->document);
    if (p->complete && !p->context && !p->document_completed && p->status==ASTER_OK) {
        p->document_completed=true;
        if (p->document->script_finish) p->status=p->document->script_finish(p->document->script,p);
        else{
            if(p->document->finish_fragment)p->status=p->document->finish_fragment(p->document->view);
            if(p->status==ASTER_OK)p->document->ready_state=2;
        }
    }
    return p->status;
}
AsterStatus html_parser_write(AsterHTMLParser *p,const char *text,size_t length)
{
    if (!p || !p->script_frames || (length && !text)) return ASTER_INVALID;
    HtmlTokenizer *t=&p->tokenizer; Aster *a=p->document->owner;
    if (length>SIZE_MAX/sizeof(uint32_t)) return ASTER_LIMIT;
    uint32_t *points=length ? aster_allocate(a,length*sizeof(*points)) : NULL;
    if (length && !points) return ASTER_NOMEM;
    size_t count=0;
    bool skip_lf=false;
    /* DOMString input is already decoded; accept its WTF-8 surrogate encoding. */
    for (size_t i=0;i<length;) {
        unsigned char lead=(unsigned char)text[i++]; uint32_t cp=lead; unsigned extra=0;
        if (lead>=0xc2 && lead<=0xdf) { cp=lead&31; extra=1; }
        else if (lead>=0xe0 && lead<=0xef) { cp=lead&15; extra=2; }
        else if (lead>=0xf0 && lead<=0xf4) { cp=lead&7; extra=3; }
        else if (lead>=128) cp=0xfffd;
        for (unsigned j=0;j<extra;++j) {
            if (i>=length || ((unsigned char)text[i]&0xc0)!=0x80) { cp=0xfffd; break; }
            cp=(cp<<6)|((unsigned char)text[i++]&63);
        }
        if (skip_lf && cp==10) { skip_lf=false; continue; }
        skip_lf=cp==13; points[count++]=cp==13 ? 10 : cp;
    }
    if (count>SIZE_MAX-t->input_count || t->input_count+count>SIZE_MAX/sizeof(uint32_t)) { aster_free(a,points); return ASTER_LIMIT; }
    size_t capacity=t->input_count+count;
    if (capacity>t->input_capacity) {
        uint32_t *input=aster_reallocate(a,t->input,capacity*sizeof(*input));
        if (!input) { aster_free(a,points); return ASTER_NOMEM; }
        t->input=input; t->input_capacity=capacity;
    }
    size_t at=p->script_frames->position;
    if (count) {
        memmove(t->input+at+count,t->input+at,(t->input_count-at)*sizeof(*t->input));
        memcpy(t->input+at,points,count*sizeof(*points)); t->input_count+=count;
    }
    aster_free(a,points);
    for (HtmlWriteFrame *f=p->script_frames;f;f=f->prev) if (f->position>=at) f->position+=count;
    for (HtmlWriteFrame *f=p->write_bounds;f;f=f->prev) if (f->position>=at) f->position+=count;
    HtmlWriteFrame bound={p->script_frames->position,p->write_bounds}; p->write_bounds=&bound;
    const size_t *previous=t->input_bound; t->input_bound=&bound.position;
    AsterStatus status=html_tokenizer_run(t);
    t->input_bound=previous; p->write_bounds=bound.prev;
    return status;
}
AsterStatus aster_html_parser_create(AsterDocument *d,AsterNode *context,const AsterHTMLOptions *options,AsterHTMLParser **out)
{
    if (!d || !out || (context && (context->document!=d || context->type!=ASTER_NODE_ELEMENT)) || (!context && d->root->first)) return ASTER_INVALID;
    *out=NULL; if (d->owner->closed) return ASTER_CLOSED;
    /* Embedders can feed the active application document directly. Its
     * relative links and resources already use the mounted application's entry. */
    if(!context && !d->address && d->script && d->owner->app){
        AsterStatus status=dom_address_install(d,d->source_path.length?html_string(&d->source_path):"index.html",NULL);
        if(status!=ASTER_OK)return status;
    }
    AsterHTMLParser *p=aster_allocate(d->owner,sizeof(*p)); if (!p) return ASTER_NOMEM;
    *p=(AsterHTMLParser){.document=d,.context=context,.allow_declarative_shadow=!context,.frameset_ok=true,.next=d->parsers};
    if (options) p->options=*options;
    html_tokenizer_init(&p->tokenizer,d->owner,token,tokenizer_error,p);
    if (p->next) p->next->prev=p; d->parsers=p;
    if (!context) p->result=d->root;
    else {
        p->result=dom_new(d,ASTER_NODE_FRAGMENT,ASTER_NS_NONE,NULL,NULL,0);
        AsterNode *root=dom_new(d,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"html",NULL,0);
        if (!p->result || !root || !nodes_push(p,&p->open,root)) p->status=ASTER_NOMEM;
        if (dom_name_in(context,"title textarea")) p->tokenizer.state=HT_RCDATA;
        else if (dom_name_in(context,"style xmp iframe noembed noframes") || (dom_is(context,"noscript") && p->options.scripting)) p->tokenizer.state=HT_RAWTEXT;
        else if (dom_is(context,"script")) p->tokenizer.state=HT_SCRIPT;
        else if (dom_is(context,"plaintext")) p->tokenizer.state=HT_PLAINTEXT;
        if (dom_is(context,"template")) tree_template_push(p,HM_TEMPLATE,NULL,NULL);
        tree_reset_mode(p);
        for (AsterNode *n=context;n;n=n->parent) if (dom_is(n,"form")) { p->form=n; break; }
        p->tokenizer.cdata_allowed=context->ns!=ASTER_NS_HTML;
    }
    if (p->status!=ASTER_OK) {
        AsterStatus status=p->status;
        aster_html_parser_destroy(p); return status;
    }
    *out=p; return ASTER_OK;
}
AsterStatus aster_html_parser_feed(AsterHTMLParser *p,const char *bytes,size_t length,bool final)
{
    if (!p) return ASTER_INVALID;
    if (p->document->owner->closed) return ASTER_CLOSED;
    if (p->feeding) return ASTER_BUSY;
    if (p->status!=ASTER_OK) return p->status;
    if (p->tokenizer.paused) return ASTER_BUSY;
    /* UTF-8 input is authoritative for local application resources. */
    p->started=true; p->feeding=true; ++p->document->owner->callback_depth;
    p->status=html_tokenizer_feed(&p->tokenizer,bytes,length,final);
    --p->document->owner->callback_depth; p->feeding=false;
    if (p->document->owner->closed) p->status=ASTER_CLOSED;
    return p->status;
}
bool aster_html_parser_paused(const AsterHTMLParser *p)
{return p && p->tokenizer.paused;}
void html_parser_progress(AsterHTMLParser *p,AsterStatus (*callback)(void *,AsterStatus),void *context)
{p->progress=callback;p->progress_context=context;}
AsterStatus html_parser_suspend(AsterHTMLParser *p,AsterStatus (*run)(void *,AsterHTMLParser *),void (*drop)(void *),void *context)
{
    if(!p || !run || !drop || !p->feeding || !p->script_frames)return ASTER_INVALID;
    if(p->blocked_run)return ASTER_BUSY;
    p->blocked_run=run;p->blocked_drop=drop;p->blocked_context=context;p->tokenizer.paused=true;return ASTER_OK;
}
void html_parser_abort_script(AsterHTMLParser *p)
{
    if(!p || !p->blocked_run)return;
    void (*drop)(void *)=p->blocked_drop;void *context=p->blocked_context;
    p->blocked_run=NULL;p->blocked_drop=NULL;p->blocked_context=NULL;p->tokenizer.paused=false;
    p->status=p->tokenizer.status=ASTER_CANCELLED;drop(context);
}
AsterStatus html_parser_resume_script(AsterHTMLParser *p)
{
    if(!p || !p->blocked_run)return ASTER_INVALID;
    if(p->feeding)return ASTER_BUSY;
    Aster *a=p->document->owner;if(a->closed)return ASTER_CLOSED;
    AsterStatus (*run)(void *,AsterHTMLParser *)=p->blocked_run;void *context=p->blocked_context;
    p->blocked_run=NULL;p->blocked_drop=NULL;p->blocked_context=NULL;p->tokenizer.paused=false;
    HtmlWriteFrame frame={p->tokenizer.input_position,p->script_frames};p->script_frames=&frame;
    p->feeding=true;++a->callback_depth;
    AsterStatus executed=run(context,p);if(p->status==ASTER_OK)p->status=executed;p->script_frames=frame.prev;
    if(p->status==ASTER_OK)p->status=html_tokenizer_run(&p->tokenizer);
    if(a->closed)p->status=ASTER_CLOSED;
    p->feeding=false;--a->callback_depth;
    AsterStatus status=p->status;
    if(p->progress)status=p->progress(p->progress_context,status);
    return status;
}
AsterNode *aster_html_parser_result(AsterHTMLParser *p) { return p ? p->result : NULL; }
AsterStatus aster_html_parser_destroy(AsterHTMLParser *p)
{
    if (!p) return ASTER_OK;
    if (p->feeding) return ASTER_BUSY;
    html_parser_abort_script(p);
    AsterDocument *d=p->document; Aster *a=d->owner;
    if (p->prev) p->prev->next=p->next; else d->parsers=p->next;
    if (p->next) p->next->prev=p->prev;
    html_tokenizer_destroy(&p->tokenizer);
    while (p->formatting.count) tree_format_remove(p,p->formatting.count-1);
    aster_free(a,p->open.items); aster_free(a,p->formatting.items); aster_free(a,p->templates);
    html_buffer_free(a,&p->pending_text); aster_free(a,p); aster_document_collect(d);
    return ASTER_OK;
}
void dom_parser_roots(AsterDocument *d,void (*mark)(AsterNode *,AsterNode **),AsterNode **work)
{
    for (AsterHTMLParser *p=d->parsers;p;p=p->next) {
        mark(p->context,work); mark(p->result,work); mark(p->head,work); mark(p->form,work); mark(p->pending_script,work);
        for (size_t i=0;i<p->open.count;++i) mark(p->open.items[i],work);
        for (size_t i=0;i<p->formatting.count;++i) {
            mark(p->formatting.items[i].node,work);
        }
        for (size_t i=0;i<p->template_count;++i) {
            mark(p->templates[i].element,work);
            mark(p->templates[i].shadow,work);
        }
    }
}
static bool belongs(AsterNode *n,AsterDocument *d) { return n && n->document==d; }
bool dom_parser_holds(AsterDocument *target)
{
    for (AsterDocument *d=target->owner->documents;d;d=d->next) if (d!=target) {
        for (AsterHTMLParser *p=d->parsers;p;p=p->next) {
            if (belongs(p->context,target) || belongs(p->result,target) || belongs(p->head,target) ||
                belongs(p->form,target) || belongs(p->pending_script,target)) return true;
            for (size_t i=0;i<p->open.count;++i) if (belongs(p->open.items[i],target)) return true;
            for (size_t i=0;i<p->formatting.count;++i)
                if (belongs(p->formatting.items[i].node,target)) return true;
            for (size_t i=0;i<p->template_count;++i)
                if (belongs(p->templates[i].element,target) || belongs(p->templates[i].shadow,target)) return true;
        }
    }
    return false;
}
