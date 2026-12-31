/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "dom_internal.h"
#include "named.h"
#include "edit.h"
#include "select.h"
#include "canvas.h"
#include "validation.h"
#if ENABLE_IFRAME
#include "iframe.h"
#endif
/* DOM ordered sets and CSS ~= split on the same five ASCII whitespace bytes. */
static AsterStringView next_token(AsterStringView value,size_t *at)
{
    while (*at<value.length && html_space((unsigned char)value.data[*at])) ++*at;
    size_t begin=*at;
    while (*at<value.length && !html_space((unsigned char)value.data[*at])) ++*at;
    return (AsterStringView){value.data ? value.data+begin : NULL,*at-begin};
}

bool dom_contains_token(AsterStringView value,AsterStringView token,bool fold)
{
    if (!token.length || token.length>value.length) return false;
    if (!fold && token.length==value.length) return !memcmp(value.data,token.data,token.length);
    for (size_t at=0;at<value.length;) {
        AsterStringView word=next_token(value,&at);
        if (word.length!=token.length) continue;
        if (!fold) {
            if (!memcmp(word.data,token.data,word.length)) return true;
        } else {
            size_t i=0;
            while (i<word.length && html_lower((unsigned char)word.data[i])==html_lower((unsigned char)token.data[i])) ++i;
            if (i==word.length) return true;
        }
    }
    return false;
}

bool dom_has_classes(const AsterNode *node,AsterStringView query)
{
    AsterStringView classes=aster_node_attribute(node,"class",NULL);
    if (!classes.length) return false;
    bool any=false,fold=node->document->mode==ASTER_QUIRKS;
    for (size_t at=0;at<query.length;) {
        AsterStringView term=next_token(query,&at);
        if (!term.length) break;
        if (!dom_contains_token(classes,term,fold)) return false;
        any=true;
    }
    return any;
}

static void buffers_free(Aster *a,DomAttribute *v)
{html_buffer_free(a,&v->name);html_buffer_free(a,&v->prefix);html_buffer_free(a,&v->value);}
void dom_attribute_release(Aster *a,DomAttribute *v)
{if(v->node){v->node->form_owner=NULL;a->dom_roots_changed=true;}else buffers_free(a,v);*v=(DomAttribute){0};}
void dom_attribute_forget(AsterNode *n)
{
    AsterNode *owner=n->form_owner;if(!owner)return;
    for(size_t i=0;i<owner->attribute_count;++i)if(owner->attributes[i].node==n){
        /* The compact entry takes its buffers back. This also handles either
         * destruction order when an entire document is reclaimed. */
        owner->attributes[i].node=NULL;n->name=(HtmlBuffer){0};n->data=(HtmlBuffer){0};n->prefix=NULL;break;
    }
    n->form_owner=NULL;
    n->document->owner->dom_roots_changed=true;
}
static void bind(AsterNode *owner,DomAttribute *v)
{if(v->node){v->node->form_owner=owner;v->node->name=v->name;v->node->data=v->value;v->node->prefix=v->prefix.data;v->node->ns=v->ns;}}
AsterNode *dom_attribute_node(AsterNode *owner,size_t index)
{
    if(!owner||index>=owner->attribute_count)return NULL;
    if(owner->style_attr_dirty)dom_sync_style_attr(owner);
    DomAttribute *v=&owner->attributes[index];
    if(v->node)return v->node;
    AsterNode *n=dom_new(owner->document,ASTER_NODE_ATTRIBUTE,v->ns,NULL,NULL,0);if(!n)return NULL;
    v->node=n;bind(owner,v);dom_binding_changed(owner);dom_changed(owner->document);return n;
}
AsterStatus dom_attributes_reserve(AsterNode *n,size_t count)
{
    if (count<=n->attribute_capacity) return ASTER_OK;
    if (count>SIZE_MAX/sizeof(DomAttribute)) return ASTER_LIMIT;
    DomAttribute *items=aster_reallocate(n->document->owner,n->attributes,count*sizeof(*items));
    if (!items) return ASTER_NOMEM;
    memset(items+n->attribute_capacity,0,(count-n->attribute_capacity)*sizeof(*items));
    n->attributes=items;n->attribute_capacity=count;
    return ASTER_OK;
}
static AsterStatus prepare(AsterNode *n,size_t i)
{
    if(!n->attributes_initializing&&dom_is(n,"input")&&dom_input_type(n)==DOM_INPUT_RANGE){AsterStringView value;AsterStatus s=dom_edit_get(n,&value);if(s!=ASTER_OK)return s;}
    if(i<n->attribute_capacity)return ASTER_OK;
    if(n->attribute_capacity>SIZE_MAX/2)return ASTER_LIMIT;
    return dom_attributes_reserve(n,n->attribute_capacity?n->attribute_capacity*2:1);
}
/* Restrict the script bridge to null-namespace HTML event attributes. */
static void content_attribute(AsterNode *n,const DomAttribute *attribute,bool removed)
{
    Aster *owner=n->document->owner;
    if(!owner->content_attribute || n->ns!=ASTER_NS_HTML || attribute->ns!=ASTER_NS_NONE)return;
    const char *name=html_string(&attribute->name);
    if(name[0]=='o' && name[1]=='n' && name[2])
        owner->content_attribute(owner->script,n,name+2,removed?NULL:html_string(&attribute->value),attribute->value.length);
}
static AsterStatus details_toggle(AsterNode *n,const DomAttribute *attr,bool open)
{
    if(attr->ns==ASTER_NS_NONE && dom_is(n,"details") && !strcmp(html_string(&attr->name),"open")){
        ((DomSlot *)n->shadow->root->last)->measure_details=false;
        if(n->document->toggle_or_close_task)return n->document->toggle_or_close_task(n,false,open);
    }
    return ASTER_OK;
}
static bool modulepreload_changed(AsterNode *n,size_t index,const DomAttribute *next)
{
    if(!(n->script_flags & DOM_LINK_ELEMENT) || !n->parent || !n->document->script_connected ||
       next->ns!=ASTER_NS_NONE)return false;
    const char *name=html_string(&next->name);
    if(!strcmp(name,"href")){
        if(!next->value.length || !dom_modulepreload_rel(aster_node_attribute(n,"rel",NULL)))return false;
        if(index==n->attribute_count)return true;
        const HtmlBuffer *old=&n->attributes[index].value;
        return old->length!=next->value.length || memcmp(old->data,next->value.data,old->length)!=0;
    }
    if(strcmp(name,"rel"))return false;
    AsterStringView value={html_string(&next->value),next->value.length};
    if(!dom_modulepreload_rel(value))return false;
    if(index==n->attribute_count)return true;
    const HtmlBuffer *old=&n->attributes[index].value;
    return !dom_modulepreload_rel((AsterStringView){html_string(old),old->length});
}
/* A media mutation can activate a previously inapplicable link. Check its
 * old value before commit releases the attribute buffer. Connection handling
 * checks the new environment before submitting any module request. */
static AsterStatus media_may_activate(AsterNode *n,size_t index,AsterNamespace ns,const char *name,bool *activate)
{
    if(!(n->script_flags & DOM_LINK_ELEMENT) || !n->parent || !n->document->link_media_matches ||
       ns!=ASTER_NS_NONE || strcmp(name,"media") || index>=n->attribute_count ||
       !dom_modulepreload_rel(aster_node_attribute(n,"rel",NULL)))return ASTER_OK;
    HtmlBuffer *old=&n->attributes[index].value;
    bool matches=true;
    AsterStatus st=n->document->link_media_matches(n->document,(AsterStringView){html_string(old),old->length},&matches);
    if(st==ASTER_OK)*activate=!matches;
    return st;
}
static inline uint16_t attr_known_bit(const char *name,size_t len)
{
    if(!len)return 0;
    switch(name[0]){
    case 'c': return len==5 && !memcmp(name,"class",5) ? (1u<<0) : 0;
    case 'i': return len==2 && name[1]=='d' ? (1u<<1) : 0;
    case 's':
        if(len==5 && !memcmp(name,"style",5))return (1u<<2);
        if(len==4 && !memcmp(name,"slot",4))return (1u<<5);
        if(len==3 && !memcmp(name,"src",3))return (1u<<10);
        return 0;
    case 'd':
        if(len==3 && !memcmp(name,"dir",3))return (1u<<3);
        if(len==8 && !memcmp(name,"disabled",8))return (1u<<6);
        if(len==1)return (1u<<12);
        return 0;
    case 'p': return len==4 && !memcmp(name,"part",4) ? (1u<<4) : 0;
    case 'h':
        if(len==6 && !memcmp(name,"hidden",6))return (1u<<7);
        if(len==4 && !memcmp(name,"href",4))return (1u<<9);
        return 0;
    case 't': return len==4 && !memcmp(name,"type",4) ? (1u<<8) : 0;
    case 'o': return len==4 && !memcmp(name,"open",4) ? (1u<<11) : 0;
    case 'v': return len==5 && !memcmp(name,"value",5) ? (1u<<13) : 0;
    default: return 0;
    }
}
static inline void attr_refresh_mask(AsterNode *n)
{
    uint16_t mask=0;
    for(size_t i=0;i<n->attribute_count;++i){
        const DomAttribute *a=&n->attributes[i];
        if(!a->prefix.length && a->name.data)
            mask|=attr_known_bit(a->name.data,a->name.length);
    }
    n->attr_present_mask=mask;
}
static AsterStatus commit(AsterNode *n,size_t i,DomAttribute replacement)
{
    Aster *a=n->document->owner;AsterStatus status=prepare(n,i);if(status!=ASTER_OK)return status;
    uint16_t df=n->dom_flags;
    DomInputType type=(df & DOM_TAG_INPUT)?dom_input_type(n):DOM_INPUT_TEXT;
    DomAttribute previous=n->attributes[i];bool added=i==n->attribute_count;
    n->attributes[i]=replacement;if(added)++n->attribute_count;
    attr_refresh_mask(n);
    const char *rname=html_string(&replacement.name);
    if(df & DOM_TAG_INPUT)status=dom_edit_attribute(n,replacement.ns,rname,type);
    if(status==ASTER_OK && ((df & (DOM_TAG_IMG | DOM_TAG_INPUT)) ||
        (n->ns==ASTER_NS_HTML && ((n->name.length==6 && !memcmp(html_string(&n->name),"source",6)) ||
                                  (n->name.length==5 && !memcmp(html_string(&n->name),"video",5))))))
        status=dom_image_attribute(n,replacement.ns,rname,type==DOM_INPUT_IMAGE);
    if(status==ASTER_OK && added && (df & DOM_TAG_DETAILS))status=details_toggle(n,&replacement,true);
    if(status!=ASTER_OK){n->attributes[i]=previous;if(added)--n->attribute_count;attr_refresh_mask(n);return status;}
#if ENABLE_IFRAME
    if(dom_is(n,"iframe"))dom_iframe_attribute(n,replacement.ns,rname);
#endif
    if((df & DOM_TAG_INPUT) && replacement.ns==ASTER_NS_NONE && !strcmp(rname,"pattern"))
        dom_pattern_clear(n);
    if(added && n->document->lists)dom_lists_href_changed(n,&replacement);
    bool is_style=replacement.ns==ASTER_NS_NONE && rname[0]=='s' && !strcmp(rname,"style");
    if(is_style && n->style_attr_dirty){
        if(!added && (a->observe_mutation || n->document->custom_attribute)){
            n->attributes[i]=previous;
            dom_sync_style_attr(n);
            previous=n->attributes[i];
            n->attributes[i]=replacement;
        }
        n->style_attr_dirty=false;
    }
    if(a->observe_mutation)dom_notify(&(DomMutation){.target=n,.kind=DOM_ATTRIBUTES,.name=&replacement.name,
        .ns=replacement.ns,.old=added?NULL:&previous.value});
    if(n->document->custom_attribute)n->document->custom_attribute(n,&replacement,added?NULL:&previous.value,&replacement.value);
    if (previous.node!=replacement.node) {
        dom_binding_changed(n);
        dom_binding_changed(previous.node);
        dom_binding_changed(replacement.node);
    }
    char old_cls_buf[256];
    AsterStringView old_cls_view={0};
    bool has_old_cls=false;
    if(replacement.ns==ASTER_NS_NONE && rname[0]=='c' && !strcmp(rname,"class")){
        if(added){old_cls_view=(AsterStringView){"",0};has_old_cls=true;}
        else if(previous.value.length<=sizeof(old_cls_buf)){
            if(previous.value.length)memcpy(old_cls_buf,html_string(&previous.value),previous.value.length);
            old_cls_view=(AsterStringView){old_cls_buf,previous.value.length};
            has_old_cls=true;
        }
    }
    if(previous.node&&previous.node==replacement.node)buffers_free(a,&previous);
    else dom_attribute_release(a,&previous);
    DomAttribute *v=&n->attributes[i];bind(n,v);
    if(v->node)dom_rehome(n->document,v->node);
    const char *vname=html_string(&v->name);
    if(v->ns==ASTER_NS_NONE && vname[0]=='i' && !strcmp(vname,"id")){
        for(AsterNode *p=n;p && !(p->subtree_flags & DOM_SUBTREE_FORM_WORK);p=p->parent)
            p->subtree_flags|=DOM_SUBTREE_FORM_WORK;
    }
    dom_form_attribute(n,v->ns,vname);
    if(is_style)++n->style_revision;
    if(df & (DOM_TAG_SELECT | DOM_TAG_OPTION | DOM_TAG_OPTGROUP))dom_select_attribute(n,v->ns,vname,added);
#if ASTER_ENABLE_3D
    if(n->canvas || n->canvas_3d)dom_canvas_attribute(n,v->ns,vname);
#else
    if(n->canvas)dom_canvas_attribute(n,v->ns,vname);
#endif
    ++n->attribute_revision;
    if(n->document->select_elements)dom_controls_changed(n);
    dom_attribute_changed_old(n,vname,has_old_cls?&old_cls_view:NULL);
    content_attribute(n,v,false);
    if((n->script_flags & DOM_MEDIA_ELEMENT) && v->ns==ASTER_NS_NONE && !strcmp(vname,"src") && n->document->media_source_change)
        n->document->media_source_change(n->document->script,n,NULL,false);
    return ASTER_OK;
}
static AsterStatus dom_attribute_at(AsterNode *n,size_t i,AsterNamespace ns,const char *prefix,const char *name,const char *value,size_t length)
{
    Aster *a=n->document->owner;
    if(i<n->attribute_count){
        DomAttribute *cur=&n->attributes[i];
        const char *cname=html_string(&cur->name);
        bool is_style=ns==ASTER_NS_NONE && cname[0]=='s' && !strcmp(cname,"style");
        bool safe_fast=!cur->node && !a->observe_mutation && !n->document->custom_attribute && !n->attributes_initializing &&
            !(n->dom_flags & (DOM_TAG_INPUT|DOM_TAG_IMG|DOM_TAG_DETAILS|DOM_TAG_SELECT|DOM_TAG_OPTION|DOM_TAG_OPTGROUP|DOM_TAG_DIALOG|DOM_TAG_STYLE_LINK)) &&
            !(n->script_flags & (DOM_SCRIPT_ELEMENT|DOM_LINK_ELEMENT|DOM_MEDIA_ELEMENT)) &&
            !n->canvas &&
#if ASTER_ENABLE_3D
            !n->canvas_3d &&
#endif
            !n->popover_open &&
            !(ns==ASTER_NS_NONE && cname[0]=='o' && cname[1]=='n' && cname[2]) &&
            !(n->ns==ASTER_NS_HTML && n->name.length==6 && !memcmp(html_string(&n->name),"source",6));
        if(safe_fast && !(is_style && n->style_attr_dirty)){
            bool noop_ok=!is_style && ns==ASTER_NS_NONE &&
                (!strcmp(cname,"class") || !strcmp(cname,"title") || !strcmp(cname,"id") ||
                 !strcmp(cname,"role") || !strcmp(cname,"tabindex") ||
                 !strncmp(cname,"data-",5) || !strncmp(cname,"aria-",5));
            if(noop_ok && cur->value.length==length && (!length || !memcmp(html_string(&cur->value),value,length)))
                return ASTER_OK;
            char old_cls_buf[256];
            AsterStringView old_cls_view={0};
            bool has_old_cls=false;
            if(ns==ASTER_NS_NONE && cname[0]=='c' && !strcmp(cname,"class")){
                if(cur->value.length<=sizeof(old_cls_buf)){
                    if(cur->value.length)memcpy(old_cls_buf,html_string(&cur->value),cur->value.length);
                    old_cls_view=(AsterStringView){old_cls_buf,cur->value.length};
                    has_old_cls=true;
                }
            }
            if(length==0){
                if(cur->value.data){cur->value.data[0]='\0';cur->value.length=0;}
            }else if(length<cur->value.capacity && cur->value.data){
                memcpy(cur->value.data,value,length);
                cur->value.data[length]='\0';
                cur->value.length=length;
            }else{
                HtmlBuffer nv={0};
                if(!html_buffer_append(a,&nv,value,length))return ASTER_NOMEM;
                html_buffer_free(a,&cur->value);
                cur->value=nv;
            }
            if(ns==ASTER_NS_NONE && cname[0]=='i' && !strcmp(cname,"id")){
                for(AsterNode *p=n;p && !(p->subtree_flags & DOM_SUBTREE_FORM_WORK);p=p->parent)
                    p->subtree_flags|=DOM_SUBTREE_FORM_WORK;
            }
            dom_form_attribute(n,cur->ns,cname);
            if(is_style)++n->style_revision;
            ++n->attribute_revision;
            if(n->document->select_elements)dom_controls_changed(n);
            dom_attribute_changed_old(n,cname,has_old_cls?&old_cls_view:NULL);
            return ASTER_OK;
        }
    }
    DomAttribute v={.ns=ns};
    /* Setting a value never renames an existing Attr, including its prefix. */
    if(i<n->attribute_count){v.node=n->attributes[i].node;prefix=html_string(&n->attributes[i].prefix);}
    if(!html_buffer_append(a,&v.name,name,strlen(name))||(prefix&&*prefix&&!html_buffer_append(a,&v.prefix,prefix,strlen(prefix)))||
       (length&&!html_buffer_append(a,&v.value,value,length))){buffers_free(a,&v);return ASTER_NOMEM;}
    bool script_attr=ns==ASTER_NS_NONE && (n->script_flags & DOM_SCRIPT_ELEMENT);
    bool async_attr=script_attr && !strcmp(name,"async"),src_attr=script_attr && !strcmp(name,"src");
    /* name can point into the old attribute, which commit releases. */
    bool details=ns==ASTER_NS_NONE && dom_is(n,"details");
    bool renamed=details && !strcmp(name,"name");
    bool opened=details && i==n->attribute_count && !strcmp(name,"open");
    bool preload=modulepreload_changed(n,i,&v);
    AsterStatus status=media_may_activate(n,i,ns,name,&preload);
    if(status==ASTER_OK)status=commit(n,i,v);
    if(status!=ASTER_OK){buffers_free(a,&v);return status;}
    if(renamed || opened)return dom_details_group(n,opened);
    if(async_attr)n->script_flags &= ~DOM_SCRIPT_FORCE_ASYNC;
    if(src_attr)return dom_script_changed(n);
    if(preload)return n->document->script_connected(n->document->script,n,NULL,NULL);
    return ASTER_OK;
}
AsterStatus dom_attribute(AsterNode *n,AsterNamespace ns,const char *prefix,const char *name,const char *value,size_t length)
{
    if(!n||n->type!=ASTER_NODE_ELEMENT||!name||!*name||(length&&!value))return ASTER_INVALID;
    Aster *a=n->document->owner;if(a->closed)return ASTER_CLOSED;size_t i=0;
    for(;i<n->attribute_count;++i)if(n->attributes[i].ns==ns&&!strcmp(html_string(&n->attributes[i].name),name))break;
    return dom_attribute_at(n,i,ns,prefix,name,value,length);
}
static inline bool attr_matches_len(bool html,const DomAttribute *a,const char *name,size_t length)
{
    size_t prefix=a->prefix.length;
    if(!prefix){
        if(a->name.length!=length)return false;
        const char *ad=a->name.data;
        if(!length)return true;
        if(!html)return ad[0]==name[0] && !memcmp(ad,name,length);
        for(size_t j=0;j<length;++j){
            if((unsigned char)ad[j]!=html_lower((unsigned char)name[j]))return false;
        }
        return true;
    }
    if(length!=a->name.length+prefix+1)return false;
    for(size_t j=0;j<length;++j){
        unsigned char expected=j<prefix?(unsigned char)a->prefix.data[j]:j==prefix?':':(unsigned char)a->name.data[j-prefix-1];
        unsigned char actual=html?html_lower((unsigned char)name[j]):(unsigned char)name[j];
        if(expected!=actual)return false;
    }
    return true;
}
bool dom_attribute_matches(const AsterNode *n,const DomAttribute *a,const char *name)
{
    return attr_matches_len(dom_html_element(n),a,name,strlen(name));
}
size_t aster_node_attribute_count(const AsterNode *n){return n?n->attribute_count:0;}
AsterAttributeView aster_node_attribute_at(const AsterNode *n,size_t i)
{if(!n||i>=n->attribute_count)return(AsterAttributeView){0};if(n->style_attr_dirty)dom_sync_style_attr(n);const DomAttribute *a=&n->attributes[i];return(AsterAttributeView){html_string(&a->name),html_string(&a->prefix),a->ns,{html_string(&a->value),a->value.length}};}
AsterStringView aster_node_attribute(const AsterNode *n,const char *name,bool *present)
{
    if(present)*present=false;
    if(!n || !name || !n->attribute_count)return(AsterStringView){"",0};
    size_t len=strlen(name);
    uint16_t bit=attr_known_bit(name,len);
    if(bit && !(n->attr_present_mask & bit))return(AsterStringView){"",0};
    bool html=dom_html_element(n);
    for(size_t i=0;i<n->attribute_count;++i)if(attr_matches_len(html,&n->attributes[i],name,len)){
        if(n->style_attr_dirty && n->attributes[i].ns==ASTER_NS_NONE && n->attributes[i].name.length==5 && !memcmp(html_string(&n->attributes[i].name),"style",5))dom_sync_style_attr(n);
        if(present)*present=true;return(AsterStringView){html_string(&n->attributes[i].value),n->attributes[i].value.length};}
    return(AsterStringView){"",0};
}
AsterStatus aster_node_set_attribute(AsterNode *n,const char *name,const char *value,size_t length)
{
    if(!n||n->type!=ASTER_NODE_ELEMENT||!name||!*name||(length&&!value))return ASTER_INVALID;
    if(n->document->owner->closed)return ASTER_CLOSED;
    size_t nlen=strlen(name);
    bool html=dom_html_element(n);
    uint16_t bit=attr_known_bit(name,nlen);
    if(n->attribute_count && (!bit || (n->attr_present_mask & bit))){
        for(size_t i=0;i<n->attribute_count;++i)if(attr_matches_len(html,&n->attributes[i],name,nlen)){DomAttribute *v=&n->attributes[i];return dom_attribute_at(n,i,v->ns,html_string(&v->prefix),html_string(&v->name),value,length);}
    }
    if(!html)return dom_attribute_at(n,n->attribute_count,ASTER_NS_NONE,NULL,name,value,length);
    if(bit)return dom_attribute_at(n,n->attribute_count,ASTER_NS_NONE,NULL,name,value,length);
    if(nlen<64){
        char lower_buf[64];
        for(size_t i=0;i<nlen;++i)lower_buf[i]=(char)html_lower((unsigned char)name[i]);
        lower_buf[nlen]='\0';
        return dom_attribute_at(n,n->attribute_count,ASTER_NS_NONE,NULL,lower_buf,value,length);
    }
    HtmlBuffer lower={0};if(!html_buffer_append(n->document->owner,&lower,name,nlen))return ASTER_NOMEM;
    for(size_t i=0;i<lower.length;++i)lower.data[i]=(char)html_lower((unsigned char)lower.data[i]);
    AsterStatus status=dom_attribute_at(n,n->attribute_count,ASTER_NS_NONE,NULL,lower.data,value,length);html_buffer_free(n->document->owner,&lower);return status;
}
AsterStatus dom_remove_attribute_at(AsterNode *n,size_t i)
{
    if(!n||i>=n->attribute_count)return ASTER_INVALID;Aster *a=n->document->owner;if(a->closed)return ASTER_CLOSED;
    bool preload=false;
    AsterStatus status=media_may_activate(n,i,n->attributes[i].ns,html_string(&n->attributes[i].name),&preload);
    if(status==ASTER_OK)status=prepare(n,i);if(status!=ASTER_OK)return status;
    if(n->style_attr_dirty && n->attributes[i].ns==ASTER_NS_NONE && !strcmp(html_string(&n->attributes[i].name),"style")){
        if(a->observe_mutation || n->document->custom_attribute)dom_sync_style_attr(n);
        n->style_attr_dirty=false;
    }
    DomAttribute removed=n->attributes[i];DomInputType type=dom_is(n,"input")?dom_input_type(n):DOM_INPUT_TEXT;
    memmove(n->attributes+i,n->attributes+i+1,(n->attribute_count-i-1)*sizeof(DomAttribute));--n->attribute_count;n->attributes[n->attribute_count]=(DomAttribute){0};
    attr_refresh_mask(n);
    status=dom_edit_attribute(n,removed.ns,html_string(&removed.name),type);
    if(status==ASTER_OK)status=dom_image_attribute(n,removed.ns,html_string(&removed.name),type==DOM_INPUT_IMAGE);

    if(status!=ASTER_OK){memmove(n->attributes+i+1,n->attributes+i,(n->attribute_count-i)*sizeof(DomAttribute));n->attributes[i]=removed;++n->attribute_count;attr_refresh_mask(n);return status;}
    /* Removing open commits even if the notification task cannot be allocated.
     * Otherwise an insertion/rename can leave two panels open in one group. */
    AsterStatus notify_status=details_toggle(n,&removed,false);
    if(removed.ns==ASTER_NS_NONE && !strcmp(html_string(&removed.name),"pattern") && dom_is(n,"input"))
        dom_pattern_clear(n);
    if(n->document->lists)dom_lists_href_changed(n,&removed);
    if(a->observe_mutation)dom_notify(&(DomMutation){.target=n,.kind=DOM_ATTRIBUTES,.name=&removed.name,.ns=removed.ns,.old=&removed.value});
    if(n->document->custom_attribute)n->document->custom_attribute(n,&removed,&removed.value,NULL);
    dom_form_attribute(n,removed.ns,html_string(&removed.name));dom_select_attribute(n,removed.ns,html_string(&removed.name),true);
    dom_canvas_attribute(n,removed.ns,html_string(&removed.name));
#if ENABLE_IFRAME
    if(dom_is(n,"iframe"))dom_iframe_attribute(n,removed.ns,html_string(&removed.name));
#endif
    if(removed.ns==ASTER_NS_NONE&&!strcmp(html_string(&removed.name),"style"))++n->style_revision;
    if (removed.node) { dom_binding_changed(n); dom_binding_changed(removed.node); }
    AsterStringView removed_val={html_string(&removed.value),removed.value.length};
    ++n->attribute_revision;dom_attribute_changed_old(n,html_string(&removed.name),&removed_val);content_attribute(n,&removed,true);dom_attribute_release(a,&removed);dom_controls_changed(n);
    if(preload && notify_status==ASTER_OK)return n->document->script_connected(n->document->script,n,NULL,NULL);
    return notify_status;
}
AsterStatus aster_node_remove_attribute(AsterNode *n,const char *name)
{
    if(!n||!name||n->type!=ASTER_NODE_ELEMENT)return ASTER_INVALID;if(n->document->owner->closed)return ASTER_CLOSED;
    for(size_t i=0;i<n->attribute_count;++i)if(dom_attribute_matches(n,&n->attributes[i],name))return dom_remove_attribute_at(n,i);return ASTER_OK;
}
AsterStatus dom_attribute_detach(AsterNode *n)
{
    if(n->type!=ASTER_NODE_ATTRIBUTE)return ASTER_INVALID;AsterNode *owner=n->form_owner;if(!owner)return ASTER_OK;
    for(size_t i=0;i<owner->attribute_count;++i)if(owner->attributes[i].node==n)return dom_remove_attribute_at(owner,i);return ASTER_INVALID;
}
AsterStatus dom_attribute_attach(AsterNode *owner,AsterNode *n,AsterNode **old)
{
    if(old)*old=NULL;
    if(!owner||!n||!old||owner->type!=ASTER_NODE_ELEMENT||n->type!=ASTER_NODE_ATTRIBUTE||owner->document->owner!=n->document->owner)return ASTER_INVALID;
    if(owner->document->owner->closed)return ASTER_CLOSED;
    if(n->form_owner&&n->form_owner!=owner)return ASTER_BUSY;
    AsterDocument *destination=owner->document;DomNamespace *namespaces=destination->namespaces;
    AsterNamespace ns=n->ns;AsterStatus status=ASTER_OK;
    if(ns>=ASTER_NS_CUSTOM_BASE&&n->document!=owner->document){AsterStringView uri=aster_node_namespace_uri(n);AsterStatus s=dom_namespace(owner->document,uri.data,uri.length,true,&ns);if(s!=ASTER_OK)return s;}
    size_t i=0;for(;i<owner->attribute_count;++i)if(owner->attributes[i].ns==ns&&!strcmp(html_string(&owner->attributes[i].name),html_string(&n->name)))break;
    AsterNode *previous=NULL;if(i<owner->attribute_count){previous=dom_attribute_node(owner,i);if(!previous){status=ASTER_NOMEM;goto done;}if(previous==n){*old=n;return ASTER_OK;}}
    size_t length=n->prefix?strlen(n->prefix):0;
    DomAttribute v={.name=n->name,.value=n->data,.prefix={n->prefix,length,length?length+1:0},.ns=ns,.node=n};
    bool preload=modulepreload_changed(owner,i,&v);
    status=media_may_activate(owner,i,ns,html_string(&n->name),&preload);
    if(status==ASTER_OK)status=commit(owner,i,v);
    if(status==ASTER_OK){
        *old=previous;
        if(preload)return owner->document->script_connected(owner->document->script,owner,NULL,NULL);
        if(ns==ASTER_NS_NONE && dom_is(owner,"details")){
            const char *name=html_string(&n->name);
            if(!strcmp(name,"name"))return dom_details_group(owner,false);
            if(!previous && !strcmp(name,"open"))return dom_details_group(owner,true);
        }
        if(ns==ASTER_NS_NONE && (owner->script_flags & DOM_SCRIPT_ELEMENT)){
            if(!strcmp(html_string(&n->name),"async"))owner->script_flags &= ~DOM_SCRIPT_FORCE_ASYNC;
            if(!strcmp(html_string(&n->name),"src"))return dom_script_changed(owner);
        }
    }
done:
    if(status!=ASTER_OK)while(destination->namespaces!=namespaces){DomNamespace *entry=destination->namespaces;destination->namespaces=entry->next;aster_free(destination->owner,entry);}
    return status;
}
