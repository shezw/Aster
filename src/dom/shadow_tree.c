/* Aster | Shadow-including ownership and named slot distribution | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "dom_internal.h"

AsterStatus dom_attach_shadow(AsterNode *host,const DomShadow *init,AsterNode **out)
{
    *out=NULL;
    if(host->ns!=ASTER_NS_HTML || host->type!=ASTER_NODE_ELEMENT ||
       !(dom_name_in(host,"article aside blockquote body div footer h1 h2 h3 h4 h5 h6 header main nav p section span") ||
         dom_custom_name(html_string(&host->name),host->name.length)))return ASTER_UNSUPPORTED;
    if(host->shadow){
        if(init->declarative || !host->shadow->declarative || host->shadow->closed!=init->closed)return ASTER_UNSUPPORTED;
        AsterNode *root=host->shadow->root;
        while(root->first)dom_unlink(root->first);
        host->shadow->declarative=false;
        host->shadow->delegates_focus=init->delegates_focus;
        host->shadow->clonable=init->clonable;
        host->shadow->serializable=init->serializable;
        host->shadow->manual=init->manual;
        dom_changed(host->document);
        *out=root;return ASTER_OK;
    }
    return dom_create_shadow(host,init,out);
}

AsterStatus dom_create_shadow(AsterNode *host,const DomShadow *init,AsterNode **out)
{
    AsterDocument *doc=host->document;
    DomShadow *tree=aster_allocate(doc->owner,sizeof(*tree));
    if(!tree)return ASTER_NOMEM;
    AsterNode *root=dom_new(doc,ASTER_NODE_FRAGMENT,ASTER_NS_NONE,NULL,NULL,0);
    if(!root){aster_free(doc->owner,tree);return ASTER_NOMEM;}
    *tree=*init;tree->host=host;tree->root=root;tree->styles=NULL;
    root->shadow=host->shadow=tree;
    ++doc->shadow_count;dom_binding_changed(host);dom_changed(doc);
    *out=root;return ASTER_OK;
}

AsterNode *dom_tree_root(AsterNode *n,bool composed)
{
    while(n){
        if(n->parent)n=n->parent;
        else if(composed && dom_shadow_host(n))n=dom_shadow_host(n);
        else break;
    }
    return n;
}

/* DOM retarget(A, B). Slotted light children keep their ordinary tree root. */
AsterNode *dom_retarget(AsterNode *source,AsterNode *against)
{
    while(source){
        AsterNode *root=dom_tree_root(source,false),*host=dom_shadow_host(root);
        if(!host)return source;
        for(AsterNode *n=against;n;){
            n=dom_tree_root(n,false);
            if(n==root)return source;
            n=dom_shadow_host(n);
        }
        source=host;
    }
    return NULL;
}
AsterNode *dom_including_next(AsterNode *n,AsterNode *boundary)
{
    if(dom_shadow_root(n))return dom_shadow_root(n);
    if(n->first)return n->first;
    while(n!=boundary){
        if(n->next)return n->next;
        if(dom_shadow_host(n)){n=dom_shadow_host(n);if(n->first)return n->first;}
        else n=n->parent;
    }
    return NULL;
}

static bool slottable(const AsterNode *n)
{ return n->type==ASTER_NODE_ELEMENT || n->type==ASTER_NODE_TEXT || n->type==ASTER_NODE_CDATA; }

static bool matches_slot(AsterNode *n,AsterNode *slot)
{
    if(!slottable(n))return false;
    AsterStringView name=aster_node_attribute(slot,"name",NULL);
    AsterStringView assigned=aster_node_attribute(n,"slot",NULL);
    return name.length==assigned.length && (!name.length || !memcmp(name.data,assigned.data,name.length));
}

AsterNode *dom_assigned_slot(AsterNode *n)
{
    AsterNode *root=dom_shadow_root(n->parent);
    if(!root || !slottable(n))return NULL;
    if(dom_is(n->parent,"details"))
        return dom_summary_owner(n)?root->first:root->last;
    if(root->shadow->manual)return dom_manual_slot(n,root);
    for(AsterNode *p=root->first;p;){
        if(dom_is(p,"slot") && matches_slot(n,p))return p;
        if(p->first){p=p->first;continue;}
        while(p!=root && !p->next)p=p->parent;
        p=p==root?NULL:p->next;
    }
    return NULL;
}

AsterNode *dom_flat_first(AsterNode *n)
{
    if(dom_shadow_root(n))return n->shadow->root->first;
    if(n->document->shadow_count && dom_is(n,"slot")){
        AsterNode *host=dom_shadow_host(dom_tree_root(n,false));
        if(dom_is(host,"details") && n==n->parent->first){
            AsterNode *summary=dom_details_summary(host);
            return summary?summary:n->first;
        }
        if(host && host->shadow->manual){
            AsterNode *first=dom_manual_first(n,host);
            if(first)return first;
        }else for(AsterNode *p=host?host->first:NULL;p;p=p->next)if(dom_assigned_slot(p)==n)return p;
    }
    return n->first;
}

AsterNode *dom_flat_next(AsterNode *n)
{
    if(dom_shadow_root(n->parent)){
        if(dom_summary_owner(n))return NULL;
        if(n->parent->shadow->manual)return dom_manual_next(n);
        AsterNode *slot=dom_assigned_slot(n);
        for(AsterNode *p=n->next;p && slot;p=p->next)if(dom_assigned_slot(p)==slot)return p;
        return NULL;
    }
    return n->next;
}

AsterNode *dom_flat_parent(AsterNode *n)
{
    AsterNode *p=n->parent;
    if(dom_shadow_root(p))return dom_assigned_slot(n);
    if(p && n->document->shadow_count && dom_is(p,"slot") && dom_flat_first(p)!=p->first)return NULL;
    return dom_shadow_host(p)?dom_shadow_host(p):p;
}
