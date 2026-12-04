/* Aster | Native disclosure widgets | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "dom_internal.h"

static bool is_open(const AsterNode *node)
{
    bool present;
    dom_control_attr(node,"open",&present);
    return present;
}

AsterNode *dom_details_summary(const AsterNode *details)
{
    for(AsterNode *child=details->first;child;child=child->next)
        if(dom_is(child,"summary"))return child;
    return NULL;
}

AsterNode *dom_summary_owner(const AsterNode *summary)
{
    if(!dom_is(summary,"summary"))return NULL;
    AsterNode *parent=summary->parent;
    if(dom_is(parent,"details"))
        return dom_details_summary(parent)==summary?parent:NULL;
    if(!dom_is(parent,"slot"))return NULL;
    AsterNode *host=dom_shadow_host(parent->parent);
    return dom_is(host,"details") && parent==parent->parent->first && !dom_details_summary(host)?host:NULL;
}

bool dom_details_closed_content(const AsterNode *slot)
{
    if(!dom_is(slot,"slot"))return false;
    AsterNode *host=dom_shadow_host(slot->parent);
    return dom_is(host,"details") && slot==slot->parent->last && !is_open(host);
}

AsterStatus dom_details_reveal(AsterNode *node)
{
    if(!node || !node->document->details_elements)return ASTER_OK;
    for(AsterNode *p=node;p;p=dom_flat_parent(p)){
        if(!dom_details_closed_content(p))continue;
        AsterStatus status=aster_node_set_attribute(dom_shadow_host(p->parent),"open","",0);
        if(status!=ASTER_OK)return status;
    }
    return ASTER_OK;
}

AsterStatus dom_details_activate(AsterNode *summary)
{
    AsterNode *host=dom_summary_owner(summary);
    if(!host)return ASTER_OK;
    return is_open(host)?aster_node_remove_attribute(host,"open"):aster_node_set_attribute(host,"open","",0);
}

static AsterNode *child(AsterNode *p,AsterNodeType type,const char *name,const char *text)
{
    AsterNode *n=dom_new(p->document,type,name?ASTER_NS_HTML:ASTER_NS_NONE,name,text,text?strlen(text):0);
    if(n)dom_insert(p,n,NULL);
    return n;
}

AsterStatus dom_details_create(AsterNode *host)
{
    AsterNode *root;
    AsterStatus st=dom_create_shadow(host,&(DomShadow){.closed=true},&root);
    if(st!=ASTER_OK)return st;
    AsterNode *slot=child(root,ASTER_NODE_ELEMENT,"slot",NULL);
    AsterNode *summary=slot?child(slot,ASTER_NODE_ELEMENT,"summary",NULL):NULL;
    if(!summary || !child(summary,ASTER_NODE_TEXT,NULL,"Details") ||
       !child(root,ASTER_NODE_ELEMENT,"slot",NULL))return ASTER_NOMEM;
    static const char style[]="display:list-item";
    return aster_node_set_attribute(summary,"style",style,sizeof(style)-1);
}

/* Changing open makes this panel win. Joining an already-open group by
 * insertion or a name change preserves the existing panel instead. */
AsterStatus dom_details_group(AsterNode *node,bool opened)
{
    if(!is_open(node))return ASTER_OK;
    AsterStringView name=dom_control_attr(node,"name",NULL);
    if(!name.length)return ASTER_OK;
    AsterNode *root=dom_tree_root(node,false);
    for(AsterNode *other=root;other;other=dom_subtree_next(other,root)){
        if(other==node || !dom_is(other,"details") || !is_open(other))continue;
        AsterStringView group=dom_control_attr(other,"name",NULL);
        if(group.length!=name.length || memcmp(name.data,group.data,name.length))continue;
        AsterStatus status=aster_node_remove_attribute(opened?other:node,"open");
        if(status!=ASTER_OK || !opened)return status;
    }
    return ASTER_OK;
}
