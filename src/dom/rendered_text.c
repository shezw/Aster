/* Aster | HTML rendered-text fragment replacement | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "live_range.h"
#include "edit.h"

/* The common innerText assignment without breaks needs at most one node.
 * For outerText keep the replacement in a private fragment until the parent
 * accepts it, including the empty Text required for an empty replacement. */
static AsterStatus replacement(AsterDocument *d,AsterStringView text,bool outer,AsterNode **out)
{
    size_t line=0;
    while(line<text.length && text.data[line]!='\r' && text.data[line]!='\n')++line;
    if(!outer && line==text.length){
        *out=line?dom_new(d,ASTER_NODE_TEXT,ASTER_NS_NONE,NULL,text.data,line):NULL;
        return *out || !line?ASTER_OK:ASTER_NOMEM;
    }
    AsterNode *fragment=dom_new(d,ASTER_NODE_FRAGMENT,ASTER_NS_NONE,NULL,NULL,0);
    if(!fragment)return ASTER_NOMEM;
    if(!text.length){
        AsterNode *empty=dom_new(d,ASTER_NODE_TEXT,ASTER_NS_NONE,NULL,"",0);
        if(!empty){dom_discard(fragment);return ASTER_NOMEM;}
        dom_insert(fragment,empty,NULL);
    }
    size_t at=0;
    while(at<text.length){
        AsterNode *child;
        if(line>at){
            child=dom_new(d,ASTER_NODE_TEXT,ASTER_NS_NONE,NULL,text.data+at,line-at);
            at=line;
        }else{
            child=dom_new(d,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"br",NULL,0);
            if(text.data[at++]=='\r' && at<text.length && text.data[at]=='\n')++at;
            line=at;
            while(line<text.length && text.data[line]!='\r' && text.data[line]!='\n')++line;
        }
        if(!child){dom_discard(fragment);return ASTER_NOMEM;}
        dom_insert(fragment,child,NULL);
    }
    *out=fragment;
    return ASTER_OK;
}

static AsterStatus merge_next_text(AsterNode *text)
{
    if(!text || text->type!=ASTER_NODE_TEXT || !text->next || text->next->type!=ASTER_NODE_TEXT)
        return ASTER_OK;
    AsterNode *next=text->next;
    Aster *owner=text->document->owner;
    HtmlBuffer joined={0};
    if(!html_buffer_append(owner,&joined,html_string(&text->data),text->data.length) ||
       !html_buffer_append(owner,&joined,html_string(&next->data),next->data.length)){
        html_buffer_free(owner,&joined);
        return ASTER_NOMEM;
    }
    dom_join_surrogates(&joined);
    dom_commit_data(text,&joined,dom_point_length(text),0,dom_point_length(next));
    dom_unlink(next);
    return ASTER_OK;
}

AsterStatus dom_set_rendered_text(AsterNode *element,AsterStringView value,bool outer)
{
    AsterNode *parent=element->parent,*previous=element->prev,*next=element->next;
    if(outer && !parent)return ASTER_INVALID;
    AsterNode *node=NULL;
    AsterStatus status=replacement(element->document,value,outer,&node);
    if(status!=ASTER_OK)return status;
    bool fragment=node && node->type==ASTER_NODE_FRAGMENT;
    status=outer?aster_node_replace(parent,node,element):dom_replace_all(element,node);
    if(fragment)dom_discard(node);
    if(outer && status==ASTER_OK && next)status=merge_next_text(next->prev);
    if(outer && status==ASTER_OK)status=merge_next_text(previous);
    return status;
}
