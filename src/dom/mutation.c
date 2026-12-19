/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "dom_internal.h"
#include "edit.h"
#include "named.h"
#include "select.h"
#include "live_range.h"
#include "node_iterator.h"
#include "image.h"
#if ENABLE_IFRAME
#include "iframe.h"
#endif
/* All other mutations retain the conservative document revision path. */
static void content_changed(AsterDocument *d,AsterNode *parent,bool attribute)
{
    ++d->revision;
    ++d->owner->document_revision;
    if (d->view_content_change) d->view_content_change(d->view,parent,attribute);
}
static bool subtree_needs_full_dom_change(AsterNode *root)
{
    if (!(root->subtree_flags & DOM_SUBTREE_SPECIAL_TREE)) return false;
    for (AsterNode *p=root;p;p=dom_subtree_next(p,root)) {
        if (p->type==ASTER_NODE_DOCUMENT || p->type==ASTER_NODE_DOCTYPE || p->type==ASTER_NODE_FRAGMENT) return true;
        if (dom_shadow_root(p)) return true;
        if (p->type==ASTER_NODE_ELEMENT) {
            if (p->ns==ASTER_NS_SVG && p->name.length==5 && !memcmp(html_string(&p->name),"style",5)) return true;
            if (p->dom_flags & DOM_TAG_SPECIAL_TREE) return true;
        }
    }
    return false;
}
static bool tree_scope_parent_ok(const AsterDocument *d,AsterNode *parent,bool *connected)
{
    *connected=false;
    if (!parent || d->fragment.length || parent->type!=ASTER_NODE_ELEMENT || parent->ns!=ASTER_NS_HTML) return false;
    AsterNode *n=parent;
    for (;n;n=n->parent) {
        if (n->type==ASTER_NODE_DOCUMENT) { *connected=(n==d->root); return *connected; }
        if (n->ns==ASTER_NS_SVG || dom_shadow_root(n) || dom_dir_state(n)==DOM_DIR_AUTO ||
            ((n->dom_flags & DOM_TAG_SPECIAL_TEXT) && !(n->dom_flags & DOM_TAG_FORM) && !dom_is(n,"fieldset"))) return false;
    }
    return true;
}
static bool node_is_style_owner(const AsterNode *n)
{
    return n && ((n->dom_flags & DOM_TAG_STYLE_LINK) ||
        (n->ns==ASTER_NS_SVG && n->name.length==5 && !strcmp(html_string(&n->name),"style")));
}
static void text_changed_impl(AsterDocument *d,AsterNode *parent,AsterNode *child,bool data_only)
{
    bool style_parent=node_is_style_owner(parent);
    if(style_parent && parent->style_data && d->style_sheet_change && !strcmp(html_string(&parent->name),"style"))
        d->style_sheet_change(d->style,parent,NULL);
    bool connected=false;
    bool inserted=child && child->parent==parent;
    if (!parent || child->type!=ASTER_NODE_TEXT || !child->data.length) {
        if (child && tree_scope_parent_ok(d,parent,&connected) && !subtree_needs_full_dom_change(child)) {
            ++d->revision;
            ++d->owner->document_revision;
            if (d->view_tree_change) d->view_tree_change(d->view,parent,child,inserted,connected);
            if (d->style_tree_changed) d->style_tree_changed(d->style,parent,child,inserted,connected);
            return;
        }
        if (parent && dom_tree_root(parent,true)!=d->root) {
            ++d->revision;
            ++d->owner->document_revision;
            if (d->view_tree_change) d->view_tree_change(d->view,parent,child,inserted,false);
            if (d->style_tree_changed) d->style_tree_changed(d->style,parent,child,inserted,false);
            return;
        }
        if (parent && parent->ns == ASTER_NS_SVG && d->view_tree_change)
            d->view_tree_change(d->view, parent, child, inserted, true);
        if (style_parent || !child || (child->subtree_flags & DOM_SUBTREE_SPECIAL_TREE))
            dom_changed(d);
        else
            dom_changed_dom(d);
        return;
    }
    for (AsterNode *n=parent;n;n=n->parent) {
        if (n->ns==ASTER_NS_SVG || dom_shadow_root(n) || dom_dir_state(n)==DOM_DIR_AUTO ||
            ((n->dom_flags & DOM_TAG_SPECIAL_TEXT) && !(n->dom_flags & DOM_TAG_FORM) && !dom_is(n,"fieldset"))) {
            if (parent && dom_tree_root(parent,true)!=d->root) {
                ++d->revision;
                ++d->owner->document_revision;
                if (d->view_tree_change) d->view_tree_change(d->view,parent,child,inserted,false);
                if (d->style_tree_changed) d->style_tree_changed(d->style,parent,child,inserted,false);
                return;
            }
            if (style_parent) dom_changed(d);
            else dom_changed_dom(d);
            return;
        }
    }
    if (parent && dom_tree_root(parent,true)!=d->root) {
        ++d->revision;
        ++d->owner->document_revision;
        if (d->view_tree_change) d->view_tree_change(d->view,parent,child,inserted,false);
        if (d->style_tree_changed) d->style_tree_changed(d->style,parent,child,inserted,false);
        return;
    }
    content_changed(d,parent,false);
    /* An in-place non-empty -> non-empty text data edit cannot alter :empty or
     * any CSS selector; advance style/attribute revision without setting
     * attribute_scope_has_tree so concurrent attribute edits keep scoped flush. */
    if (d->style_tree_changed && tree_scope_parent_ok(d,parent,&connected))
        d->style_tree_changed(d->style,parent,child,inserted,data_only ? false : connected);
}
void dom_text_changed(AsterDocument *d,AsterNode *parent,AsterNode *child)
{ text_changed_impl(d,parent,child,false); }
void dom_text_data_changed(AsterDocument *d,AsterNode *parent,AsterNode *child)
{ text_changed_impl(d,parent,child,true); }
void dom_attribute_changed_old(AsterNode *n,const char *name,const AsterStringView *old_val)
{
    /* A detached element can be prepared by script (e.g. React setting type,
     * draggable, viewBox, d, class, style) before insertion. It cannot affect
     * the connected view or stylesheets until it is attached to the document. */
    if(!n->view_slot && !(n->dom_flags & (DOM_TAG_STYLE_LINK | DOM_TAG_META_BASE | DOM_TAG_DIALOG)) &&
       !n->popover_open && dom_tree_root(n,true)!=n->document->root){
        ++n->document->owner->document_revision;
        return;
    }
    if(n->style_data && n->document->style_sheet_change && (n->dom_flags & DOM_TAG_STYLE_LINK))
        n->document->style_sheet_change(n->document->style,n,name);
    if(n->dom_flags & DOM_TAG_META_BASE){
        if(dom_is(n,"meta") && (!strcmp(name,"name") || !strcmp(name,"content")))dom_meta_referrer_changed(n,false);
        if(n->document->base_elements && !strcmp(name,"href") && dom_is(n,"base"))dom_base_changed(n,true);
    }
    if((n->dom_flags & DOM_TAG_DIALOG) && !strcmp(name,"open"))dom_dialog_sync(n);
    if(n->popover_open && !strcmp(name,"popover"))dom_popover_sync(n);
    if (n->ns==ASTER_NS_SVG && strcmp(name,"id") && strcmp(html_string(&n->name),"style") &&
        ((n->parent && n->parent->ns==ASTER_NS_SVG) || !n->view_slot)){
        content_changed(n->document,n,true);
        if(n->document->style_attribute_changed)n->document->style_attribute_changed(n->document->style,n,name,old_val);
        return;
    }
    bool img_attr=n->ns==ASTER_NS_HTML &&
        ((dom_is(n,"img") && (!strcmp(name,"src") || (!strcmp(name,"alt") && (dom_image_has_content(n) || !n->view_slot)))) ||
         (dom_is(n,"video") && !strcmp(name,"poster")));
    bool btn_disabled=n->ns==ASTER_NS_HTML && dom_is(n,"button") && !strcmp(name,"disabled");
    if (n->ns!=ASTER_NS_HTML || (n->dom_flags & DOM_TAG_STYLE_LINK) ||
        (!img_attr && !btn_disabled &&
         strncmp(name,"data-",5) && strncmp(name,"aria-",5) && strcmp(name,"class") &&
         strcmp(name,"style") && strcmp(name,"tabindex") && strcmp(name,"role") &&
         strcmp(name,"title") && strcmp(name,"draggable"))) {
        if (n->ns==ASTER_NS_SVG && n->document->view_content_change)
            n->document->view_content_change(n->document->view,n,true);
        if (node_is_style_owner(n)) dom_changed(n->document);
        else dom_changed_dom(n->document);
        return;
    }
    content_changed(n->document,n,true);
    if(n->document->style_attribute_changed)n->document->style_attribute_changed(n->document->style,n,name,old_val);
}
void dom_attribute_changed(AsterNode *n,const char *name)
{
    dom_attribute_changed_old(n,name,NULL);
}
static void changed_links(AsterNode *n)
{
    dom_binding_changed(n);
    dom_binding_changed(n->parent);
    dom_binding_changed(n->prev);
    dom_binding_changed(n->next);
}
static void unlink_node(AsterNode *n)
{
    if (!n->parent) return;
    AsterNode *old_next=n->next;AsterNode *old_parent=n->parent;AsterNode *old_select=dom_select_external(n);
    if(n->document->dialogs)dom_dialog_detach(n);
    if(n->document->popovers)dom_popover_detach(n);
    if(n->document->fullscreen)dom_fullscreen_detach(n);
#if ENABLE_IFRAME
    if(n->document->iframes)dom_iframe_detach_subtree(n);
#endif
    if(n->document->style_detach)n->document->style_detach(n->document->style,n);
    if (n->document->view_detach) n->document->view_detach(n->document->view,n);
    if(n->document->owner->live_ranges)dom_ranges_remove(n);
    if(n->document->owner->node_iterators)dom_iterators_remove(n);
    if(n->document->owner->script && n->document->custom_tree)n->document->custom_tree(n,false);
    changed_links(n);
    dom_controls_changed(n->parent);
    if((n->script_flags & DOM_TRACK_ELEMENT) && (n->parent->script_flags & DOM_MEDIA_ELEMENT) && n->document->owner->track_membership)
        n->document->owner->track_membership(n->document->owner->script,n->parent,n,true);
    if((n->parent->script_flags & DOM_MEDIA_ELEMENT) && n->document->media_source_change)
        n->document->media_source_change(n->document->script,n->parent,n,true);
    if(n->document->owner->manual_assignments || (n->document->shadow_count && dom_is(n->parent,"slot")))
        dom_manual_tree_change(n->parent,n);
    if (n->prev) n->prev->next=n->next; else n->parent->first=n->next;
    if (n->next) n->next->prev=n->prev; else n->parent->last=n->prev;
    n->parent=n->prev=n->next=NULL;
    ++n->document->detached_nodes;
    n->document->owner->dom_roots_changed=true;
    if(dom_is(old_parent,"picture")){
        if(dom_is(n,"source"))dom_image_siblings(old_parent,old_next);
        if(dom_is(n,"img"))dom_image_siblings(NULL,n);
    }
    if(old_parent->document->lists && n->type==ASTER_NODE_ELEMENT)dom_lists_tree_changed(old_parent->document);
    if(n->document->base_elements)dom_base_changed(n,false);
    if(old_select)dom_select_normalize(old_select);dom_form_tree_changed(n); dom_edit_children(old_parent); dom_text_changed(n->document,old_parent,n);
}
static void detaching(AsterNode *n)
{
    if(n->parent && n->document->owner->observe_mutation)
        dom_notify(&(DomMutation){.kind=DOM_DETACH,.target=n->parent,.removed_first=n});
}
void dom_unlink(AsterNode *n)
{
    if(!n->parent)return;
    if(n->document->owner->observe_mutation){
        detaching(n);
        dom_notify(&(DomMutation){.kind=DOM_CHILD_LIST,.target=n->parent,.removed_first=n,.removed_last=n,
                                 .previous=n->prev,.next=n->next});
    }
    unlink_node(n);
}
static void link_node(AsterNode *parent,AsterNode *n,AsterNode *before)
{
    if(parent->document->owner->live_ranges)dom_ranges_insert(parent,before);
    if(n->script_flags & DOM_SCRIPT_TREE){
        for(AsterNode *p=parent;p && !(p->script_flags & DOM_SCRIPT_TREE);p=p->parent?p->parent:dom_shadow_host(p))
            p->script_flags |= DOM_SCRIPT_TREE;
    }
    if(n->subtree_flags){
        uint8_t bits=n->subtree_flags;
        for(AsterNode *p=parent;p && (p->subtree_flags & bits)!=bits;p=p->parent)
            p->subtree_flags |= bits;
    }
    if(n->document->detached_nodes)--n->document->detached_nodes;
    n->parent=parent; n->next=before; n->prev=before ? before->prev : parent->last;
    if (n->prev) n->prev->next=n; else parent->first=n;
    if (before) before->prev=n; else parent->last=n;
    if(parent->document->owner->manual_assignments || (parent->document->shadow_count && dom_is(parent,"slot")))
        dom_manual_tree_change(parent,n);
    if((n->script_flags & DOM_TRACK_ELEMENT) && (parent->script_flags & DOM_MEDIA_ELEMENT) && parent->document->owner->track_membership)
        parent->document->owner->track_membership(parent->document->owner->script,parent,n,false);
    if((parent->script_flags & DOM_MEDIA_ELEMENT) && parent->document->media_source_change && dom_is(n,"source"))
        parent->document->media_source_change(parent->document->script,parent,n,false);
    if(parent->ns==ASTER_NS_HTML && parent->name.length==7 && !memcmp(html_string(&parent->name),"picture",7) &&
       ((n->dom_flags & DOM_TAG_IMG) || dom_is(n,"source")))
        dom_image_siblings(dom_is(n,"source")?parent:NULL,n);
    if(parent->document->lists && n->type==ASTER_NODE_ELEMENT)dom_lists_tree_changed(parent->document);
    if(parent->document->meta_elements && (n->subtree_flags & DOM_SUBTREE_META))dom_meta_referrer_changed(n,true);
    if(parent->document->base_elements)dom_base_changed(n,false);
    if(parent->document->details_elements>1 && (n->subtree_flags & DOM_SUBTREE_DETAILS)){
        for(AsterNode *p=n;p;p=dom_subtree_next(p,n)){
            if(p->dom_flags & DOM_TAG_DETAILS)dom_details_group(p,false);
        }
    }
    if(parent->document->custom_tree)parent->document->custom_tree(n,true);
    changed_links(n);
    dom_text_changed(parent->document,parent,n);
    if(parent->document->select_elements){dom_controls_changed(n);dom_select_inserted(n);}
    if(n->subtree_flags & DOM_SUBTREE_FORM_WORK)dom_form_tree_changed(n);
    if(parent->dom_flags & DOM_TAG_TEXTAREA)dom_edit_children(parent);
#if ENABLE_IFRAME
    dom_iframe_connect_subtree(n);
#endif
}
void dom_insert(AsterNode *parent,AsterNode *n,AsterNode *before)
{
    if(n==before)before=n->next;
    dom_unlink(n);
    if(parent->document->owner->observe_mutation)
        dom_notify(&(DomMutation){.kind=DOM_CHILD_LIST,.target=parent,.added_first=n,.added_last=n,
                                 .previous=before?before->prev:parent->last,.next=before});
    link_node(parent,n,before);
}
static bool ancestor(AsterNode *n,AsterNode *parent)
{
    for (;parent;parent=parent->parent ? parent->parent : parent->template_host ? parent->template_host : dom_shadow_host(parent)) if (parent==n) return true;
    return false;
}
static AsterStatus validate_insert(AsterNode *parent,AsterNode *n,AsterNode *before,AsterNode *replaced,bool replace_all)
{
    if (!parent || !n || parent->document->owner!=n->document->owner || ancestor(n,parent) ||
        (before && before->parent!=parent) ||
        (parent->type!=ASTER_NODE_ELEMENT && parent->type!=ASTER_NODE_FRAGMENT && parent->type!=ASTER_NODE_DOCUMENT) ||
        (n->type==ASTER_NODE_DOCUMENT || n->type==ASTER_NODE_ATTRIBUTE) || (n->type==ASTER_NODE_DOCTYPE && parent->type!=ASTER_NODE_DOCUMENT)) return ASTER_INVALID;
    if (parent->document->owner->closed) return ASTER_CLOSED;
    if (before==n) before=n->next;
    if (parent->type==ASTER_NODE_DOCUMENT) {
        /* Validate the complete prospective child sequence before mutating. */
        size_t elements=0, doctypes=0; bool seen_element=false;
        AsterNode *cursor=replace_all?NULL:parent->first;
        bool inserted=false;
        while (cursor || !inserted) {
            if (!inserted && cursor==before) {
                for (AsterNode *child=n->type==ASTER_NODE_FRAGMENT ? n->first : n;child;child=n->type==ASTER_NODE_FRAGMENT ? child->next : NULL) {
                    if (child->type==ASTER_NODE_ELEMENT) { ++elements; seen_element=true; }
                    else if (child->type==ASTER_NODE_DOCTYPE) { if (seen_element) return ASTER_INVALID; ++doctypes; }
                    else if (child->type!=ASTER_NODE_COMMENT && child->type!=ASTER_NODE_PI) return ASTER_INVALID;
                }
                inserted=true;
            }
            if (!cursor) break;
            if (cursor!=n && cursor!=replaced) {
                if (cursor->type==ASTER_NODE_ELEMENT) { ++elements; seen_element=true; }
                else if (cursor->type==ASTER_NODE_DOCTYPE) { if (seen_element) return ASTER_INVALID; ++doctypes; }
            }
            cursor=cursor->next;
        }
        if (elements>1 || doctypes>1) return ASTER_INVALID;
    }
    return ASTER_OK;
}
/* Gather the two node sequences while their sibling links still exist. The
 * fragment and destination each receive one record for the entire operation. */
static AsterStatus splice(AsterNode *parent,AsterNode *node,AsterNode *before,AsterNode *old,bool all)
{
    AsterNode *previous=old?old->prev:NULL;
    if(before && before==node)before=node->next;
    if(node && (!all || node->document!=parent->document)){
        AsterStatus status=node->type==ASTER_NODE_FRAGMENT && !old?
            dom_adopt_fragment_children(parent->document,node):dom_adopt(parent->document,node);
        if(status!=ASTER_OK)return status;
    }
    bool fragment=node && node->type==ASTER_NODE_FRAGMENT;
    AsterNode *first=fragment?node->first:node,*last=fragment?node->last:node;
    AsterNode *removed=all?parent->first:old && old->parent?old:NULL;
    AsterNode *removed_last=all?parent->last:removed;
    if(parent->document->owner->observe_mutation){
        for(AsterNode *n=removed;n;n=n->next){
            detaching(n);
            if(n==removed_last)break;
        }
    }
    if(all && node && node->parent!=parent)dom_unlink(node);
    if(parent->document->owner->observe_mutation){
        if(fragment && first){
            for(AsterNode *n=first;n;n=n->next)detaching(n);
            dom_notify(&(DomMutation){.kind=DOM_CHILD_LIST,.target=node,.removed_first=first,.removed_last=last});
        }
        if(first || removed){
            if(!old && !all)previous=before?before->prev:parent->last;
            dom_notify(&(DomMutation){.kind=DOM_CHILD_LIST,.target=parent,.added_first=first,.added_last=last,
                                     .removed_first=removed,.removed_last=removed_last,.previous=previous,.next=before});
        }
    }
    if(all){while(parent->first)unlink_node(parent->first);}
    else if(removed)unlink_node(removed);
    if(fragment){
        while(node->first){
            AsterNode *child=node->first;
            unlink_node(child);link_node(parent,child,before);
        }
    }else if(node)link_node(parent,node,before);
    if(parent->document->script_connected &&
       ((parent->script_flags & DOM_SCRIPT_ELEMENT) || (node && (node->script_flags & DOM_SCRIPT_TREE))))
        return parent->document->script_connected(parent->document->script,parent,first,last);
    return ASTER_OK;
}
AsterStatus dom_replace_all(AsterNode *parent,AsterNode *node)
{
    if(node){
        AsterStatus status=validate_insert(parent,node,NULL,NULL,true);
        if(status!=ASTER_OK)return status;
    }
    return splice(parent,node,NULL,NULL,true);
}
AsterStatus aster_node_insert(AsterNode *parent,AsterNode *n,AsterNode *before)
{
    AsterStatus status=validate_insert(parent,n,before,NULL,false);
    if(status!=ASTER_OK)return status;
    return splice(parent,n,before,NULL,false);
}
AsterStatus aster_node_replace(AsterNode *parent,AsterNode *n,AsterNode *old)
{
    if(!old || old->parent!=parent)return ASTER_INVALID;
    AsterStatus status=validate_insert(parent,n,old,old,false);
    if(status!=ASTER_OK)return status;
    return splice(parent,n,old->next,old,false);
}
AsterStatus aster_node_remove(AsterNode *n)
{ if (!n) return ASTER_INVALID; if (n->document->owner->closed) return ASTER_CLOSED; dom_unlink(n); return ASTER_OK; }

/* Find the sibling that survives conversion of the argument sequence into a
 * fragment. No allocation, mutation or callback runs while membership is marked. */
static AsterNode *viable_sibling(AsterNode *receiver,DomTreeArgument *args,size_t count,bool previous)
{
    AsterNode *next=previous?receiver->prev:receiver->next;
    if(!next || !count)return next;
    if(count==1)return next==args[0].node?(previous?next->prev:next->next):next;
    for(size_t i=0;i<count;++i)if(args[i].node)args[i].node->in_mutation_args=true;
    while(next && next->in_mutation_args)next=previous?next->prev:next->next;
    for(size_t i=0;i<count;++i)if(args[i].node)args[i].node->in_mutation_args=false;
    return next;
}

AsterStatus dom_edit_nodes(AsterNode *receiver,DomTreeEdit op,DomTreeArgument *args,size_t count)
{
    if(op==DOM_REMOVE)return aster_node_remove(receiver);
    bool relative=op==DOM_BEFORE || op==DOM_AFTER || op==DOM_REPLACE_WITH;
    AsterNode *parent=relative?receiver->parent:receiver;
    if(!parent)return ASTER_OK;
    AsterDocument *doc=receiver->document;
    AsterNode *anchor=relative?viable_sibling(receiver,args,count,op==DOM_BEFORE):NULL;
    for(size_t i=0;i<count;++i){
        if(!args[i].node){
            args[i].node=dom_new(doc,ASTER_NODE_TEXT,ASTER_NS_NONE,NULL,args[i].text.data,args[i].text.length);
            if(!args[i].node)return ASTER_NOMEM;
        }
    }
    AsterNode *node;
    if(count==1)node=args[0].node;
    else{
        node=dom_new(doc,ASTER_NODE_FRAGMENT,ASTER_NS_NONE,NULL,NULL,0);
        if(!node)return ASTER_NOMEM;
        for(size_t i=0;i<count;++i){
            AsterStatus status=aster_node_insert(node,args[i].node,NULL);
            if(status!=ASTER_OK)return status;
        }
    }
    if(op==DOM_REPLACE_CHILDREN)return dom_replace_all(parent,node);
    if(op==DOM_REPLACE_WITH && receiver->parent==parent)return aster_node_replace(parent,node,receiver);
    if(op==DOM_BEFORE)anchor=anchor?anchor->next:parent->first;
    if(op==DOM_PREPEND)anchor=parent->first;
    return aster_node_insert(parent,node,anchor);
}

static AsterNode *copy_node(AsterNode *n)
{
    AsterNode *copy=dom_new(n->document,n->type,n->ns,n->name.length ? html_string(&n->name) : NULL,html_string(&n->data),n->data.length);
    if (!copy) return NULL;
    copy->script_flags |= n->script_flags & DOM_SCRIPT_STARTED;
    if (n->prefix) {
        size_t length=strlen(n->prefix)+1; copy->prefix=aster_allocate(n->document->owner,length);
        if (!copy->prefix) goto fail;
        memcpy(copy->prefix,n->prefix,length);
    }
    copy->attributes_initializing=true;
    if (n->style_attr_dirty) dom_sync_style_attr(n);
    for (size_t i=0;i<n->attribute_count;++i) {
        DomAttribute *v=&n->attributes[i];
        if (dom_attribute(copy,v->ns,html_string(&v->prefix),html_string(&v->name),html_string(&v->value),v->value.length)!=ASTER_OK) goto fail;
    }
    copy->attributes_initializing=false;
    if (n->type==ASTER_NODE_DOCTYPE) {
        DomDocumentType *source=(DomDocumentType *)n, *target=(DomDocumentType *)copy;
        if ((source->public_id.length && !html_buffer_append(n->document->owner,&target->public_id,html_string(&source->public_id),source->public_id.length)) ||
            (source->system_id.length && !html_buffer_append(n->document->owner,&target->system_id,html_string(&source->system_id),source->system_id.length))) goto fail;
    }
    if(dom_edit_clone(n,copy)!=ASTER_OK)goto fail;
    copy->checked=n->checked;copy->checked_dirty=n->checked_dirty;copy->indeterminate=n->indeterminate;
    return copy;
fail: dom_discard(copy); return NULL;
}
static AsterNode *clone_subtree(AsterNode *root,bool deep)
{
    AsterNode *copy=copy_node(root); if (!copy) return NULL;
    AsterNode *source=root,*target=copy;
    for (;;) {
        AsterNode *shadow=dom_shadow_root(source),*child=NULL;
        if(shadow && shadow->shadow->clonable)child=shadow;
        else if(deep || source!=root)child=source->template_content ? source->template_content : source->first;
        if (!child) {
            while (source!=root) {
                AsterNode *host=dom_shadow_host(source);
                if(host){
                    source=host;target=dom_shadow_host(target);
                    child=(deep || source!=root)?source->first:NULL;
                }else{
                    child=source->template_host ? source->template_host->first : source->next;
                    source=source->parent ? source->parent : source->template_host;
                    target=target->parent ? target->parent : target->template_host;
                }
                if (child) break;
            }
            if (!child) return copy;
        }
        AsterNode *next;
        if(dom_shadow_host(child)){
            if(dom_attach_shadow(target,child->shadow,&next)!=ASTER_OK){dom_discard(copy);return NULL;}
        }else if (child->template_host) next=target->template_content;
        else {
            next=copy_node(child);
            if (!next) { dom_discard(copy); return NULL; }
            if (next->document!=target->document && dom_adopt(target->document,next)!=ASTER_OK) {
                dom_discard(next); dom_discard(copy); return NULL;
            }
            dom_insert(target,next,NULL);
        }
        source=child; target=next;
    }
}
AsterNode *dom_clone(AsterNode *node) { return clone_subtree(node,false); }
AsterNode *dom_clone_tree(AsterNode *node) { return clone_subtree(node,true); }
