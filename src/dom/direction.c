/* Aster | HTML element directionality | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "edit.h"
#include <unicode/uchar.h>

static bool keyword(AsterStringView value,const char *word)
{
    if(value.length!=strlen(word))return false;
    for(size_t i=0;i<value.length;++i)
        if(html_lower((unsigned char)value.data[i])!=(unsigned char)word[i])return false;
    return true;
}

DomDirection dom_dir_state(const AsterNode *node)
{
    if(!node || node->ns!=ASTER_NS_HTML || node->type!=ASTER_NODE_ELEMENT)return DOM_DIR_UNDEFINED;
    AsterStringView value=dom_control_attr(node,"dir",NULL);
    if(keyword(value,"ltr"))return DOM_DIR_LTR;
    if(keyword(value,"rtl"))return DOM_DIR_RTL;
    if(keyword(value,"auto"))return DOM_DIR_AUTO;
    return DOM_DIR_UNDEFINED;
}

static DomDirection first_strong(AsterStringView text)
{
    for(size_t offset=0;offset<text.length;){
        uint32_t cp=dom_next_codepoint(text.data,text.length,&offset);
        switch(u_charDirection((UChar32)cp)){
        case U_LEFT_TO_RIGHT:return DOM_DIR_LTR;
        case U_RIGHT_TO_LEFT:case U_RIGHT_TO_LEFT_ARABIC:return DOM_DIR_RTL;
        default:break;
        }
    }
    return DOM_DIR_UNDEFINED;
}

static DomDirection buffer_direction(const HtmlBuffer *text)
{return first_strong((AsterStringView){html_string(text),text->length});}
static bool is_text(const AsterNode *n)
{return n->type==ASTER_NODE_TEXT || n->type==ASTER_NODE_CDATA;}

static bool excluded(const AsterNode *n)
{
    return n->ns==ASTER_NS_HTML && (dom_name_in(n,"bdi script style textarea") ||
                                    dom_dir_state(n)!=DOM_DIR_UNDEFINED);
}

static AsterNode *slot_host(const AsterNode *n)
{
    if(n->document->shadow_count && dom_is(n,"slot"))
        return dom_shadow_host(dom_tree_root((AsterNode *)n,false));
    return NULL;
}

/* Walk only the light subtree. A descendant slot can redirect the outer
 * resolution to a host; return that dependency instead of recursing. */
static DomDirection contained(const AsterNode *root,bool exclude_root,const AsterNode **host)
{
    if(exclude_root && excluded(root))return DOM_DIR_UNDEFINED;
    for(const AsterNode *p=root->first;p;){
        if(is_text(p)){
            DomDirection dir=buffer_direction(&p->data);
            if(dir!=DOM_DIR_UNDEFINED)return dir;
        }else if(!excluded(p)){
            *host=slot_host(p);
            if(*host)return DOM_DIR_UNDEFINED;
            if(p->first){p=p->first;continue;}
        }
        while(p!=root && !p->next)p=p->parent;
        p=p==root?NULL:p->next;
    }
    return DOM_DIR_UNDEFINED;
}

static DomDirection auto_direction(const AsterNode *node,const AsterNode **redirect,AsterStatus *status)
{
    if(dom_name_in(node,"input textarea")){
        DomInputType type=dom_input_type(node);
        if(type<=DOM_INPUT_HIDDEN || type==DOM_INPUT_SUBMIT || type==DOM_INPUT_RESET ||
           type==DOM_INPUT_BUTTON || type==DOM_INPUT_TEXTAREA){
            /* Use the live, sanitized value even before script reads .value.
             * A textarea can join UTF-16 surrogate halves across Text nodes. */
            AsterStringView value;
            *status=dom_edit_get((AsterNode *)node,&value);
            return *status==ASTER_OK?first_strong(value):DOM_DIR_UNDEFINED;
        }
    }
    AsterNode *host=slot_host(node);
    if(host){
        bool assigned=false;
        for(AsterNode *p=dom_flat_first((AsterNode *)node);p && p->parent==host;p=dom_flat_next(p)){
            assigned=true;
            DomDirection dir=is_text(p)?buffer_direction(&p->data):contained(p,true,redirect);
            if(dir!=DOM_DIR_UNDEFINED || *redirect)return dir;
        }
        if(assigned)return DOM_DIR_UNDEFINED;
    }
    return contained(node,false,redirect);
}

DomDirection dom_direction(const AsterNode *node,DomDirectionParent parent,void *context,AsterStatus *status)
{
    while(*status==ASTER_OK && node && node->type==ASTER_NODE_ELEMENT){
        DomDirection dir=dom_dir_state(node);
        if(dir==DOM_DIR_LTR || dir==DOM_DIR_RTL)return dir;
        if(dir==DOM_DIR_AUTO || dom_is(node,"bdi")){
            const AsterNode *redirect=NULL;
            dir=auto_direction(node,&redirect,status);
            if(redirect){node=redirect;continue;}
            return dir==DOM_DIR_RTL?dir:DOM_DIR_LTR;
        }
        if(dom_is(node,"input") && dom_input_type(node)==DOM_INPUT_TEL)return DOM_DIR_LTR;
        node=parent?parent(node,context):node->parent;
        if(dom_shadow_host(node))node=dom_shadow_host(node);
    }
    return DOM_DIR_LTR;
}
