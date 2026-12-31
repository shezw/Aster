/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "dom_internal.h"
#include "live_range.h"
#include "canvas.h"
#include "image_resource.h"
#include "edit.h"
#include "named.h"
#include "validation.h"
#if ENABLE_IFRAME
#include "iframe.h"
#endif
#if ASTER_ENABLE_3D
void dom_canvas_3d_destroy(struct DomCanvas3D *c3d);
#endif
static void free_node(AsterNode *n)
{
    AsterDocument *d=n->document; Aster *a=d->owner;
    if(a->manual_assignments)dom_manual_forget(n);
    if(n->dom_flags & DOM_TAG_DIALOG){DomDialog *dialog=(DomDialog *)n;dom_dialog_unlink(dialog);html_buffer_free(a,&dialog->result);}
    if(n->popover_open)dom_popover_detach(n);
    if(d->popover_targets)dom_popover_target_forget(n);
    if(d->fullscreen==n)d->fullscreen=NULL;
    if(n->dom_flags & DOM_TAG_META_BASE){
        if(!strcmp(html_string(&n->name),"meta"))--d->meta_elements;
        else --d->base_elements;
    }
    if(n->dom_flags & DOM_TAG_DETAILS)--d->details_elements;
    if(n->dom_flags & DOM_TAG_SELECT)--d->select_elements;
    if(n->dom_flags & DOM_TAG_NAMED_DOC)--d->named_elements;
    if(n->dom_flags & DOM_TAG_INPUT)dom_pattern_clear(n);
    if(n->dom_flags & DOM_TAG_FORM_CONTROL)aster_free(a,((DomFormControl *)n)->error);
    dom_named_release(n);
    dom_image_destroy(n);
#if ENABLE_IFRAME
    if(n->iframe)dom_iframe_destroy_node(n);
#endif
    canvas_paint_destroy(n->canvas);
#if ASTER_ENABLE_3D
    if(n->canvas_3d){dom_canvas_3d_destroy(n->canvas_3d);n->canvas_3d=NULL;}
#endif
    if (n->type==ASTER_NODE_ATTRIBUTE) dom_attribute_forget(n);
    if (n->template_content) n->template_content->template_host=NULL;
    if (n->template_host) n->template_host->template_content=NULL;
    if (d->style_node_destroy) d->style_node_destroy(d->style,n);
    if(n->shadow){
        DomShadow *tree=n->shadow;
        if(n==tree->root){
            if(tree->host)tree->host->shadow=NULL;
            --d->shadow_count;aster_free(a,tree);
        }else tree->host=NULL;
    }
    if (n->all_prev) n->all_prev->all_next=n->all_next; else d->nodes=n->all_next;
    if (n->all_next) n->all_next->all_prev=n->all_prev;
    for (size_t i=0;i<n->attribute_count;++i) dom_attribute_release(a,&n->attributes[i]);
    aster_free(a,n->attributes);
    if (n->type!=ASTER_NODE_ELEMENT) html_buffer_free(a,&n->name);
    html_buffer_free(a,&n->data);
    if (n->type==ASTER_NODE_DOCTYPE) {
        DomDocumentType *doctype=(DomDocumentType *)n;
        html_buffer_free(a,&doctype->public_id);
        html_buffer_free(a,&doctype->system_id);
    }
    aster_free(a,n->prefix); dom_edit_free(n); dom_custom_states_free(n);
    if(n->type!=ASTER_NODE_DOCUMENT && !n->parent && d->detached_nodes)--d->detached_nodes;
    --d->node_count; aster_free(a,n);
}
struct DomCustomStates { HtmlBuffer entries; };
static bool find_custom_state(const HtmlBuffer *entries, AsterStringView state, size_t *pos)
{
    const char *p = html_string(entries);
    size_t i = 0;
    while (i < entries->length) {
        size_t len = strlen(p + i);
        if (len == state.length && (!len || !memcmp(p + i, state.data, len))) {
            if (pos) *pos = i;
            return true;
        }
        i += len + 1;
    }
    return false;
}
bool dom_custom_state_has(const AsterNode *n, AsterStringView state)
{
    if (!n || !n->custom_states || !state.length || memchr(state.data, 0, state.length)) return false;
    return find_custom_state(&n->custom_states->entries, state, NULL);
}
AsterStatus dom_custom_state_add(AsterNode *n, AsterStringView state)
{
    if (!n || !state.length || memchr(state.data, 0, state.length)) return ASTER_INVALID;
    if (dom_custom_state_has(n, state)) return ASTER_OK;
    Aster *a = n->document->owner;
    if (!n->custom_states) {
        n->custom_states = aster_allocate(a, sizeof(*n->custom_states));
        if (!n->custom_states) return ASTER_NOMEM;
        *n->custom_states = (struct DomCustomStates){0};
    }
    if (!html_buffer_append(a, &n->custom_states->entries, state.data, state.length) ||
        !html_buffer_append(a, &n->custom_states->entries, "\0", 1))
        return ASTER_NOMEM;
    dom_changed(n->document);
    return ASTER_OK;
}
bool dom_custom_state_delete(AsterNode *n, AsterStringView state)
{
    size_t pos = 0;
    if (!n || !n->custom_states || !state.length || memchr(state.data, 0, state.length) ||
        !find_custom_state(&n->custom_states->entries, state, &pos))
        return false;
    HtmlBuffer *b = &n->custom_states->entries;
    size_t span = state.length + 1;
    memmove(b->data + pos, b->data + pos + span, b->length - pos - span);
    b->length -= span;
    if (b->data) b->data[b->length] = 0;
    dom_changed(n->document);
    return true;
}
void dom_custom_state_clear(AsterNode *n)
{
    if (!n || !n->custom_states || !n->custom_states->entries.length) return;
    n->custom_states->entries.length = 0;
    if (n->custom_states->entries.data) n->custom_states->entries.data[0] = 0;
    dom_changed(n->document);
}
void dom_custom_states_free(AsterNode *n)
{
    if (!n || !n->custom_states) return;
    Aster *a = n->document->owner;
    html_buffer_free(a, &n->custom_states->entries);
    aster_free(a, n->custom_states);
    n->custom_states = NULL;
}
void dom_discard(AsterNode *root)
{
    if (!root) return;
    AsterNode *n=root;
    for (;;) {
        if (n->template_content) { n=n->template_content; continue; }
        if(dom_shadow_root(n)){n=dom_shadow_root(n);continue;}
        if (n->first) { n=n->first; continue; }
        AsterNode *parent=n->parent ? n->parent : n->template_host?n->template_host:dom_shadow_host(n);
        bool done=n==root;
        if (n->template_host) n->template_host->template_content=NULL;
        dom_unlink(n); free_node(n);
        if (done) break;
        n=parent;
    }
}
AsterNode *dom_new(AsterDocument *d,AsterNodeType type,AsterNamespace ns,const char *name,const char *data,size_t length)
{
    size_t bytes=type==ASTER_NODE_DOCTYPE ? sizeof(DomDocumentType) : sizeof(AsterNode);
    bool slot=type==ASTER_NODE_ELEMENT && ns==ASTER_NS_HTML && name && !strcmp(name,"slot");
    if(slot)bytes=sizeof(DomSlot);
    bool dialog=type==ASTER_NODE_ELEMENT && ns==ASTER_NS_HTML && name && !strcmp(name,"dialog");
    if(dialog)bytes=sizeof(DomDialog);
    bool form=type==ASTER_NODE_ELEMENT && ns==ASTER_NS_HTML && name && !strcmp(name,"form");
    if(form)bytes=sizeof(DomForm);
    bool control=type==ASTER_NODE_ELEMENT && ns==ASTER_NS_HTML && name && dom_form_control_name(name);
    if(control)bytes=sizeof(DomFormControl);
    bool input=control && !strcmp(name,"input");
    if(input)bytes=sizeof(DomInputControl);
    size_t header=bytes;
    /* An element's immutable local name lives in the same allocation. Attr
     * names retain independent ownership when moved between element maps. */
    size_t name_length=name ? strlen(name) : 0;
    if (type==ASTER_NODE_ELEMENT && name) {
        if (name_length>=SIZE_MAX-bytes) return NULL;
        bytes+=name_length+1;
    }
    AsterNode *n=aster_allocate(d->owner,bytes);
    if (!n) return NULL;
    if (type==ASTER_NODE_DOCTYPE) *(DomDocumentType *)n=(DomDocumentType){0};
    if(slot)*(DomSlot *)n=(DomSlot){0};
    if(dialog)*(DomDialog *)n=(DomDialog){0};
    if(form)*(DomForm *)n=(DomForm){0};
    if(control)((DomFormControl *)n)->error=NULL;
    if(input)((DomInputControl *)n)->pattern=NULL;
    *n=(AsterNode){.document=d,.type=type,.ns=ns,.all_next=d->nodes};
    if (d->nodes) d->nodes->all_prev=n; d->nodes=n; ++d->node_count;
    if (type!=ASTER_NODE_DOCUMENT) ++d->detached_nodes;
    d->owner->dom_roots_changed=true;
    if (type==ASTER_NODE_DOCUMENT || type==ASTER_NODE_DOCTYPE || type==ASTER_NODE_FRAGMENT)
        n->subtree_flags |= DOM_SUBTREE_SPECIAL_TREE;
    if (type==ASTER_NODE_ELEMENT && name) {
        char *local=(char *)n+header;
        memcpy(local,name,name_length+1);
        n->name=(HtmlBuffer){local,name_length,name_length+1};
        if(ns==ASTER_NS_HTML){
            uint16_t df=0;
            uint8_t sf=0;
            if(control){df|=DOM_TAG_FORM_CONTROL;sf|=DOM_SUBTREE_FORM_WORK;}
            if(form){df|=DOM_TAG_FORM|DOM_TAG_SPECIAL_TREE|DOM_TAG_SPECIAL_TEXT|DOM_TAG_NAMED_DOC;sf|=DOM_SUBTREE_SPECIAL_TREE|DOM_SUBTREE_FORM_WORK;++d->named_elements;}
            else if(dialog){df|=DOM_TAG_DIALOG;sf|=DOM_SUBTREE_FORM_WORK;}
            else if(slot){df|=DOM_TAG_SPECIAL_TREE;sf|=DOM_SUBTREE_SPECIAL_TREE;}
            else if(input){df|=DOM_TAG_INPUT|DOM_TAG_SPECIAL_TREE;sf|=DOM_SUBTREE_SPECIAL_TREE;}
            else {
                switch(local[0]){
                case 'a': if(!strcmp(local,"audio"))n->script_flags|=DOM_MEDIA_ELEMENT; break;
                case 'b':
                    if(!strcmp(local,"base")){df|=DOM_TAG_META_BASE|DOM_TAG_SPECIAL_TREE;sf|=DOM_SUBTREE_SPECIAL_TREE;++d->base_elements;}
                    else if(!strcmp(local,"bdi"))df|=DOM_TAG_SPECIAL_TEXT;
                    break;
                case 'c': if(!strcmp(local,"canvas"))df|=DOM_TAG_CANVAS; break;
                case 'd': if(!strcmp(local,"details")){df|=DOM_TAG_DETAILS;sf|=DOM_SUBTREE_DETAILS;++d->details_elements;} break;
                case 'e': if(!strcmp(local,"embed")){df|=DOM_TAG_NAMED_DOC;sf|=DOM_SUBTREE_FORM_WORK;++d->named_elements;} break;
                case 'f': if(!strcmp(local,"fieldset")){df|=DOM_TAG_SPECIAL_TREE|DOM_TAG_SPECIAL_TEXT;sf|=DOM_SUBTREE_SPECIAL_TREE;} break;
                case 'i':
                    if(!strcmp(local,"img")){df|=DOM_TAG_IMG|DOM_TAG_NAMED_DOC;sf|=DOM_SUBTREE_FORM_WORK;++d->named_elements;}
                    else if(!strcmp(local,"iframe")){df|=DOM_TAG_NAMED_DOC;sf|=DOM_SUBTREE_FORM_WORK;++d->named_elements;}
                    break;
                case 'l':
                    if(!strcmp(local,"link")){n->script_flags|=DOM_SCRIPT_TREE|DOM_LINK_ELEMENT;df|=DOM_TAG_STYLE_LINK|DOM_TAG_SPECIAL_TREE;sf|=DOM_SUBTREE_SPECIAL_TREE;}
                    else if(!strcmp(local,"legend")){df|=DOM_TAG_SPECIAL_TREE;sf|=DOM_SUBTREE_SPECIAL_TREE;}
                    break;
                case 'm': if(!strcmp(local,"meta")){df|=DOM_TAG_META_BASE;sf|=DOM_SUBTREE_META;++d->meta_elements;} break;
                case 'o':
                    if(!strcmp(local,"option")){df|=DOM_TAG_OPTION|DOM_TAG_SPECIAL_TREE|DOM_TAG_SPECIAL_TEXT;sf|=DOM_SUBTREE_SPECIAL_TREE;}
                    else if(!strcmp(local,"optgroup")){df|=DOM_TAG_OPTGROUP|DOM_TAG_SPECIAL_TREE;sf|=DOM_SUBTREE_SPECIAL_TREE;}
                    else if(!strcmp(local,"object")){df|=DOM_TAG_NAMED_DOC;sf|=DOM_SUBTREE_FORM_WORK;++d->named_elements;}
                    break;
                case 's':
                    if(!strcmp(local,"select")){df|=DOM_TAG_SELECT|DOM_TAG_SPECIAL_TREE|DOM_TAG_SPECIAL_TEXT;sf|=DOM_SUBTREE_SPECIAL_TREE|DOM_SUBTREE_SELECT;++d->select_elements;}
                    else if(!strcmp(local,"style")){df|=DOM_TAG_STYLE_LINK|DOM_TAG_SPECIAL_TREE|DOM_TAG_SPECIAL_TEXT;sf|=DOM_SUBTREE_SPECIAL_TREE;}
                    else if(!strcmp(local,"script")){n->script_flags=DOM_SCRIPT_TREE|DOM_SCRIPT_ELEMENT|DOM_SCRIPT_FORCE_ASYNC;df|=DOM_TAG_SPECIAL_TEXT;}
                    break;
                case 't':
                    if(!strcmp(local,"textarea")){df|=DOM_TAG_TEXTAREA|DOM_TAG_SPECIAL_TREE|DOM_TAG_SPECIAL_TEXT;sf|=DOM_SUBTREE_SPECIAL_TREE;}
                    else if(!strcmp(local,"template")){df|=DOM_TAG_SPECIAL_TREE;sf|=DOM_SUBTREE_SPECIAL_TREE;}
                    else if(!strcmp(local,"title"))df|=DOM_TAG_SPECIAL_TEXT;
                    else if(!strcmp(local,"track"))n->script_flags|=DOM_TRACK_ELEMENT;
                    break;
                case 'v': if(!strcmp(local,"video"))n->script_flags|=DOM_MEDIA_ELEMENT; break;
                default: break;
                }
            }
            n->dom_flags=df;
            n->subtree_flags|=sf;
            if(memchr(local,'-',name_length) && dom_custom_name(local,name_length))n->custom_status=DOM_CUSTOM_CANDIDATE;
        }else if(ns==ASTER_NS_SVG && name_length==5 && !memcmp(local,"style",5)){
            n->subtree_flags|=DOM_SUBTREE_SPECIAL_TREE;
        }
    }
    if ((type!=ASTER_NODE_ELEMENT && name && !html_buffer_append(d->owner,&n->name,name,name_length)) ||
        (length && !html_buffer_append(d->owner,&n->data,data,length))) { free_node(n); return NULL; }
    if (type==ASTER_NODE_ELEMENT && ns==ASTER_NS_HTML && name && !strcmp(name,"template")) {
        AsterDocument *contents;
        if (dom_template_document(d,&contents)!=ASTER_OK) { free_node(n); return NULL; }
        n->template_content=dom_new(contents,ASTER_NODE_FRAGMENT,ASTER_NS_NONE,NULL,NULL,0);
        if (!n->template_content) { free_node(n); return NULL; }
        n->template_content->template_host=n;
    }
    if(dom_is(n,"details") && dom_details_create(n)!=ASTER_OK){dom_discard(n);return NULL;}
    return n;
}
static void close_documents(Aster *a)
{
    /* Parsers and retained layouts can refer to nodes adopted into another
     * document. Release every consumer before destroying any document. */
    for (AsterDocument *d=a->documents;d;d=d->next) {
        if (d->view_destroy) d->view_destroy(d->view);
        dom_load_destroy(d);
        while (d->parsers) aster_html_parser_destroy(d->parsers);
    }
    while (a->documents) {
        AsterDocument *d=a->documents;
        /* Script runtime is closed first by the instance. */
        d->script=NULL; dom_document_destroy(d);
    }
}
AsterStatus dom_document_init(Aster *a,AsterDocument *d)
{
    *d=(AsterDocument){.owner=a,.allowed_close_groups=1,.next_close_group=true};
    d->root=dom_new(d,ASTER_NODE_DOCUMENT,ASTER_NS_NONE,NULL,NULL,0);
    return d->root?ASTER_OK:ASTER_NOMEM;
}
AsterStatus aster_document_create(Aster *a,AsterDocument **out)
{
    if (!a || !out) return ASTER_INVALID;
    *out=NULL; if (a->closed) return ASTER_CLOSED;
    AsterDocument *d=aster_allocate(a,sizeof(*d)); if (!d) return ASTER_NOMEM;
    AsterStatus status=dom_document_init(a,d);
    if (status!=ASTER_OK) { aster_free(a,d); return status; }
    d->next=a->documents;
    if (d->next) d->next->prev=d; a->documents=d; a->documents_close=close_documents;
    *out=d; return ASTER_OK;
}
AsterStatus dom_inherit_origin(AsterDocument *d,const AsterDocument *source)
{
    const char *host=source->origin_host;
    if(d->origin_host==host || (host && d->origin_host && !strcmp(host,d->origin_host)))return ASTER_OK;
    char *copy=NULL;
    if(host){
        size_t length=strlen(host)+1;
        copy=aster_allocate(d->owner,length);
        if(!copy)return ASTER_NOMEM;
        memcpy(copy,host,length);
    }
    aster_free(d->owner,d->origin_host);d->origin_host=copy;
    return ASTER_OK;
}
AsterStatus dom_derived_document(AsterDocument *creator,AsterDocument **out)
{
    AsterStatus st=aster_document_create(creator->owner,out);
    if(st==ASTER_OK){
        st=dom_inherit_origin(*out,creator);
        if(st!=ASTER_OK){dom_document_destroy(*out);*out=NULL;}
    }
    return st;
}
AsterStatus dom_template_document(AsterDocument *d,AsterDocument **out)
{
    if (d->inert_template) { *out=d; return ASTER_OK; }
    if (!d->template_document) {
        AsterDocument *contents; AsterStatus status;
#if SVG_ENABLE && XML_ENABLE
        if(dom_is_image_document(d))status=dom_image_document_create(d->owner,&contents);
        else
#endif
        status=aster_document_create(d->owner,&contents);
        if (status!=ASTER_OK) return status;
        contents->inert_template=true; contents->ready_state=2; contents->template_owner=d;
        contents->xml_kind=d->xml_kind ? 1 : 0;
        contents->binding_owner=d->binding_owner; d->template_document=contents; dom_binding_changed(d->root); dom_changed(d);
    }
    *out=d->template_document; return ASTER_OK;
}
AsterStatus dom_document_destroy(AsterDocument *d)
{
    if (!d) return ASTER_OK;
    if (d->view_destroy) { AsterStatus status=d->view_destroy(d->view); if (status!=ASTER_OK) return status; }
    d->destroying=true;
#if ENABLE_IFRAME
    dom_iframe_destroy_document(d);
#endif
    d->selection_changed=NULL;d->selection_paint=NULL;dom_selection_use(d,NULL,false);
    dom_history_destroy(d);
    dom_load_destroy(d);
    while (d->parsers) aster_html_parser_destroy(d->parsers);
    if (d->style_destroy) d->style_destroy(d->style);
    Aster *a=d->owner;
    AsterDocument *owned_templates=dom_is_image_document(d)?d->template_document:NULL;
    if (d->template_document) d->template_document->template_owner=NULL;
    if (d->template_owner) d->template_owner->template_document=NULL;
    if(!dom_is_image_document(d)){
        if (d->prev) d->prev->next=d->next; else a->documents=d->next;
        if (d->next) d->next->prev=d->prev;
    }
    aster_free(a,d->lists);d->lists=NULL;
    while (d->nodes) free_node(d->nodes);
    dom_image_loads_destroy(d);
    if(owned_templates)dom_document_destroy(owned_templates);
    while (d->namespaces) { DomNamespace *next=d->namespaces->next; aster_free(a,d->namespaces); d->namespaces=next; }
    aster_free(a,d->referrer);aster_free(a,d->origin_host);aster_free(a,d->clone_base);aster_free(a,d->address);html_buffer_free(a,&d->source_path);html_buffer_free(a,&d->frozen_base);
    html_buffer_free(a,&d->fragment);
    if (!a->documents) a->documents_close=NULL;
    aster_free(a,d); return ASTER_OK;
}
AsterStatus aster_document_destroy(AsterDocument *d)
{
    if (!d) return ASTER_OK;
    if (d->script || d->binding_owner || d->template_owner || d->owner->callback_depth || dom_parser_holds(d)) return ASTER_BUSY;
    for(DomLiveRange *r=d->owner->live_ranges;r;r=r->next)
        if((r->start.node->document==d || r->end.node->document==d) &&
           (r!=d->selection || r->references>1))return ASTER_BUSY;
    for (AsterNode *n=d->nodes;n;n=n->all_next)
        if (n->template_host && n->template_host->document!=d) return ASTER_BUSY;
    Aster *a=d->owner; AsterStatus status=dom_document_destroy(d);
    if (status==ASTER_OK) dom_collect_managed(a);
    return status;
}
static void mark(AsterNode *n,AsterNode **work)
{ if (n && !n->marked) { n->marked=true; n->gc_next=*work; *work=n; } }
static void parser_mark(AsterNode *n,AsterNode **work)
{ if (n) { n->document->parser_referenced=true; mark(n,work); } }
static void mark_documents(Aster *a)
{
    AsterNode *work=NULL;
    for (AsterDocument *d=a->documents;d;d=d->next) {
        d->parser_referenced=d->gc_live=false;
        for (AsterNode *n=d->nodes;n;n=n->all_next) { n->marked=false; n->gc_next=NULL; }
    }
    for (AsterDocument *d=a->documents;d;d=d->next) {
        if ((!d->script_created && !d->inert_template) || d->script || d->parsers || d->view || d->destroying) mark(d->root,&work);
        for (AsterNode *n=d->nodes;n;n=n->all_next) if (n->references) mark(n,&work);
        dom_parser_roots(d,parser_mark,&work);
    }
    while (work) {
        AsterNode *n=work; work=n->gc_next; n->gc_next=NULL;
        n->document->gc_live=true; mark(n->document->root,&work);
        if (n==n->document->root && n->document->template_document) mark(n->document->template_document->root,&work);
        mark(n->parent,&work); mark(n->first,&work); mark(n->next,&work);
        for (size_t i=0;i<n->attribute_count;++i) mark(n->attributes[i].node,&work);
        if(n->shadow){mark(n->shadow->host,&work);mark(n->shadow->root,&work);}
        mark(n->template_content,&work); mark(n->template_host,&work); mark(n->form_owner,&work);
    }
}
static void sweep(AsterDocument *d)
{
    /* An unreachable managed document is reclaimed as a unit. Keep its root
     * and child links intact until the document reaper runs. */
    if (!d->gc_live) return;
    AsterNode *n=d->nodes;
    while (n) { AsterNode *next=n->all_next; if (!n->marked) free_node(n); n=next; }
}
void dom_collect(AsterDocument *d)
{ if (d) dom_collect_all(d->owner); }
void dom_collect_all(Aster *a)
{
    mark_documents(a);
    for (AsterDocument *d=a->documents;d;d=d->next) sweep(d);
}
void dom_collect_managed(Aster *a)
{
    dom_collect_all(a);
    for (AsterDocument *d=a->documents,*next;d;d=next) {
        next=d->next;
        if ((d->script_created || d->inert_template) && !d->gc_live) dom_document_destroy(d);
    }
}
void aster_document_collect(AsterDocument *d)
{ if (d && !d->owner->callback_depth) dom_collect_managed(d->owner); }
AsterNode *aster_document_node(AsterDocument *d) { return d ? d->root : NULL; }
AsterDocumentMode aster_document_mode(const AsterDocument *d) { return d ? d->mode : ASTER_NO_QUIRKS; }
bool aster_document_visible(const AsterDocument *d)
{
    return d && (d->visibility_set ? d->visible : d->script || d->view);
}
AsterStatus aster_document_set_visibility(AsterDocument *d,bool visible)
{
    if(!d)return ASTER_INVALID;
    if(d->owner->closed)return ASTER_CLOSED;
    bool changed=aster_document_visible(d)!=visible;
    d->visibility_set=true;
    d->visible=visible;
    return changed && d->script_event ? d->script_event(d->script,d->root,"visibilitychange",true) : ASTER_OK;
}
size_t aster_document_node_count(const AsterDocument *d) { return d ? d->node_count : 0; }
AsterStringView aster_document_fragment(const AsterDocument *d)
{ return d?(AsterStringView){html_string(&d->fragment),d->fragment.length}:(AsterStringView){"",0}; }
AsterStatus aster_document_set_fragment(AsterDocument *d,const char *text,size_t length)
{
    if (!d || (!text && length)) return ASTER_INVALID;
    if (d->owner->closed) return ASTER_CLOSED;
    HtmlBuffer value={0};
    if (length && !html_buffer_append(d->owner,&value,text,length)) return ASTER_NOMEM;
    html_buffer_free(d->owner,&d->fragment); d->fragment=value; dom_changed(d); return ASTER_OK;
}
AsterStatus aster_node_create(AsterDocument *d,AsterNodeType type,AsterNamespace ns,const char *name,const char *data,size_t length,AsterNode **out)
{
    if (!d || !out || (length && !data) || ns>ASTER_NS_XLINK ||
        (type!=ASTER_NODE_ELEMENT && type!=ASTER_NODE_ATTRIBUTE && type!=ASTER_NODE_TEXT && type!=ASTER_NODE_CDATA && type!=ASTER_NODE_COMMENT &&
         type!=ASTER_NODE_PI && type!=ASTER_NODE_DOCTYPE && type!=ASTER_NODE_FRAGMENT) ||
        ((type==ASTER_NODE_ELEMENT || type==ASTER_NODE_ATTRIBUTE || type==ASTER_NODE_PI) && (!name || !*name))) return ASTER_INVALID;
    *out=NULL; if (d->owner->closed) return ASTER_CLOSED;
    AsterNode *n=dom_new(d,type,ns,name,data,length); if (!n) return ASTER_NOMEM;
    n->references=1; *out=n; return ASTER_OK;
}
AsterStatus aster_node_retain(AsterNode *n)
{ if (!n) return ASTER_INVALID; if (n->references==SIZE_MAX) return ASTER_LIMIT; ++n->references; return ASTER_OK; }
void aster_node_release(AsterNode *n) { if (n && n->references && !--n->references) n->document->owner->dom_roots_changed=true; }
AsterNodeType aster_node_type(const AsterNode *n) { return n ? n->type : 0; }
AsterNamespace aster_node_namespace(const AsterNode *n) { return n ? n->ns : ASTER_NS_NONE; }
AsterStringView aster_node_namespace_uri(const AsterNode *n)
{ return n ? dom_namespace_uri(n->document,n->ns) : (AsterStringView){"",0}; }
const char *aster_node_name(const AsterNode *n) { return n ? html_string(&n->name) : ""; }
AsterDocument *aster_node_document(const AsterNode *n) { return n ? n->document : NULL; }
AsterNode *aster_node_open_shadow_root(const AsterNode *n)
{ return dom_shadow_root(n) && !n->shadow->closed?n->shadow->root:NULL; }
AsterNode *aster_shadow_root_host(const AsterNode *n) { return dom_shadow_host(n); }
AsterNode *aster_node_parent(const AsterNode *n) { return n ? n->parent : NULL; }
AsterNode *aster_node_first_child(const AsterNode *n) { return n ? n->first : NULL; }
AsterNode *aster_node_next_sibling(const AsterNode *n) { return n ? n->next : NULL; }
AsterNode *aster_node_template_content(const AsterNode *n) { return n ? n->template_content : NULL; }
static bool equal_buffer(const HtmlBuffer *a,const HtmlBuffer *b)
{
    return a->length==b->length && (!a->length || !memcmp(a->data,b->data,a->length));
}

static bool equal_namespace(const AsterNode *a,AsterNamespace left,const AsterNode *b,AsterNamespace right)
{
    if(a->document==b->document || left<ASTER_NS_CUSTOM_BASE || right<ASTER_NS_CUSTOM_BASE)
        return left==right;
    AsterStringView x=dom_namespace_uri(a->document,left),y=dom_namespace_uri(b->document,right);
    return x.length==y.length && !memcmp(x.data,y.data,x.length);
}

static bool equal_attribute(const AsterNode *a,const DomAttribute *x,const AsterNode *b,const DomAttribute *y)
{
    return equal_buffer(&x->name,&y->name) && equal_namespace(a,x->ns,b,y->ns) &&
           equal_buffer(&x->value,&y->value);
}

static bool equal_node_fields(const AsterNode *a,const AsterNode *b)
{
    if(a->type!=b->type)return false;
    switch(a->type){
    case ASTER_NODE_ELEMENT:
        if(!equal_buffer(&a->name,&b->name) || !equal_namespace(a,a->ns,b,b->ns) ||
           strcmp(a->prefix?a->prefix:"",b->prefix?b->prefix:"") || a->attribute_count!=b->attribute_count)return false;
        if(a->style_attr_dirty)dom_sync_style_attr(a);
        if(b->style_attr_dirty)dom_sync_style_attr(b);
        for(size_t i=0;i<a->attribute_count;++i){
            const DomAttribute *attr=&a->attributes[i];
            if(equal_attribute(a,attr,b,&b->attributes[i]))continue;
            size_t j=0;
            while(j<b->attribute_count && !equal_attribute(a,attr,b,&b->attributes[j]))++j;
            if(j==b->attribute_count)return false;
        }
        return true;
    case ASTER_NODE_ATTRIBUTE:
        return equal_namespace(a,a->ns,b,b->ns) && equal_buffer(&a->name,&b->name) && equal_buffer(&a->data,&b->data);
    case ASTER_NODE_DOCTYPE:{
        const DomDocumentType *x=(const DomDocumentType *)a,*y=(const DomDocumentType *)b;
        return equal_buffer(&a->name,&b->name) && equal_buffer(&x->public_id,&y->public_id) && equal_buffer(&x->system_id,&y->system_id);
    }
    case ASTER_NODE_PI:
        return equal_buffer(&a->name,&b->name) && equal_buffer(&a->data,&b->data);
    case ASTER_NODE_TEXT:case ASTER_NODE_CDATA:case ASTER_NODE_COMMENT:
        return equal_buffer(&a->data,&b->data);
    default:return true;
    }
}

/* DOM tree order, including the special position of an element's Attr
 * nodes. Walk the two ancestor chains without allocating or crossing hosts. */
unsigned dom_compare_position(const AsterNode *reference,const AsterNode *other)
{
    if(reference==other)return 0;
    bool ref_attr=reference->type==ASTER_NODE_ATTRIBUTE;
    bool other_attr=other->type==ASTER_NODE_ATTRIBUTE;
    const AsterNode *a=ref_attr?reference->form_owner:reference;
    const AsterNode *b=other_attr?other->form_owner:other;

    if(a && a==b){
        if(!ref_attr)return DOM_POSITION_FOLLOWING|DOM_POSITION_CONTAINED_BY;
        if(!other_attr)return DOM_POSITION_PRECEDING|DOM_POSITION_CONTAINS;
        for(size_t i=0;i<a->attribute_count;++i){
            if(a->attributes[i].node==other)return DOM_POSITION_IMPLEMENTATION_SPECIFIC|DOM_POSITION_PRECEDING;
            if(a->attributes[i].node==reference)return DOM_POSITION_IMPLEMENTATION_SPECIFIC|DOM_POSITION_FOLLOWING;
        }
    }
    const AsterNode *ar=a?a:reference,*br=b?b:other;
    size_t ad=0,bd=0;
    while(ar->parent){ar=ar->parent;++ad;}
    while(br->parent){br=br->parent;++bd;}
    if(ar!=br){
        unsigned order=(uintptr_t)ar<(uintptr_t)br?DOM_POSITION_FOLLOWING:DOM_POSITION_PRECEDING;
        return DOM_POSITION_DISCONNECTED|DOM_POSITION_IMPLEMENTATION_SPECIFIC|order;
    }
    while(ad>bd){
        a=a->parent;--ad;
        if(a==b)return DOM_POSITION_PRECEDING|(other_attr?0:DOM_POSITION_CONTAINS);
    }
    while(bd>ad){
        b=b->parent;--bd;
        if(a==b)return DOM_POSITION_FOLLOWING|(ref_attr?0:DOM_POSITION_CONTAINED_BY);
    }
    while(a->parent!=b->parent){a=a->parent;b=b->parent;}
    for(const AsterNode *n=a->next;n;n=n->next)if(n==b)return DOM_POSITION_FOLLOWING;
    return DOM_POSITION_PRECEDING;
}

bool dom_equal_node(const AsterNode *left,const AsterNode *right)
{
    if(left==right)return true;
    const AsterNode *a=left,*b=right;
    /* Pair ordinary children only. Parent links keep stack use constant even
     * for deep trees; simultaneous ascents preserve sibling grouping. */
    for(;;){
        if(!equal_node_fields(a,b) || !!a->first!=!!b->first)return false;
        if(a->first){a=a->first;b=b->first;continue;}
        while(a!=left && !a->next){
            if(b->next)return false;
            a=a->parent;b=b->parent;
        }
        if(a==left)return true;
        if(!b->next)return false;
        a=a->next;b=b->next;
    }
}

AsterStringView aster_node_data(const AsterNode *n) { return n ? (AsterStringView){html_string(&n->data),n->data.length} : (AsterStringView){"",0}; }
void dom_commit_data(AsterNode *n,HtmlBuffer *next,uint32_t offset,uint32_t removed,uint32_t added)
{
    if(n->type!=ASTER_NODE_ATTRIBUTE && n->document->owner->observe_mutation)
        dom_notify(&(DomMutation){.kind=DOM_CHARACTER_DATA,.target=n,.old=&n->data});
    if(n->document->owner->live_ranges)dom_ranges_text(n,offset,removed,added);
    bool was_empty=!n->data.length;
    html_buffer_free(n->document->owner,&n->data);
    n->data=*next;*next=(HtmlBuffer){0};
    dom_edit_children(n->parent);
    if(was_empty && (!n->parent || n->parent->view_slot || (n->parent->dom_flags & DOM_TAG_STYLE_LINK) ||
       (n->parent->ns==ASTER_NS_SVG && n->parent->name.length==5 && !strcmp(html_string(&n->parent->name),"style")))){
        bool is_style_parent=n->parent && ((n->parent->dom_flags & DOM_TAG_STYLE_LINK) ||
            (n->parent->ns==ASTER_NS_SVG && n->parent->name.length==5 && !strcmp(html_string(&n->parent->name),"style")));
        if(is_style_parent){
            if(n->parent->style_data && n->document->style_sheet_change && !strcmp(html_string(&n->parent->name),"style"))
                n->document->style_sheet_change(n->document->style,n->parent,NULL);
            dom_changed(n->document);
        }else if(n->parent){
            dom_text_changed(n->document,n->parent,n);
        }else{
            dom_changed_dom(n->document);
        }
    }else dom_text_data_changed(n->document,n->parent,n);
}
AsterStatus aster_node_set_data(AsterNode *n,const char *data,size_t length)
{
    if (!n || (length && !data) || (n->type!=ASTER_NODE_ATTRIBUTE && n->type!=ASTER_NODE_TEXT && n->type!=ASTER_NODE_CDATA && n->type!=ASTER_NODE_COMMENT && n->type!=ASTER_NODE_PI)) return ASTER_INVALID;
    if (n->document->owner->closed) return ASTER_CLOSED;
    if (n->type==ASTER_NODE_ATTRIBUTE && n->form_owner)
        return dom_attribute(n->form_owner,n->ns,n->prefix,html_string(&n->name),data,length);
    HtmlBuffer next={0}; if (!html_buffer_append(n->document->owner,&next,data,length)) return ASTER_NOMEM;
    /* Replacing the entire value collapses every nonzero boundary to zero. */
    dom_commit_data(n,&next,0,UINT32_MAX,0);
    return dom_script_changed(n->parent);
}
bool dom_html_heading(const AsterNode *n)
{
    return n && n->type==ASTER_NODE_ELEMENT && n->ns==ASTER_NS_HTML && n->name.length==2 &&
        n->name.data[0]=='h' && n->name.data[1]>='1' && n->name.data[1]<='6';
}
bool dom_name_in(const AsterNode *n,const char *names)
{
    if (!n || n->type!=ASTER_NODE_ELEMENT || n->ns!=ASTER_NS_HTML || !n->name.data) return false;
    size_t length=n->name.length;
    const char *nd=n->name.data;
    char c0=nd[0];
    for (const char *p=names;*p;) {
        const char *end=p;
        while (*end && *end!=' ') ++end;
        if ((size_t)(end-p)==length && p[0]==c0 && !memcmp(p,nd,length)) return true;
        p=*end ? end+1 : end;
    }
    return false;
}
