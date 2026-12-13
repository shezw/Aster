/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "dom_internal.h"
#include "named.h"
/* Include template contents without recursion or a temporary node array. */
static AsterNode *next(AsterNode *n,AsterNode *root,unsigned *template_depth)
{
    if (n->template_content) { ++*template_depth; return n->template_content; }
    if(dom_shadow_root(n))return dom_shadow_root(n);
    if (n->first) return n->first;
    while (n!=root) {
        if (n->template_host) { --*template_depth; n=n->template_host; if (n->first) return n->first; }
        else if(dom_shadow_host(n)){n=dom_shadow_host(n);if(n->first)return n->first;}
        else { if (n->next) return n->next; n=n->parent; }
    }
    return NULL;
}
static AsterStatus namespace_id(AsterDocument *target,const AsterDocument *source,AsterNamespace old,bool create,AsterNamespace *out)
{
    if (old<ASTER_NS_CUSTOM_BASE || source==target) { *out=old; return ASTER_OK; }
    AsterStringView uri=dom_namespace_uri(source,old);
    return uri.length ? dom_namespace(target,uri.data,uri.length,create,out) : ASTER_INVALID;
}
static void rollback_namespaces(AsterDocument *d,DomNamespace *previous)
{
    while (d->namespaces!=previous) { DomNamespace *n=d->namespaces; d->namespaces=n->next; aster_free(d->owner,n); }
}
void dom_rehome(AsterDocument *destination,AsterNode *n)
{
    AsterDocument *old=n->document;if(old==destination)return;
    if(dom_shadow_host(n)){--old->shadow_count;++destination->shadow_count;}
    if(n->dom_flags & DOM_TAG_DETAILS){--old->details_elements;++destination->details_elements;}
    if(n->dom_flags & DOM_TAG_META_BASE){
        if(!strcmp(html_string(&n->name),"meta")){--old->meta_elements;++destination->meta_elements;}
        else {--old->base_elements;++destination->base_elements;}
    }
    if(n->dom_flags & DOM_TAG_SELECT){--old->select_elements;++destination->select_elements;}
    if(n->dom_flags & DOM_TAG_NAMED_DOC){--old->named_elements;++destination->named_elements;}
    if(n->all_prev)n->all_prev->all_next=n->all_next;else old->nodes=n->all_next;
    if(n->all_next)n->all_next->all_prev=n->all_prev;
    --old->node_count;
    if(n->type!=ASTER_NODE_DOCUMENT && !n->parent){if(old->detached_nodes)--old->detached_nodes;++destination->detached_nodes;}
    old->owner->dom_roots_changed=true;
    dom_changed(old);n->all_prev=NULL;n->all_next=destination->nodes;
    if(destination->nodes)destination->nodes->all_prev=n;
    destination->nodes=n;++destination->node_count;
    if(dom_is(n,"form"))((DomForm *)n)->index.document=NULL;
    n->document=destination;
    if(n->binding&&!destination->binding_owner){destination->binding_owner=old->binding_owner;destination->control_selection=old->control_selection;}
    if(n->controls_pending)destination->controls_pending=true;
    dom_binding_changed(n);
    if(dom_tree_root(n,true)==destination->root)dom_changed(destination);
    else ++destination->owner->document_revision;
}
static AsterStatus adopt(AsterDocument *target,AsterNode *root,bool contents_only)
{
    if (!target || !root || target->owner!=root->document->owner || root->type==ASTER_NODE_DOCUMENT) return ASTER_INVALID;
    if (target->owner->closed) return ASTER_CLOSED;
    if (root->document==target) { if(contents_only)return ASTER_OK;if(root->type==ASTER_NODE_ATTRIBUTE)return dom_attribute_detach(root);dom_unlink(root); return ASTER_OK; }
    /* Namespace IDs are document-local. Reserve every destination mapping
     * before unlinking anything; failure leaves the source tree intact. */
    AsterNode *first=contents_only?root->first:root;
    DomNamespace *previous=target->namespaces;
    AsterDocument *inert=target->inert_template ? target : target->template_document;
    DomNamespace *inert_previous=inert ? inert->namespaces : NULL;
    bool created=false; unsigned depth=0; AsterStatus status=ASTER_OK; AsterNamespace mapped;
    for (AsterNode *n=first;n && status==ASTER_OK;n=next(n,root,&depth)) {
        if (depth && !inert) { status=dom_template_document(target,&inert); created=status==ASTER_OK; }
        if (status!=ASTER_OK) break;
        AsterDocument *destination=depth ? inert : target;
        if (destination==n->document) continue;
        status=namespace_id(destination,n->document,n->ns,true,&mapped);
        for (size_t i=0;i<n->attribute_count && status==ASTER_OK;++i)
            status=namespace_id(destination,n->document,n->attributes[i].ns,true,&mapped);
        if (status==ASTER_OK && (n->style_data || (dom_shadow_host(n) && n->shadow->styles)) && n->document->style_adopt)
            status=n->document->style_adopt(n->document->style,destination,n,false);
        if (status==ASTER_OK)status=dom_image_adopt(n,destination,0,n!=root && (!contents_only || n->parent!=root));
        if (status==ASTER_OK && n->document->view_invalidate)
            status=n->document->view_invalidate(n->document->view);
    }
    if (status!=ASTER_OK) {
        depth=0;for(AsterNode *n=first;n;n=next(n,root,&depth))dom_image_adopt(n,NULL,2,false);
        rollback_namespaces(target,previous);
        if (inert && inert!=target) {
            if (created) dom_document_destroy(inert); else rollback_namespaces(inert,inert_previous);
        }
        return status;
    }
    if(root->type==ASTER_NODE_ATTRIBUTE){status=dom_attribute_detach(root);if(status!=ASTER_OK){rollback_namespaces(target,previous);return status;}}
    else if(!contents_only)dom_unlink(root);
    depth=0;
    for (AsterNode *n=first;n;n=next(n,root,&depth)) {
        AsterDocument *destination=depth ? inert : target;
        AsterDocument *old=n->document; if (old==destination) continue;
        n->parser_stylesheet=false;
        if (old->style_adopt) old->style_adopt(old->style,destination,n,true);
        else if (old->style_node_destroy) old->style_node_destroy(old->style,n);
        namespace_id(destination,old,n->ns,false,&n->ns);
        for (size_t i=0;i<n->attribute_count;++i) {
            DomAttribute *v=&n->attributes[i];namespace_id(destination,old,v->ns,false,&v->ns);
            if(v->node){v->node->ns=v->ns;dom_rehome(destination,v->node);}
        }
        dom_image_adopt(n,destination,1,false);
        dom_rehome(destination,n);
        if(old->custom_adopt)old->custom_adopt(n,old,destination);
    }
    return ASTER_OK;
}
AsterStatus dom_adopt(AsterDocument *target,AsterNode *root)
{ return adopt(target,root,false); }
AsterStatus dom_adopt_fragment_children(AsterDocument *target,AsterNode *fragment)
{ return adopt(target,fragment,true); }
AsterStatus dom_copy(AsterDocument *target,AsterNode *source,bool deep,AsterNode **out)
{
    if (out) *out=NULL;
    if (!target || !source || !out || target->owner!=source->document->owner || source->type==ASTER_NODE_DOCUMENT) return ASTER_INVALID;
    if (target->owner->closed) return ASTER_CLOSED;
    AsterNode *copy=deep ? dom_clone_tree(source) : dom_clone(source); if (!copy) return ASTER_NOMEM;
    AsterStatus status=dom_adopt(target,copy);
    if (status!=ASTER_OK) dom_discard(copy); else *out=copy;
    return status;
}

AsterStatus dom_clone_document(AsterDocument *source,bool deep,AsterDocument **out)
{
    *out=NULL;
    AsterDocument *copy=NULL;
    AsterStatus status=aster_document_create(source->owner,&copy);
    if(status!=ASTER_OK)return status;
    copy->xml_kind=source->xml_kind;
    copy->plain_text_document=source->plain_text_document;
    copy->xml_interface=source->xml_interface;
    copy->mode=source->mode;
    copy->ready_state=2;
    if(source->address)
        status=dom_address_install(copy,source->address,dom_address_fragment(source));
    if(status==ASTER_OK)status=dom_inherit_origin(copy,source);
    if(status==ASTER_OK && source->source_path.length &&
       !html_buffer_append(source->owner,&copy->source_path,source->source_path.data,source->source_path.length))
        status=ASTER_NOMEM;
    if(status==ASTER_OK){
        HtmlBuffer base={0};
        status=dom_address_base(source,&base);
        if(status==ASTER_OK)copy->clone_base=base.data;
        else html_buffer_free(source->owner,&base);
    }
    for(AsterNode *child=deep?source->root->first:NULL;child && status==ASTER_OK;child=child->next){
        AsterNode *cloned=NULL;
        status=dom_copy(copy,child,true,&cloned);
        if(status==ASTER_OK)dom_insert(copy->root,cloned,NULL);
    }
    if(status!=ASTER_OK){dom_document_destroy(copy);return status;}
    *out=copy;
    return ASTER_OK;
}
