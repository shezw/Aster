/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "select.h"
#include <limits.h>
static bool has(const AsterNode *n,const char *name)
{bool present;dom_control_attr(n,name,&present);return present;}
static AsterNode *next(AsterNode *n,AsterNode *root,bool descend)
{
    if(descend&&n->first)return n->first;
    while(n!=root&&!n->next)n=n->parent;
    return n==root?NULL:n->next;
}
AsterNode *dom_select_owner(const AsterNode *n)
{
    bool group=false;
    for(AsterNode *p=n->parent;p;p=p->parent){
        if(dom_name_in(p,"datalist hr option"))return NULL;
        if(dom_is(p,"optgroup")){if(group)return NULL;group=true;}
        if(dom_is(p,"select"))return p;
    }
    return NULL;
}
AsterNode *dom_select_next(AsterNode *select,AsterNode *previous)
{
    AsterNode *n=previous?next(previous,select,false):select->first;
    while(n){
        if(dom_is(n,"option"))return n;
        bool descend=!dom_name_in(n,"select hr datalist");
        if(dom_is(n,"optgroup"))for(AsterNode *p=n->parent;p&&p!=select;p=p->parent)if(dom_is(p,"optgroup")){descend=false;break;}
        n=next(n,select,descend);
    }
    return NULL;
}
AsterNode *dom_select_item(AsterNode *select,uint32_t index)
{for(AsterNode *n=dom_select_next(select,NULL);n;n=dom_select_next(select,n))if(!index--)return n;return NULL;}
uint32_t dom_select_count(AsterNode *select)
{uint32_t count=0;for(AsterNode *n=dom_select_next(select,NULL);n;n=dom_select_next(select,n))++count;return count;}
bool dom_select_multiple(const AsterNode *n){return has(n,"multiple");}
uint32_t dom_select_size(const AsterNode *n,bool display)
{
    AsterStringView s=dom_control_attr(n,"size",NULL);size_t i=0;uint64_t value=0;
    while(i<s.length&&html_space((unsigned char)s.data[i]))++i;
    if(i<s.length&&s.data[i]=='+')++i;size_t start=i;
    while(i<s.length&&s.data[i]>='0'&&s.data[i]<='9'){
        value=value*10+(unsigned)(s.data[i++]-'0');if(value>INT32_MAX){value=0;break;}}
    if(i==start)value=0;
    return value?(uint32_t)value:display?(dom_select_multiple(n)?4:1):0;
}
int32_t dom_select_index(AsterNode *select)
{
    int32_t i=0;for(AsterNode *n=dom_select_next(select,NULL);n;n=dom_select_next(select,n),++i)if(n->selected)return i;return -1;
}
static void selected_changed(AsterNode *select)
{dom_select_pending(select);dom_changed(select->document);}
void dom_select_normalize(AsterNode *select)
{
    if(dom_select_multiple(select))return;
    AsterNode *first=NULL,*last=NULL;bool changed=false;
    for(AsterNode *n=dom_select_next(select,NULL);n;n=dom_select_next(select,n)){
        if(!first&&!dom_control_disabled(n))first=n;
        if(n->selected){if(last){last->selected=false;changed=true;}last=n;}
    }
    if(!last&&first&&dom_select_size(select,true)==1){first->selected=true;changed=true;}
    if(changed)selected_changed(select);
}
AsterNode *dom_select_external(AsterNode *node)
{
    if(node->document->updating_controls||dom_is(node,"select"))return NULL;
    AsterNode *select=dom_select_owner(node);if(!select)return NULL;
    for(AsterNode *n=dom_select_next(select,NULL);n;n=dom_select_next(select,n)){
        AsterNode *p=n;while(p&&p!=node)p=p->parent;if(p)return select;
    }return NULL;
}
void dom_select_inserted(AsterNode *node)
{
    AsterNode *select=dom_select_external(node);if(!select)return;
    AsterNode *last=NULL;
    if(!dom_select_multiple(select)){
        for(AsterNode *n=dom_select_next(select,NULL);n;n=dom_select_next(select,n))if(n->selected){
            AsterNode *p=n;while(p&&p!=node)p=p->parent;if(p)last=n;
        }
        if(last)for(AsterNode *n=dom_select_next(select,NULL);n;n=dom_select_next(select,n))n->selected=n==last;
    }
    dom_select_normalize(select);
}
void dom_option_selected(AsterNode *option,bool value,bool dirty)
{
    option->selected=value;if(dirty)option->selection_dirty=true;
    AsterNode *select=dom_select_owner(option);
    if(select){
        if(value&&!dom_select_multiple(select))for(AsterNode *n=dom_select_next(select,NULL);n;n=dom_select_next(select,n))if(n!=option)n->selected=false;
        dom_select_normalize(select);selected_changed(select);
    }else dom_changed(option->document);
}
void dom_select_attribute(AsterNode *n,AsterNamespace ns,const char *name,bool presence_changed)
{
    if(ns!=ASTER_NS_NONE)return;
    if(dom_is(n,"option")){
        if(!strcmp(name,"selected")&&presence_changed){
            if(!n->selection_dirty)dom_option_selected(n,has(n,"selected"),false);
            else {AsterNode *select=dom_select_owner(n);if(select)dom_select_normalize(select);}
        }else if(!strcmp(name,"disabled")&&presence_changed){AsterNode *select=dom_select_owner(n);if(select)dom_select_normalize(select);}
    }else if(dom_is(n,"optgroup")&&!strcmp(name,"disabled")&&presence_changed){
        AsterNode *select=dom_select_owner(n);if(select)dom_select_normalize(select);
    }else if(dom_is(n,"select")){
        if(!strcmp(name,"multiple")&&presence_changed){
            if(!has(n,"multiple")){bool found=false;for(AsterNode *p=dom_select_next(n,NULL);p;p=dom_select_next(n,p))if(p->selected){if(found)p->selected=false;found=true;}}
            dom_select_normalize(n);
        }else if(!strcmp(name,"size"))dom_select_normalize(n);
    }
}
void dom_select_index_set(AsterNode *select,int32_t index)
{
    int64_t i=0;for(AsterNode *n=dom_select_next(select,NULL);n;n=dom_select_next(select,n),++i){n->selected=i==index;if(n->selected)n->selection_dirty=true;}
    selected_changed(select);
}
AsterStatus dom_option_string(AsterNode *option,unsigned kind,HtmlBuffer *out)
{
    Aster *a=option->document->owner;
    if(kind){bool present;AsterStringView value=dom_control_attr(option,kind==1?"value":"label",&present);
        if(present&&(kind!=3||value.length))return html_buffer_append(a,out,value.data,value.length)?ASTER_OK:ASTER_NOMEM;}
    bool space=false;
    for(AsterNode *n=option->first;n;){
        if(n->type==ASTER_NODE_TEXT||n->type==ASTER_NODE_CDATA)for(size_t i=0;i<n->data.length;++i){
            unsigned char c=(unsigned char)n->data.data[i];if(html_space(c)){space=out->length>0;continue;}
            if(space&&!html_buffer_append(a,out," ",1))return ASTER_NOMEM;space=false;
            if(!html_buffer_append(a,out,(const char *)&c,1))return ASTER_NOMEM;
        }
        bool skip=dom_name_in(n,"script img")||(n->ns==ASTER_NS_SVG&&!strcmp(html_string(&n->name),"script"));
        n=next(n,option,!skip);
    }
    return ASTER_OK;
}
AsterStatus dom_select_value_set(AsterNode *select,const char *value,size_t length)
{
    /* Find before modifying: a failed text allocation leaves selection intact. */
    AsterNode *match=NULL;HtmlBuffer text={0};Aster *a=select->document->owner;
    for(AsterNode *n=dom_select_next(select,NULL);n;n=dom_select_next(select,n)){
        text.length=0;if(text.data)text.data[0]=0;AsterStatus status=dom_option_string(n,1,&text);
        if(status!=ASTER_OK){html_buffer_free(a,&text);return status;}
        if(text.length==length&&(!length||!memcmp(text.data,value,length))){match=n;break;}
    }
    html_buffer_free(a,&text);
    for(AsterNode *n=dom_select_next(select,NULL);n;n=dom_select_next(select,n)){n->selected=n==match;if(n==match)n->selection_dirty=true;}
    selected_changed(select);return ASTER_OK;
}
static AsterStatus blanks(AsterNode *select,uint32_t count,AsterNode **out)
{
    *out=dom_new(select->document,ASTER_NODE_FRAGMENT,ASTER_NS_NONE,NULL,NULL,0);if(!*out)return ASTER_NOMEM;
    for(uint32_t i=0;i<count;++i){AsterNode *n=dom_new(select->document,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"option",NULL,0);
        if(!n){dom_discard(*out);*out=NULL;return ASTER_NOMEM;}dom_insert(*out,n,NULL);}
    return ASTER_OK;
}
AsterStatus dom_select_length_set(AsterNode *select,uint32_t length)
{
    uint32_t count=dom_select_count(select);
    if(length>count&&length>100000)return ASTER_OK;if(length==count)return ASTER_OK;
    AsterNode *fragment=NULL;
    if(length>count){AsterStatus status=blanks(select,length-count,&fragment);if(status!=ASTER_OK)return status;}
    bool updating=select->document->updating_controls;select->document->updating_controls=true;
    if(length<count){AsterNode *n=dom_select_item(select,length);while(n){AsterNode *after=dom_select_next(select,n);dom_unlink(n);n=after;}}
    else {while(fragment->first)dom_insert(select,fragment->first,NULL);dom_discard(fragment);}
    select->document->updating_controls=updating;dom_select_normalize(select);selected_changed(select);return ASTER_OK;
}

AsterStatus dom_select_replace(AsterNode *select,uint32_t index,AsterNode *option)
{
    AsterNode *old=dom_select_item(select,index);
    if(!option){if(old)dom_unlink(old);return ASTER_OK;}
    for(AsterNode *p=select;p;p=p->parent)if(p==option)return ASTER_INVALID;
    if(old)return aster_node_replace(old->parent,option,old);
    uint32_t count=dom_select_count(select);AsterNode *fragment=NULL;
    AsterStatus status=index>count?blanks(select,index-count,&fragment):ASTER_OK;if(status!=ASTER_OK)return status;
    /* Adoption can allocate; complete it before publishing new blank options. */
    if(option->document!=select->document)status=dom_adopt(select->document,option);
    if(status==ASTER_OK){
        bool updating=select->document->updating_controls;select->document->updating_controls=true;
        if(fragment)while(fragment->first)dom_insert(select,fragment->first,NULL);
        select->document->updating_controls=updating;dom_insert(select,option,NULL);dom_select_normalize(select);
    }
    if(fragment)dom_discard(fragment);return status;
}
