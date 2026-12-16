/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "select.h"
#include <limits.h>
static bool has(AsterNode *n,const char *name)
{ bool present; dom_control_attr(n,name,&present); return present; }
static AsterNode *next(AsterNode *n,AsterNode *root)
{
    if (n->first) return n->first;
    while (n!=root) { if (n->next) return n->next; n=n->parent; }
    return NULL;
}
static AsterNode *content_select(AsterNode *n)
{
    AsterNode *select=NULL;
    for (AsterNode *p=n->parent;p;p=p->parent) {
        if (dom_name_in(p,"option selectedcontent")) return NULL;
        if (dom_is(p,"select")) { if (select) return NULL; select=p; }
    }
    return select;
}
void dom_controls_changed(AsterNode *node)
{
    if (!node || node->document->updating_controls || !node->document->select_elements) return;
    for (AsterNode *n=node;n;n=n->parent) if (n->dom_flags & DOM_TAG_SELECT) dom_select_pending(n);
    /* A moved subtree may itself contain selects. */
    if (node->subtree_flags & DOM_SUBTREE_SELECT)
        for (AsterNode *n=node->first;n;n=next(n,node)) if (n->dom_flags & DOM_TAG_SELECT) dom_select_pending(n);
}
static AsterStatus update_content(AsterNode *content,AsterNode *option)
{
    AsterDocument *d=content->document;
    AsterNode *fragment=dom_new(d,ASTER_NODE_FRAGMENT,ASTER_NS_NONE,NULL,NULL,0);
    if (!fragment) return ASTER_NOMEM;
    for (AsterNode *c=option ? option->first : NULL;c;c=c->next) {
        AsterNode *copy=dom_clone_tree(c);
        if (!copy) { dom_discard(fragment); return ASTER_NOMEM; }
        dom_insert(fragment,copy,NULL);
    }
    for (AsterNode *n=fragment->first;n;) {
        bool remove=dom_name_in(n,"script frame iframe embed object") ||
            (n->ns==ASTER_NS_SVG && !strcmp(html_string(&n->name),"script"));
        if (remove) {
            AsterNode *after=n;
            while (after!=fragment && !after->next) after=after->parent;
            after=after==fragment ? NULL : after->next;
            dom_unlink(n); dom_discard(n); n=after;
        } else n=next(n,fragment);
    }
    /* Allocate the entire clone before replacing the existing content. */
    AsterStatus result=dom_replace_all(content,fragment);
    dom_discard(fragment); return result;
}
AsterStatus dom_controls_flush(AsterDocument *d)
{
    if (d->updating_controls || !d->controls_pending) return ASTER_OK;
    d->controls_pending=false;
    d->updating_controls=true; AsterStatus status=ASTER_OK;
    for (AsterNode *select=d->nodes;select;select=select->all_next) if (dom_is(select,"select") && select->controls_pending) {
        select->controls_pending=false; AsterNode *option=dom_select_item(select,(uint32_t)dom_select_index(select));
        AsterNode *root=dom_tree_root(select,true);
        if (has(select,"multiple") || root!=d->root) continue;
        for (AsterNode *n=select->first;n;n=next(n,select)) if (dom_is(n,"selectedcontent") && content_select(n)==select) {
            status=update_content(n,option);
            if (status!=ASTER_OK) { dom_select_pending(select); goto done; }
        }
    }
done: d->updating_controls=false; return status;
}

bool dom_signed_int_attribute(const AsterNode *node,const char *name,int32_t *result)
{
    AsterStringView text=aster_node_attribute(node,name,NULL);
    size_t i=0;
    while(i<text.length && html_space((unsigned char)text.data[i]))++i;
    bool negative=i<text.length && text.data[i]=='-';
    if(negative || (i<text.length && text.data[i]=='+'))++i;
    if(i==text.length || text.data[i]<'0' || text.data[i]>'9')return false;
    uint64_t magnitude=0;
    for(;i<text.length && text.data[i]>='0' && text.data[i]<='9';++i){
        magnitude=magnitude*10+(unsigned)(text.data[i]-'0');
        if(magnitude>(uint64_t)INT32_MAX+negative)return false;
    }
    *result=negative?(int32_t)-(int64_t)magnitude:(int32_t)magnitude;
    return true;
}
bool dom_tab_attribute(const AsterNode *n,int32_t *out)
{
    return dom_signed_int_attribute(n,"tabindex",out);
}
static bool editable_token(AsterStringView value,const char *keyword)
{
    size_t length=strlen(keyword);
    if(value.length!=length)return false;
    for(size_t i=0;i<length;++i)if(html_lower((unsigned char)value.data[i])!=(unsigned char)keyword[i])return false;
    return true;
}
static int editable_state(const AsterNode *n)
{
    if(!n || n->type!=ASTER_NODE_ELEMENT || n->ns!=ASTER_NS_HTML)return -1;
    bool found;AsterStringView value=aster_node_attribute(n,"contenteditable",&found);
    if(!found)return -1;
    if(!value.length || editable_token(value,"true") || editable_token(value,"plaintext-only"))return 1;
    return editable_token(value,"false")?0:-1;
}
bool dom_content_editable(const AsterNode *n)
{
    for(;n;n=n->parent){
        int state=editable_state(n);
        if(state>=0)return state!=0;
    }
    return false;
}
bool dom_editing_host(const AsterNode *n)
{ return editable_state(n)==1 && !dom_content_editable(n->parent); }
bool dom_default_focus(const AsterNode *n)
{
    if(n->ns!=ASTER_NS_HTML)return false;
    if(dom_name_in(n,"button input select textarea") || dom_summary_owner(n))return true;
    if(dom_name_in(n,"a area"))return aster_node_attribute(n,"href",NULL).data!=NULL;
    return false;
}
int32_t dom_tab_index(const AsterNode *n)
{ int32_t result;if(dom_tab_attribute(n,&result))return result;return dom_default_focus(n)||dom_editing_host(n)?0:-1; }
