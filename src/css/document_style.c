/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "sparse_style.h"
#include "prof_internal.h"
#include "background.h"
#include "shadow.h"
#include "document_style_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include "block_internal.h"
#include "computed_value.h"
#include "part_names.h"
#include "web_effect.h"
#include "rule_candidates.h"
#include "media.h"
#include "constructed.h"
#include "selector_internal.h"
#include "dom_internal.h"
#include "style_reuse.h"
#include "validation.h"
#include "edit.h"
#include "../dom/image.h"
#if SVG_ENABLE
#include "../svg/presentation.h"
#include "../svg/instance.h"
#include "../svg/style.h"
#endif
static bool style_element(const AsterNode *node)
{
#if SVG_ENABLE
    if(svg_element(node,"style"))return true;
#endif
    return dom_is(node,"style");
}
static const char ua_css_base[]=
    "html,body,div,p,section,article,aside,header,footer,nav,main,form,fieldset,legend,ul,ol,dl,dt,dd,h1,h2,h3,h4,h5,h6,pre,blockquote,hr,option,optgroup,details,summary{display:block}"
    "li,details>summary:first-of-type{display:list-item}"
    "table{display:table;border-spacing:2px}thead{display:table-header-group}tbody{display:table-row-group}tfoot{display:table-footer-group}"
    "thead,tbody,tfoot{vertical-align:middle}tr{display:table-row;vertical-align:inherit}td,th{display:table-cell;vertical-align:inherit;padding:1px}"
    "caption{display:table-caption;text-align:center}col{display:table-column}colgroup{display:table-column-group}th{font-weight:bold;text-align:center}"
    "slot{display:contents}head,style,title,link,meta,script,template,rp{display:none}body{margin:8px}p,blockquote,pre,ul,ol,dl{margin:1em 0}"
    "h1{font-size:2em;font-weight:bold;margin:.67em 0}h2{font-size:1.5em;font-weight:bold;margin:.83em 0}"
    "h3{font-size:1.17em;font-weight:bold;margin:1em 0}h4,h5,h6,b,strong{font-weight:bold}i,em{font-style:italic}"
    "u,ins{text-decoration:underline}s,strike,del{text-decoration:line-through}"
    "pre{white-space:pre;font-family:monospace}code,kbd,samp{font-family:monospace}"
    "button,input,select,textarea{display:inline-block;font-family:sans-serif;font-size:13.333333px}"
    "input{overflow:hidden}textarea{white-space:pre-wrap;overflow:auto}textarea[wrap=off i]{white-space:pre}"
    "input[type=number i]{appearance:auto}input[type=number i]::-webkit-inner-spin-button{appearance:auto;display:inline-block;opacity:1}";
static const char ua_css_end[]=
    "dialog:not([open]){display:none}"
    "[popover]:not(:popover-open):not(dialog[open]){display:none}"
    "[popover]::backdrop{display:block;position:fixed;left:0;top:0;right:0;bottom:0;background-color:transparent;pointer-events:none}"
    "input[type=hidden i]{display:none!important}"
    "input[type=file i]{border:0;padding:0;white-space:nowrap;background-color:transparent;overflow:visible}"
    "input[type=image i]{padding:0;border:0;background-color:transparent}"
    "input[type=checkbox i],input[type=radio i]{appearance:auto;box-sizing:border-box;padding:0;background-color:transparent;border:0;border-radius:0}"
    "audio:not([controls]){display:none}audio[controls]{display:inline-block}video{display:inline-block}"
    "@media (scripting){noscript{display:none!important}}"
    "[hidden]{display:none}";
/* Ordinary HTML keeps compact controls. Native UI decoration is opt-in. */
static const char ua_css_web[]=
    "dialog{display:block;position:absolute;left:0;right:0;width:fit-content;height:fit-content;margin:auto;"
    "border:3px solid;padding:1em;color:light-dark(black,white);background-color:light-dark(white,#202020)}"
    "dialog:modal{position:fixed;top:0;bottom:0;overflow:auto}dialog::backdrop{display:block;position:fixed;"
    "left:0;top:0;right:0;bottom:0;background-color:rgba(0,0,0,.1)}"
    "[popover]{position:fixed;left:0;top:0;right:0;bottom:0;width:fit-content;height:fit-content;margin:auto;"
    "border:2px solid;padding:.25em;overflow:auto;color:light-dark(black,white);background-color:light-dark(white,#202020)}"
    "a:any-link,area:any-link{text-decoration:underline;color:light-dark(#0000ee,#9ecbff)}"
    "button,input,select,textarea{line-height:normal;color:light-dark(black,white);background-color:light-dark(white,#292929);"
    "border:2px solid light-dark(#777,#999);padding:2px}"
    "button,input[type=button i],input[type=submit i],input[type=reset i],input[type=file i]::file-selector-button{"
    "box-sizing:border-box;background-color:light-dark(#efefef,#404040);border:1px solid light-dark(#767676,#999);"
    "border-radius:2px;text-align:center;padding:1px 6px}"
    "input::placeholder,textarea::placeholder{color:light-dark(#757575,#aaa)}"
    "input[type=file i]::file-selector-button{display:inline-block;color:light-dark(black,white);margin-inline-end:4px;white-space:nowrap}"
    "button:disabled,input:not([type=checkbox i]):not([type=radio i]):disabled,select:disabled,textarea:disabled{opacity:.5}"
    ":focus-visible{outline:2px solid light-dark(#1469df,#8ab4f8)}"
    "input[type=range i]{appearance:auto;touch-action:pan-y;margin:2px;border:0;padding:0;background-color:transparent;"
    "color:light-dark(#0075ff,#8ab4f8);overflow:visible}"
    "input[type=range i]:not(:disabled):hover{color:light-dark(#005cc8,#aecbfa)}"
    "input[type=range i]:not(:disabled):active{color:light-dark(#3793ff,#669df6)}"
    "progress{display:inline-block;width:10em;height:1em;color:light-dark(#1469df,#8ab4f8)}";
static const char ua_css_celadon[]=
    "dialog{display:block;position:absolute;left:12px;right:12px;width:fit-content;height:fit-content;margin:auto;"
    "border:1px solid light-dark(#d7dcd8,#2f3633);border-radius:10px;padding:20px 24px;color:light-dark(#1e2321,#eef1ef);"
    "background-color:light-dark(#fdfdfc,#1d2220);box-shadow:0 2px 0 1px light-dark(rgba(30,35,33,.06),rgba(0,0,0,.28)),0 5px 0 2px light-dark(rgba(30,35,33,.04),rgba(0,0,0,.18))}"
    "dialog:modal{position:fixed;top:12px;bottom:12px;max-height:calc(100% - 66px);overflow:auto}dialog::backdrop{display:block;position:fixed;"
    "left:0;top:0;right:0;bottom:0;background-color:light-dark(rgba(30,35,33,.18),rgba(10,12,11,.48))}"
    "[popover]{position:fixed;left:12px;top:12px;right:12px;bottom:12px;width:fit-content;height:fit-content;max-height:calc(100% - 46px);margin:auto;"
    "border:1px solid light-dark(#d7dcd8,#2f3633);border-radius:10px;padding:10px 14px;overflow:auto;"
    "color:light-dark(#1e2321,#eef1ef);background-color:light-dark(#fdfdfc,#1d2220);"
    "box-shadow:0 2px 0 1px light-dark(rgba(30,35,33,.06),rgba(0,0,0,.28)),0 5px 0 2px light-dark(rgba(30,35,33,.04),rgba(0,0,0,.18))}"
    "a:any-link,area:any-link{text-decoration:underline;color:light-dark(#2f6973,#6eb0bc)}"
    "button,input,select,textarea{line-height:1.4;"
    "color:light-dark(#1e2321,#eef1ef);background-color:light-dark(#e9ecea,#0f1211);"
    "border:1px solid light-dark(#d7dcd8,#2f3633);border-radius:6px;padding:7px 12px}"
    "select{background-color:light-dark(#fdfdfc,#1d2220);padding:5px 12px;box-shadow:inset 0 1px 0 light-dark(rgba(255,255,255,.85),rgba(255,255,255,.06))}"
    "select[multiple]{padding:4px;border-radius:10px;box-shadow:none}"
    "button{box-sizing:border-box;background-color:light-dark(#fdfdfc,#1d2220);border:1px solid light-dark(#b0b9b4,#525e59);"
    "border-radius:6px;padding:7px 14px;text-align:center;box-shadow:inset 0 1px 0 light-dark(rgba(255,255,255,.95),rgba(255,255,255,.06))}"
    "textarea{padding:10px 12px;line-height:1.5}"
    "input::placeholder,textarea::placeholder{color:light-dark(#646d69,#97a29d)}"
    "input[type=file i]::file-selector-button{display:inline-block;border:1px solid light-dark(#b0b9b4,#525e59);border-radius:6px;"
    "padding:6px 12px;margin-inline-end:8px;background-color:light-dark(#fdfdfc,#1d2220);color:light-dark(#1e2321,#eef1ef);"
    "box-shadow:inset 0 1px 0 light-dark(rgba(255,255,255,.9),rgba(255,255,255,.06));white-space:nowrap}"
    "input[type=color i]{background-color:light-dark(#fdfdfc,#1d2220);padding:4px}"
    "input[type=button i],input[type=submit i],input[type=reset i]{box-sizing:border-box;background-color:light-dark(#fdfdfc,#1d2220);"
    "border:1px solid light-dark(#b0b9b4,#525e59);border-radius:6px;text-align:center;padding:7px 14px;"
    "box-shadow:inset 0 1px 0 light-dark(rgba(255,255,255,.95),rgba(255,255,255,.06))}";
static const char ua_css_celadon_states[]=
    "button:not(:disabled):hover,input[type=button i]:not(:disabled):hover,input[type=reset i]:not(:disabled):hover,select:not(:disabled):hover,"
    "input[type=date i]:not(:disabled):hover,input[type=time i]:not(:disabled):hover,input[type=month i]:not(:disabled):hover,"
    "input[type=week i]:not(:disabled):hover,input[type=datetime-local i]:not(:disabled):hover,input[type=color i]:not(:disabled):hover"
    "{background-color:light-dark(#e9ecea,#262c29);border-color:light-dark(#b0b9b4,#525e59)}"
    "button:not(:disabled):active,input[type=button i]:not(:disabled):active,input[type=reset i]:not(:disabled):active{background-color:light-dark(#dfe4e1,#141716);box-shadow:inset 0 1px 2px light-dark(rgba(30,35,33,.10),rgba(0,0,0,.32))}"
    "input[type=submit i]{background-color:light-dark(#2f6973,#6eb0bc);border-color:light-dark(#2f6973,#6eb0bc);color:light-dark(#fdfdfc,#141716);"
    "box-shadow:inset 0 1px 0 light-dark(rgba(255,255,255,.22),rgba(255,255,255,.28))}"
    "input[type=submit i]:not(:disabled):hover{background-color:light-dark(#25555e,#82beca);border-color:light-dark(#25555e,#82beca)}"
    "input[type=submit i]:not(:disabled):active{background-color:light-dark(#1c434a,#5a9aa6);border-color:light-dark(#1c434a,#5a9aa6)}"
    "input:not([type=checkbox i],[type=radio i],[type=submit i],[type=button i],[type=reset i],[type=range i],[type=file i],[type=image i],[type=color i]):focus,textarea:focus{background-color:light-dark(#fdfdfc,#1d2220);border-color:light-dark(#2f6973,#6eb0bc);outline:2px solid light-dark(#2f6973,#6eb0bc)}"
    "select:focus{background-color:light-dark(#fdfdfc,#1d2220);border-color:light-dark(#2f6973,#6eb0bc);outline:2px solid light-dark(#2f6973,#6eb0bc)}"
    "input:user-invalid,textarea:user-invalid,input[aria-invalid=true i],textarea[aria-invalid=true i]{background-color:light-dark(#fdfdfc,#0f1211);border-color:light-dark(#c63d30,#e06b5e)}"
    "input:user-invalid:focus,textarea:user-invalid:focus,input[aria-invalid=true i]:focus,textarea[aria-invalid=true i]:focus{border-color:light-dark(#c63d30,#e06b5e);outline:2px solid light-dark(#c63d30,#e06b5e)}"
    "button:disabled,input[type=button i]:disabled,input[type=reset i]:disabled{background-color:light-dark(#f4f5f3,#0f1211);border-color:light-dark(#d7dcd8,#2f3633);color:light-dark(#69726e,#808b86);box-shadow:none}"
    "input:not([type=checkbox i]):not([type=radio i]):disabled,select:disabled,textarea:disabled{opacity:.55;box-shadow:none}"
    ":focus-visible{outline:2px solid light-dark(#2f6973,#6eb0bc)}"
    "input[type=range i]{appearance:auto;touch-action:pan-y;margin:2px;border:0;padding:0;background-color:transparent;color:light-dark(#2f6973,#6eb0bc);overflow:visible}"
    "input[type=range i]:not(:disabled):hover{color:light-dark(#25555e,#82beca)}input[type=range i]:not(:disabled):active{color:light-dark(#1c434a,#5a9aa6)}"
    "progress{display:inline-block;width:10em;height:1em;color:light-dark(#2f6973,#6eb0bc)}";
/* HTML rendering rules apply only to HTML subjects. A foreign element may
 * still match an author's :dir() selector through its HTML ancestors. */
static const char html_direction_css[]=
    "[dir]:dir(ltr),bdi:dir(ltr),input[type=tel i]:dir(ltr){direction:ltr}"
    "[dir]:dir(rtl),bdi:dir(rtl){direction:rtl}";
static AsterNode *next(AsterNode *node,AsterNode *root)
{
    if (node->first) return node->first;
    while (node!=root && !node->next) node=node->parent;
    return node==root ? NULL : node->next;
}
int css_document_window_state(const AsterNode *n)
{
    const NodeStyle *data=n?n->style_data:NULL;
    return data && data->window_candidate ? (int)data->window_open : -1;
}
bool css_document_window_set(CssDocumentStyle *d,AsterNode *n,bool open)
{
    NodeStyle *data=n->style_data;
    if(!data || !data->window_candidate || data->window_open==open)return false;
    /* Keep running effects on the normal timeline. Aster can elect to keep an
     * auto subtree realized; dropping an active descendant would cancel it. */
    if(!open && data->window_explicit){
        for(AsterNode *p=n;p;p=next(p,n)){
            NodeStyle *origin=p->style_data;
            for(NodeStyle *s=origin;s;s=s==origin?s->pseudos:s->pseudo_next)
                if(s->motion)return false;
        }
    }
    data->window_open=open;
    d->dirty=true;
    return true;
}
void css_document_window_policy(CssDocumentStyle *d,CssWindowPolicy policy,void *context)
{
    d->window_policy=policy;d->window_context=context;d->dirty=true;
}
static void classify_window(CssDocumentStyle *d,NodeStyle *data,NodeStyle *parent,CssWindowCursor *cursor)
{
    if(d->window_policy && parent && !data->node->first && !data->node->prev){
        cursor->spacer=data->node;
        cursor->spacer_style=data->computed;
    }
    bool hint=false;
    bool candidate=d->window_policy && parent && data->node->first &&
        d->window_policy(d->window_context,data->node,data->computed,parent->computed,cursor,&hint);
    if(candidate)d->has_window_candidates=true;
    data->window_explicit=data->computed->values[CSS_CONTENT_VISIBILITY].keyword==CSS_CONTENT_AUTO;
    if(!candidate)data->window_open=false;
    else if(!data->window_candidate && hint)data->window_open=true;
    data->window_candidate=candidate;
}
static AsterNode *style_next(AsterNode *n,AsterNode *root)
{
    const NodeStyle *data=n->style_data;
    if(!data || !data->window_candidate || !data->window_explicit || data->window_open){
        AsterNode *child=dom_flat_first(n);if(child)return child;
    }
    while(n && n!=root){
        AsterNode *sibling=dom_flat_next(n);if(sibling)return sibling;
        n=dom_flat_parent(n);
    }
    return NULL;
}
static bool same(const HtmlBuffer *b,AsterStringView v)
{ return b->length==v.length && (!v.length || !memcmp(html_string(b),v.data,v.length)); }
static AsterStatus entry(CssDocumentStyle *d,AsterNode *node,NodeStyle **out)
{
    if (node->style_data) { *out=node->style_data; return ASTER_OK; }
    NodeStyle *data=aster_allocate(d->owner,sizeof(*data)); if (!data) return ASTER_NOMEM;
    *data=(NodeStyle){.node=node}; node->style_data=data; *out=data; return ASTER_OK;
}
static void free_pseudos(CssDocumentStyle *d,NodeStyle *origin)
{
    while(origin->pseudos){NodeStyle *p=origin->pseudos;origin->pseudos=p->pseudo_next;
        css_reuse_forget(d,p);css_document_motion_forget(d,p);css_computed_destroy(p->computed);aster_free(d->owner,p);}
}
static NodeStyle *pseudo_entry(NodeStyle *origin,CssPseudo pseudo)
{for(NodeStyle *p=origin->pseudos;p;p=p->pseudo_next)if(p->pseudo==pseudo)return p;return NULL;}
static AsterStatus add_pseudo(CssDocumentStyle *d,NodeStyle *origin,CssPseudo pseudo,NodeStyle **out)
{
    NodeStyle *p=aster_allocate(d->owner,sizeof(*p));if(!p)return ASTER_NOMEM;
    *p=(NodeStyle){.node=origin->node,.pseudo=pseudo,.pseudo_next=origin->pseudos};origin->pseudos=p;*out=p;return ASTER_OK;
}
static void clear_attribute_scopes(CssDocumentStyle *d)
{
    d->attribute_scope_count=0;
    d->attribute_scope_overflow=false;
    d->attribute_scope_style_only=true;
    d->attribute_scope_exact=true;
    d->attribute_scope_has_tree=false;
    d->attribute_scope_has_state=false;
}
static bool within_attribute_scope(AsterNode *node,AsterNode *scope);
static AsterStatus inv_visit_key(CssSheet *sheet,void *opaque)
{
    struct { uint64_t key; CssInvResult *out; } *q=opaque;
    CssInvalidationSet *set=css_sheet_invalidation(sheet);
    if(set)css_invalidation_query_key(set,q->key,q->out);
    else q->out->flags|=CSS_INV_WHOLE_DOC;
    return ASTER_OK;
}
static AsterStatus inv_visit_state(CssSheet *sheet,void *opaque)
{
    struct { unsigned mask; CssInvResult *out; } *q=opaque;
    CssInvalidationSet *set=css_sheet_invalidation(sheet);
    if(set)css_invalidation_query_state(set,q->mask,q->out);
    else q->out->flags|=CSS_INV_WHOLE_DOC;
    return ASTER_OK;
}
static void doc_inv_query_key(CssDocumentStyle *d,uint64_t key,CssInvResult *out)
{
    struct { uint64_t key; CssInvResult *out; } q={key,out};
    if(d->ua)(void)inv_visit_key(d->ua,&q);
    if(d->html_direction)(void)inv_visit_key(d->html_direction,&q);
    for(CssSource *s=d->sheet_scope.first;s;s=s->next)
        (void)css_sheet_visit(s->sheet,&d->environment,inv_visit_key,&q);
}
static void doc_inv_query_state(CssDocumentStyle *d,unsigned state_mask,CssInvResult *out)
{
    struct { unsigned mask; CssInvResult *out; } q={state_mask,out};
    if(d->ua)(void)inv_visit_state(d->ua,&q);
    if(d->html_direction)(void)inv_visit_state(d->html_direction,&q);
    for(CssSource *s=d->sheet_scope.first;s;s=s->next)
        (void)css_sheet_visit(s->sheet,&d->environment,inv_visit_state,&q);
}
static bool is_ws_char(unsigned char c){return c==' '||c=='\t'||c=='\n'||c=='\r'||c=='\f';}
static bool token_in_list(AsterStringView tok,AsterStringView list)
{
    size_t i=0;
    while(i<list.length){
        while(i<list.length && is_ws_char((unsigned char)list.data[i]))++i;
        size_t s=i;
        while(i<list.length && !is_ws_char((unsigned char)list.data[i]))++i;
        if(i-s==tok.length && !memcmp(list.data+s,tok.data,tok.length))return true;
    }
    return false;
}
static void query_diff_tokens(CssDocumentStyle *d,AsterStringView a,AsterStringView b,CssInvResult *out)
{
    size_t i=0;
    while(i<a.length){
        while(i<a.length && is_ws_char((unsigned char)a.data[i]))++i;
        size_t s=i;
        while(i<a.length && !is_ws_char((unsigned char)a.data[i]))++i;
        if(i>s){
            AsterStringView tok={a.data+s,i-s};
            if(!token_in_list(tok,b))doc_inv_query_key(d,css_invalidation_key(SEL_CLASS,tok),out);
        }
    }
}
static unsigned light_depth(const AsterNode *node)
{
    unsigned depth=0;
    for(const AsterNode *p=node;p;p=p->parent)++depth;
    return depth;
}
static AsterNode *light_lca(AsterNode *a,AsterNode *b,unsigned *out_depth)
{
    unsigned da=light_depth(a),db=light_depth(b);
    while(da>db && a){a=a->parent;--da;}
    while(db>da && b){b=b->parent;--db;}
    while(a && b && a!=b){a=a->parent;b=b->parent;--da;}
    *out_depth=a?da:0;
    return a;
}
enum { INLINE_SCOPES=sizeof(((CssDocumentStyle *)0)->attribute_scopes)/sizeof(AsterNode *) };
static uint32_t self_order(const AsterNode *n)
{
    const NodeStyle *data=n->style_data;
    return data->order_index;
}
/* Most patch lists arrive in document order. Otherwise use binary insertion,
 * so recording a repeated edit never grows the buffer. */
static unsigned self_position(AsterNode *const *nodes,unsigned count,uint32_t key)
{
    if(!count || self_order(nodes[count-1])<key)return count;
    unsigned lo=0,hi=count;
    while(lo<hi){
        unsigned mid=lo+(hi-lo)/2;
        if(self_order(nodes[mid])<key)lo=mid+1;else hi=mid;
    }
    return lo;
}
static bool insert_self(CssDocumentStyle *d,AsterNode *node,unsigned *count)
{
    const NodeStyle *data=node->style_data;
    if(!data || !data->order_index || data->generation!=d->generation)return false;
    unsigned n=*count,pos=self_position(d->self_scopes,n,data->order_index);
    if(pos<n && self_order(d->self_scopes[pos])==data->order_index)
        return d->self_scopes[pos]==node;
    if(n==d->self_capacity){
        size_t cap=n?n+n/2u:96;
        if(cap<=n || cap>UINT32_MAX || cap>SIZE_MAX/sizeof(*d->self_scopes))return false;
        AsterNode **nodes=aster_reallocate(d->owner,d->self_scopes,cap*sizeof(*nodes));
        if(!nodes)return false;
        d->self_scopes=nodes;d->self_capacity=(uint32_t)cap;
    }
    if(pos<n)memmove(d->self_scopes+pos+1,d->self_scopes+pos,(n-pos)*sizeof(*d->self_scopes));
    d->self_scopes[pos]=node;
    *count=n+1;
    return true;
}
static bool expand_self_scopes(CssDocumentStyle *d,AsterNode *node)
{
    unsigned count=0;
    for(unsigned i=0;i<INLINE_SCOPES;++i)
        if(d->attribute_scope_flags[i]!=CSS_INV_SELF)return false;
    for(unsigned i=0;i<INLINE_SCOPES;++i)
        if(!insert_self(d,d->attribute_scopes[i],&count))return false;
    if(!insert_self(d,node,&count))return false;
    d->attribute_scope_count=count;
    return true;
}
static void record_attribute_scope_inv(CssDocumentStyle *d,AsterNode *scope,uint8_t flags,uint64_t desc_features)
{
    if(!scope){d->attribute_scope_overflow=true;d->attribute_scope_count=0;d->attribute_scope_exact=false;return;}
    AsterNode *root=scope;
    while(root && root->parent)root=root->parent;
    if(root!=d->document->root){d->attribute_scope_overflow=true;d->attribute_scope_count=0;d->attribute_scope_exact=false;return;}
    if(d->attribute_scope_count>INLINE_SCOPES){
        if(flags==CSS_INV_SELF && !d->attribute_scope_has_tree && !d->attribute_scope_has_state &&
           insert_self(d,scope,&d->attribute_scope_count))return;
        /* A mixed batch or failed growth must also cover all earlier edits. */
        d->attribute_scope_overflow=true;d->attribute_scope_count=0;return;
    }
    bool full_sub=(flags & (CSS_INV_SELF|CSS_INV_DESCENDANTS|CSS_INV_DESC_ANY))==(CSS_INV_SELF|CSS_INV_DESCENDANTS|CSS_INV_DESC_ANY);
    for(unsigned i=0;i<d->attribute_scope_count;++i){
        if(d->attribute_scopes[i]==scope){
            uint8_t old_f=d->attribute_scope_flags[i];
            d->attribute_scope_flags[i]=(uint8_t)(((old_f|flags)&~CSS_INV_STYLE_ONLY)|(old_f&flags&CSS_INV_STYLE_ONLY));
            d->attribute_scope_desc[i]|=desc_features;
            return;
        }
    }
    if(d->attribute_scope_style_only && d->attribute_scope_exact){
        if(d->attribute_scope_count<sizeof(d->attribute_scopes)/sizeof(*d->attribute_scopes)){
            unsigned idx=d->attribute_scope_count++;
            d->attribute_scopes[idx]=scope;
            d->attribute_scope_flags[idx]=flags;
            d->attribute_scope_desc[idx]=desc_features;
            return;
        }
        d->attribute_scope_exact=false;
    }else{
        d->attribute_scope_exact=false;
    }
    for(unsigned i=0;i<d->attribute_scope_count;++i){
        bool anc_full=(d->attribute_scope_flags[i] & (CSS_INV_SELF|CSS_INV_DESCENDANTS|CSS_INV_DESC_ANY))==(CSS_INV_SELF|CSS_INV_DESCENDANTS|CSS_INV_DESC_ANY);
        if(anc_full && within_attribute_scope(scope,d->attribute_scopes[i]))return;
    }
    if(full_sub){
        for(unsigned i=0;i<d->attribute_scope_count;){
            if(within_attribute_scope(d->attribute_scopes[i],scope)){
                unsigned last=--d->attribute_scope_count;
                d->attribute_scopes[i]=d->attribute_scopes[last];
                d->attribute_scope_flags[i]=d->attribute_scope_flags[last];
                d->attribute_scope_desc[i]=d->attribute_scope_desc[last];
            }else ++i;
        }
    }
    if(d->attribute_scope_count==sizeof(d->attribute_scopes)/sizeof(*d->attribute_scopes)){
        if(flags==CSS_INV_SELF && !d->attribute_scope_has_tree && !d->attribute_scope_has_state &&
           expand_self_scopes(d,scope))return;
        AsterNode *all[sizeof(d->attribute_scopes)/sizeof(*d->attribute_scopes)+1];
        uint8_t all_f[sizeof(d->attribute_scopes)/sizeof(*d->attribute_scopes)+1];
        uint64_t all_d[sizeof(d->attribute_scopes)/sizeof(*d->attribute_scopes)+1];
        unsigned total=d->attribute_scope_count;
        memcpy(all,d->attribute_scopes,total*sizeof(*all));
        memcpy(all_f,d->attribute_scope_flags,total*sizeof(*all_f));
        memcpy(all_d,d->attribute_scope_desc,total*sizeof(*all_d));
        all[total]=scope;all_f[total]=flags;all_d[total]=desc_features;++total;
        AsterNode *best_lca=NULL;
        unsigned best_depth=0,best_i=0,best_j=0;
        for(unsigned i=0;i<total;++i){
            for(unsigned j=i+1;j<total;++j){
                unsigned depth=0;
                AsterNode *lca=light_lca(all[i],all[j],&depth);
                if(lca && lca->type==ASTER_NODE_ELEMENT && lca->parent!=d->document->root && depth>best_depth){
                    best_depth=depth;best_lca=lca;best_i=i;best_j=j;
                }
            }
        }
        if(!best_lca){d->attribute_scope_overflow=true;d->attribute_scope_count=0;return;}
        if(d->owner->update_probe)++d->owner->update_probe->scope_merges;
        d->attribute_scope_count=0;
        for(unsigned k=0;k<total;++k){
            if(k==best_i || k==best_j)continue;
            if(!within_attribute_scope(all[k],best_lca)){
                unsigned idx=d->attribute_scope_count++;
                d->attribute_scopes[idx]=all[k];
                d->attribute_scope_flags[idx]=all_f[k];
                d->attribute_scope_desc[idx]=all_d[k];
            }
        }
        unsigned idx=d->attribute_scope_count++;
        d->attribute_scopes[idx]=best_lca;
        d->attribute_scope_flags[idx]=CSS_INV_SELF|CSS_INV_DESCENDANTS|CSS_INV_DESC_ANY;
        d->attribute_scope_desc[idx]=0;
        return;
    }
    unsigned idx=d->attribute_scope_count++;
    d->attribute_scopes[idx]=scope;
    d->attribute_scope_flags[idx]=flags;
    d->attribute_scope_desc[idx]=desc_features;
}
static void record_attribute_scope(CssDocumentStyle *d,AsterNode *scope)
{
    record_attribute_scope_inv(d,scope,CSS_INV_SELF|CSS_INV_DESCENDANTS|CSS_INV_DESC_ANY,0);
}
/* Class, style and data-* edits normally affect the element or parent subtree. A
 * relative selector can carry a change back to an ancestor or an earlier
 * sibling, whose rules may style other branches. */
static void attribute_changed(void *context,AsterNode *node,const char *name,const AsterStringView *old_val)
{
    CssDocumentStyle *d=context;
    if(node->parent==d->document->root && !strcmp(name,"data-aster-theme")){
        d->theme_dirty=true;
        css_document_style_invalidate(d);
        return;
    }
    if(d->document->shadow_count && (!strcmp(name,"part") || !strcmp(name,"exportparts")) &&
       dom_shadow_host(dom_tree_root(node,false))){
        css_document_style_invalidate(d);return;
    }
    if(!d->generation || d->busy)return;
    uint64_t previous=d->document->revision-1;
    bool is_style=!strcmp(name,"style"),is_class=!strcmp(name,"class"),is_disabled=!strcmp(name,"disabled");
    if(is_class)++d->class_generation;
    if(is_disabled && d->document->view_style_damage &&
       dom_tree_root(node,false)==d->document->root && dom_name_in(node,"input fieldset"))
        d->document->view_style_damage(d->document->view,node,0,DOM_DAMAGE_PAINT_REBUILD);
#if SVG_ENABLE
    bool is_svg_pres=node->ns==ASTER_NS_SVG && svg_is_presentation_attribute(node,name);
#else
    bool is_svg_pres=false;
#endif
    bool inv_ready=d->observed_ready && d->source_revision==d->document->sheet_changes+1 &&
        !dom_shadow_root(node) && dom_tree_root(node,false)==d->document->root;
    if(!is_style && !is_class && !is_disabled && !is_svg_pres && d->observed_ready && d->source_revision==d->document->sheet_changes+1){
        uint64_t bits=css_selector_feature(SEL_ATTRIBUTE,(AsterStringView){name,strlen(name)});
        if((d->observed_attributes&bits)!=bits){
            css_reuse_sync_attributes(node->style_data);
            if(!d->dirty){
                if(d->revision==previous)d->revision=d->document->revision;
                else if(d->attribute_revision==previous)d->attribute_revision=d->document->revision;
            }
            return;
        }
    }
    CssInvResult inv={0};
    bool have_inv=false;
    if(inv_ready && !is_disabled && (is_class || !is_style)){
        if(is_class && old_val){
            AsterStringView cur=aster_node_attribute(node,"class",NULL);
            query_diff_tokens(d,*old_val,cur,&inv);
            query_diff_tokens(d,cur,*old_val,&inv);
            if(d->inv_has_class_attr)doc_inv_query_key(d,css_invalidation_key(SEL_ATTRIBUTE,(AsterStringView){"class",5}),&inv);
            have_inv=true;
        }else if(!is_class && !is_style && d->observed_attributes!=UINT64_MAX){
            doc_inv_query_key(d,css_invalidation_key(SEL_ATTRIBUTE,(AsterStringView){name,strlen(name)}),&inv);
            have_inv=true;
        }
        if(have_inv && inv.flags==0 && !is_svg_pres){
            css_reuse_sync_attributes(node->style_data);
            if(!d->dirty){
                if(d->revision==previous)d->revision=d->document->revision;
                else if(d->attribute_revision==previous)d->attribute_revision=d->document->revision;
            }
            return;
        }
    }
    if(d->dirty)return;
    if (d->relational_attributes && !have_inv && (!is_style || !d->observed_ready || d->inv_has_rel_style)) {
        uint64_t bits=css_selector_feature(SEL_ATTRIBUTE,(AsterStringView){name,strlen(name)});
        if ((d->relational_attributes&bits)==bits) {
            d->attribute_scope_overflow=true;
            d->attribute_scope_count=0;
            d->attribute_revision=d->document->revision;
            return;
        }
    }
    if(d->revision==previous && !d->attribute_scope_has_state)clear_attribute_scopes(d);
    else if(d->revision!=previous && d->attribute_revision!=previous){d->attribute_scope_overflow=true;d->attribute_scope_count=0;d->attribute_scope_style_only=false;}
    if(!d->attribute_scope_overflow){
        bool style_observed=!d->observed_ready || d->inv_has_style_attr;
        if(!(is_style && !d->style_attribute_siblings && !style_observed))d->attribute_scope_style_only=false;
        if(is_svg_pres && (!have_inv || inv.flags==0)){
            record_attribute_scope(d,node);
        }else if(have_inv && !(inv.flags & CSS_INV_WHOLE_DOC)){
            if(inv.flags & CSS_INV_SIBLINGS){
                record_attribute_scope_inv(d,node->parent,(uint8_t)(CSS_INV_DESCENDANTS|(inv.flags&CSS_INV_DESC_ANY)),inv.desc_features);
                if(inv.flags & CSS_INV_SELF)record_attribute_scope_inv(d,node,CSS_INV_SELF,0);
            }else{
                record_attribute_scope_inv(d,node,inv.flags,inv.desc_features);
            }
            if(is_svg_pres)record_attribute_scope(d,node);
        }else if(have_inv && (inv.flags & CSS_INV_WHOLE_DOC)){
            d->attribute_scope_overflow=true;d->attribute_scope_count=0;
        }else if(is_style && !d->style_attribute_siblings && !style_observed){
            record_attribute_scope_inv(d,node,(uint8_t)(CSS_INV_SELF|CSS_INV_STYLE_ONLY),0);
        }else{
            bool self_only=(is_style && !d->style_attribute_siblings) || (!d->sibling_selectors && !d->relational_attributes);
            record_attribute_scope(d,self_only?node:node->parent);
        }
    }
    d->attribute_revision=d->document->revision;
}
static void control_value_changed(void *context,AsterNode *node)
{
    CssDocumentStyle *d=context;
    if(!d->generation || d->busy || d->dirty)return;
    uint64_t previous=d->document->revision-1;
    if(d->inv_has_has || d->relational_attributes){
        d->attribute_scope_overflow=true;
        d->attribute_scope_count=0;
        d->attribute_revision=d->document->revision;
        return;
    }
    if(d->revision==previous && !d->attribute_scope_has_state)clear_attribute_scopes(d);
    else if(d->revision!=previous && d->attribute_revision!=previous){
        d->attribute_scope_overflow=true;d->attribute_scope_count=0;d->attribute_scope_style_only=false;
    }
    if(!d->attribute_scope_overflow){
        d->attribute_scope_style_only=false;
        record_attribute_scope(d,d->sibling_selectors && node->parent ? node->parent : node);
    }
    d->attribute_revision=d->document->revision;
}
static uint64_t node_all_features(const AsterNode *n)
{
    uint64_t f=css_selector_node_features(n);
    for(size_t i=0;i<n->attribute_count;++i){
        AsterStringView nm={html_string(&n->attributes[i].name),n->attributes[i].name.length};
        if(nm.length)f|=css_selector_feature(SEL_ATTRIBUTE,nm);
    }
    return f;
}
enum { HAS_KEY_TABLE_SIZE = 512, HAS_KEY_TABLE_MASK = 511 };
typedef struct {
    uint32_t slots[HAS_KEY_TABLE_SIZE];
    unsigned count;
    bool overflow;
} HasKeySet;
static void has_key_set_add_node(HasKeySet *ks,const AsterNode *n)
{
    if(ks->overflow)return;
    CssNodeKeys nk;
    css_node_keys_collect(n,&nk);
    if(nk.overflow){ks->overflow=true;return;}
    for(unsigned i=0;i<nk.count;++i){
        uint32_t h=nk.hashes[i];
        unsigned slot=h & HAS_KEY_TABLE_MASK;
        for(unsigned probe=0;probe<HAS_KEY_TABLE_SIZE;++probe){
            uint32_t cur=ks->slots[slot];
            if(!cur){
                if(ks->count>=384u){ks->overflow=true;return;}
                ks->slots[slot]=h;++ks->count;break;
            }
            if(cur==h)break;
            slot=(slot+1u)&HAS_KEY_TABLE_MASK;
        }
    }
}
static bool has_key_set_contains(const HasKeySet *ks,uint32_t h)
{
    if(ks->overflow)return true;
    unsigned slot=h & HAS_KEY_TABLE_MASK;
    for(unsigned probe=0;probe<HAS_KEY_TABLE_SIZE;++probe){
        uint32_t cur=ks->slots[slot];
        if(!cur)return false;
        if(cur==h)return true;
        slot=(slot+1u)&HAS_KEY_TABLE_MASK;
    }
    return false;
}
typedef struct {
    uint64_t child_feat,anc_feat,lat_feat;
    const HasKeySet *anc_keys,*lat_keys;
    bool text_only;
    bool affected;
} HasTreeCheck;
static AsterStatus check_sheet_has_tree(CssSheet *sheet,void *opaque)
{
    HasTreeCheck *c=opaque;
    if(c->affected)return ASTER_OK;
    CssInvalidationSet *inv=css_sheet_invalidation(sheet);
    if(!inv || inv->has_entries_overflow){c->affected=true;return ASTER_OK;}
    for(uint16_t i=0;i<inv->has_entry_count;++i){
        const CssHasEntry *e=&inv->has_entries[i];
        if(c->text_only && !e->has_empty)continue;
        if((c->child_feat & e->inner_feat)!=e->inner_feat)continue;
        if(e->subj_key){
            if(!has_key_set_contains(e->lateral?c->lat_keys:c->anc_keys,e->subj_key))continue;
        }else{
            uint64_t subj_pool=e->lateral?c->lat_feat:c->anc_feat;
            if((subj_pool & e->subj_feat)!=e->subj_feat)continue;
        }
        c->affected=true;
        return ASTER_OK;
    }
    return ASTER_OK;
}
static bool doc_has_tree_affected(CssDocumentStyle *d,AsterNode *parent,AsterNode *child,bool inserted)
{
    if(!d->inv_has_has && !d->relational_attributes)return false;
    if(!d->observed_ready || d->source_revision!=d->document->sheet_changes+1)return true;
    bool text_only=(child && child->type==ASTER_NODE_TEXT);
    if(text_only && !d->inv_has_rel_empty)return false;
    uint64_t child_feat=0;
    unsigned cnt=0;
    if(text_only){
        if(parent && parent->type==ASTER_NODE_ELEMENT)child_feat=node_all_features(parent);
    }else if(child){
        for(AsterNode *n=child;n;){
            if(n->type==ASTER_NODE_ELEMENT){
                if(++cnt>16u)return true;
                child_feat|=node_all_features(n);
            }
            if(n->first)n=n->first;
            else{
                while(n!=child && !n->next)n=n->parent;
                n=n==child?NULL:n->next;
            }
        }
    }
    uint64_t anc_feat=0,lat_feat=0;
    HasKeySet anc_keys={0},lat_keys={0};
    unsigned lat_cnt=0;
    for(AsterNode *a=parent;a && a->type==ASTER_NODE_ELEMENT;a=a->parent){
        uint64_t af=node_all_features(a);
        anc_feat|=af;lat_feat|=af;
        has_key_set_add_node(&anc_keys,a);
        has_key_set_add_node(&lat_keys,a);
        for(AsterNode *p=a->prev;p;p=p->prev){
            if(p->type==ASTER_NODE_ELEMENT){
                if(++lat_cnt>512u){lat_feat=UINT64_MAX;lat_keys.overflow=true;break;}
                lat_feat|=node_all_features(p);
                has_key_set_add_node(&lat_keys,p);
            }
        }
    }
    if(parent && parent->type==ASTER_NODE_ELEMENT && !lat_keys.overflow){
        AsterNode *stop=inserted?child:NULL;
        for(AsterNode *p=parent->first;p && p!=stop;p=p->next){
            if(p->type==ASTER_NODE_ELEMENT){
                if(++lat_cnt>512u){lat_feat=UINT64_MAX;lat_keys.overflow=true;break;}
                lat_feat|=node_all_features(p);
                has_key_set_add_node(&lat_keys,p);
            }
        }
    }
    HasTreeCheck chk={.child_feat=child_feat,.anc_feat=anc_feat,.lat_feat=lat_feat,
                      .anc_keys=&anc_keys,.lat_keys=&lat_keys,.text_only=text_only,.affected=false};
    for(CssSource *s=d->sheet_scope.first;s && !chk.affected;s=s->next)
        (void)css_sheet_visit(s->sheet,&d->environment,check_sheet_has_tree,&chk);
    return chk.affected;
}
static void tree_changed(void *context,AsterNode *parent,AsterNode *child,bool inserted,bool connected)
{
    CssDocumentStyle *d=context;
    if(parent==d->document->root && child && child->type==ASTER_NODE_ELEMENT){
        d->theme_dirty=true;
        css_document_style_invalidate(d);
        return;
    }
    if(!d->generation || d->busy || d->dirty)return;
    uint64_t previous=d->document->revision-1;
    if(!connected){
        if(d->revision==previous)d->revision=d->document->revision;
        else if(d->attribute_revision==previous)d->attribute_revision=d->document->revision;
        return;
    }
    if(child && child->type==ASTER_NODE_TEXT && d->observed_ready &&
       d->source_revision==d->document->sheet_changes+1 && !doc_has_tree_affected(d,parent,child,inserted)){
        if(d->revision==previous && !d->attribute_scope_has_state)clear_attribute_scopes(d);
        else if(d->revision!=previous && d->attribute_revision!=previous){d->attribute_scope_overflow=true;d->attribute_scope_count=0;}
        d->attribute_scope_style_only=false;d->attribute_scope_exact=false;
        if(!d->attribute_scope_overflow){
            AsterNode *sc=(d->sibling_selectors && parent->parent && parent->parent->type==ASTER_NODE_ELEMENT)?parent->parent:parent;
            record_attribute_scope(d,sc);
        }
        d->attribute_revision=d->document->revision;
        return;
    }
    if((d->relational_attributes || d->inv_has_has) && doc_has_tree_affected(d,parent,child,inserted)){
        d->attribute_scope_overflow=true;
        d->attribute_scope_count=0;
        d->attribute_revision=d->document->revision;
        return;
    }
    if(d->revision==previous && !d->attribute_scope_has_state)clear_attribute_scopes(d);
    else if(d->revision!=previous && d->attribute_revision!=previous){d->attribute_scope_overflow=true;d->attribute_scope_count=0;}
    d->attribute_scope_style_only=false;d->attribute_scope_exact=false;d->attribute_scope_has_tree=true;
    if(!d->attribute_scope_overflow){
        bool narrow_ok=d->observed_ready && d->source_revision==d->document->sheet_changes+1 &&
            !d->inv_has_tree_structural && !d->inv_has_has && !d->relational_attributes &&
            !d->document->details_elements && !d->document->shadow_count;
        if(narrow_ok){
            if(inserted && child && child->type==ASTER_NODE_ELEMENT)
                record_attribute_scope(d,child);
            else if(inserted && child && child->type==ASTER_NODE_TEXT && d->environment.font_local_demand)
                record_attribute_scope_inv(d,parent,CSS_INV_SELF,0);
        }else{
            record_attribute_scope(d,parent);
        }
    }
    d->attribute_revision=d->document->revision;
}
static void sheet_change(void *opaque,AsterNode *node,const char *attribute)
{
    CssDocumentStyle *d=opaque;NodeStyle *entry=node->style_data;
    if(!entry || (!entry->association && !entry->linked))return;
    CssConstructed *s=entry->association;
    if(attribute && (!strcmp(attribute,"media") || !strcmp(attribute,"title"))){
        if(!s)return;
        AsterStringView raw=aster_node_attribute(node,attribute,NULL);
        AsterStatus status=ASTER_OK;
        if(!strcmp(attribute,"media")){
            CssSyntax media={0};
            if(raw.length)status=css_tokenize(d->owner,raw.data,raw.length,false,&media);
            if(status==ASTER_OK){css_syntax_destroy(&s->media);s->media=media;}
        }else{
            HtmlBuffer title={0};
            if(raw.length && !html_buffer_append(d->owner,&title,raw.data,raw.length))status=ASTER_NOMEM;
            if(status==ASTER_OK){html_buffer_free(d->owner,&s->title);s->title=title;}
            else html_buffer_free(d->owner,&title);
        }
        if(status!=ASTER_OK && d->owner->task_error==ASTER_OK)d->owner->task_error=status;
    }else if(attribute && !strcmp(attribute,"href") && aster_node_attribute(node,"href",NULL).length){
        /* The loader keeps the previously committed sheet while the new URL is pending. */
        return;
    }else if(!attribute || !strcmp(attribute,"type") || (dom_is(node,"link") &&
             (!strcmp(attribute,"rel") || !strcmp(attribute,"href") || !strcmp(attribute,"crossorigin") || !strcmp(attribute,"disabled")))){
        css_link_forget(d,entry);
    }
}
static void detach_styles(void *opaque,AsterNode *root)
{
    css_document_motion_detach(opaque,root);
    CssDocumentStyle *d=opaque;
    if(!d->associated_count || d->document->destroying || d->owner->closed)return;
    for(AsterNode *n=root;n;n=dom_including_next(n,root)){
        if(n->style_data && (style_element(n) || dom_is(n,"link")))sheet_change(d,n,NULL);
    }
}
static void release_scope(CssDocumentStyle *,AsterNode *);
static void free_node(void *opaque,AsterNode *node)
{
    CssDocumentStyle *d=opaque;
    release_scope(d,node);
    AsterNode **pending=d->attribute_scope_count>INLINE_SCOPES?d->self_scopes:d->attribute_scopes;
    for(unsigned i=0;i<d->attribute_scope_count;++i)
        if(pending[i]==node){d->attribute_scope_overflow=true;d->attribute_scope_count=0;d->attribute_scope_has_state=false;break;}
    NodeStyle *data=node->style_data; if (!data) return;
    /* The source-order list is rebuilt before the next flush; never leave a
     * freed stylesheet record reachable through that previous list. Ordinary
     * non-stylesheet nodes only need removal from state_roots/ordered. */
    bool is_sheet=((style_element(node) || dom_is(node,"link")) && data->source.sheet) ||
        data->source.next || data->association || data->linked ||
        d->sheet_scope.first==&data->source || d->sheet_scope.last==&data->source;
    if(is_sheet){
        d->sheet_scope.first=d->sheet_scope.last=NULL; d->dirty=true;d->source_revision=0;d->state_count=0;
    }else{
        for(unsigned i=0;i<d->state_count;){
            if(d->state_roots[i]==node)d->state_roots[i]=d->state_roots[--d->state_count];
            else ++i;
        }
    }
    free_pseudos(d,data);css_reuse_forget(d,data);css_document_motion_forget(d,data);
    if(is_sheet)css_link_forget(d,data);
    css_computed_destroy(data->computed); css_block_destroy(data->inline_block); css_sheet_destroy(data->source.sheet);
    html_buffer_free(d->owner,&data->sheet_source);
    aster_free(d->owner,data); node->style_data=NULL;
}
static void sync_style_attr(void *opaque,AsterNode *node)
{
    CssDocumentStyle *d=opaque;
    if(!d || !node || !node->style_attr_dirty)return;
    node->style_attr_dirty=false;
    NodeStyle *data=node->style_data;
    if(!data || !data->inline_block)return;
    for(size_t i=0;i<node->attribute_count;++i){
        DomAttribute *a=&node->attributes[i];
        if(a->ns==ASTER_NS_NONE && !strcmp(html_string(&a->name),"style")){
            HtmlBuffer source={0};
            if(css_block_serialize(data->inline_block,&source)==ASTER_OK){
                html_buffer_free(d->owner,&a->value);
                a->value=source;
                if(a->node)a->node->data=source;
            }else{
                html_buffer_free(d->owner,&source);
                node->style_attr_dirty=true;
            }
            return;
        }
    }
}
static AsterStatus adopt_style(void *opaque,AsterDocument *target,AsterNode *node,bool commit)
{
    CssDocumentStyle *from=opaque;
    if (!commit) { CssDocumentStyle *to; return css_document_style_acquire(target,&to); }
    if (node->style_attr_dirty) sync_style_attr(from,node);
    release_scope(from,node);
    clear_attribute_scopes(from);
    from->dirty=true;
    NodeStyle *data=node->style_data; if (!data) return ASTER_OK;
    from->sheet_scope.first=from->sheet_scope.last=NULL; from->dirty=true;from->source_revision=0;
    /* The declaration block is node state, including pending shorthand
     * entries that cannot be reconstructed from the serialized attribute. */
    free_pseudos(from,data);css_reuse_forget(from,data);css_document_motion_forget(from,data);
    css_link_forget(from,data);
    css_computed_destroy(data->computed); data->computed=NULL;
    css_sheet_destroy(data->source.sheet); data->source.sheet=NULL; data->source.next=NULL; data->generation=0;
    html_buffer_free(from->owner,&data->sheet_source);
    return ASTER_OK;
}
void css_document_style_destroy(CssDocumentStyle *d)
{
    if (!d || d->busy || d->motion_dispatching) return;
    d->destroying=true;
    clear_attribute_scopes(d);
    aster_free(d->owner,d->self_scopes);
    d->self_scopes=NULL;d->self_capacity=0;
    while(d->web_effects)css_web_effect_cancel(d->web_effects);
    css_adopt_clear(d,&d->sheet_scope);
    css_fonts_destroy(&d->font_registry,d->owner);
    css_document_style_cancel_events(d);
    for (AsterNode *node=d->document->nodes;node;node=node->all_next) { if (node->style_attr_dirty) sync_style_attr(d,node); free_node(d,node); }
    d->ordered=d->ordered_tail=NULL;
    d->document->style_sync_attr=NULL;
    d->document->image_environment=NULL;d->document->style=NULL; d->document->style_destroy=NULL; d->document->style_node_destroy=NULL; d->document->style_adopt=NULL; d->document->style_detach=NULL;d->document->style_sheet_change=NULL;d->document->style_attribute_changed=NULL;d->document->style_control_value_changed=NULL;d->document->style_tree_changed=NULL;
#if SVG_ENABLE
    css_sheet_destroy(d->svg_ua);
    for(size_t i=0;i<32;++i){css_sheet_destroy(d->svg_hints_cache[i].sheet);html_buffer_free(d->owner,&d->svg_hints_cache[i].key);}
#endif
    css_sheet_destroy(d->details_slot[0]);css_sheet_destroy(d->details_slot[1]);
    css_sheet_cache_destroy(d->sheet_cache);
    css_sheet_destroy(d->html_direction); css_sheet_destroy(d->ua); css_computed_destroy(d->initial); css_cascade_destroy(d->cascade); css_value_pool_clear(&d->value_pool); aster_free(d->owner,d);
}
bool css_document_uses_celadon(const CssDocumentStyle *d)
{
    return d && d->celadon;
}
static bool requests_celadon(const AsterDocument *doc)
{
    for(AsterNode *n=doc->root->first;n;n=n->next){
        if(n->type!=ASTER_NODE_ELEMENT)continue;
        if(!dom_is(n,"html"))return false;
        AsterStringView value=aster_node_attribute(n,"data-aster-theme",NULL);
        return value.length==7 && !memcmp(value.data,"celadon",7);
    }
    return false;
}
/* Parse one UA profile per document. A failed change keeps the previous
 * sheet and native palette together until the next style flush retries. */
static AsterStatus update_ua_sheet(CssDocumentStyle *d)
{
    bool celadon=requests_celadon(d->document);
    if(!d->ua || d->celadon!=celadon){
        const char *controls=celadon?ua_css_celadon:ua_css_web;
        size_t controls_length=celadon?sizeof(ua_css_celadon)-1:sizeof(ua_css_web)-1;
        size_t states_length=celadon?sizeof(ua_css_celadon_states)-1:0;
        size_t length=sizeof(ua_css_base)-1+controls_length+states_length+sizeof(ua_css_end)-1;
        char *text=aster_allocate(d->owner,length);
        if(!text)return ASTER_NOMEM;
        size_t at=sizeof(ua_css_base)-1;
        memcpy(text,ua_css_base,at);
        memcpy(text+at,controls,controls_length);at+=controls_length;
        memcpy(text+at,ua_css_celadon_states,states_length);at+=states_length;
        memcpy(text+at,ua_css_end,sizeof(ua_css_end)-1);
        CssSheet *sheet=NULL;
        AsterStatus status=css_sheet_parse(d->owner,text,length,&sheet);
        aster_free(d->owner,text);
        if(status!=ASTER_OK)return status;
        css_sheet_destroy(d->ua);
        d->ua=sheet;
        d->celadon=celadon;
        d->source_revision=0;
    }
    d->theme_dirty=false;
    return ASTER_OK;
}
static void destroy(void *opaque) { css_document_style_destroy(opaque); }
AsterStatus css_document_style_create(AsterDocument *document,const CssComputeEnvironment *environment,CssDocumentStyle **out)
{
    if (out) *out=NULL;
    if (!document || !environment || !out) return ASTER_INVALID;
    if (document->owner->closed) return ASTER_CLOSED;
    if (document->style) return ASTER_BUSY;
    CssDocumentStyle *d=aster_allocate(document->owner,sizeof(*d)); if (!d) return ASTER_NOMEM;
    *d=(CssDocumentStyle){.document=document,.owner=document->owner,.environment=*environment,.dirty=true};
    d->environment.scripting=document->script!=NULL;
    AsterStatus status=update_ua_sheet(d);
    if(status==ASTER_OK)status=css_sheet_parse(d->owner,html_direction_css,sizeof(html_direction_css)-1,&d->html_direction);
    if (status==ASTER_OK) status=css_cascade_create(d->owner,&d->cascade);
    if (status==ASTER_OK) css_cascade_require_supported(d->cascade);
    if (status==ASTER_OK) status=css_computed_create(d->owner,NULL,NULL,NULL,environment,&d->initial);
    if (status!=ASTER_OK) { css_document_style_destroy(d); return status; }
    document->style=d; document->image_environment=css_image_source;document->style_destroy=destroy; document->style_node_destroy=free_node; document->style_adopt=adopt_style; document->style_detach=detach_styles;document->style_sync_attr=sync_style_attr;document->style_sheet_change=sheet_change;document->style_attribute_changed=attribute_changed;document->style_control_value_changed=control_value_changed;document->style_tree_changed=tree_changed;
    dom_image_environment_changed(document,environment->width,environment->device_pixel_ratio);
    *out=d; return ASTER_OK;
}
void css_document_style_configure(CssDocumentStyle *d,const CssComputeEnvironment *env,const AsterSelectorContext *selectors)
{
    if(!d)return;
    if(env){
        bool images_changed=d->environment.width!=env->width || d->environment.height!=env->height ||
            d->environment.device_pixel_ratio!=env->device_pixel_ratio || d->environment.initial_font_size!=env->initial_font_size;
        d->environment=*env;
        d->environment.scripting=d->document->script!=NULL;
        d->defaults_dirty=true;d->source_revision=0;
        if(images_changed)dom_image_environment_changed(d->document,env->width,env->device_pixel_ratio);
    }
    if(selectors)d->selectors=*selectors;
    ++d->reuse_epoch;d->dirty=true;
}
void css_document_scripting_changed(AsterDocument *document)
{
    CssDocumentStyle *styles=document->style;
    bool enabled=document->script!=NULL;
    if(!styles || styles->environment.scripting==enabled)return;
    styles->environment.scripting=enabled;
    dom_image_environment_changed(document,styles->environment.width,styles->environment.device_pixel_ratio);
    styles->source_revision=0;
    css_document_style_invalidate(styles);
    if(document->view_invalidate)document->view_invalidate(document->view);
}
bool css_document_style_needs_update(const CssDocumentStyle *d)
{return d && (d->state_count || d->attribute_scope_has_state || d->interaction_states || d->dirty || d->animation_dirty || d->revision!=d->document->revision);}
bool css_document_local_pending(const CssDocumentStyle *d)
{return d && d->state_count && !d->attribute_scope_has_state && !d->interaction_states && !d->dirty && !d->animation_dirty && d->revision==d->document->revision;}
bool css_document_background_subject(const AsterNode *n)
{const NodeStyle *s=n?n->style_data:NULL;return s && (s->background_states || s->bg_color_states);}
uint8_t css_document_shadow_subject(const AsterNode *n)
{
    const NodeStyle *s=n?n->style_data:NULL;
    if(!s || !(s->shadow_states&0x3fu))return 0;
    return (uint8_t)(((s->shadow_states>>6)&3u)|4u);
}
static bool record_state_invalidation_scope(CssDocumentStyle *d,AsterNode *n,unsigned raw_state)
{
    if(d->inv_has_has || d->relational_attributes || d->document->shadow_count ||
       !d->observed_ready || d->source_revision!=d->document->sheet_changes+1)return false;
    if(n->ns!=ASTER_NS_HTML || dom_name_in(n,"html body") || !n->parent || n->parent==d->document->root)return false;
    CssInvResult inv={0};
    doc_inv_query_state(d,raw_state,&inv);
    if(inv.flags==0)return true;
    if(inv.flags & CSS_INV_WHOLE_DOC)return false;
    if(d->revision==d->document->revision && !d->attribute_scope_has_state)clear_attribute_scopes(d);
    if(d->attribute_scope_overflow)return false;
    d->attribute_scope_style_only=false;
    d->attribute_scope_exact=false;
    if(inv.flags & CSS_INV_SIBLINGS){
        record_attribute_scope_inv(d,n->parent,(uint8_t)(CSS_INV_DESCENDANTS|(inv.flags&CSS_INV_DESC_ANY)),inv.desc_features);
        if(inv.flags & CSS_INV_SELF)record_attribute_scope_inv(d,n,CSS_INV_SELF,0);
    }else{
        record_attribute_scope_inv(d,n,inv.flags,inv.desc_features);
    }
    if(d->attribute_scope_overflow)return false;
    d->attribute_scope_has_state=true;
    return true;
}
/* The view supplies the changed state chain. No document walk for states
 * that cannot affect a selector in the current cascade. */
bool css_document_state_change(CssDocumentStyle *d,AsterNode *n,unsigned state)
{
    if(!n)return true;
    if(dom_tree_root(n,true)!=d->document->root)return true;
    if(d->interaction_states || d->dirty || d->animation_dirty || (state & d->selection_states))return false;
    NodeStyle *s=n->style_data;
    if(!s || s->generation!=d->generation)return false;
    unsigned raw_state=state;
    if(d->revision!=d->document->revision){
        /* DOM already changed in this turn; merge state invalidation into scoped scopes if possible. */
        if(!(raw_state & (s->input_reads.own | n->related_input_reads)))return true;
        if(d->attribute_revision==d->document->revision && !d->attribute_scope_overflow)
            return record_state_invalidation_scope(d,n,raw_state);
        return false;
    }
    if(raw_state & n->related_input_reads)
        return record_state_invalidation_scope(d,n,raw_state);
    unsigned own_state=raw_state & s->input_reads.own;
    if(own_state & s->other_states)
        return record_state_invalidation_scope(d,n,own_state);
    if(!(own_state & s->background_states))return true;
    if(d->attribute_scope_has_state)
        return record_state_invalidation_scope(d,n,own_state);
    if(n->ns!=ASTER_NS_HTML || dom_name_in(n,"html body"))return false;
    for(AsterNode *p=n;p;p=p->parent)
        for(unsigned i=0;i<d->state_count;++i)if(d->state_roots[i]==p)return true;
    /* Inheritance needs parent-before-child ordering. Pseudos and keyframes
     * use the full cascade's two-pass ordering. */
    for(AsterNode *p=n;p;p=next(p,n)){
        if(p->type!=ASTER_NODE_ELEMENT)continue;
        NodeStyle *data=p->style_data;
        if(!data || !data->computed || data->generation!=d->generation || data->pseudos ||
           p->ns!=ASTER_NS_HTML || dom_shadow_root(p) || (data->motion && data->motion->animations) ||
           (data->computed->animation_active & ~(8u|2u)) || css_document_animations_specified(data->computed))
            return record_state_invalidation_scope(d,n,own_state);
        if(p!=n)for(unsigned i=0;i<d->state_count;++i)
            if(d->state_roots[i]==p){d->state_roots[i]=d->state_roots[--d->state_count];break;}
    }
    if(d->state_count==sizeof(d->state_roots)/sizeof(*d->state_roots))
        return record_state_invalidation_scope(d,n,own_state);
    d->state_roots[d->state_count++]=n;
    return true;
}
static bool within_attribute_scope(AsterNode *node,AsterNode *scope)
{
    /* attribute_changed only records scopes in the document's light tree.
     * Assigned children already reach a light ancestor through their DOM
     * parents. Shadow descendants reach that ancestor through their host. */
    for(;node;node=node->parent?node->parent:dom_shadow_host(node))
        if(node==scope)return true;
    return false;
}
void css_document_style_invalidate(CssDocumentStyle *d) { if (d) {++d->reuse_epoch;d->dirty=true;d->attribute_scope_has_state=false;} }
void css_document_style_interaction(CssDocumentStyle *d,unsigned changed_states)
{
    if(!d)return;
    d->interaction_states |= d->state_count ? UINT8_MAX : changed_states;
    if(d->interaction_states & d->selection_states)d->dirty=true;
}
/* Matching reads every condition needed for the previous result, including
 * those that evaluated false. A change to an unread bit cannot alter that
 * path. A read on another element always retries the corresponding state. */
static bool input_reads_unchanged(const CssDocumentStyle *d,const NodeStyle *data,uint8_t changed)
{
    const CssInputReads *reads=&data->input_reads;
    if(reads->external & changed)return false;
    uint8_t own=reads->own & changed;
    if(!own)return true;
    const AsterNode *node=data->node;
    uint32_t state=0;
    if(d->selectors.state)state=d->selectors.state(d->selectors.context,node);
    else if(node->document->view_state)state=node->document->view_state(node->document->view,node);
    return ((reads->values ^ state) & own)==0;
}
AsterStatus css_document_style_acquire(AsterDocument *document,CssDocumentStyle **out)
{
    if (!document || !out) return ASTER_INVALID;
    if (document->owner->closed) return ASTER_CLOSED;
    if (document->style) { *out=document->style; return ASTER_OK; }
    const CssComputeEnvironment environment={0}; return css_document_style_create(document,&environment,out);
}
static AsterStringView inline_source(AsterNode *node)
{
    for (size_t i=0;i<node->attribute_count;++i) {
        DomAttribute *a=&node->attributes[i];
        if (a->ns==ASTER_NS_NONE && !strcmp(html_string(&a->name),"style")) return (AsterStringView){html_string(&a->value),a->value.length};
    }
    return (AsterStringView){"",0};
}
AsterStatus css_document_inline(CssDocumentStyle *d,AsterNode *node,const CssDeclarationBlock **out)
{
    if (out) *out=NULL;
    if (!d || !node || !out || node->document!=d->document || node->type!=ASTER_NODE_ELEMENT) return ASTER_INVALID;
    if (d->owner->closed) return ASTER_CLOSED;
    NodeStyle *data; AsterStatus status=entry(d,node,&data); if (status!=ASTER_OK) return status;
    if (!data->inline_block || data->inline_revision!=node->style_revision) {
        AsterStringView source=inline_source(node); CssDeclarationBlock *block=NULL;
        status=css_block_parse(d->owner,source.data,source.length,&block); if (status!=ASTER_OK) return status;
        css_block_destroy(data->inline_block); data->inline_block=block; data->inline_revision=node->style_revision;
    }
    *out=data->inline_block; return ASTER_OK;
}
AsterStatus css_document_inline_commit(CssDocumentStyle *d,AsterNode *node,CssDeclarationBlock *block)
{
    if (!d || !node || !block || node->document!=d->document || node->type!=ASTER_NODE_ELEMENT) return ASTER_INVALID;
    if (d->owner->closed) return ASTER_CLOSED;
    NodeStyle *data; AsterStatus status=entry(d,node,&data); if (status!=ASTER_OK) return status;
    HtmlBuffer source={0}; status=css_block_serialize(block,&source);
    if (status==ASTER_OK) status=dom_attribute(node,ASTER_NS_NONE,NULL,"style",html_string(&source),source.length);
    html_buffer_free(d->owner,&source);
    if (status!=ASTER_OK) return status;
    css_block_destroy(data->inline_block); data->inline_block=block; data->inline_revision=node->style_revision;
    return ASTER_OK;
}
AsterStatus css_document_inline_set_prop(CssDocumentStyle *d,AsterNode *node,CssProperty prop,AsterStringView key,AsterStringView value,bool important,bool *used)
{
    if(used)*used=false;
    if(!d || !node || node->document!=d->document || node->type!=ASTER_NODE_ELEMENT)return ASTER_INVALID;
    if(d->owner->closed)return ASTER_CLOSED;
    if(d->owner->observe_mutation || node->document->custom_attribute)return ASTER_OK;
    if(d->generation){
        if(!d->observed_ready || d->source_revision!=d->document->sheet_changes+1)return ASTER_OK;
        if(d->inv_has_style_attr || d->observed_attributes==UINT64_MAX)return ASTER_OK;
    }
    bool has_plain_style=false,has_any_style=false;
    for(size_t i=0;i<node->attribute_count;++i){
        const DomAttribute *a=&node->attributes[i];
        if(a->ns==ASTER_NS_NONE && a->name.length==5 && !memcmp(html_string(&a->name),"style",5)){
            has_any_style=true;
            has_plain_style=(a->node==NULL);
            break;
        }
    }
    if(has_any_style && !has_plain_style)return ASTER_OK;
    NodeStyle *data=node->style_data;
    if(!has_any_style){
        if(!value.length){if(used)*used=true;return ASTER_OK;}
        CssDeclarationBlock *block=NULL;
        AsterStatus status=css_block_parse(d->owner,"",0,&block);
        if(status!=ASTER_OK)return status;
        bool changed=false;
        status=css_block_set_prop(block,prop,key,value,important,&changed);
        if(status!=ASTER_OK){css_block_destroy(block);return status;}
        if(!changed){css_block_destroy(block);if(used)*used=true;return ASTER_OK;}
        status=entry(d,node,&data);
        if(status!=ASTER_OK){css_block_destroy(block);return status;}
        status=dom_attribute(node,ASTER_NS_NONE,NULL,"style","",0);
        if(status!=ASTER_OK){css_block_destroy(block);return status;}
        css_block_destroy(data->inline_block);
        data->inline_block=block;
        data->inline_revision=node->style_revision;
        node->style_attr_dirty=true;
        if(used)*used=true;
        return ASTER_OK;
    }
    if(!data || !data->inline_block || data->inline_revision!=node->style_revision){
        const CssDeclarationBlock *loaded=NULL;
        AsterStatus st=css_document_inline(d,node,&loaded);
        if(st!=ASTER_OK)return st;
        data=node->style_data;
        if(!data || !data->inline_block)return ASTER_OK;
    }
    bool changed=false;
    AsterStatus status=css_block_set_prop(data->inline_block,prop,key,value,important,&changed);
    if(status!=ASTER_OK)return status;
    if(used)*used=true;
    if(!changed)return ASTER_OK;
    node->style_attr_dirty=true;
    ++node->style_revision;
    data->inline_revision=node->style_revision;
    ++node->attribute_revision;
    dom_attribute_changed(node,"style");
    return ASTER_OK;
}
AsterStatus css_document_inline_set(CssDocumentStyle *d,AsterNode *node,AsterStringView key,AsterStringView value,bool important,bool *used)
{
    return css_document_inline_set_prop(d,node,css_property_find(key),key,value,important,used);
}
static bool rel_has(AsterNode *node,const char *token)
{
    AsterStringView value=aster_node_attribute(node,"rel",NULL); size_t length=strlen(token);
    for (size_t at=0;at<value.length;) {
        while (at<value.length && html_space((unsigned char)value.data[at])) ++at;
        size_t end=at; while (end<value.length && !html_space((unsigned char)value.data[end])) ++end;
        if (end-at==length) {
            size_t i=0; for (;i<length;++i) if (html_lower((unsigned char)value.data[at+i])!=(unsigned char)token[i]) break;
            if (i==length) return true;
        }
        at=end;
    }
    return false;
}
static AsterStatus replace_sheet(CssDocumentStyle *d,CssSheet **slot,HtmlBuffer *old,AsterStringView text,bool inline_style)
{
    if (*slot && same(old,text)) return ASTER_OK;
    CssSheet *sheet=NULL; HtmlBuffer saved={0};
    if (!html_buffer_append(d->owner,&saved,text.data,text.length)) return ASTER_NOMEM;
    AsterStatus status=inline_style ? css_declarations_parse(d->owner,text.data,text.length,&sheet) : css_sheet_parse(d->owner,text.data,text.length,&sheet);
    if (status!=ASTER_OK) { html_buffer_free(d->owner,&saved); return status; }
    css_sheet_destroy(*slot); html_buffer_free(d->owner,old); *slot=sheet; *old=saved; return ASTER_OK;
}
/* HTML presentation hints precede author rules at specificity zero. Only
 * sanitized CSS values are appended to the parsed declaration list. */
static bool hint_value(Aster *a,HtmlBuffer *b,const char *property,AsterStringView v,const char *unit)
{
    return html_buffer_append(a,b,property,strlen(property)) && html_buffer_cp(a,b,':') &&
        html_buffer_append(a,b,v.data,v.length) && html_buffer_append(a,b,unit,strlen(unit)) && html_buffer_cp(a,b,';');
}
static bool dimension_hint(Aster *a,HtmlBuffer *source,const AsterNode *n,const char *attr,const char *prop,bool percent)
{
    AsterStringView value=dom_control_attr(n,attr,NULL);size_t at=0;
    while(at<value.length && html_space((unsigned char)value.data[at]))++at;
    size_t begin=at;
    while(at<value.length && value.data[at]>='0' && value.data[at]<='9')++at;
    if(at==begin)return true;
    if(percent && at<value.length && value.data[at]=='.'){
        ++at;while(at<value.length && value.data[at]>='0' && value.data[at]<='9')++at;
    }
    const char *unit=percent && at<value.length && value.data[at]=='%'?"%":"px";
    return hint_value(a,source,prop,(AsterStringView){value.data+begin,at-begin},unit);
}
static bool keyword_matches(AsterStringView v,const char *keyword,size_t length)
{
    if(v.length!=length)return false;
    for(size_t i=0;i<length;++i)if(html_lower((unsigned char)v.data[i])!=(unsigned char)keyword[i])return false;
    return true;
}
static bool keyword_value_hint(Aster *a,HtmlBuffer *s,AsterStringView v,const char *property,const char *allowed)
{
    for(const char *p=allowed;*p;){
        size_t len=strcspn(p," ");
        if(keyword_matches(v,p,len))return hint_value(a,s,property,(AsterStringView){p,len},"");
        p+=len;if(*p)++p;
    }
    return true;
}
static bool keyword_hint(Aster *a,HtmlBuffer *s,const AsterNode *node,const char *attr,const char *property,const char *allowed)
{return keyword_value_hint(a,s,dom_control_attr(node,attr,NULL),property,allowed);}
static bool heading_align_hint(Aster *a,HtmlBuffer *s,const AsterNode *n)
{
    AsterStringView v=dom_control_attr(n,"align",NULL);
    if(keyword_matches(v,"middle",6))
        return hint_value(a,s,"text-align",(AsterStringView){"center",6},"");
    while(v.length && html_space((unsigned char)v.data[0])){++v.data;--v.length;}
    while(v.length && html_space((unsigned char)v.data[v.length-1]))--v.length;
    return keyword_value_hint(a,s,v,"text-align","left center right justify start end match-parent inherit initial unset revert revert-layer");
}
static bool background_hint(Aster *a,HtmlBuffer *s,const AsterNode *n)
{
    AsterStringView v=dom_control_attr(n,"bgcolor",NULL);
    if(!v.length)return true;
    bool hash=v.data[0]=='#';
    for(size_t i=hash;i<v.length;++i){
        int c=html_lower((unsigned char)v.data[i]);
        if(!(c>='a' && c<=(hash?'f':'z')) && !(hash && c>='0' && c<='9'))return true;
    }
    return hint_value(a,s,"background-color",v,"");
}
static AsterStatus html_hints(CssDocumentStyle *d,AsterNode *node,NodeStyle *data)
{
    bool heading=dom_html_heading(node),image=dom_is(node,"img") || dom_image_input(node);
#if ENABLE_IFRAME
    bool iframe=dom_is(node,"iframe");
    if(!heading && !image && !iframe && !dom_name_in(node,"table thead tbody tfoot tr td th col colgroup"))return ASTER_OK;
#else
    if(!heading && !image && !dom_name_in(node,"table thead tbody tfoot tr td th col colgroup"))return ASTER_OK;
#endif
    HtmlBuffer source={0};Aster *a=d->owner;bool ok=true;
#if ENABLE_IFRAME
    if(iframe){
        ok=dimension_hint(a,&source,node,"width","width",true);
        if(ok)ok=dimension_hint(a,&source,node,"height","height",true);
        if(ok){
            bool has_fb=false;
            AsterStringView fb=aster_node_attribute(node,"frameborder",&has_fb);
            if(has_fb && fb.length==1 && fb.data[0]=='0')
                ok=html_buffer_append(a,&source,"border:0;",9);
        }
    } else
#endif
    if(image || dom_name_in(node,"table td th col colgroup")){
        AsterNode *dimensions=image?dom_image_dimensions(node):node;
        ok=dimension_hint(a,&source,dimensions,"width","width",true);
        if(ok && !dom_name_in(node,"col colgroup"))ok=dimension_hint(a,&source,dimensions,"height","height",true);
    }
    if(heading){
        ok=heading_align_hint(a,&source,node);
    }else if(!image){
        if(ok)ok=background_hint(a,&source,node);
        if(ok && dom_is(node,"table"))ok=dimension_hint(a,&source,node,"cellspacing","border-spacing",false);
        else if(ok && !dom_name_in(node,"col colgroup")){
            ok=keyword_hint(a,&source,node,"align","text-align","left center right justify") &&
               keyword_hint(a,&source,node,"valign","vertical-align","top middle bottom baseline");
        }
        if(ok && dom_name_in(node,"td th")){
            const AsterNode *table=node->parent;
            while(table && !dom_is(table,"table"))table=table->parent;
            if(table)ok=dimension_hint(a,&source,table,"cellpadding","padding",false);
        }
    }
    AsterStatus status=ok?ASTER_OK:ASTER_NOMEM;
    if(status==ASTER_OK && (source.length || data->source.sheet))status=replace_sheet(d,&data->source.sheet,&data->sheet_source,(AsterStringView){html_string(&source),source.length},true);
    html_buffer_free(d->owner,&source);
    if(status==ASTER_OK && data->source.sheet)status=css_cascade_apply(d->cascade,CSS_ORIGIN_AUTHOR,&data->source.sheet->syntax,data->source.sheet->declarations,data->source.sheet->declaration_count,0,false);
    return status;
}
#if SVG_ENABLE
static void svg_hints_cache_clear(CssDocumentStyle *d)
{
    for(size_t i=0;i<32;++i){
        css_sheet_destroy(d->svg_hints_cache[i].sheet);
        d->svg_hints_cache[i].sheet=NULL;
        html_buffer_free(d->owner,&d->svg_hints_cache[i].key);
        d->svg_hints_cache[i].hash=0;
    }
}
static AsterStatus svg_defaults(CssDocumentStyle *d,AsterNode *node,bool instance)
{
    if(node->ns!=ASTER_NS_SVG)return ASTER_OK;
    if(!d->svg_ua){static const char defaults[]="transform-origin:0 0;overflow:hidden;display:none!important";
        AsterStatus status=css_declarations_parse(d->owner,defaults,sizeof(defaults)-1,&d->svg_ua);if(status!=ASTER_OK)return status;}
    /* Fixed 3-declaration sheet: [0]=transform-origin, [1]=overflow, [2]=display. */
    for(size_t i=0;i<d->svg_ua->declaration_count;++i){
        bool apply=i==0?(!svg_outer(node) || instance):i==2?svg_definition(node):(svg_element(node,"svg") || svg_element(node,"symbol"));
        if(!apply)continue;
        AsterStatus status=css_cascade_apply(d->cascade,CSS_ORIGIN_UA,&d->svg_ua->syntax,d->svg_ua->declarations+i,1,0,false);
        if(status!=ASTER_OK)return status;
    }
    return ASTER_OK;
}
static uint64_t svg_hint_hash(const char *s,size_t n)
{
    uint64_t h=UINT64_C(14695981039346656037);
    for(size_t i=0;i<n;++i){h^=(unsigned char)s[i];h*=UINT64_C(1099511628211);}
    return h;
}
static AsterStatus svg_presentation_hints(CssDocumentStyle *d,AsterNode *node)
{
    if(node->ns!=ASTER_NS_SVG || svg_element(node,"style"))return ASTER_OK;
    HtmlBuffer source={0};AsterStatus status=svg_presentation_source(d->owner,node,&source);
    if(status!=ASTER_OK || !source.length){html_buffer_free(d->owner,&source);return status;}
    AsterStringView text={html_string(&source),source.length};
    uint64_t h=svg_hint_hash(text.data,text.length);
    SvgHintCacheEntry *slot=&d->svg_hints_cache[h&31u];
    CssSheet *sheet=NULL;
    if(slot->sheet && slot->hash==h && same(&slot->key,text)){
        sheet=slot->sheet;
    }else{
        status=css_declarations_parse(d->owner,text.data,text.length,&sheet);
        if(status==ASTER_OK){
            HtmlBuffer saved={0};
            if(!html_buffer_append(d->owner,&saved,text.data,text.length)){
                css_sheet_destroy(sheet);html_buffer_free(d->owner,&source);return ASTER_NOMEM;
            }
            css_sheet_destroy(slot->sheet);html_buffer_free(d->owner,&slot->key);
            slot->hash=h;slot->key=saved;slot->sheet=sheet;
        }
    }
    html_buffer_free(d->owner,&source);
    if(status==ASTER_OK && sheet)
        status=css_cascade_apply(d->cascade,CSS_ORIGIN_AUTHOR,&sheet->syntax,sheet->declarations,sheet->declaration_count,0,false);
    return status;
}
static AsterStatus svg_hints(CssDocumentStyle *d,AsterNode *node,NodeStyle *data)
{
    (void)data;
    if(node->ns!=ASTER_NS_SVG)return ASTER_OK;
    AsterStatus status=svg_defaults(d,node,false);if(status!=ASTER_OK)return status;
    return svg_presentation_hints(d,node);
}
#endif
static AsterStatus source_sheet(CssDocumentStyle *d,CssShadowStyles *scope,AsterNode *node)
{
    AsterStringView type=aster_node_attribute(node,"type",NULL),media=aster_node_attribute(node,"media",NULL);
    if (type.length) {
        size_t begin=0,end=0; while (begin<type.length && html_space((unsigned char)type.data[begin])) ++begin;
        end=begin; while (end<type.length && type.data[end]!=';') ++end;
        while (end>begin && html_space((unsigned char)type.data[end-1])) --end;
        if (end-begin!=8) return ASTER_OK;
        for (size_t i=0;i<8;++i) if (html_lower((unsigned char)type.data[begin+i])!=(unsigned char)"text/css"[i]) return ASTER_OK;
    }
    bool alternate=false;
    if (dom_is(node,"link")) {
        bool disabled=false; aster_node_attribute(node,"disabled",&disabled);
        alternate=rel_has(node,"alternate");
        if (disabled || (alternate && !aster_node_attribute(node,"title",NULL).length)) return ASTER_OK;
    }
    bool matches=true;
    if (media.length) {
        CssSyntax syntax; AsterStatus status=css_tokenize(d->owner,media.data,media.length,false,&syntax);
        matches=status==ASTER_OK && css_media_matches(&syntax,(CssRange){0,(uint32_t)syntax.count-1},&d->environment);
        css_syntax_destroy(&syntax); if (status!=ASTER_OK) return status;
    }
    NodeStyle *data; AsterStatus status=entry(d,node,&data); if (status!=ASTER_OK) return status;
    if (style_element(node)) {
        HtmlBuffer source={0};
        for (AsterNode *n=node->first;n;n=next(n,node)) if ((n->type==ASTER_NODE_TEXT || n->type==ASTER_NODE_CDATA) && !html_buffer_append(d->owner,&source,html_string(&n->data),n->data.length)) { status=ASTER_NOMEM; break; }
        if (status==ASTER_OK) status=css_inline_sheet(d,node,data,(AsterStringView){html_string(&source),source.length},matches);
        html_buffer_free(d->owner,&source);
    } else status=css_link_sheet(d,node,data,matches);
    if (status!=ASTER_OK || !data->source.sheet) return status;
    if(scope->collect_owners){
        if(scope->owner_count==scope->owner_capacity){
            size_t cap=scope->owner_capacity?scope->owner_capacity*2:8;
            if(cap<=scope->owner_count || cap>SIZE_MAX/sizeof(*scope->owners))return ASTER_LIMIT;
            AsterNode **owners=aster_reallocate(d->owner,scope->owners,cap*sizeof(*owners));
            if(!owners)return ASTER_NOMEM;
            scope->owners=owners;scope->owner_capacity=cap;
        }
        scope->owners[scope->owner_count++]=node;
    }
    if(data->association){
        CssConstructed *s=data->association;
        matches=!s->disabled && (!s->media.count || css_media_matches(&s->media,(CssRange){0,(uint32_t)s->media.count-1},&d->environment));
    }
    if(!matches || alternate)return ASTER_OK;
    css_document_append_source(scope,&data->source);
    return ASTER_OK;
}
void css_document_append_source(CssShadowStyles *scope,CssSource *source)
{
    source->next=NULL;
    if(scope->last)scope->last->next=source;else scope->first=source;
    scope->last=source;
}

static AsterStatus gather(CssDocumentStyle *d,AsterNode *root)
{
    CssShadowStyles *scope=root->shadow?root->shadow->styles:&d->sheet_scope;
    if(scope){scope->first=scope->last=NULL;scope->owner_count=0;}
    for(AsterNode *n=root->first;n;n=next(n,root)){
        if(!style_element(n) && !(dom_is(n,"link") && rel_has(n,"stylesheet")))continue;
        if(!scope && !(scope=css_shadow_styles(d->document,root->shadow)))return ASTER_NOMEM;
        AsterStatus st=source_sheet(d,scope,n);
        if(st!=ASTER_OK)return st;
    }
    if(!scope)return ASTER_OK;
    css_adopt_append_sources(d,scope);
    return css_layers_build(d,scope);
}
typedef struct { uint64_t observed; bool siblings,class_attr,style_attr,rel_style_attr,rel_empty,has_has,tree_structural,has_custom_keyframes; } SheetFacts;
static AsterStatus collect_sheet_facts(CssSheet *sheet,void *opaque)
{
    SheetFacts *f=opaque;
    f->observed|=sheet->observed_attributes;
    f->siblings|=sheet->sibling_selectors;
    f->has_custom_keyframes|=sheet->has_custom_keyframes;
    CssInvalidationSet *inv=css_sheet_invalidation(sheet);
    if(inv){
        f->class_attr|=inv->has_class_attr_selector;
        f->style_attr|=inv->has_style_attr_selector;
        f->rel_style_attr|=inv->has_rel_style_attr;
        f->rel_empty|=inv->has_rel_empty;
        f->has_has|=inv->has_has_selector;
        f->tree_structural|=inv->has_tree_structural_selector;
    }else{
        f->rel_style_attr=true;
        f->rel_empty=true;
        f->has_has=true;
        f->tree_structural=true;
    }
    return ASTER_OK;
}
static void collect_scope_facts(CssDocumentStyle *d,const CssShadowStyles *scope,SheetFacts *f)
{
    if(!scope)return;
    for(CssSource *s=scope->first;s;s=s->next)
        (void)css_sheet_visit(s->sheet,&d->environment,collect_sheet_facts,f);
}
AsterStatus css_document_sources(CssDocumentStyle *d)
{
    if(d->source_revision==d->document->sheet_changes+1)return ASTER_OK;
    ++d->source_generation;
    AsterNode *doc=d->document->root;
    AsterStatus st=gather(d,doc);
    if(d->document->shadow_count)
        for(AsterNode *n=doc;st==ASTER_OK && n;n=dom_including_next(n,doc))
            if(dom_shadow_host(n))st=gather(d,n);
    if(st==ASTER_OK){
        css_link_sweep(d);
        SheetFacts facts={.observed=d->ua->observed_attributes|d->html_direction->observed_attributes,.siblings=d->ua&&d->ua->sibling_selectors};
        (void)collect_sheet_facts(d->ua,&facts);
        (void)collect_sheet_facts(d->html_direction,&facts);
        facts.tree_structural=false;
        collect_scope_facts(d,&d->sheet_scope,&facts);
        if(d->document->shadow_count)
            for(AsterNode *n=doc;n;n=dom_including_next(n,doc))
                if(dom_shadow_host(n))collect_scope_facts(d,n->shadow->styles,&facts);
        if(d->observed_ready && (facts.observed & ~d->observed_attributes))++d->reuse_epoch;
        d->observed_attributes=facts.observed;
        d->sibling_selectors=facts.siblings;
        d->inv_has_class_attr=facts.class_attr;
        d->inv_has_style_attr=facts.style_attr;
        d->inv_has_rel_style=facts.rel_style_attr;
        d->inv_has_rel_empty=facts.rel_empty;
        d->inv_has_has=facts.has_has;
        d->inv_has_tree_structural=facts.tree_structural;
        d->has_custom_keyframes=facts.has_custom_keyframes;
        d->observed_ready=true;
        d->source_revision=d->document->sheet_changes+1;
    }
    return st;
}
/* Materialize tree-order entries only for scopes actually inspected via CSSOM. */
AsterStatus css_sheet_catalog(AsterNode *root,AsterNode ***items,size_t *count)
{
    *items=NULL;*count=0;
    if(dom_shadow_host(root)){
        AsterNode *n=root;
        while(n->parent || dom_shadow_host(n))n=n->parent?n->parent:dom_shadow_host(n);
        if(n!=root->document->root)return ASTER_OK;
    }
    CssDocumentStyle *d;AsterStatus st=css_document_style_acquire(root->document,&d);
    if(st!=ASTER_OK)return st;
    CssShadowStyles *scope=css_shadow_styles(d->document,root->shadow);
    if(!scope)return ASTER_NOMEM;
    if(!scope->collect_owners){scope->collect_owners=true;d->source_revision=0;}
    st=css_document_sources(d);
    if(st==ASTER_OK){*items=scope->owners;*count=scope->owner_count;}
    return st;
}
void css_sheet_disassociate(NodeStyle *entry)
{
    if(!entry->association)return;
    --((CssDocumentStyle *)entry->node->document->style)->associated_count;
    entry->association->owner_node=NULL;
    css_constructed_release(entry->association);entry->association=NULL;
}
AsterStatus css_sheet_associate(AsterNode *node,CssConstructed **out)
{
    NodeStyle *entry=node->style_data;
    if(entry->association){*out=entry->association;return ASTER_OK;}
    AsterDocument *doc=node->document;
    CssConstructed *s=aster_allocate(doc->owner,sizeof(*s));
    if(!s)return ASTER_NOMEM;
    *s=(CssConstructed){.document=doc,.references=1,.associated=true,.opaque=entry->sheet_opaque,
                       .owner_node=node,.parsed=entry->source.sheet};
    css_sheet_retain(s->parsed);
    AsterStringView title=aster_node_attribute(node,"title",NULL),media=aster_node_attribute(node,"media",NULL);
    AsterStatus st=media.length?css_tokenize(doc->owner,media.data,media.length,false,&s->media):ASTER_OK;
    if(st==ASTER_OK && title.length && !html_buffer_append(doc->owner,&s->title,title.data,title.length))st=ASTER_NOMEM;
    if(st==ASTER_OK && dom_is(node,"link")){
        /* The loader stores package paths relative to the application root. */
        st=dom_address_resolve(doc,"file:///",html_string(&s->parsed->base),true,&s->href);
    }
    if(st!=ASTER_OK){css_constructed_release(s);return st;}
    ++((CssDocumentStyle *)doc->style)->associated_count;
    entry->association=s;*out=s;return ASTER_OK;
}
static CssSource *element_sources(CssDocumentStyle *d,const AsterNode *n,AsterNode **host)
{
    if(d->document->shadow_count){
        while(n && n->parent)n=n->parent;
        if(dom_shadow_host(n)){
            if(host)*host=dom_shadow_host(n);
            return n->shadow->styles?n->shadow->styles->first:NULL;
        }
    }
    return d->sheet_scope.first;
}
CssSource *css_element_sources(CssDocumentStyle *d,const AsterNode *n)
{ return element_sources(d,n,NULL); }
static void release_scope(CssDocumentStyle *d,AsterNode *n)
{
    if(n->type==ASTER_NODE_FRAGMENT && n->shadow && n->shadow->styles){
        css_adopt_clear(d,n->shadow->styles);aster_free(d->owner,n->shadow->styles);n->shadow->styles=NULL;
    }
}
AsterStatus css_document_resources_update(AsterDocument *document)
{
    if(!document)return ASTER_INVALID;
    if(document->owner->closed)return ASTER_CLOSED;
    if(document->script_created || document->inert_template)return ASTER_OK;
    CssDocumentStyle *styles=document->style;
    if(!styles){
        AsterNode *root=document->root;bool found=false;
        for(AsterNode *n=root->first;n;n=next(n,root))if(style_element(n) || (dom_is(n,"link") && rel_has(n,"stylesheet"))){found=true;break;}
        if(!found)return ASTER_OK;
        AsterStatus status=css_document_style_acquire(document,&styles);if(status!=ASTER_OK)return status;
    }
    return css_document_sources(styles);
}
typedef struct {CssDocumentStyle *styles;CssFontFaceVisitor visit;void *context;const CssLayerBinding *layers;} FontVisit;
static AsterStatus font_faces(CssSheet *sheet,void *opaque)
{
    FontVisit *v=opaque;
    css_sheet_evaluate_conditions(sheet,&v->styles->environment);
    for(uint32_t i=0;i<sheet->rule_count;++i){
        const CssRule *rule=&sheet->rules[i];
        if(rule->kind!=CSS_FONT_FACE_RULE || rule->excluded_by_group)continue;
        uint32_t layer=css_rule_enclosing_layer(sheet,rule);
        AsterStatus status=v->visit(sheet,i,css_layer_order(v->layers,sheet,layer),v->context);
        if(status!=ASTER_OK)return status;
    }
    return ASTER_OK;
}
AsterStatus css_document_font_faces(CssDocumentStyle *d,CssFontFaceVisitor visit,void *context)
{
    if(!d || !visit)return ASTER_INVALID;if(d->owner->closed)return ASTER_CLOSED;
    AsterStatus status=css_document_sources(d);FontVisit v={.styles=d,.visit=visit,.context=context};
    for(CssSource *node=d->sheet_scope.first;node && status==ASTER_OK;node=node->next){
        v.layers=node->layers;status=css_sheet_visit(node->sheet,&d->environment,font_faces,&v);
    }
    return status;
}
typedef struct {CssDocumentStyle *d;CssOrigin origin;AsterNode *node;CssPseudo pseudo;bool matched;AsterNode *host;
    CssAncestorFilter ancestors;
    uint64_t node_features;
    bool has_node_features;
    CssNodeKeys node_keys;
    bool has_node_keys;
    const CssPartTarget *parts;
    size_t part_count;
    bool parts_only;
    CssReuseScan *reuse;
    const CssLayerBinding *layers;
#if SVG_ENABLE
    const CssSelectorTree *tree;
#endif
} ApplySheet;
static unsigned first_rule_bit(uint64_t mask)
{
#if defined(__GNUC__) || defined(__clang__)
    return (unsigned)__builtin_ctzll(mask);
#else
    unsigned index=0;
    while(!(mask&1)){mask>>=1;++index;}
    return index;
#endif
}
static bool container_name_matches(const CssComputed *style,AsterStringView want)
{
    if(!want.length)return true;
    const CssComputedValue *v=css_sparse_value(style,CSS_CONTAINER_NAME);
    if(v->kind!=CSS_COMPUTED_TEXT)return false;
    const char *p=v->data.text->data,*end=p+v->data.text->length;
    while(p<end){
        while(p<end && *p==' ')++p;
        const char *word=p;
        while(p<end && *p!=' ')++p;
        if((size_t)(p-word)==want.length && !memcmp(word,want.data,want.length))return true;
    }
    return false;
}
static bool container_rules_match(const CssDocumentStyle *d,const CssSheet *sheet,const CssRule *rule,const AsterNode *node)
{
    for(uint32_t g=rule->parent;g!=UINT32_MAX;g=sheet->rules[g].parent){
        if(sheet->rules[g].kind!=CSS_CONTAINER_RULE)continue;
        AsterStringView want={0}; CssRange cond={0};
        if(!css_container_parse_prelude(&sheet->syntax,sheet->rules[g].prelude,&want,&cond))return false;
        const AsterNode *anc=dom_flat_parent((AsterNode *)node);
        bool matched=false;
        for(;anc;anc=dom_flat_parent((AsterNode *)anc)){
            const NodeStyle *st=anc->style_data;
            if(!st || !st->computed)continue;
            const CssComputedValue *ct=css_sparse_value(st->computed,CSS_CONTAINER_TYPE);
            if(ct->kind!=CSS_COMPUTED_KEYWORD || ct->keyword==0)continue;
            if(!container_name_matches(st->computed,want))continue;
            if(!st->container_valid)return false;
            matched=css_container_matches(&sheet->syntax,cond,st->container_width,st->container_height,ct->keyword==1,&d->environment);
            break;
        }
        if(!matched)return false;
    }
    return true;
}
bool css_document_has_containers(const CssDocumentStyle *d)
{ return d && d->has_containers; }
bool css_document_container_update(CssDocumentStyle *d,AsterNode *node,double width,double height)
{
    if(!d || !node || !node->style_data)return false;
    NodeStyle *s=node->style_data;
    bool has_block=s->computed && css_sparse_value(s->computed,CSS_CONTAINER_TYPE)->keyword==1;
    float w=(float)width,h=has_block?(float)height:0.0f;
    if(s->container_valid && s->container_width==w && (!has_block || s->container_height==h))return false;
    s->container_width=w;if(has_block)s->container_height=h;s->container_valid=1;
    ++d->reuse_epoch;
    return true;
}
static void seed_descendant_classes(const CssDocumentStyle *d,NodeStyle *data,const AsterNode *n)
{
    if(data->descendant_classes_gen==d->class_generation)return;
    const AsterNode *lp=n->parent;
    if(!lp || lp->type!=ASTER_NODE_ELEMENT){
        memset(data->descendant_classes,0,sizeof(data->descendant_classes));
    }else if(lp->style_data && ((NodeStyle *)lp->style_data)->descendant_classes_gen==d->class_generation){
        memcpy(data->descendant_classes,((NodeStyle *)lp->style_data)->descendant_classes,sizeof(data->descendant_classes));
    }else{
        return;
    }
    AsterStringView cls=aster_node_attribute(n,"class",NULL);
    const char *s=cls.data;size_t len=cls.length;
    for(size_t at=0;at<len;){
        while(at<len && html_space((unsigned char)s[at]))++at;
        size_t start=at;
        while(at<len && !html_space((unsigned char)s[at]))++at;
        if(at>start){
            uint8_t bit=css_ancestor_class_bit((AsterStringView){s+start,at-start});
            data->descendant_classes[bit/64]|=UINT64_C(1)<<(bit%64);
        }
    }
    data->descendant_classes_gen=d->class_generation;
}
static inline AsterStatus apply_rule_at(CssSheet *sheet,ApplySheet *request,size_t i,
                                        unsigned pseudo_bit,bool indexed,CssInputReads *reads)
{
    CssDocumentStyle *d=request->d;CssOrigin origin=request->origin;AsterNode *node=request->node;
    CssRule *rule=&sheet->rules[i];
    if(!indexed && pseudo_bit && !(rule->selector->pseudo_mask&pseudo_bit))return ASTER_OK;
    if(rule->excluded_by_group || (request->parts_only && !rule->selector->has_parts))return ASTER_OK;
    if(sheet->has_containers && !container_rules_match(d,sheet,rule,node))return ASTER_OK;
    uint64_t specificity;
    if(!request->pseudo && node->style_data){
        NodeStyle *entry=node->style_data;
        if(rule->local_effect_only)entry->background_states|=rule->selector->subject_states;
        else entry->other_states|=rule->selector->subject_states;
    }
    const struct CssSelectorTree *tree=NULL;
#if SVG_ENABLE
    tree=request->tree;
#endif
    if(!tree && request->reuse && request->reuse->probe && request->reuse->same_document &&
       !rule->selector->interaction_sensitive && css_reuse_sheet_known(request->reuse,sheet)){
        if(!css_reuse_static_match(request->reuse,sheet,(uint32_t)i,origin,&specificity))return ASTER_OK;
    }else{
        AsterStatus status=ASTER_OK;
        /* Shadow and SVG instance selectors can traverse different parents. */
        if(!tree && !request->part_count && !request->host &&
           !css_selector_may_match_ancestors(rule->selector,node,&request->ancestors))return ASTER_OK;
        specificity=0;
        CssInputReads rule_reads={0};
        CssInputReads *target_reads=(!request->pseudo && node->style_data && rule->selector->subject_states &&
            (rule->has_bg_color || rule->has_box_shadow)) ? &rule_reads : reads;
        bool matched=!request->parts_only && css_rule_specificity(rule->selector,node,&d->selectors,request->host,tree,
                                          request->pseudo,d->validity_memo,target_reads,&specificity,&status);
        if(rule->selector->has_parts)for(size_t j=0;j<request->part_count && status==ASTER_OK;++j){
            uint64_t weight;
            if(css_part_specificity(rule->selector,&request->parts[j],&d->selectors,request->host,
                                    request->pseudo,d->validity_memo,target_reads,&weight,&status)){
                if(!matched || weight>specificity)specificity=weight;
                matched=true;
            }
        }
        if(target_reads==&rule_reads){
            if(reads){
                reads->own|=rule_reads.own;
                reads->external|=rule_reads.external;
                reads->values|=rule_reads.values;
            }
            uint8_t hit=(uint8_t)(rule_reads.own & rule->selector->subject_states);
            if(hit){
                NodeStyle *entry=node->style_data;
                if(rule->has_bg_color)entry->bg_color_states|=hit;
                if(rule->has_box_shadow){
                    entry->shadow_states|=hit;
                    if(rule->has_inset_shadow)entry->shadow_states|=0x40u;
                    if(rule->has_outset_shadow)entry->shadow_states|=0x80u;
                }
            }
        }
        if(status!=ASTER_OK)return status;
        if(!matched)return ASTER_OK;
    }
    request->matched=true;
    uint32_t order=css_layer_order(request->layers,sheet,css_rule_enclosing_layer(sheet,rule));
    if(request->reuse){
        AsterStatus status=css_reuse_match(request->reuse,sheet,(uint32_t)i,origin,order,specificity);
        if(status!=ASTER_OK)return status;
        if(request->reuse->probe)return ASTER_OK;
    }
    css_cascade_layer(d->cascade,order);
    AsterStatus status=css_cascade_apply_rule(d->cascade,origin,sheet,rule,specificity);
    css_cascade_layer(d->cascade,UINT32_MAX);
    return status;
}
static AsterStatus apply_one(CssSheet *sheet,void *context)
{
    ApplySheet *request=context;CssDocumentStyle *d=request->d;AsterNode *node=request->node;
    if(request->parts_only && !sheet->has_parts)return ASTER_OK;
    if(sheet->has_containers)d->has_containers=true;
    d->relational_attributes|=sheet->relational_attributes;
    /* ::selection is styled on demand and may have no recorded reads yet. */
    d->selection_states|=sheet->selection_states;
    d->style_attribute_siblings|=sheet->style_attribute_siblings;
    if(!request->pseudo)d->pseudo_mask|=sheet->pseudo_mask;
    unsigned pseudo_bit=request->pseudo?1u<<request->pseudo:0;
    if(pseudo_bit && !(sheet->pseudo_mask&pseudo_bit))return ASTER_OK;
    css_sheet_evaluate_conditions(sheet,&d->environment);
    NodeStyle *origin_style=node->style_data;
    CssInputReads *reads=d->busy && origin_style && request->pseudo!=CSS_PSEUDO_SELECTION
        ? &origin_style->input_reads : NULL;
    if(!request->ancestors.ready && !request->host && !request->part_count
#if SVG_ENABLE
       && !request->tree
#endif
       ){
        AsterNode *lp=node->parent;
        if(!lp || lp->type!=ASTER_NODE_ELEMENT){
            memset(request->ancestors.classes,0,sizeof(request->ancestors.classes));
            request->ancestors.ready=true;
        }else if(lp->style_data && ((NodeStyle *)lp->style_data)->descendant_classes_gen==d->class_generation){
            memcpy(request->ancestors.classes,((NodeStyle *)lp->style_data)->descendant_classes,sizeof(request->ancestors.classes));
            request->ancestors.ready=true;
        }
    }
    if(!request->parts_only && !request->part_count){
        if(!request->has_node_keys){
            css_node_keys_collect(node,&request->node_keys);
            request->has_node_keys=true;
        }
        uint16_t map_rules[512];
        size_t map_count=0;
        if(css_rule_map_collect(sheet,&request->node_keys,request->pseudo,map_rules,512,&map_count)){
            for(size_t m=0;m<map_count;++m){
                AsterStatus st=apply_rule_at(sheet,request,map_rules[m],pseudo_bit,false,reads);
                if(st!=ASTER_OK)return st;
            }
            return ASTER_OK;
        }
    }
    uint64_t features=0;
    if(!request->parts_only){
        if(!request->has_node_features){
            request->node_features=css_selector_node_features(node);
            request->has_node_features=true;
        }
        features=request->node_features;
    }
    if(sheet->has_parts)for(size_t i=0;i<request->part_count;++i)
        features|=css_selector_node_features(request->parts[i].origin);
    bool indexed=pseudo_bit && sheet->pseudo_blocks;
    for(size_t first=0;first<sheet->rule_count;first+=64){
        uint64_t subset=indexed?sheet->pseudo_blocks[first/64].rules[request->pseudo-1]:UINT64_MAX;
        uint64_t candidates=css_rule_candidates(sheet,first,features,subset);
        while(candidates){
            size_t i=first+first_rule_bit(candidates);
            candidates&=candidates-1;
            AsterStatus st=apply_rule_at(sheet,request,i,pseudo_bit,indexed,reads);
            if(st!=ASTER_OK)return st;
        }
    }
    return ASTER_OK;
}
static AsterStatus apply_user_agent(ApplySheet *request)
{
    CssDocumentStyle *d=request->d;
    AsterStatus status=css_sheet_visit(d->ua,&d->environment,apply_one,request);
    AsterNode *n=request->node;
    if(status!=ASTER_OK || request->pseudo || n->ns!=ASTER_NS_HTML)return status;
    if(dom_is(n,"slot") && dom_is(dom_shadow_host(n->parent),"details") && n==n->parent->last){
        bool closed=dom_details_closed_content(n);
        CssSheet **sheet=&d->details_slot[closed];
        if(!*sheet){
            const char *css=closed?"slot{display:flow-root;height:0;overflow:clip;position:relative}":"slot{display:block}";
            status=css_sheet_parse(d->owner,css,strlen(css),sheet);
            if(status!=ASTER_OK)return status;
        }
        return css_sheet_visit(*sheet,&d->environment,apply_one,request);
    }
    bool present=false;
    dom_control_attr(n,"dir",&present);
    if(!present && !dom_name_in(n,"bdi input"))return status;
    return css_sheet_visit(d->html_direction,&d->environment,apply_one,request);
}
static bool source_shadowed_by_later(const CssSource *s)
{
    if(!s || !s->sheet || s->layers || s->sheet->has_layers || s->sheet->import_count)return false;
    for(const CssSource *later=s->next;later;later=later->next){
        if(later->sheet==s->sheet && !later->layers && !later->sheet->has_layers)return true;
    }
    return false;
}
static AsterStatus apply_source(CssSource *source,ApplySheet *request)
{
    if(source_shadowed_by_later(source))return ASTER_OK;
    request->layers=source->layers;
    return css_sheet_visit(source->sheet,&request->d->environment,apply_one,request);
}
static AsterStatus apply_tree_rules(ApplySheet *request)
{
    request->host=NULL;
    CssSource *first=element_sources(request->d,request->node,&request->host);
    AsterNode *node=request->node;
    AsterStringView names=request->host?aster_node_attribute(node,"part",NULL):(AsterStringView){0};
    if(!names.length){
        for(CssSource *sheet=first;sheet;sheet=sheet->next){
            AsterStatus st=apply_source(sheet,request);
            if(st!=ASTER_OK)return st;
        }
        return ASTER_OK;
    }
    /* In each scope compare ordinary and part branches in the original rule
     * order. The enclosing host may also address its own exposed names with
     * :host::part(). Forwarding determines whether a further scope is visited. */
    int32_t depth=0;
    CssPartTarget prior={0};
    HtmlBuffer owned={0},retired={0};
    AsterStatus status=ASTER_OK;
    for(;;){
        CssPartTarget parts[2];
        size_t count=0;
        if(prior.origin)parts[count++]=prior;
        AsterNode *host=request->host;
        if(host && names.length)parts[count++]=(CssPartTarget){host,node,names};
        request->parts=parts;request->part_count=count;request->parts_only=depth<0;
        css_cascade_context(request->d->cascade,depth);
        for(CssSource *sheet=first;sheet && status==ASTER_OK;sheet=sheet->next)status=apply_source(sheet,request);
        if(status!=ASTER_OK || !host || !names.length)break;
        prior=(CssPartTarget){host,node,names};
        request->host=NULL;
        first=element_sources(request->d,host,&request->host);
        HtmlBuffer next={0};
        if(request->host)
            status=css_forward_part_names(request->d->owner,names,aster_node_attribute(host,"exportparts",NULL),&next);
        /* prior.names is needed for one more scope. Keep the previous buffer
         * alive until that scope has collected all matching rules. */
        html_buffer_free(request->d->owner,&retired);
        retired=owned;owned=next;
        names=(AsterStringView){owned.data,owned.length};
        if(status!=ASTER_OK)break;
        if(depth==INT32_MIN){status=ASTER_LIMIT;break;}
        --depth;
    }
    html_buffer_free(request->d->owner,&retired);
    html_buffer_free(request->d->owner,&owned);
    request->parts=NULL;request->part_count=0;request->parts_only=false;
    css_cascade_context(request->d->cascade,0);
    return status;
}
static AsterStatus apply_host_rules(ApplySheet *request)
{
    AsterNode *n=request->node;
    if(!dom_shadow_root(n) || !n->shadow->styles)return ASTER_OK;
    request->host=n;
    CssCascade *cascade=request->d->cascade;
    css_cascade_context(cascade,1);
    AsterStatus status=ASTER_OK;
    for(CssSource *sheet=n->shadow->styles->first;sheet && status==ASTER_OK;sheet=sheet->next)
        status=apply_source(sheet,request);
    css_cascade_context(cascade,0);
    return status;
}
static AsterStatus apply_reuse(CssDocumentStyle *d,CssOrigin origin,AsterNode *node,CssReuseScan *scan)
{
    ApplySheet request={.d=d,.origin=origin,.node=node,.reuse=scan};
    if(origin==CSS_ORIGIN_UA)return apply_user_agent(&request);
    return apply_tree_rules(&request);
}
#if SVG_ENABLE
static AsterStatus svg_local_style(CssDocumentStyle *d,AsterNode *node,const CssSelectorTree *tree,
    const CssComputed *parent,const CssComputed *root,bool query,CssComputed **out)
{
    if(out)*out=NULL;
    if(!d || !node || !out || node->document!=d->document || node->type!=ASTER_NODE_ELEMENT ||
        (!query && (!tree || !parent || node->ns!=ASTER_NS_SVG)))return ASTER_INVALID;
    if(d->owner->closed)return ASTER_CLOSED;
    if(d->busy || css_document_style_needs_update(d))return ASTER_BUSY;
    NodeStyle *data=node->style_data;
    if(!query && (!data || data->generation!=d->generation))return ASTER_NOT_FOUND;
    unsigned pseudo_mask=d->pseudo_mask;
    d->busy=true;AsterStatus status=ASTER_OK;
    if(query){status=entry(d,node,&data);
        const CssDeclarationBlock *block=NULL;
        if(status==ASTER_OK && (inline_source(node).length || data->inline_block))status=css_document_inline(d,node,&block);}
    css_cascade_reset(d->cascade);
    ApplySheet request={.d=d,.origin=CSS_ORIGIN_UA,.node=node,.tree=tree};
    if(status==ASTER_OK)status=apply_user_agent(&request);
    css_cascade_layer(d->cascade,0);
    if(status==ASTER_OK)status=svg_presentation_hints(d,node);
    if(status==ASTER_OK)status=svg_defaults(d,node,tree!=NULL);
    css_cascade_layer(d->cascade,UINT32_MAX);
    request.origin=CSS_ORIGIN_AUTHOR;
    for(CssSource *sheet=css_element_sources(d,node);sheet && status==ASTER_OK;sheet=sheet->next)
        status=apply_source(sheet,&request);
    if(status==ASTER_OK && data->inline_block)status=css_block_apply(data->inline_block,d->cascade,CSS_ORIGIN_AUTHOR,0,true);
    CssCascadeResult *result=NULL;
    if(status==ASTER_OK)status=css_cascade_resolve_in_direction(d->cascade,parent?parent->variables:NULL,css_computed_rtl(parent),&result);
    CssComputeEnvironment env=d->environment;env.element=node;
    if(!root)for(AsterNode *n=d->document->root->first;n;n=n->next)if(n->type==ASTER_NODE_ELEMENT){
        NodeStyle *style=n->style_data;if(style && style->computed)root=style->computed;break;}
    if(root){env.root_style=root;env.root_font_size=root->values[CSS_FONT_SIZE].data.number;env.root_line_height=root->used_line_height;}
    if(status==ASTER_OK)status=css_computed_create(d->owner,result,parent?parent:query?d->initial:NULL,d->initial,&env,out);
    if(status==ASTER_OK && tree && node==tree->root && svg_element(node,"symbol"))
        css_computed_mutable_values(*out)[CSS_DISPLAY]=d->initial->values[CSS_DISPLAY];
    css_cascade_result_destroy(result);css_cascade_trim(d->cascade);svg_hints_cache_clear(d);if(query)d->pseudo_mask=pseudo_mask;d->busy=false;return status;
}
AsterStatus svg_instance_style(CssDocumentStyle *d,AsterNode *node,const CssSelectorTree *tree,const CssComputed *parent,CssComputed **out)
{return svg_local_style(d,node,tree,parent,NULL,false,out);}
AsterStatus svg_query_style(CssDocumentStyle *d,AsterNode *node,const CssSelectorTree *tree,
    const CssComputed *parent,const CssComputed *root,CssComputed **out)
{return svg_local_style(d,node,tree,parent,root,true,out);}

#endif
uint64_t css_document_geometry_revision(const CssDocumentStyle *d){return d?d->geometry_revision:0;}
bool css_document_geometry_stable(const CssDocumentStyle *d){return d && !d->animation_dirty;}
bool css_document_paint_fast_only(const CssDocumentStyle *d){return d && d->paint_fast_only;}
bool css_document_paint_z_changed(const CssDocumentStyle *d){return d && d->paint_z_changed;}
void css_document_paint_fast_reset(CssDocumentStyle *d){if(d){d->paint_fast_only=false;d->paint_z_changed=false;}}
uint64_t css_document_environment_revision(const CssDocumentStyle *d){return d?d->reuse_epoch:0;}
bool css_document_media_matches(const AsterDocument *document,const CssSyntax *query)
{
    const CssDocumentStyle *d=document->style;
    const CssComputeEnvironment empty={.scripting=document->script!=NULL};
    return css_media_matches(query,(CssRange){0,(uint32_t)query->count-1},d?&d->environment:&empty);
}
static bool local_paint_property(unsigned i)
{
    return (i>=CSS_OUTLINE_COLOR && i<=CSS_OUTLINE_OFFSET) || i==CSS_OBJECT_FIT || i==CSS_OBJECT_POSITION || i==CSS_COLOR || i==CSS_BOX_SHADOW || i==CSS_TEXT_SHADOW || i==CSS_OPACITY ||
        i==CSS_Z_INDEX || i==CSS_TRANSFORM || i==CSS_TRANSFORM_ORIGIN || i==CSS_POINTER_EVENTS || i==CSS_USER_SELECT || (i>=CSS_BACKGROUND_COLOR && i<=CSS_BACKGROUND_CLIP) ||
        (i>=CSS_BORDER_TOP_LEFT_RADIUS && i<=CSS_BORDER_BOTTOM_LEFT_RADIUS) ||
        (i>=CSS_BORDER_TOP_COLOR && i<=CSS_BORDER_LEFT_COLOR);
}
static bool local_paint_change(unsigned i,const CssComputedValue *a,const CssComputedValue *b)
{
    if(local_paint_property(i))return true;
    /* visibility: visible <-> hidden preserves layout; collapse can affect table sizing. */
    if(i==CSS_VISIBILITY)return a->keyword!=2 && b->keyword!=2;
    return false;
}
static bool same_geometry(const CssComputed *a,const CssComputed *b)
{
    if(!a || !b)return false;
    /* Transform/context presence is compared after the complete effect
     * cascade in document_motion.c, not against its intermediate base style. */
    if(!css_sparse_style_equal(a->sparse,b->sparse))return false;
    if(a->blockifies_children!=b->blockifies_children || a->inline_before_blockification!=b->inline_before_blockification ||
       a->used_line_height!=b->used_line_height || memcmp(&a->metrics,&b->metrics,sizeof(a->metrics)))return false;
#if SVG_ENABLE
    if(!svg_style_equal(a,b))return false;
#endif
    if(a->values==b->values)return true;
    for(unsigned i=0;i<CSS_CORE_PROPERTY_COUNT;++i){
        if(local_paint_change(i,&a->values[i],&b->values[i]))continue;
        if(!css_computed_value_equal(&a->values[i],&b->values[i]))return false;
    }
    return true;
}
static bool topology_preserving_geometry(const CssComputed *old,const CssComputed *next)
{
    if(!old || !next)return false;
    if(old->values[CSS_DISPLAY].keyword!=next->values[CSS_DISPLAY].keyword)return false;
    uint16_t op=old->values[CSS_POSITION].keyword,np=next->values[CSS_POSITION].keyword;
    if((op==CSS_POSITION_ABSOLUTE||op==CSS_POSITION_FIXED)!=(np==CSS_POSITION_ABSOLUTE||np==CSS_POSITION_FIXED))return false;
    if((op==CSS_POSITION_STICKY)!=(np==CSS_POSITION_STICKY))return false;
    if((old->values[CSS_FLOAT].keyword!=0)!=(next->values[CSS_FLOAT].keyword!=0))return false;
    if(old->values[CSS_CONTENT_VISIBILITY].keyword!=next->values[CSS_CONTENT_VISIBILITY].keyword)return false;
    if(old->values[CSS_OVERFLOW_X].keyword!=next->values[CSS_OVERFLOW_X].keyword ||
       old->values[CSS_OVERFLOW_Y].keyword!=next->values[CSS_OVERFLOW_Y].keyword)return false;
    if(!css_computed_value_equal(&old->values[CSS_CONTENT],&next->values[CSS_CONTENT]))return false;
    if(old->blockifies_children!=next->blockifies_children ||
       old->inline_before_blockification!=next->inline_before_blockification)return false;
    return true;
}
static CssMotionMask visible_currentcolor_mask(const CssComputed *s)
{
    CssMotionMask m = s->animation_currentcolor;
    if (!m) return 0;
    for (unsigned side = 0; side < 4; ++side) {
        CssMotionMask bit = (CssMotionMask)(1u << (4 + side));
        if ((m & bit) && !(s->values[CSS_BORDER_TOP_STYLE + side].keyword > 1 &&
                           s->values[CSS_BORDER_TOP_WIDTH + side].data.number > 0))
            m &= (CssMotionMask)~bit;
    }
    return m;
}
static bool transitions_transform(const CssComputed *s)
{
    if(!s || !s->motion)return false;
    CssTransitionParameters p={0};
    if(css_transition_match(s,CSS_TRANSFORM,&p) && (p.duration>0 || p.delay>0))return true;
    if(css_transition_match(s,CSS_TRANSLATE,&p) && (p.duration>0 || p.delay>0))return true;
    return false;
}
static bool style_hidden_by_opacity(const NodeStyle *n)
{
    for(const NodeStyle *p=n;p;p=p->style_parent){
        const CssComputed *s=p->computed;
        if(s && s->values[CSS_OPACITY].data.number<=0 && !(s->animation_active&1))return true;
    }
    return false;
}
static bool shadow_list_has_outset(const CssComputed *s)
{
    if(!s || s->values[CSS_BOX_SHADOW].kind!=CSS_COMPUTED_SHADOW)return false;
    const CssShadowList *list=s->values[CSS_BOX_SHADOW].data.shadow;
    if(!list)return false;
    for(size_t i=0;i<list->count;++i)if(!list->items[i].inset)return true;
    return false;
}
static bool paint_difference(CssDocumentStyle *d,NodeStyle *node,const CssComputed *old,const CssComputed *next)
{
    if(!old){d->paint_fast_only=false;return true;}
    bool notify=d->document->view_style_damage!=NULL;
    bool hidden_anc=style_hidden_by_opacity(node->style_parent);
    bool background_only=true;
    bool changed=false,fast_ok=!node->pseudo && (node->node->view_slot!=0 || node->node->ns==ASTER_NS_SVG),bg_grad=false,bg_dynamic=false,box_shadow=false,geom_only=false;
    unsigned scope=DOM_DAMAGE_PAINT;
    if(old->values!=next->values)
    for(unsigned i=0;i<CSS_CORE_PROPERTY_COUNT;++i) {
        if(css_computed_value_equal(&old->values[i],&next->values[i]))continue;
        if(old->values[i].kind==CSS_COMPUTED_TRANSFORM && next->values[i].kind==CSS_COMPUTED_TRANSFORM){
            bool equal=false;
            if(css_transform_equal(old->values[i].data.transform,next->values[i].data.transform,&equal)==ASTER_OK && equal)continue;
        }
        changed=true;
        if(i!=CSS_BACKGROUND_COLOR)background_only=false;
        if(i==CSS_TRANSFORM || i==CSS_TRANSLATE || i==CSS_ROTATE || i==CSS_SCALE){
            if(css_computed_keyword(old,(CssProperty)i,"none")!=css_computed_keyword(next,(CssProperty)i,"none")){
                bool prealloc=(!css_computed_keyword(old,CSS_Z_INDEX,"auto") && !css_computed_keyword(next,CSS_Z_INDEX,"auto") &&
                    !css_computed_keyword(old,CSS_POSITION,"static") && !css_computed_keyword(next,CSS_POSITION,"static") &&
                    transitions_transform(old) && transitions_transform(next)) ||
                    ((old->aster.container==ASTER_CONTAINER_STRIP_X || old->aster.container==ASTER_CONTAINER_STRIP_Y) &&
                     old->aster.container==next->aster.container);
                if(!prealloc)fast_ok=false;
            }
            scope=DOM_DAMAGE_TRANSFORM;continue;
        }
        if(i==CSS_OPACITY){
            double oa=old->values[CSS_OPACITY].data.number,na=next->values[CSS_OPACITY].data.number;
            bool z_wrapped=!css_computed_keyword(old,CSS_Z_INDEX,"auto") && !css_computed_keyword(next,CSS_Z_INDEX,"auto") &&
                !css_computed_keyword(old,CSS_POSITION,"static") && !css_computed_keyword(next,CSS_POSITION,"static");
            if(oa<=0 || na<=0 || (!z_wrapped && (oa>=1 || na>=1)))fast_ok=false;
            continue;
        }
        if(i==CSS_Z_INDEX){
            if(css_computed_keyword(old,CSS_Z_INDEX,"auto") || css_computed_keyword(next,CSS_Z_INDEX,"auto"))
                fast_ok=false;
            else d->paint_z_changed=true;
            continue;
        }
        if(i==CSS_POINTER_EVENTS || i==CSS_USER_SELECT || i==CSS_CURSOR){
            continue;
        }
        if(i==CSS_BACKGROUND_COLOR){
            float oa_c[4],na_c[4];
            const float *oc=css_used_rgba(&old->values[i],oa_c),*nc=css_used_rgba(&next->values[i],na_c);
            bool bg_bound=!node->pseudo && !dom_name_in(node->node,"html body") &&
                (!dom_is(node->node,"input") || (dom_input_type(node->node)!=DOM_INPUT_CHECKBOX && dom_input_type(node->node)!=DOM_INPUT_RADIO)) &&
                (node->background_states || node->bg_color_states || (old->animation_inherited&8u) || (old->animation_active&8u));
            bool has_outset=shadow_list_has_outset(old) || shadow_list_has_outset(next);
            if(has_outset || oc[3]<1.f || nc[3]<1.f)background_only=false;
            bool opacity_edge=(oc[3]>=1.f)!=(nc[3]>=1.f);
            bool shadow_ok=!has_outset || !opacity_edge;
            if(!shadow_ok && !node->pseudo && !dom_name_in(node->node,"html body") && (node->shadow_states&0x80u)){
                box_shadow=true;
                shadow_ok=true;
            }
            if(!((bg_bound || (oc[3]>0 && nc[3]>0)) && shadow_ok))
                fast_ok=false;
            else if(bg_bound && (oc[3]<=0 || nc[3]<=0))
                bg_dynamic=true;
            continue;
        }
        if(i==CSS_BACKGROUND_IMAGE){
            const CssBackgroundList *ol=old->values[i].kind==CSS_COMPUTED_BACKGROUND?old->values[i].data.background:NULL;
            const CssBackgroundList *nl=next->values[i].kind==CSS_COMPUTED_BACKGROUND?next->values[i].data.background:NULL;
            bool grad_swap=ol && nl && ol->count==1 && nl->count==1 && ol->images && nl->images &&
                ol->images->items[0].gradient && nl->images->items[0].gradient &&
                !ol->images->items[0].has_url && !nl->images->items[0].has_url &&
                !ol->images->items[0].gradient->conic && !nl->images->items[0].gradient->conic &&
                !ol->images->items[0].gradient->repeating && !nl->images->items[0].gradient->repeating;
            if(grad_swap)bg_grad=true;
            else fast_ok=false;
            continue;
        }
        if(i>=CSS_BORDER_TOP_COLOR && i<=CSS_BORDER_LEFT_COLOR){
            unsigned side=i-CSS_BORDER_TOP_COLOR;
            bool has_b=old->values[CSS_BORDER_TOP_STYLE+side].keyword>1 && old->values[CSS_BORDER_TOP_WIDTH+side].data.number>0;
            bool has_nb=next->values[CSS_BORDER_TOP_STYLE+side].keyword>1 && next->values[CSS_BORDER_TOP_WIDTH+side].data.number>0;
            if(!has_b && !has_nb)continue;
            float oa_c[4],na_c[4];
            const float *oc=css_used_rgba(&old->values[i],oa_c),*nc=css_used_rgba(&next->values[i],na_c);
            if(!(has_b && has_nb && oc[3]>0 && nc[3]>0))fast_ok=false;
            continue;
        }
        if(i==CSS_OUTLINE_COLOR){
            bool has_o=old->values[CSS_OUTLINE_STYLE].keyword>0 && old->values[CSS_OUTLINE_WIDTH].data.number>0;
            bool has_no=next->values[CSS_OUTLINE_STYLE].keyword>0 && next->values[CSS_OUTLINE_WIDTH].data.number>0;
            if(!has_o && !has_no)continue;
            float oa_c[4],na_c[4];
            const float *oc=css_used_rgba(&old->values[i],oa_c),*nc=css_used_rgba(&next->values[i],na_c);
            if(!(has_o && has_no && oc[3]>0 && nc[3]>0))fast_ok=false;
            scope=DOM_DAMAGE_TRANSFORM;continue;
        }
        if(i==CSS_COLOR){
            float oa_c[4],na_c[4];
            const float *oc=css_used_rgba(&old->values[i],oa_c),*nc=css_used_rgba(&next->values[i],na_c);
            bool svg_ok=node->node->ns==ASTER_NS_SVG;
            bool no_deco=!css_sparse_value(old,CSS_TEXT_DECORATION_LINE)->modifier &&
                         !css_sparse_value(next,CSS_TEXT_DECORATION_LINE)->modifier;
            if(!svg_ok && !(oc[3]>0 && nc[3]>0 &&
                 !visible_currentcolor_mask(old) && !visible_currentcolor_mask(next) &&
                 old->values[CSS_TEXT_SHADOW].kind!=CSS_COMPUTED_SHADOW && next->values[CSS_TEXT_SHADOW].kind!=CSS_COMPUTED_SHADOW &&
                 no_deco && node->node->ns==ASTER_NS_HTML &&
                 !dom_name_in(node->node,"input textarea select")))
                fast_ok=false;
            continue;
        }
        if(i==CSS_BOX_SHADOW){
            bool has_outset=shadow_list_has_outset(old) || shadow_list_has_outset(next);
            if(!node->pseudo && !dom_name_in(node->node,"html body") && node->shadow_states!=0){
                box_shadow=true;
                if(has_outset)scope=DOM_DAMAGE_TRANSFORM;
            }else{
                fast_ok=false;
                scope=DOM_DAMAGE_TRANSFORM;
            }
            continue;
        }
        if(!local_paint_change(i,&old->values[i],&next->values[i])){
            if(!node->pseudo && node->node->view_slot && topology_preserving_geometry(old,next)){
                scope=DOM_DAMAGE_GEOMETRY;
                geom_only=true;
                continue;
            }
            fast_ok=false;
            scope=DOM_DAMAGE_GLOBAL;
            break;
        }
        fast_ok=false;
        if(i==CSS_TRANSFORM_ORIGIN || i==CSS_TEXT_SHADOW ||
            (i>=CSS_OUTLINE_COLOR && i<=CSS_OUTLINE_OFFSET)){scope=DOM_DAMAGE_TRANSFORM;continue;}
    }
#if SVG_ENABLE
    if(!svg_style_equal(old,next)){changed=true;fast_ok=false;scope=DOM_DAMAGE_GLOBAL;}
#endif
    if(!css_sparse_style_equal(old->sparse,next->sparse)){changed=true;fast_ok=false;scope=DOM_DAMAGE_GLOBAL;}
    if(memcmp(&old->aster,&next->aster,sizeof(old->aster))!=0){changed=true;fast_ok=false;scope=DOM_DAMAGE_GLOBAL;}
    if(changed && notify){
        if(hidden_anc && scope!=DOM_DAMAGE_GLOBAL && scope!=DOM_DAMAGE_GEOMETRY){
            /* Ancestor is non-animating opacity:0 (culled from scene); paint-only
             * edits cannot affect any drawn pixel or retained draw node. */
            return true;
        }
        if(!fast_ok){
            if(!(hidden_anc && scope==DOM_DAMAGE_GEOMETRY)){
                d->paint_fast_only=false;
                d->existing_paint_fast_only=false;
            }else{
                d->paint_fast_only=false;
            }
            if(scope==DOM_DAMAGE_PAINT)scope=DOM_DAMAGE_PAINT_REBUILD;
            else if(scope==DOM_DAMAGE_TRANSFORM)
                d->document->view_style_damage(d->document->view,node->node,node->pseudo,DOM_DAMAGE_PAINT_REBUILD);
        }else{
            if(background_only && scope==DOM_DAMAGE_PAINT)scope=DOM_DAMAGE_OPAQUE_BACKGROUND;
            if(geom_only)d->paint_fast_only=false;
            if(bg_grad && !hidden_anc)d->document->view_style_damage(d->document->view,node->node,node->pseudo,DOM_DAMAGE_BG_GRADIENT);
            if(box_shadow && !hidden_anc)d->document->view_style_damage(d->document->view,node->node,node->pseudo,DOM_DAMAGE_BOX_SHADOW);
            if(bg_dynamic && !hidden_anc)d->document->view_style_damage(d->document->view,node->node,node->pseudo,DOM_DAMAGE_BG_DYNAMIC);
        }
        d->document->view_style_damage(d->document->view,node->node,node->pseudo,scope);
    }
    return changed;
}
/* Ordinary children consume inherited properties, parent font metrics and the
 * parent's formatting mode. An explicit inherit on another property uses the
 * full parent version instead. Unknown/shared-object differences are misses. */
static bool same_child_inputs_ex(const CssComputed *a,const CssComputed *b,bool ignore_vis_pe,bool ignore_vars)
{
    if(!a || a->blockifies_children!=b->blockifies_children || (!ignore_vars && a->variables!=b->variables) || a->used_line_height!=b->used_line_height ||
       a->animation_effective_currentcolor!=b->animation_effective_currentcolor ||
       a->animation_currentcolor!=b->animation_currentcolor ||
       ((a->animation_active|b->animation_active)&4u) ||
       memcmp(&a->metrics,&b->metrics,sizeof(a->metrics)))return false;
#if SVG_ENABLE
    if(!svg_style_equal(a,b))return false;
#endif
    if(a->sparse!=b->sparse){
        for(CssProperty p=CSS_GRID_TEMPLATE_AREAS;p<=CSS_SPARSE_END;++p)
            if(css_property_inherited(p) && !css_computed_value_equal(css_sparse_value(a,p),css_sparse_value(b,p)))
                return false;
    }
    if(a->values==b->values)return true;
    if(!css_computed_value_equal(a->values+CSS_DISPLAY,b->values+CSS_DISPLAY))return false;
    uint8_t inh_count=0;
    const uint8_t *inh_props=css_group_properties(CSS_VAL_GROUP_INHERITED,&inh_count);
    for(uint8_t i=0;i<inh_count;++i){
        CssProperty p=(CssProperty)inh_props[i];
        if(ignore_vis_pe && (p==CSS_VISIBILITY || p==CSS_POINTER_EVENTS))continue;
        if(!css_computed_value_equal(a->values+p,b->values+p))return false;
    }
    return true;
}
static bool same_child_inputs(const CssComputed *a,const CssComputed *b,bool ignore_vis_pe)
{ return same_child_inputs_ex(a,b,ignore_vis_pe,false); }
static void append_ordered(CssDocumentStyle *d,NodeStyle *data)
{
    if(d->scoped_flush && (data->style_next || d->ordered_tail==data))return;
    data->style_next=NULL;
    data->order_index=++d->order_counter;
    if(d->ordered_tail)d->ordered_tail->style_next=data;else d->ordered=data;
    d->ordered_tail=data;
}
static AsterStatus compute_node(CssDocumentStyle *d,NodeStyle *data,NodeStyle *parent,
    CssCascadeResult *result,CssComputeEnvironment *env,uint64_t previous,unsigned pass,bool animation_only,bool *actual_pass,const CssComputed *peer)
{
    const CssComputed *parent_style=parent?parent->computed:NULL;AsterStatus status;
    env->element=data->node;
    env->parent_rendered=!parent || (parent->rendered && !css_computed_keyword(parent->computed,CSS_DISPLAY,"none"));
    env->container_width=0;env->container_height=0;
    if(d->has_containers){
        for(AsterNode *anc=dom_flat_parent(data->node);anc;anc=dom_flat_parent(anc)){
            const NodeStyle *st=anc->style_data;
            if(!st || !st->computed)continue;
            const CssComputedValue *ct=css_sparse_value(st->computed,CSS_CONTAINER_TYPE);
            if(ct->kind==CSS_COMPUTED_KEYWORD && ct->keyword!=0 && st->container_valid){
                env->container_width=st->container_width;
                if(ct->keyword==1)env->container_height=st->container_height;
                break;
            }
        }
    }
    /* Replace one style at a time. Keep the object address stable for view
     * consumers; only one temporary style coexists, not two complete trees. */
    CssComputedValue before[CSS_MOTION_VALUE_COUNT]={0};bool rendered=data->rendered && data->generation==previous;
    if(!pass && data->computed)for(unsigned i=0;i<CSS_MOTION_VALUE_COUNT;++i){before[i]=data->computed->values[css_motion_property(i)];css_transition_value_retain(&before[i]);}
    bool previously_rendered=data->rendered;
    CssComputed *old=data->computed;data->computed=NULL;
    status=peer ? css_computed_copy_html(peer,&data->computed) :
        css_computed_create(d->owner,result,parent_style,d->initial,env,&data->computed);
    if(status==ASTER_OK && old && old->variables!=data->computed->variables &&
       css_variables_equal(old->variables,data->computed->variables)){
        css_variables_retain(old->variables);
        css_variables_release(data->computed->variables);
        data->computed->variables=old->variables;
    }
    if(status==ASTER_OK)d->inherited_motion_bits|=data->computed->animation_inherited;
    if(status==ASTER_OK){
        const CssComputedValue *new_ct=css_sparse_value(data->computed,CSS_CONTAINER_TYPE);
        if(new_ct->keyword!=0)d->has_containers=true;
        if(old && d->has_containers){
            if(!css_computed_value_equal(css_sparse_value(old,CSS_CONTAINER_TYPE),new_ct) ||
               !css_computed_value_equal(css_sparse_value(old,CSS_CONTAINER_NAME),css_sparse_value(data->computed,CSS_CONTAINER_NAME)))
                ++d->reuse_epoch;
        }
    }
    if(status==ASTER_OK && (data->pseudo==CSS_PSEUDO_BEFORE || data->pseudo==CSS_PSEUDO_AFTER || data->pseudo==CSS_PSEUDO_BACKDROP) && css_computed_keyword(data->computed,CSS_CONTENT,"normal"))
        css_computed_mutable_values(data->computed)[CSS_CONTENT].keyword=1; /* content: none */
    data->style_parent=parent;
    /* Own eligibility uses the base display, so an effect can hide and
     * later reveal itself. Descendants also require their parent's
     * effective display: an animated none removes their rendering. */
    bool placeholder=false;
    if(status==ASTER_OK && data->pseudo==CSS_PSEUDO_PLACEHOLDER)
        status=dom_placeholder_shown(data->node,&placeholder);
    data->rendered=status==ASTER_OK && (!parent || (parent->rendered &&
        !css_computed_keyword(parent->computed,CSS_DISPLAY,"none"))) &&
        !css_computed_keyword(data->computed,CSS_DISPLAY,"none") &&
        (!data->pseudo || (data->pseudo==CSS_PSEUDO_SELECTION || data->pseudo==CSS_PSEUDO_DETAILS_CONTENT ? false :
         data->pseudo==CSS_PSEUDO_MARKER ? (parent && css_computed_keyword(parent->computed,CSS_DISPLAY,"list-item") && data->computed->values[CSS_CONTENT].kind==CSS_COMPUTED_TEXT) :
         data->pseudo==CSS_PSEUDO_PLACEHOLDER ? placeholder :
         data->pseudo==CSS_PSEUDO_SPIN_BUTTON ? dom_number_input(data->node) :
         data->pseudo==CSS_PSEUDO_FILE_BUTTON ? dom_file_input(data->node) :
         (!dom_name_in(data->node,"img canvas input textarea select") &&
          ((data->pseudo==CSS_PSEUDO_BACKDROP && (dom_modal(data->node) || dom_popover_open(data->node))) ||
           data->computed->values[CSS_CONTENT].kind==CSS_COMPUTED_TEXT))));
    if(status==ASTER_OK){
        if(!pass){
            bool has_anim=(data->motion && data->motion->animations) || css_document_animations_specified(data->computed);
            if(has_anim && !css_document_animations_idle_static(data->motion?data->motion->animations:NULL,data->computed,d->frame_ns))
                *actual_pass=true;
            status=css_document_motion_after(d,data,before,rendered,env);
        }
        else {
            if(animation_only && !data->rendered)status=css_document_motion_after(d,data,NULL,false,env);
            if(status==ASTER_OK)status=css_document_motion_actual(d,data,env);
        }
    }
    for(unsigned i=0;i<CSS_MOTION_VALUE_COUNT;++i)css_transition_value_release(&before[i]);
    if(status==ASTER_OK){
        if(!data->motion && !data->computed->animation_active)css_computed_intern(data->computed,&d->value_pool);
        if(old && !data->pseudo && d->document->anchor_style_changed)
            d->document->anchor_style_changed(d->document->view,data->node,old,data->computed);
        bool visual_changed=!old || previously_rendered!=data->rendered ||
            old->animation_active!=data->computed->animation_active;
        if(d->local_cascade && old && d->document->view_style_damage){
            visual_changed=true;
            if(!css_computed_value_equal(&old->values[CSS_BACKGROUND_COLOR],&data->computed->values[CSS_BACKGROUND_COLOR]))
                d->document->view_style_damage(d->document->view,data->node,data->pseudo,DOM_DAMAGE_BACKGROUND);
            if(!css_computed_value_equal(&old->values[CSS_TRANSFORM],&data->computed->values[CSS_TRANSFORM]) ||
               !css_computed_value_equal(&old->values[CSS_TRANSLATE],&data->computed->values[CSS_TRANSLATE]) ||
               !css_computed_value_equal(&old->values[CSS_ROTATE],&data->computed->values[CSS_ROTATE]) ||
               !css_computed_value_equal(&old->values[CSS_SCALE],&data->computed->values[CSS_SCALE])){
                d->local_motion_changes|=2;
                d->document->view_style_damage(d->document->view,data->node,data->pseudo,DOM_DAMAGE_TRANSFORM);
            }
        }else if(paint_difference(d,data,old,data->computed)){
            visual_changed=true;
        }
        bool geom_changed=!same_geometry(old,data->computed);
        if(!(data->node->ns==ASTER_NS_SVG && data->node->parent && data->node->parent->ns==ASTER_NS_SVG) && geom_changed){
            ++d->geometry_revision;
            if(old){
                ++d->existing_geometry_revision;
                if(data->pseudo || !data->node->view_slot || !topology_preserving_geometry(old,data->computed))
                    ++d->non_topo_geometry_revision;
            }
        }
        data->computed_version=++d->computed_serial;
        if(visual_changed || geom_changed || !data->visual_version)
            data->visual_version=data->computed_version;
        data->inherited_vis_pe_only=false;
        data->inherited_vars_only=false;
        data->vis_damaged=false;
        if(previously_rendered!=data->rendered || !same_child_inputs(old,data->computed,false)){
            uint64_t old_inherited=data->inherited_version;
            data->inherited_version=data->computed_version;
            if(previously_rendered==data->rendered && old){
                if(same_child_inputs(old,data->computed,true)){
                    data->inherited_prev_version=old_inherited;
                    data->inherited_vis_pe_only=true;
                    data->vis_damaged=!d->local_cascade && data->node->view_slot!=0 &&
                        !css_computed_value_equal(&old->values[CSS_VISIBILITY],&data->computed->values[CSS_VISIBILITY]);
                }else if(same_child_inputs_ex(old,data->computed,false,true)){
                    data->inherited_prev_version=old_inherited;
                    data->inherited_vars_only=true;
                }
            }
        }
        if(old){CssComputed swap=*old;*old=*data->computed;*data->computed=swap;css_computed_destroy(data->computed);data->computed=old;}
        data->generation=d->generation;
        data->motion_sync_needed=true;
        css_document_motion_track(d,data);
        if(!d->local_cascade)append_ordered(d,data);
    }
    else {css_computed_destroy(data->computed);data->computed=old;}
    return status;
}
/* The selected fragment inherits each missing highlight color through the
 * highlight tree. Variables resolve against the element owning each rule. */
AsterStatus css_document_selection_colors(CssDocumentStyle *d,AsterNode *element,CssComputedValue colors[2],bool *authored)
{
    *authored=false;
    NodeStyle *origin=element?element->style_data:NULL;
    if(!origin || !origin->computed)return ASTER_INVALID;
    colors[0]=origin->computed->values[CSS_COLOR];
    colors[1]=(CssComputedValue){.kind=CSS_COMPUTED_COLOR};
    if(!(d->pseudo_mask&(1u<<CSS_PSEUDO_SELECTION)))return ASTER_OK;
    const CssProperty properties[2]={CSS_COLOR,CSS_BACKGROUND_COLOR};
    bool found[2]={false,false};
    for(AsterNode *node=element;node && !(found[0] && found[1]);node=node->parent){
        NodeStyle *style=node->style_data;
        if(node->type!=ASTER_NODE_ELEMENT || !style || !style->computed)continue;
        css_cascade_reset(d->cascade);
        ApplySheet request={.d=d,.origin=CSS_ORIGIN_AUTHOR,.node=node,.pseudo=CSS_PSEUDO_SELECTION};
        AsterStatus status=ASTER_OK;
        status=apply_host_rules(&request);
        if(status==ASTER_OK)status=apply_tree_rules(&request);
        if(status!=ASTER_OK)return status;
        if(!request.matched)continue;
        CssCascadeResult *result=NULL;
        status=css_cascade_resolve_in_direction(d->cascade,style->computed->variables,css_computed_rtl(style->computed),&result);
        if(status!=ASTER_OK)return status;
        CssComputeEnvironment env=d->environment;env.element=node;
        for(unsigned i=0;i<2 && status==ASTER_OK;++i){
            CssProperty property=properties[i];
            const CssCascadedValue *value=&result->values[property];
            if(found[i] || !value->specified)continue;
            *authored=true;
            if(value->wide==CSS_INHERIT || value->wide==CSS_UNSET)continue;
            if(!value->syntax && value->wide==CSS_WIDE_NONE)continue;
            found[i]=true;
            status=css_computed_keyframe(result,property,style->computed,origin->computed,d->initial,&env,&colors[i],NULL);
        }
        css_cascade_result_destroy(result);
        if(status!=ASTER_OK)return status;
    }
    if(colors[1].kind==CSS_COMPUTED_CURRENT_COLOR)colors[1]=colors[0];
    return ASTER_OK;
}
/* The origin retained its computed inputs and its selector context. Keep
 * static generated styles in the original cascade traversal order. */
static bool retain_pseudos(CssDocumentStyle *d,NodeStyle *origin,uint64_t previous,unsigned pass)
{
    for(NodeStyle *p=origin->pseudos;p;p=p->pseudo_next){
        bool valid_gen=p->generation==previous || (pass && p->generation==d->generation);
        if(!valid_gen || !p->computed || p->motion || p->computed->animation_active ||
           css_document_animations_specified(p->computed))return false;
    }
    for(CssPseudo id=CSS_PSEUDO_BEFORE;id<=CSS_PSEUDO_SELECTION;++id){
        NodeStyle *p=pseudo_entry(origin,id);
        if(p){p->generation=d->generation;append_ordered(d,p);}
    }
    return true;
}
static AsterStatus compute_pseudos(CssDocumentStyle *d,NodeStyle *origin,CssComputeEnvironment *env,
    uint64_t previous,unsigned pass,bool animation_only,bool *actual_pass)
{
    CssNodeKeys shared_keys={0};
    bool have_shared_keys=false;
    CssAncestorFilter shared_anc={0};
    for(CssPseudo pseudo=CSS_PSEUDO_BEFORE;pseudo<=CSS_PSEUDO_SELECTION;++pseudo){
        if(pseudo==CSS_PSEUDO_PLACEHOLDER && !dom_has_placeholder(origin->node) && !pseudo_entry(origin,pseudo))continue;
        if(pseudo==CSS_PSEUDO_SPIN_BUTTON && !dom_number_input(origin->node) && !pseudo_entry(origin,pseudo))continue;
        if(pseudo==CSS_PSEUDO_FILE_BUTTON && !dom_file_input(origin->node) && !pseudo_entry(origin,pseudo))continue;
        if(pseudo==CSS_PSEUDO_BACKDROP && !dom_modal(origin->node) && !dom_popover_open(origin->node) && !pseudo_entry(origin,pseudo))continue;
        if(pseudo==CSS_PSEUDO_DETAILS_CONTENT && (dom_is(origin->node,"details") || !pseudo_entry(origin,pseudo)))continue;
        if(pseudo==CSS_PSEUDO_MARKER && !css_computed_keyword(origin->computed,CSS_DISPLAY,"list-item") && !pseudo_entry(origin,pseudo))continue;
        if(pseudo==CSS_PSEUDO_SELECTION && !pseudo_entry(origin,pseudo))continue;
        NodeStyle *data=pseudo_entry(origin,pseudo);
        if(!data && !(d->pseudo_mask&(1u<<pseudo)))continue;
        if(!have_shared_keys){
            css_node_keys_collect(origin->node,&shared_keys);
            have_shared_keys=true;
        }
        css_cascade_reset(d->cascade);
        ApplySheet request={.d=d,.origin=CSS_ORIGIN_UA,.node=origin->node,.pseudo=pseudo,
            .ancestors=shared_anc,.node_keys=shared_keys,.has_node_keys=true};
        AsterStatus status=apply_user_agent(&request);request.origin=CSS_ORIGIN_AUTHOR;
        if(status==ASTER_OK)status=apply_host_rules(&request);
        if(status==ASTER_OK)status=apply_tree_rules(&request);
        if(request.ancestors.ready && !shared_anc.ready)shared_anc=request.ancestors;
        if(status!=ASTER_OK)return status;
        if(!data && !request.matched)continue;
        if(!data){status=add_pseudo(d,origin,pseudo,&data);if(status!=ASTER_OK)return status;}
        CssCascadeResult *result=NULL;status=css_cascade_resolve_in_direction(d->cascade,origin->computed->variables,css_computed_rtl(origin->computed),&result);
        if(status==ASTER_OK)status=compute_node(d,data,origin,result,env,previous,pass,animation_only,actual_pass,NULL);
        css_cascade_result_destroy(result);if(status!=ASTER_OK)return status;
    }
    return ASTER_OK;
}
static int inline_fast_bit(CssProperty p)
{
    switch(p){
    case CSS_TRANSFORM: return 0;
    case CSS_TRANSLATE: return 1;
    case CSS_OPACITY: return 2;
    case CSS_Z_INDEX: return 3;
    case CSS_POINTER_EVENTS: return 4;
    case CSS_VISIBILITY: return 5;
    default: return -1;
    }
}
static uint64_t inline_hash_bytes(uint64_t h,const void *data,size_t len)
{
    const unsigned char *p=data;
    while(len--){h^=*p++;h*=UINT64_C(1099511628211);}
    return h;
}
static void inline_block_fingerprint(const CssDeclarationBlock *block,uint8_t *fast_mask,uint8_t *fast_important,
                                     uint16_t *other_count,uint64_t *other_hash)
{
    uint8_t fm=0,fi=0;uint16_t oc=0;uint64_t oh=UINT64_C(14695981039346656037);
    if(block){
        for(size_t i=0;i<block->count;++i){
            const CssBlockEntry *e=&block->entries[i];
            int bit=inline_fast_bit(e->assignment.property);
            if(bit>=0){
                fm|=(uint8_t)(1u<<bit);
                if(e->important)fi|=(uint8_t)(1u<<bit);
                continue;
            }
            ++oc;
            uint32_t prop=(uint32_t)e->assignment.property;
            uint8_t imp=e->important?1u:0u;
            oh=inline_hash_bytes(oh,&prop,sizeof(prop));
            oh=inline_hash_bytes(oh,&imp,sizeof(imp));
            if(e->assignment.property==CSS_CUSTOM_PROPERTY){
                AsterStringView cn=css_text(&e->arena->syntax,e->custom_name);
                oh=inline_hash_bytes(oh,cn.data,cn.length);
                const char *in=html_string(&e->arena->syntax.input);
                oh=inline_hash_bytes(oh,in+e->raw_custom.offset,e->raw_custom.length);
            }else if(e->assignment.literal){
                oh=inline_hash_bytes(oh,e->assignment.literal,strlen(e->assignment.literal));
            }else{
                const CssSyntax *s=&e->arena->syntax;
                CssRange r=e->assignment.value;
                if(r.begin<r.end){
                    const char *in=html_string(&s->input);
                    size_t start=s->tokens[r.begin].start,end=s->tokens[r.end-1].end;
                    oh=inline_hash_bytes(oh,in+start,end-start);
                }
            }
        }
    }
    *fast_mask=fm;if(fast_important)*fast_important=fi;*other_count=oc;*other_hash=oh;
}
static bool inline_range_direct(const CssSyntax *s,CssRange r)
{
    r.begin=css_space(s,r.begin,r.end);
    while(r.end>r.begin && s->tokens[r.end-1].kind==CSS_SPACE)--r.end;
    if(r.begin==r.end)return false;
    if(r.end==r.begin+1 && s->tokens[r.begin].kind==CSS_IDENT){
        CssSpan t=s->tokens[r.begin].text;
        if(css_equal(s,t,"inherit",true) || css_equal(s,t,"initial",true) ||
           css_equal(s,t,"unset",true) || css_equal(s,t,"revert",true) ||
           css_equal(s,t,"revert-layer",true))return false;
    }
    for(uint32_t i=r.begin;i<r.end;++i){
        if(s->tokens[i].kind==CSS_FUNCTION){
            CssSpan fn=s->tokens[i].text;
            if(css_equal(s,fn,"var",true) || css_equal(s,fn,"env",true))return false;
        }
    }
    return true;
}
static AsterStatus try_resolve_inline_fast(CssDocumentStyle *d,NodeStyle *data,NodeStyle *parent,
    CssComputeEnvironment *env,uint64_t expected_gen,bool *used)
{
    *used=false;
    AsterNode *n=data->node;
    if(!data->computed || data->generation!=expected_gen || data->pseudo ||
       (data->motion && data->motion->animations) || data->computed->animation_active || css_document_animations_specified(data->computed) ||
       d->document->anchor_style_changed || !css_reuse_inline_valid(d,data,parent) ||
       n->ns!=ASTER_NS_HTML || dom_name_in(n,"td th style link") || dom_image_input(n) || dom_shadow_root(n))
        return ASTER_OK;
    const CssDeclarationBlock *inline_block=NULL;
    if(data->inline_block || inline_source(n).length){
        AsterStatus st=css_document_inline(d,n,&inline_block);
        if(st!=ASTER_OK)return st;
    }
    if(!inline_block)return ASTER_OK;
    uint8_t new_mask=0,new_imp=0;uint16_t other_count=0;uint64_t other_hash=0;
    inline_block_fingerprint(inline_block,&new_mask,&new_imp,&other_count,&other_hash);
    if(other_count!=data->inline_other_count || other_hash!=data->inline_other_hash)return ASTER_OK;
    if((new_mask & data->inline_fast_mask)!=data->inline_fast_mask)return ASTER_OK;
    if(!new_mask)return ASTER_OK;
    static const CssProperty fast_props[6]={CSS_TRANSFORM,CSS_TRANSLATE,CSS_OPACITY,CSS_Z_INDEX,CSS_POINTER_EVENTS,CSS_VISIBILITY};
    const CssBlockEntry *entries[6]={0};
    for(size_t i=0;i<inline_block->count;++i){
        const CssBlockEntry *e=&inline_block->entries[i];
        int bit=inline_fast_bit(e->assignment.property);
        if(bit<0)continue;
        if(e->assignment.pending || e->assignment.literal)return ASTER_OK;
        if(!e->important && (data->rule_important_fast & (1u<<bit)))return ASTER_OK;
        if(!inline_range_direct(&e->arena->syntax,e->assignment.value))return ASTER_OK;
        entries[bit]=e;
    }
    CssComputed *cur=data->computed;
    double initial_size=env->initial_font_size>0?env->initial_font_size:16;
    double font_size=cur->values[CSS_FONT_SIZE].data.number;
    CssNumericContext num={
        .viewport_width=env->width,.viewport_height=env->height,
        .container_width=env->width,.container_height=env->height,
        .root_font_size=env->root_font_size>0?env->root_font_size:initial_size,
        .root_line_height=env->root_line_height>0?env->root_line_height:initial_size*1.2,
        .font_size=font_size,.ex=cur->metrics.ex,.ch=cur->metrics.ch,
        .cap=cur->metrics.cap,.ic=cur->metrics.ic,.line_height=cur->used_line_height,
        .percent_basis=1
    };
    CssComputedValue converted[6]={0};
    uint8_t have_mask=0;
    AsterStatus status=ASTER_OK;
    for(unsigned b=0;b<6 && status==ASTER_OK;++b){
        if(!entries[b])continue;
        const CssBlockEntry *e=entries[b];
        status=css_value_convert(d->owner,fast_props[b],&e->arena->syntax,e->assignment.value,e->assignment.second,&num,n,&converted[b]);
        if(status==ASTER_INVALID){status=ASTER_OK;goto bail;}
        if(status!=ASTER_OK)goto bail;
        if(fast_props[b]==CSS_OPACITY){double op=converted[b].data.number;if(op<0)op=0;else if(op>1)op=1;converted[b].data.number=op;}
        have_mask|=(uint8_t)(1u<<b);
        /* Pointer-events and visibility are inherited; bail to full resolve if they actually changed. */
        if(b>=4 && !css_computed_value_equal(&cur->values[fast_props[b]],&converted[b]))goto bail;
    }
    bool any_changed=false,fast_ok=n->view_slot!=0;
    unsigned damage_scope=DOM_DAMAGE_PAINT;
    uint8_t changed_mask=0;
    for(unsigned b=0;b<4;++b){
        if(!(have_mask & (1u<<b)))continue;
        CssProperty p=fast_props[b];
        const CssComputedValue *old_v=&cur->values[p],*new_v=&converted[b];
        if(css_computed_value_equal(old_v,new_v))continue;
        if(old_v->kind==CSS_COMPUTED_TRANSFORM && new_v->kind==CSS_COMPUTED_TRANSFORM){
            bool equal=false;
            if(css_transform_equal(old_v->data.transform,new_v->data.transform,&equal)==ASTER_OK && equal)continue;
        }
        any_changed=true;
        changed_mask|=(uint8_t)(1u<<b);
        if(p==CSS_TRANSFORM || p==CSS_TRANSLATE){
            bool old_none=(old_v->kind==CSS_COMPUTED_KEYWORD && old_v->keyword==0);
            bool new_none=(new_v->kind==CSS_COMPUTED_KEYWORD && new_v->keyword==0);
            if(old_none!=new_none)fast_ok=false;
            damage_scope=DOM_DAMAGE_TRANSFORM;
        }else if(p==CSS_OPACITY){
            double oa=old_v->data.number,na=new_v->data.number;
            bool z_wrapped=!css_computed_keyword(cur,CSS_Z_INDEX,"auto") &&
                !css_computed_keyword(cur,CSS_POSITION,"static");
            if(oa<=0 || na<=0 || (!z_wrapped && (oa>=1 || na>=1)))fast_ok=false;
        }else if(p==CSS_Z_INDEX){
            bool old_auto=(old_v->kind==CSS_COMPUTED_KEYWORD && old_v->keyword==0);
            bool new_auto=(new_v->kind==CSS_COMPUTED_KEYWORD && new_v->keyword==0);
            if(old_auto || new_auto)fast_ok=false;
            else d->paint_z_changed=true;
        }
    }
    if(any_changed){
        CssComputedValue before[CSS_MOTION_VALUE_COUNT]={0};
        bool run_motion=cur->motion!=NULL || data->motion!=NULL;
        if(run_motion){
            for(unsigned i=0;i<CSS_MOTION_VALUE_COUNT;++i){
                before[i]=cur->values[css_motion_property(i)];
                css_transition_value_retain(&before[i]);
            }
        }
        status=css_computed_make_writable_groups(cur,1u<<CSS_VAL_GROUP_VISUAL);
        if(status!=ASTER_OK){
            if(run_motion)for(unsigned i=0;i<CSS_MOTION_VALUE_COUNT;++i)css_transition_value_release(&before[i]);
            goto bail;
        }
        CssComputedValue *vals=css_computed_mutable_values(cur);
        for(unsigned b=0;b<4;++b){
            if(!(changed_mask & (1u<<b)))continue;
            CssProperty p=fast_props[b];
            css_value_release(&vals[p]);
            vals[p]=converted[b];
            converted[b]=(CssComputedValue){0};
            have_mask&=(uint8_t)~(1u<<b);
        }
        if(changed_mask & (1u<<1)){++d->geometry_revision;++d->existing_geometry_revision;++d->non_topo_geometry_revision;} /* CSS_TRANSLATE is outside local_paint_property */
        if(run_motion){
            env->element=n;
            status=css_document_motion_after(d,data,before,data->rendered,env);
            for(unsigned i=0;i<CSS_MOTION_VALUE_COUNT;++i)css_transition_value_release(&before[i]);
            if(status!=ASTER_OK)goto bail;
        }
        if(d->document->view_style_damage){
            if(!fast_ok){d->paint_fast_only=false;d->existing_paint_fast_only=false;}
            d->document->view_style_damage(d->document->view,n,data->pseudo,damage_scope);
        }
        data->computed_version=++d->computed_serial;
        data->visual_version=data->computed_version;
        data->motion_sync_needed=true;
        css_document_motion_track(d,data);
    }
    data->inline_fast_mask=new_mask;
    data->inherited_vis_pe_only=false;
    data->inherited_vars_only=false;
    data->vis_damaged=false;
    css_reuse_commit(d,data,parent);
    if(data->generation!=d->generation){data->generation=d->generation;append_ordered(d,data);}
    *used=true;
bail:
    for(unsigned b=0;b<6;++b)if(have_mask & (1u<<b))css_value_release(&converted[b]);
    return status;
}
static AsterStatus resolve_element(CssDocumentStyle *d,NodeStyle *data,NodeStyle *parent,CssComputeEnvironment *env,
    uint64_t previous,unsigned pass,bool animation_only,bool *actual_pass,CssReuseScan *record)
{
    AsterNode *n=data->node;AsterStatus status=ASTER_OK;
    const CssDeclarationBlock *inline_block=NULL;
    if (data->inline_block || inline_source(n).length) status=css_document_inline(d,n,&inline_block);
    if (status!=ASTER_OK)return status;
    if(record)status=css_reuse_record(d,data,record);
    else css_reuse_forget(d,data);
    if(status!=ASTER_OK)return status;
    css_cascade_reset(d->cascade); status=apply_reuse(d,CSS_ORIGIN_UA,n,record);
    css_cascade_layer(d->cascade,0);
    if(status==ASTER_OK)status=html_hints(d,n,data);
#if SVG_ENABLE
    if(status==ASTER_OK)status=svg_hints(d,n,data);
#endif
    css_cascade_layer(d->cascade,UINT32_MAX);
    bool details_content=dom_is(n,"slot") && n->parent && n==n->parent->last && dom_is(dom_shadow_host(n->parent),"details");
    if(details_content)record=NULL;
    ApplySheet context={.d=d,.origin=CSS_ORIGIN_AUTHOR,.node=n,.reuse=record};
    if(status==ASTER_OK)status=apply_host_rules(&context);
    if(status==ASTER_OK)status=apply_tree_rules(&context);
    if(status==ASTER_OK && details_content){
        ApplySheet dc={.d=d,.origin=CSS_ORIGIN_AUTHOR,.node=dom_shadow_host(n->parent),.pseudo=CSS_PSEUDO_DETAILS_CONTENT};
        status=apply_host_rules(&dc);
        if(status==ASTER_OK)status=apply_tree_rules(&dc);
    }
    if (status==ASTER_OK && inline_block) status=css_block_apply(inline_block,d->cascade,CSS_ORIGIN_AUTHOR,0,true);
    CssComputed *parent_style=parent ? parent->computed : NULL;
    CssCascadeResult *result=NULL; if (status==ASTER_OK) status=css_cascade_resolve_in_direction(d->cascade,parent_style ? parent_style->variables : NULL,css_computed_rtl(parent_style),&result);
    if (status==ASTER_OK) {
        uint8_t fm=0,fi=0;uint16_t oc=0;uint64_t oh=0;
        inline_block_fingerprint(inline_block,&fm,&fi,&oc,&oh);
        data->inline_fast_mask=fm;data->inline_other_count=oc;data->inline_other_hash=oh;
        uint8_t imp=0;
        static const CssProperty fast_props[6]={CSS_TRANSFORM,CSS_TRANSLATE,CSS_OPACITY,CSS_Z_INDEX,CSS_POINTER_EVENTS,CSS_VISIBILITY};
        for(unsigned b=0;b<6;++b)if(result->values[fast_props[b]].important)imp|=(uint8_t)(1u<<b);
        data->rule_important_fast=imp;
        status=compute_node(d,data,parent,result,env,previous,pass,animation_only,actual_pass,NULL);
    }
    css_cascade_result_destroy(result);
    if(status==ASTER_OK && record && css_reuse_eligible(data))css_reuse_commit(d,data,parent);
    else css_reuse_forget(d,data);
    return status;
}
/* Static signature & ancestor-chain peer cache (CSS Staticization Cut #2).
 * Nodes sharing identical (ancestor chain, tag, class, CSS-observed attributes,
 * parent inherited inputs) reuse immutable CssComputed blocks; when no candidate
 * rule in UA or author sheets is position- or state-sensitive, selector matching
 * and empty pseudo-element scans are skipped altogether. */
enum { PEER_CACHE_SIZE = 512, PEER_CACHE_MASK = 511, PEER_PROBE_LEN = 4 };
static int peer_attr_class(const CssDocumentStyle *d,const DomAttribute *a)
{
    if(a->ns!=ASTER_NS_NONE || a->prefix.length)return -1;
    const char *name=html_string(&a->name);
    size_t len=a->name.length;
    if(len==5 && !memcmp(name,"class",5))return 1;
    /* Disqualify attributes with special HTML/DOM/CSSOM semantics or hints. */
    switch(len){
    case 2: if(!memcmp(name,"id",2) || !memcmp(name,"is",2))return -1; break;
    case 3: if(!memcmp(name,"dir",3))return -1; break;
    case 4:
        if(!memcmp(name,"lang",4) || !memcmp(name,"part",4) || !memcmp(name,"slot",4) ||
           !memcmp(name,"open",4) || !memcmp(name,"href",4))return -1;
        break;
    case 5: if(!memcmp(name,"style",5) || !memcmp(name,"width",5) || !memcmp(name,"align",5))return -1; break;
    case 6: if(!memcmp(name,"hidden",6) || !memcmp(name,"height",6) || !memcmp(name,"valign",6))return -1; break;
    case 7: if(!memcmp(name,"checked",7) || !memcmp(name,"bgcolor",7) || !memcmp(name,"popover",7))return -1; break;
    case 8: if(!memcmp(name,"disabled",8) || !memcmp(name,"required",8) || !memcmp(name,"readonly",8))return -1; break;
    case 11: if(!memcmp(name,"cellspacing",11) || !memcmp(name,"cellpadding",11))return -1; break;
    default: break;
    }
    if(!d->observed_ready)return 1;
    uint64_t bit=css_selector_feature(SEL_ATTRIBUTE,(AsterStringView){name,len});
    return (d->observed_attributes & bit)!=0 ? 1 : 0;
}
static bool peer_node_eligible(const CssDocumentStyle *d,const AsterNode *n)
{
    if(n->ns!=ASTER_NS_HTML)return false;
    if(dom_name_in(n,"a area dialog fieldset input optgroup select textarea option details slot table td th tr col colgroup thead tbody tfoot bdi style link"))return false;
    if(dom_is(n,"img") && dom_image_dimensions((AsterNode *)n)!=n)return false;
    for(size_t i=0;i<n->attribute_count;++i)
        if(peer_attr_class(d,&n->attributes[i])<0)return false;
    return true;
}
static inline uint32_t node_pointer_state(const CssDocumentStyle *d,const AsterNode *n)
{
    if(d->selectors.state)return d->selectors.state(d->selectors.context,n);
    if(n->document->view_state)return n->document->view_state(n->document->view,n);
    return 0;
}
typedef struct {
    NodeStyle *peers[PEER_CACHE_SIZE];
    uint32_t next_chain_id;
} StylePeerCache;
static uint32_t peer_key_hash(const CssDocumentStyle *d,const AsterNode *n,const NodeStyle *parent)
{
    uint32_t h=UINT32_C(2166136261);
    const char *tag=html_string(&n->name);
    for(size_t i=0;i<n->name.length;++i){h^=(unsigned char)tag[i];h*=UINT32_C(16777619);}
    for(size_t i=0;i<n->attribute_count;++i){
        const DomAttribute *a=&n->attributes[i];
        if(peer_attr_class(d,a)!=1)continue;
        const char *an=html_string(&a->name);
        for(size_t k=0;k<a->name.length;++k){h^=(unsigned char)an[k];h*=UINT32_C(16777619);}
        const char *av=html_string(&a->value);
        for(size_t k=0;k<a->value.length;++k){h^=(unsigned char)av[k];h*=UINT32_C(16777619);}
    }
    uint32_t pc=parent?parent->chain_id:0u;
    h^=pc;h*=UINT32_C(16777619);
    uintptr_t pv=(parent && parent->computed)?(uintptr_t)parent->computed->value_block:0;
    h^=(uint32_t)(pv>>4);h*=UINT32_C(16777619);
    return h;
}
static bool peer_parents_equivalent(const NodeStyle *a,const NodeStyle *b,bool inherits_noninherited)
{
    if(a==b)return true;
    if(inherits_noninherited || !a || !b || !a->computed || !b->computed || a->rendered!=b->rendered)return false;
    const CssComputed *ca=a->computed,*cb=b->computed;
    return ca->value_block==cb->value_block && ca->variables==cb->variables &&
        ca->blockifies_children==cb->blockifies_children && ca->sparse==cb->sparse &&
        ca->used_line_height==cb->used_line_height &&
        ca->animation_effective_currentcolor==cb->animation_effective_currentcolor &&
        ca->animation_currentcolor==cb->animation_currentcolor &&
        !((ca->animation_active|cb->animation_active)&4u) &&
        !memcmp(&ca->metrics,&cb->metrics,sizeof(ca->metrics));
}
static bool peer_compatible(const CssDocumentStyle *d,const AsterNode *n,const NodeStyle *parent,const NodeStyle *peer,bool *same_chain)
{
    if(!peer || peer->generation!=d->generation || !peer->computed || !peer->reuse ||
       peer->inline_block || peer->motion || !css_reuse_eligible(peer) || peer->computed->animation_active)
        return false;
#if SVG_ENABLE
    if(peer->computed->svg)return false;
#endif
    if(!peer_parents_equivalent(peer->style_parent,parent,peer->computed->inherits_noninherited))return false;
    const AsterNode *other=peer->node;
    if(n->ns!=other->ns || n->name.length!=other->name.length ||
       memcmp(html_string(&n->name),html_string(&other->name),n->name.length))return false;
    size_t i=0,j=0;
    for(;;){
        while(i<n->attribute_count && peer_attr_class(d,&n->attributes[i])==0)++i;
        while(j<other->attribute_count && peer_attr_class(d,&other->attributes[j])==0)++j;
        bool end_i=(i>=n->attribute_count),end_j=(j>=other->attribute_count);
        if(end_i!=end_j)return false;
        if(end_i)break;
        const DomAttribute *a=&n->attributes[i++],*b=&other->attributes[j++];
        if(peer_attr_class(d,a)!=1 || peer_attr_class(d,b)!=1 ||
           a->name.length!=b->name.length || memcmp(html_string(&a->name),html_string(&b->name),a->name.length) ||
           a->value.length!=b->value.length || (a->value.length && memcmp(html_string(&a->value),html_string(&b->value),a->value.length)))
            return false;
    }
    if(same_chain){
        *same_chain=(peer->style_parent==parent) ||
            (parent && peer->style_parent && parent->chain_id && parent->chain_id==peer->style_parent->chain_id);
    }
    return true;
}
typedef struct {
    uint64_t features;
    unsigned pseudo_mask;
    bool normal_safe,pseudo_safe;
} SigSafetyProbe;
static AsterStatus probe_sheet_safety(CssSheet *sheet,void *opaque)
{
    SigSafetyProbe *p=opaque;
    if(sheet->has_containers){p->normal_safe=false;p->pseudo_safe=false;return ASTER_OK;}
    for(size_t first=0;first<sheet->rule_count && (p->normal_safe || p->pseudo_safe);first+=64){
        uint64_t cand=css_rule_candidates(sheet,first,p->features,UINT64_MAX);
        while(cand){
            size_t i=first+first_rule_bit(cand);
            cand&=cand-1;
            const CssRule *rule=&sheet->rules[i];
            if(rule->excluded_by_group)continue;
            if(!rule->selector->tree_static_unsafe)continue;
            if(rule->selector->pseudo_mask & p->pseudo_mask)p->pseudo_safe=false;
            if(rule->selector->pseudo_mask==0)p->normal_safe=false;
        }
    }
    return ASTER_OK;
}
static void compute_peer_static_flags(CssDocumentStyle *d,NodeStyle *data)
{
    data->sig_static_safe=false;
    data->sig_no_pseudos=false;
    if(d->has_containers || d->document->shadow_count || !d->observed_ready || d->inv_has_has || d->has_window_candidates)
        return;
    SigSafetyProbe probe={
        .features=css_selector_node_features(data->node),
        .pseudo_mask=d->pseudo_mask & ((1u<<CSS_PSEUDO_BEFORE)|(1u<<CSS_PSEUDO_AFTER)),
        .normal_safe=true,
        .pseudo_safe=true,
    };
    (void)css_sheet_visit(d->ua,&d->environment,probe_sheet_safety,&probe);
    for(CssSource *s=d->sheet_scope.first;s && (probe.normal_safe || probe.pseudo_safe);s=s->next)
        (void)css_sheet_visit(s->sheet,&d->environment,probe_sheet_safety,&probe);
    data->sig_static_safe=probe.normal_safe;
    data->sig_no_pseudos=probe.pseudo_safe && data->pseudos==NULL &&
        !css_computed_keyword(data->computed,CSS_DISPLAY,"list-item") &&
        !dom_modal(data->node) && !dom_popover_open(data->node) &&
        !dom_has_placeholder(data->node) && !dom_number_input(data->node) && !dom_file_input(data->node);
}
static AsterStatus sibling_style(CssDocumentStyle *d,NodeStyle *data,NodeStyle *parent,CssComputeEnvironment *env,
                                 uint64_t previous,StylePeerCache *cache,uint32_t *out_slot,bool *actual,bool *used,bool *skip_pseudos)
{
    AsterNode *n=data->node;
    *out_slot=UINT32_MAX;
    *skip_pseudos=false;
    if(data->computed || data->inline_block || !peer_node_eligible(d,n))return ASTER_OK;
    uint32_t base=peer_key_hash(d,n,parent)&PEER_CACHE_MASK;
    *out_slot=base;
    NodeStyle *peer=NULL;
    bool best_same_chain=false;
    for(uint32_t p=0;p<PEER_PROBE_LEN;++p){
        NodeStyle *cand=cache->peers[(base+p)&PEER_CACHE_MASK];
        if(!cand)break;
        bool sc=false;
        if(peer_compatible(d,n,parent,cand,&sc)){
            if(sc && cand->sig_static_safe){peer=cand;best_same_chain=true;break;}
            if(!peer || (sc && !best_same_chain)){peer=cand;best_same_chain=sc;}
        }
    }
    if(!peer){
        AsterNode *sibling=n->prev;
        while(sibling && sibling->type!=ASTER_NODE_ELEMENT)sibling=sibling->prev;
        NodeStyle *cand=sibling?sibling->style_data:NULL;
        bool sc=false;
        if(peer_compatible(d,n,parent,cand,&sc)){peer=cand;best_same_chain=sc;}
    }
    if(!peer)return ASTER_OK;
    bool n_state=(parent && parent->chain_has_state) || node_pointer_state(d,n)!=0;
    bool zero_match=best_same_chain && peer->sig_static_safe && !n_state && !peer->chain_has_state &&
        !d->has_containers && !d->document->shadow_count && d->observed_ready && !d->inv_has_has;
    AsterStatus status=ASTER_OK;
    if(!zero_match){
        CssReuseScan scan={.cache=peer->reuse,.probe=true,.equal=true};
        status=apply_reuse(d,CSS_ORIGIN_UA,n,&scan);
        if(status==ASTER_OK)status=apply_reuse(d,CSS_ORIGIN_AUTHOR,n,&scan);
        if(status!=ASTER_OK || !css_reuse_matches(&scan))return status;
    }else{
        data->input_reads=peer->input_reads;
        data->background_states=peer->background_states;
        data->other_states=peer->other_states;
        data->bg_color_states=peer->bg_color_states;
        data->shadow_states=peer->shadow_states;
    }
    if(env->font_local_demand && (!parent || (parent->rendered && !css_computed_keyword(parent->computed,CSS_DISPLAY,"none"))) &&
       !css_computed_keyword(peer->computed,CSS_DISPLAY,"none") && peer->computed->values[CSS_FONT_SIZE].data.number>0){
        for(const AsterNode *child=n->first;child;child=child->next){
            if(child->type!=ASTER_NODE_TEXT && child->type!=ASTER_NODE_CDATA)continue;
            AsterStringView text=aster_node_data(child);
            bool any=false;
            for(size_t k=0;k<text.length;++k){unsigned char c=(unsigned char)text.data[k];if(c!=' '&&c!='\t'&&c!='\n'&&c!='\r'&&c!='\f'){any=true;break;}}
            if(!any)continue;
            ++d->owner->callback_depth;
            status=env->font_local_demand(env->context,peer->computed,text.data,text.length);
            --d->owner->callback_depth;
            if(d->owner->closed)status=ASTER_CLOSED;
            if(status!=ASTER_OK)return status;
        }
    }
    status=css_reuse_copy_matches(d,data,peer->reuse);
    if(status==ASTER_OK)status=compute_node(d,data,parent,NULL,env,previous,0,false,actual,peer->computed);
    if(status==ASTER_OK){
        css_reuse_commit(d,data,parent);
        data->chain_id=best_same_chain && peer->chain_id ? peer->chain_id : ++cache->next_chain_id;
        data->chain_has_state=n_state;
        data->sig_static_safe=peer->sig_static_safe;
        data->sig_no_pseudos=peer->sig_no_pseudos;
        if(zero_match && peer->sig_no_pseudos && data->pseudos==NULL)*skip_pseudos=true;
        *used=true;
    }
    return status;
}
static AsterStatus flush_state_roots(CssDocumentStyle *d,uint64_t now)
{
    CssComputeEnvironment env=d->environment;
    const NodeStyle *scope=d->selectors.scope?d->selectors.scope->style_data:NULL;
    const CssComputed *root=scope?scope->computed:NULL;
    if(root){env.root_style=root;env.root_font_size=root->values[CSS_FONT_SIZE].data.number;env.root_line_height=root->used_line_height;}
    d->local_cascade=true;d->busy=true;
    bool actual=false,structural=false;CssMotionMask changed=0;
    AsterStatus status=css_document_motion_apply(d,now,false,&changed,&structural);
    for(unsigned i=0;i<d->state_count && status==ASTER_OK;++i){
        AsterNode *origin=d->state_roots[i];
        for(AsterNode *n=origin;n && status==ASTER_OK;n=style_next(n,origin)){
            if(n->type!=ASTER_NODE_ELEMENT)continue;
            NodeStyle *node=n->style_data;if(!node || node->generation!=d->generation)continue;
            if(d->owner->update_probe)++d->owner->update_probe->style_nodes;
            status=resolve_element(d,node,node->style_parent,&env,d->generation,0,false,&actual,NULL);
        }
        for(AsterNode *n=origin;n && status==ASTER_OK;n=style_next(n,origin)){
            if(n->type!=ASTER_NODE_ELEMENT)continue;
            NodeStyle *node=n->style_data;if(!node || node->generation!=d->generation)continue;env.element=n;
            status=css_document_motion_actual(d,node,&env);
            if(status==ASTER_OK)status=css_motion_sample_node(d,node,now,&changed,&structural,&d->motion_active);
        }
    }
    if(structural)++d->geometry_revision;
    d->local_motion_changes|=changed;d->local_motion_structure|=structural;
    d->local_cascade=false;d->busy=false;d->state_count=0;
    if(status!=ASTER_OK){css_document_motion_reset(d);d->dirty=true;}
    return status;
}
static inline uint64_t scope_ptr_bit(const AsterNode *p)
{
    uintptr_t v=(uintptr_t)p;
    v^=v>>16;
    return UINT64_C(1)<<((v>>4)&63u);
}
typedef struct {
    AsterNode *const *scopes;
    const uint8_t *flags;
    const uint64_t *desc;
    uint8_t count;
    uint64_t self_bloom;
    uint8_t desc_idx[64];
    uint8_t desc_count;
} ScopeMatcher;
static void scope_matcher_init(ScopeMatcher *m,AsterNode *const *scopes,const uint8_t *flags,const uint64_t *desc,uint8_t count)
{
    m->scopes=scopes;m->flags=flags;m->desc=desc;m->count=count;
    m->self_bloom=0;m->desc_count=0;
    for(uint8_t i=0;i<count;++i){
        if(flags[i] & CSS_INV_SELF)m->self_bloom|=scope_ptr_bit(scopes[i]);
        if(flags[i] & CSS_INV_DESCENDANTS)m->desc_idx[m->desc_count++]=i;
    }
}
static bool scope_matcher_hit(const ScopeMatcher *m,AsterNode *node,bool *style_only_hit)
{
    bool hit=false,non_style=false;
    if(m->self_bloom & scope_ptr_bit(node)){
        for(uint8_t i=0;i<m->count;++i){
            if(node==m->scopes[i] && (m->flags[i] & CSS_INV_SELF)){
                hit=true;
                if(!(m->flags[i] & CSS_INV_STYLE_ONLY))non_style=true;
                break;
            }
        }
    }
    if(!non_style && m->desc_count){
        for(uint8_t d=0;d<m->desc_count;++d){
            uint8_t i=m->desc_idx[d];
            if(node==m->scopes[i])continue;
            if(!within_attribute_scope(node,m->scopes[i]))continue;
            if((m->flags[i] & CSS_INV_DESC_ANY) || (css_selector_node_features(node) & m->desc[i])!=0){
                hit=true;non_style=true;break;
            }
        }
    }
    if(style_only_hit)*style_only_hit=hit && !non_style;
    return hit;
}
/* When a parent only changed visibility/pointer-events and this element's own
 * matched rules are unchanged, update inherited slots without re-cascading. */
static AsterStatus apply_vis_pe_inheritance(CssDocumentStyle *d,NodeStyle *data,NodeStyle *parent,bool *changed_out)
{
    *changed_out=false;
    CssComputed *cur=data->computed;
    const CssComputed *p=parent->computed;
    bool ch_vis=cur->inherits_visibility && !css_computed_value_equal(&cur->values[CSS_VISIBILITY],&p->values[CSS_VISIBILITY]);
    bool ch_pe=cur->inherits_pointer_events && !css_computed_value_equal(&cur->values[CSS_POINTER_EVENTS],&p->values[CSS_POINTER_EVENTS]);
    data->inherited_vis_pe_only=false;
    data->inherited_vars_only=false;
    data->vis_damaged=false;
    if(!ch_vis && !ch_pe){
        css_reuse_commit(d,data,parent);
        data->generation=d->generation;append_ordered(d,data);
        return ASTER_OK;
    }
    if(ch_vis || ch_pe){d->paint_fast_only=false;d->existing_paint_fast_only=false;}
    if(ch_vis && !local_paint_change(CSS_VISIBILITY,&cur->values[CSS_VISIBILITY],&p->values[CSS_VISIBILITY]))
        {++d->geometry_revision;++d->existing_geometry_revision;++d->non_topo_geometry_revision;}
    AsterStatus status=css_computed_set_vis_pe(cur,&d->value_pool,ch_vis,p->values[CSS_VISIBILITY],ch_pe,p->values[CSS_POINTER_EVENTS],!data->motion && !cur->animation_active);
    if(status!=ASTER_OK)return status;
    bool ancestor_damaged=parent->vis_damaged;
    if(ch_vis && d->document->view_style_damage && (!ancestor_damaged || data->node->ns==ASTER_NS_SVG))
        d->document->view_style_damage(d->document->view,data->node,data->pseudo,DOM_DAMAGE_PAINT_REBUILD);
    uint64_t old_inherited=data->inherited_version;
    data->computed_version=++d->computed_serial;
    if(ch_vis || !data->visual_version)data->visual_version=data->computed_version;
    data->inherited_version=data->computed_version;
    data->inherited_prev_version=old_inherited;
    data->inherited_vis_pe_only=true;
    data->vis_damaged=ch_vis && (ancestor_damaged || data->node->view_slot!=0);
    css_reuse_commit(d,data,parent);
    data->generation=d->generation;append_ordered(d,data);
    *changed_out=true;
    return ASTER_OK;
}
/* When a parent only changed custom properties and this element (and its
 * pseudos) neither defines nor substitutes any var(), forward the parent's
 * CssVariables pointer without re-cascading or damaging paint/layout. */
static void apply_vars_inheritance(CssDocumentStyle *d,NodeStyle *data,NodeStyle *parent)
{
    CssComputed *cur=data->computed;
    CssVariables *pv=parent->computed->variables;
    if(cur->variables!=pv){
        css_variables_retain(pv);
        css_variables_release(cur->variables);
        cur->variables=pv;
    }
    for(NodeStyle *p=data->pseudos;p;p=p->pseudo_next){
        if(p->computed && p->computed->variables!=pv){
            css_variables_retain(pv);
            css_variables_release(p->computed->variables);
            p->computed->variables=pv;
        }
    }
    uint64_t old_inherited=data->inherited_version;
    data->computed_version=++d->computed_serial;
    data->inherited_version=data->computed_version;
    data->inherited_prev_version=old_inherited;
    data->inherited_vis_pe_only=false;
    data->inherited_vars_only=true;
    data->vis_damaged=false;
    css_reuse_commit(d,data,parent);
    data->generation=d->generation;append_ordered(d,data);
}
/* Static presentation hints have no matched-rule cache. With a known
 * invalidation scope, their previous values are still usable when their
 * flat-tree parent and root were preserved through this cascade. */
static bool has_web_effect_target(const CssDocumentStyle *d,const AsterNode *n)
{
    for(const CssWebEffect *e=d->web_effects;e;e=e->next)
        if(e->target==n)return true;
    return false;
}
static bool static_inputs_unchanged(const CssDocumentStyle *d,const NodeStyle *data,
                                    const NodeStyle *parent,uint64_t previous_serial)
{
    return data->computed && !data->motion && !data->computed->animation_active &&
        !css_document_animations_specified(data->computed) && data->style_parent==parent &&
        (!parent || (parent->generation==d->generation && parent->computed_version<=previous_serial)) &&
        d->reuse_root_version<=previous_serial;
}
AsterStatus css_document_style_flush_at(CssDocumentStyle *d,uint64_t now)
{
    if (!d) return ASTER_INVALID;
    if (d->owner->closed) return ASTER_CLOSED;
    if (d->busy) return ASTER_BUSY;
    AsterStatus deferred=css_document_motion_take_error(d); if(deferred!=ASTER_OK)return deferred;
    if (!css_document_style_needs_update(d)) return ASTER_OK;
    if(d->theme_dirty || !d->generation){
        AsterStatus status=update_ua_sheet(d);
        if(status!=ASTER_OK)return status;
    }
    AsterNode *inline_scopes[INLINE_SCOPES];
    AsterNode **scopes=inline_scopes;
    uint8_t scope_flags[INLINE_SCOPES];
    uint64_t scope_desc[INLINE_SCOPES];
    unsigned scope_count=0;
    bool style_only_scopes=false,exact_scopes=false,has_tree_scopes=false,tree_scoped_active=false;
    bool had_state_scopes=d->attribute_scope_has_state;
    bool orig_dirty=d->dirty;
    bool orig_overflow=d->attribute_scope_overflow;
    bool scope_rev_ok=(d->revision!=d->document->revision && d->attribute_revision==d->document->revision) ||
        (d->revision==d->document->revision && had_state_scopes);
    if(!d->interaction_states && !d->dirty && !d->animation_dirty && !d->attribute_scope_overflow &&
       (d->attribute_scope_count || d->attribute_scope_has_tree) && scope_rev_ok && d->source_revision==d->document->sheet_changes+1){
        has_tree_scopes=d->attribute_scope_has_tree;
        style_only_scopes=d->attribute_scope_style_only && d->state_count==0 && !has_tree_scopes && !had_state_scopes;
        exact_scopes=style_only_scopes && d->attribute_scope_exact;
        for(unsigned i=0;i<d->state_count && !d->attribute_scope_overflow;++i)
            record_attribute_scope(d,d->state_roots[i]);
        if(!d->attribute_scope_overflow){
            scope_count=d->attribute_scope_count;
            tree_scoped_active=has_tree_scopes;
            if(scope_count>INLINE_SCOPES){
                scopes=d->self_scopes;
            }else if(scope_count){
                memcpy(scopes,d->attribute_scopes,scope_count*sizeof(*scopes));
                memcpy(scope_flags,d->attribute_scope_flags,scope_count*sizeof(*scope_flags));
                memcpy(scope_desc,d->attribute_scope_desc,scope_count*sizeof(*scope_desc));
            }
        }
    }
    clear_attribute_scopes(d);
    ++d->transition_generation;
    if(!had_state_scopes && css_document_local_pending(d)){
        struct AsterUpdateProbe *probe=d->owner->update_probe;
        uint64_t start=probe?aster_now_ns(d->owner):0;
        DomValidityMemo validity={0};d->validity_memo=&validity;
        AsterStatus status=flush_state_roots(d,now);
        d->validity_memo=NULL;
        if(probe)probe->style_ns+=aster_now_ns(d->owner)-start;
        return status;
    }
    uint64_t previous_serial=d->computed_serial;
    uint8_t input_changes=0;
    if(!d->dirty && !d->animation_dirty && d->revision==d->document->revision)
        input_changes=d->interaction_states;
    d->state_count=0;
    static int sprof_env_raw=-1;
    if(sprof_env_raw<0)sprof_env_raw=getenv("ASTER_ACC2D_PROF")!=NULL?1:0;
    bool sprof_rec=ASTER_PROF_CUR(d->owner)!=NULL;
    bool sprof_env=(sprof_env_raw!=0) || sprof_rec;
    uint64_t sp_entry=sprof_env?aster_now_ns(d->owner):0;
    CssMotionMask changed;bool structural;
    AsterStatus sampled=css_document_motion_apply(d,now,false,&changed,&structural);if(sampled!=ASTER_OK)return sampled;
    uint64_t sp_m1=sprof_env?(aster_now_ns(d->owner)-sp_entry):0;
    if(structural || d->animation_dirty)input_changes=0;
    /* Direct paint effects do not invalidate static siblings. Animated
     * custom properties still require the full base/actual cascade. */
    bool reuse_allowed=!d->custom_animation_dirty;
    /* Advancing an animation is not a new declaration change. Recompute its
     * variable consumers, retaining existing transition targets and clocks. */
    bool animation_only=!d->interaction_states && !had_state_scopes && !d->dirty && d->revision==d->document->revision;
    struct AsterUpdateProbe *probe=d->owner->update_probe;
    uint64_t start=probe?aster_now_ns(d->owner):0;
    DomValidityMemo validity={0};d->validity_memo=&validity;
    d->paint_fast_only=!d->dirty && !d->animation_dirty && !d->web_effects && !d->interaction_states && !structural;
    d->existing_paint_fast_only=!d->defaults_dirty && !d->animation_dirty && !d->web_effects && !structural;
    d->paint_z_changed=false;
    d->busy=true; d->dirty=true; AsterStatus status=ASTER_OK;
    if (d->defaults_dirty) {
        CssComputed *initial=NULL; status=css_computed_create(d->owner,NULL,NULL,NULL,&d->environment,&initial);
        if (status==ASTER_OK) { css_computed_destroy(d->initial); d->initial=initial; d->defaults_dirty=false; }
    }
    AsterNode *root=d->document->root;
    uint64_t sp_src0=sprof_env?aster_now_ns(d->owner):0;
    if(status==ASTER_OK)status=css_document_sources(d);
    uint64_t sp_src=sprof_env?(aster_now_ns(d->owner)-sp_src0):0;
    CssComputeEnvironment env=d->environment;
    bool actual_pass=animation_only || d->web_effects!=NULL;
    /* Pure attribute or pseudo-state edits only affect their invalidation
     * scopes. Keep generation and d->ordered intact instead of walking the
     * entire document tree and all document nodes. */
    bool scoped_only=status==ASTER_OK && scope_count>0 && !has_tree_scopes && !input_changes && !actual_pass &&
        !d->defaults_dirty && !d->web_effects && !d->has_window_candidates &&
        !structural && d->generation>0 && d->selectors.scope;
    uint64_t sp_t0=sprof_env?aster_now_ns(d->owner):0;
    unsigned sp_reason=0;
    if(sprof_env && !scoped_only){
        sp_reason=(scope_count==0?1u:0u)|(has_tree_scopes?2u:0u)|(input_changes?4u:0u)|
            (actual_pass?8u:0u)|(d->interaction_states?16u:0u)|(orig_overflow?32u:0u)|
            (!scope_rev_ok?64u:0u)|(orig_dirty?128u:0u);
    }
    NodeStyle *root_style=scoped_only ? (NodeStyle *)d->selectors.scope->style_data : NULL;
    if(scoped_only && (!root_style || !root_style->computed || root_style->generation!=d->generation))
        scoped_only=false;
    for(unsigned s=0;scoped_only && s<scope_count;++s){
        AsterNode *sc=scopes[s];
        NodeStyle *sd=sc && sc->type==ASTER_NODE_ELEMENT ? (NodeStyle *)sc->style_data : NULL;
        CssMotionMask size_motion=(1u<<CSS_MOTION_WIDTH_SLOT)|(1u<<CSS_MOTION_HEIGHT_SLOT);
        if(!sd || !sd->computed || sd->generation!=d->generation || sc->parent==root ||
           (d->has_containers && css_sparse_value(sd->computed,CSS_CONTAINER_TYPE)->keyword!=0) ||
           (sd->computed->animation_active & size_motion) ||
           (sd->motion && sd->motion->animations) || css_document_animations_specified(sd->computed) ||
           dom_shadow_root(sc) || dom_tree_root(sc,false)!=root){scoped_only=false;break;}
        if(sd->inline_block){
            for(size_t k=0;k<sd->inline_block->count;++k){
                CssProperty p=sd->inline_block->entries[k].assignment.property;
                if(p>=CSS_CORE_PROPERTY_COUNT && p<CSS_MOTION_PROPERTY_END){scoped_only=false;break;}
            }
        }
    }
    if(scoped_only){
        bool ordered_self=scopes!=inline_scopes;
        if(!ordered_self && scope_count>1){
            unsigned depths[INLINE_SCOPES];
            for(unsigned i=0;i<scope_count;++i)depths[i]=light_depth(scopes[i]);
            for(unsigned i=1;i<scope_count;++i){
                AsterNode *kn=scopes[i];uint8_t kf=scope_flags[i];uint64_t kdesc=scope_desc[i];unsigned kd=depths[i],j=i;
                while(j>0 && depths[j-1]>kd){
                    scopes[j]=scopes[j-1];scope_flags[j]=scope_flags[j-1];scope_desc[j]=scope_desc[j-1];depths[j]=depths[j-1];--j;
                }
                scopes[j]=kn;scope_flags[j]=kf;scope_desc[j]=kdesc;depths[j]=kd;
            }
        }
        d->scoped_flush=true;
        ScopeMatcher sm_scoped;
        if(!ordered_self)scope_matcher_init(&sm_scoped,scopes,scope_flags,scope_desc,(uint8_t)scope_count);
        env.root_style=root_style->computed;
        env.root_font_size=root_style->computed->values[CSS_FONT_SIZE].data.number;
        env.root_line_height=root_style->computed->used_line_height;
        d->reuse_root_version=root_style->computed_version;
        uint64_t previous=d->generation;
        uint64_t scoped_epoch=d->reuse_epoch;
        uint64_t flush_serial=d->computed_serial;
        bool fallback_full=false;
        unsigned sp_vis=0,sp_fast=0,sp_res=0,sp_reu=0;
        for(unsigned s=0;s<scope_count && status==ASTER_OK && !fallback_full;++s){
            AsterNode *scope=scopes[s];
            uint8_t sf=ordered_self?CSS_INV_SELF:scope_flags[s];
            uint64_t sd_mask=ordered_self?0:scope_desc[s];
            bool self_only_scope=!(sf & CSS_INV_DESCENDANTS);
            for(AsterNode *n=scope;n && status==ASTER_OK && !fallback_full;n=style_next(n,scope)){
                if(n->type!=ASTER_NODE_ELEMENT)continue;
                NodeStyle *data=n->style_data;
                if(!data || data->generation!=previous){fallback_full=true;break;}
                AsterNode *inherited=dom_flat_parent(n);
                NodeStyle *parent=inherited?inherited->style_data:NULL;
                if(n==scope && !(sf & CSS_INV_SELF))continue;
                if(n!=scope){
                    bool parent_inh_changed=parent && (parent->inherited_version>flush_serial ||
                        (parent->computed_version>flush_serial && data->computed && data->computed->inherits_noninherited));
                    if(!parent_inh_changed){
                        if(self_only_scope)continue;
                        if(!(sf & CSS_INV_DESC_ANY) && (css_selector_node_features(n) & sd_mask)==0)continue;
                    }
                }
                ++sp_vis;
                if(probe)++probe->style_nodes;
                bool skip_descendants=false;
                if((style_only_scopes || (sf & CSS_INV_STYLE_ONLY)) && n==scope){
                    bool fast_used=false;
                    status=try_resolve_inline_fast(d,data,parent,&env,d->generation,&fast_used);
                    if(status!=ASTER_OK)break;
                    if(fast_used){
                        ++sp_fast;
                        bool child_noninh=false;
                        for(AsterNode *ch=n->first;ch;ch=ch->next){
                            if(ch->type!=ASTER_NODE_ELEMENT)continue;
                            NodeStyle *cd=ch->style_data;
                            if(!cd || !cd->computed || cd->computed->inherits_noninherited){child_noninh=true;break;}
                        }
                        bool need_pseudos=false;
                        for(NodeStyle *p=data->pseudos;p;p=p->pseudo_next){
                            if(!p->computed || p->computed->inherits_noninherited || p->motion || p->computed->animation_active){
                                need_pseudos=true;break;
                            }
                        }
                        NodeStyle *prev_pseudos=data->pseudos;
                        if(need_pseudos)status=compute_pseudos(d,data,&env,previous,0,false,&actual_pass);
                        if(data->pseudos!=prev_pseudos){fallback_full=true;break;}
                        if(status==ASTER_OK && data->motion){env.element=n;status=css_document_motion_actual(d,data,&env);}
                        if(actual_pass || d->reuse_epoch!=scoped_epoch){fallback_full=true;break;}
                        if((exact_scopes || self_only_scope) && !child_noninh)break;
                        continue;
                    }
                }
                uint64_t old_inherited=data->inherited_version;
                bool old_rendered=data->rendered;
                bool eligible=reuse_allowed && (!dom_is(n,"img") || dom_image_dimensions(n)==n) && !dom_shadow_root(n) && !has_web_effect_target(d,n) && css_reuse_eligible(data);
                CssReuseScan scan={0};bool reused=false,vis_pe_fast=false,vis_pe_changed=false,vars_fast=false;
                bool cached=eligible && css_reuse_probe(d,data,parent,&scan);
                if(!cached && eligible && css_reuse_probe_vis_pe(d,data,parent,&scan))vis_pe_fast=true;
                if(!cached && !vis_pe_fast && eligible && css_reuse_probe_vars(d,data,parent,&scan))vars_fast=true;
                bool desc_unaffected=false;
                if(n!=scope){
                    if(ordered_self){
                        unsigned pos=self_position(scopes,scope_count,data->order_index);
                        desc_unaffected=pos==scope_count || scopes[pos]!=n;
                    }else desc_unaffected=!scope_matcher_hit(&sm_scoped,n,NULL);
                }
                bool unaffected=(style_only_scopes && n!=scope && (cached || vis_pe_fast || vars_fast || (!eligible && static_inputs_unchanged(d,data,parent,previous_serial)))) ||
                                (desc_unaffected && (cached || vis_pe_fast || vars_fast));
                reused=unaffected;
                if(!reused){
                    data->background_states=data->other_states=data->bg_color_states=data->shadow_states=0;
                }
                if((cached || vis_pe_fast || vars_fast) && !reused){
                    status=apply_reuse(d,CSS_ORIGIN_UA,n,&scan);
                    if(status==ASTER_OK)status=apply_reuse(d,CSS_ORIGIN_AUTHOR,n,&scan);
                    if(status!=ASTER_OK)break;
                    reused=css_reuse_matches(&scan);
                }
                if(reused){
                    ++sp_reu;
                    if(vis_pe_fast){
                        status=apply_vis_pe_inheritance(d,data,parent,&vis_pe_changed);
                    }else if(vars_fast){
                        apply_vars_inheritance(d,data,parent);
                    }else{
                        data->inherited_vis_pe_only=false;
                        data->inherited_vars_only=false;
                        data->vis_damaged=false;
                        if(!unaffected || cached)css_reuse_commit(d,data,parent);
                    }
                }else{
                    ++sp_res;
                    if(probe)++probe->style_resolved;
                    status=resolve_element(d,data,parent,&env,previous,0,false,&actual_pass,eligible?&scan:NULL);
                }
                if(status==ASTER_OK){
                    if(d->window_policy){
                        CssWindowCursor wcur={0};
                        classify_window(d,data,parent,&wcur);
                        if(d->has_window_candidates){fallback_full=true;break;}
                    }
                    bool keep_pseudos=((unaffected && !vis_pe_fast) || (vars_fast && reused) || (vis_pe_fast && reused && (!vis_pe_changed || !data->pseudos))) &&
                        retain_pseudos(d,data,previous,0);
                    NodeStyle *prev_pseudos=data->pseudos;
                    if(!keep_pseudos)
                        status=compute_pseudos(d,data,&env,previous,0,false,&actual_pass);
                    if(data->pseudos!=prev_pseudos){fallback_full=true;break;}
                    if(status==ASTER_OK && (data->motion || (data->computed && data->computed->motion))){env.element=n;status=css_document_motion_actual(d,data,&env);}
                    for(NodeStyle *p=data->pseudos;p && status==ASTER_OK;p=p->pseudo_next)
                        if(p->motion || (p->computed && p->computed->motion)){env.element=p->node;status=css_document_motion_actual(d,p,&env);}
                }
                if(actual_pass || d->reuse_epoch!=scoped_epoch){fallback_full=true;break;}
                if((exact_scopes || self_only_scope) && n==scope && data->inherited_version==old_inherited && data->rendered==old_rendered){
                    bool child_noninh=false;
                    for(AsterNode *ch=n->first;ch;ch=ch->next){
                        if(ch->type!=ASTER_NODE_ELEMENT)continue;
                        NodeStyle *cd=ch->style_data;
                        if(!cd || !cd->computed || cd->computed->inherits_noninherited){child_noninh=true;break;}
                    }
                    if(!child_noninh)skip_descendants=true;
                }
                if(skip_descendants)break;
            }
        }
        d->scoped_flush=false;
        if(!fallback_full){
            uint64_t sp_m2_0=sprof_env?aster_now_ns(d->owner):0;
            uint64_t before_nt=d->non_topo_geometry_revision;
            if(status==ASTER_OK)status=css_document_motion_apply(d,now,true,&changed,&structural);
            uint64_t sp_m2=sprof_env?(aster_now_ns(d->owner)-sp_m2_0):0;
            if(sprof_env){
                uint64_t dt=aster_now_ns(d->owner)-sp_t0;
                if(sprof_env_raw && dt+sp_m1+sp_src>2000000ULL)
                    fprintf(stderr,"    [PROF:style] scoped=1 cnt=%u vis=%u fast=%u reu=%u res=%u m1=%.2f src=%.2f loop=%.2f m2=%.2f mc=%zu pi=%d\n",
                        (unsigned)scope_count,sp_vis,sp_fast,sp_reu,sp_res,sp_m1/1e6,sp_src/1e6,(sp_m2_0-sp_t0)/1e6,sp_m2/1e6,d->motion_count,(int)d->motion_prev_inherited);
#if ASTER_INSPECTOR_ENABLE
                if(sprof_rec){
                    AsterFrameProf *fp=ASTER_PROF_CUR(d->owner);
                    fp->style_recorded=true;
                    fp->style_scoped_only=true;
                    fp->style_scope_count=(uint32_t)scope_count;
                    fp->style_visited+=sp_vis;
                    fp->style_fast+=sp_fast;
                    fp->style_reused+=sp_reu;
                    fp->style_resolved+=sp_res;
                    fp->style_motion1_ns+=sp_m1;
                    fp->style_sources_ns+=sp_src;
                    fp->style_loop_ns+=(sp_m2_0>=sp_t0?sp_m2_0-sp_t0:0);
                    fp->style_motion2_ns+=sp_m2;
                }
#endif
            }
            if(structural){d->paint_fast_only=false;if(d->non_topo_geometry_revision!=before_nt)d->existing_paint_fast_only=false;}
            if(status==ASTER_OK){d->revision=d->document->revision;d->dirty=d->animation_dirty=d->custom_animation_dirty=false;d->interaction_states=0;}
            else css_document_motion_reset(d);
            if(probe)probe->style_ns+=aster_now_ns(d->owner)-start;
#if SVG_ENABLE
            svg_hints_cache_clear(d);
#endif
            css_cascade_trim(d->cascade);
            d->validity_memo=NULL;d->busy=false;return status;
        }
        d->paint_fast_only=false;
    }
    uint64_t previous=d->generation; ++d->generation; ++d->class_generation;
    /* An order index is valid for a single generation. A general cascade
     * rebuilds that order and cannot use the expanded SELF filter. */
    if(scopes!=inline_scopes){scope_count=0;tree_scoped_active=false;}
    bool scope_active=scope_count>0 || tree_scoped_active;
    unsigned full_res=0,full_reu=0,full_unaff=0;
    ScopeMatcher sm={0};
    if(scope_count)scope_matcher_init(&sm,scopes,scope_flags,scope_desc,scope_count);
    if(!input_changes && !scope_active){d->relational_attributes=0;d->selection_states=0;d->style_attribute_siblings=false;}
    for(unsigned pass=animation_only?1u:0u;pass<(actual_pass?2u:1u) && status==ASTER_OK;++pass){
        uint64_t pass_serial=d->computed_serial;
        env=d->environment;d->ordered=d->ordered_tail=NULL;d->order_counter=0;if(!pass)d->has_window_candidates=false;if(!input_changes && !scope_active && (!pass || animation_only))d->pseudo_mask=0;d->reuse_root_version=0;
        CssWindowCursor cursor={0};
        StylePeerCache peer_cache={0};
        for (AsterNode *n=root->first;n && status==ASTER_OK;n=style_next(n,root)) {
            if (n->type!=ASTER_NODE_ELEMENT) continue;
            if(probe)++probe->style_nodes;
            NodeStyle *data; status=entry(d,n,&data); if (status!=ASTER_OK) break;
            if(!pass && !dom_shadow_root(n))seed_descendant_classes(d,data,n);
            if (n->parent==root) d->selectors.scope=n;
            AsterNode *inherited=dom_flat_parent(n);
            NodeStyle *parent=inherited?inherited->style_data:NULL;
            if(d->has_containers && !pass && data->style_parent && data->style_parent!=parent && n->first){
                for(AsterNode *sub=dom_flat_first(n);sub;sub=style_next(sub,n)){
                    if(sub->type==ASTER_NODE_ELEMENT && sub->style_data)
                        css_reuse_forget(d,(NodeStyle *)sub->style_data);
                }
            }
            bool eligible=reuse_allowed && (!dom_is(n,"img") || dom_image_dimensions(n)==n) && !dom_shadow_root(n) && !animation_only && !has_web_effect_target(d,n) && css_reuse_eligible(data);
            CssReuseScan scan={0};bool reused=false,vis_pe_fast=false,vis_pe_changed=false,vars_fast=false;
            bool cached=eligible && css_reuse_probe(d,data,parent,&scan);
            if(!cached && eligible && !pass && css_reuse_probe_vis_pe(d,data,parent,&scan))vis_pe_fast=true;
            if(!cached && !vis_pe_fast && eligible && !pass && css_reuse_probe_vars(d,data,parent,&scan))vars_fast=true;
            /* The two passes have the same DOM, rules and interaction state.
             * The first pass validated selector matches; parent and root inputs
             * must still match after their animated styles are resolved. */
            bool unaffected=false,inline_style_hit=false;
            if(!pass && data->generation==previous){
                if(input_changes){
                    bool motion_clean=!data->motion && (!data->computed || !data->computed->animation_active);
                    bool stable=cached ? scan.same_document :
                        (!eligible && static_inputs_unchanged(d,data,parent,previous_serial));
                    unaffected=motion_clean && stable && input_reads_unchanged(d,data,input_changes);
                }else if(scope_active && (!scope_count || !scope_matcher_hit(&sm,n,&inline_style_hit))){
                    unaffected=cached || vis_pe_fast || vars_fast || (!eligible && reuse_allowed && !changed && !structural &&
                        static_inputs_unchanged(d,data,parent,previous_serial));
                }
            }else if(pass && !animation_only && scope_active && reuse_allowed && !eligible &&
                     data->generation==d->generation){
                /* The base pass already validated this node. A recomputed
                 * animated parent or root advances the serial on this pass. */
                unaffected=static_inputs_unchanged(d,data,parent,pass_serial);
            }
            bool pass1_reused=cached && pass && !animation_only && data->generation==d->generation && scan.same_document;
            bool fast_inline_used=false;
            if(!unaffected && !pass1_reused && inline_style_hit && !pass && !animation_only && reuse_allowed){
                status=try_resolve_inline_fast(d,data,parent,&env,previous,&fast_inline_used);
                if(status!=ASTER_OK)break;
            }
            reused=unaffected || pass1_reused || fast_inline_used;
            if(!reused){
                data->background_states=data->other_states=data->bg_color_states=data->shadow_states=0;
                /* Clear only before a complete base and pseudo scan. */
                if(!pass && !input_changes && !scope_active && !vis_pe_fast && !vars_fast)data->input_reads=(CssInputReads){0};
            }
            if((cached || vis_pe_fast || vars_fast) && !reused){
                status=apply_reuse(d,CSS_ORIGIN_UA,n,&scan);
                if(status==ASTER_OK)status=apply_reuse(d,CSS_ORIGIN_AUTHOR,n,&scan);
                if(status!=ASTER_OK)break;
                reused=css_reuse_matches(&scan);
            }
            bool shared=false,skip_pseudos=false;
            uint32_t peer_slot=UINT32_MAX;
            if(reused){
                ++full_reu;if(unaffected)++full_unaff;
                data->chain_id=++peer_cache.next_chain_id;
                data->chain_has_state=(parent && parent->chain_has_state) || node_pointer_state(d,n)!=0;
                if(!pass && !data->chain_has_state && data->sig_static_safe && data->reuse && data->computed &&
                   !data->motion && !data->computed->animation_active && peer_node_eligible(d,n)){
                    uint32_t rslot=peer_key_hash(d,n,parent)&PEER_CACHE_MASK;
                    if(!peer_cache.peers[rslot])peer_cache.peers[rslot]=data;
                }
                if(fast_inline_used){
                    /* already committed and appended to d->ordered */
                }else if(vis_pe_fast){
                    status=apply_vis_pe_inheritance(d,data,parent,&vis_pe_changed);
                }else if(vars_fast){
                    apply_vars_inheritance(d,data,parent);
                }else{
                    data->inherited_vis_pe_only=false;
                    data->inherited_vars_only=false;
                    data->vis_damaged=false;
                    if(!unaffected || cached)css_reuse_commit(d,data,parent);
                    data->generation=d->generation;append_ordered(d,data);
                }
            }else{
                ++full_res;
                if(probe)++probe->style_resolved;
                if(eligible && !pass && !data->computed)
                    status=sibling_style(d,data,parent,&env,previous,&peer_cache,&peer_slot,&actual_pass,&shared,&skip_pseudos);
                if(status==ASTER_OK && !shared){
                    status=resolve_element(d,data,parent,&env,previous,pass,animation_only,&actual_pass,eligible?&scan:NULL);
                    data->chain_id=++peer_cache.next_chain_id;
                    data->chain_has_state=(parent && parent->chain_has_state) || node_pointer_state(d,n)!=0;
                }
            }
            if (status==ASTER_OK) {
                classify_window(d,data,parent,&cursor);
                if (n->parent==root) { env.root_style=data->computed; env.root_font_size=data->computed->values[CSS_FONT_SIZE].data.number; env.root_line_height=data->computed->used_line_height;d->reuse_root_version=data->computed_version; }
                bool keep_pseudos=skip_pseudos || (((unaffected && !vis_pe_fast) || pass1_reused || (vars_fast && reused) || (vis_pe_fast && reused && (!vis_pe_changed || !data->pseudos))) &&
                    retain_pseudos(d,data,previous,pass));
                if(!keep_pseudos)
                    status=compute_pseudos(d,data,&env,previous,pass,animation_only,&actual_pass);
                if(status==ASTER_OK && !reused && !shared && peer_slot<PEER_CACHE_SIZE && data->reuse && !data->motion &&
                   data->computed && !data->computed->animation_active && css_reuse_eligible(data)){
                    compute_peer_static_flags(d,data);
                    uint32_t ins=peer_slot;
                    for(uint32_t p=0;p<PEER_PROBE_LEN;++p){
                        uint32_t idx=(peer_slot+p)&PEER_CACHE_MASK;
                        if(!peer_cache.peers[idx]){ins=idx;break;}
                    }
                    peer_cache.peers[ins]=data;
                }
            }
        }
    }
    if(!actual_pass)for(NodeStyle *data=d->ordered;data && status==ASTER_OK;data=data->style_next)
        if(data->motion || (data->computed && data->computed->motion)){env.element=data->node;status=css_document_motion_actual(d,data,&env);}
    if(d->motion_active)for(AsterNode *n=d->document->nodes;n && status==ASTER_OK;n=n->all_next){NodeStyle *data=n->style_data;
        if(data)for(NodeStyle *item=data;item && status==ASTER_OK;item=item==data?data->pseudos:item->pseudo_next)
            if(item->generation!=d->generation && item->motion){item->rendered=false;env.element=item->node;status=css_document_motion_reconcile(d,item,NULL,false,&env);}}
    uint64_t before_nt_full=d->non_topo_geometry_revision;
    if(status==ASTER_OK)status=css_document_motion_apply(d,now,true,&changed,&structural);
    if(changed || structural)d->paint_fast_only=false;
    if(structural && d->non_topo_geometry_revision!=before_nt_full)d->existing_paint_fast_only=false;
    if (status==ASTER_OK) { d->revision=d->document->revision; d->dirty=d->animation_dirty=d->custom_animation_dirty=false; d->interaction_states=0; }
    else css_document_motion_reset(d);
    if(sprof_env){
        uint64_t dt=aster_now_ns(d->owner)-sp_t0;
        if(sprof_env_raw && dt>2000000ULL){
            fprintf(stderr,"    [PROF:style] scoped=0 reason=0x%x cnt=%u ts=%d res=%u reu=%u un=%u dt=%.2fms\n",
                sp_reason,(unsigned)scope_count,(int)tree_scoped_active,full_res,full_reu,full_unaff,dt/1e6);
        }
#if ASTER_INSPECTOR_ENABLE
        if(sprof_rec){
            AsterFrameProf *fp=ASTER_PROF_CUR(d->owner);
            fp->style_recorded=true;
            fp->style_scoped_only=false;
            fp->style_fallback_mask=sp_reason;
            fp->style_scope_count=(uint32_t)scope_count;
            fp->style_resolved+=full_res;
            fp->style_reused+=full_reu;
            fp->style_unaffected+=full_unaff;
            fp->style_motion1_ns+=sp_m1;
            fp->style_sources_ns+=sp_src;
            fp->style_loop_ns+=dt;
        }
#endif
    }
    if(probe)probe->style_ns+=aster_now_ns(d->owner)-start;
#if SVG_ENABLE
    svg_hints_cache_clear(d);
#endif
    css_cascade_trim(d->cascade);
    d->validity_memo=NULL;d->busy=false; return status;
}
AsterStatus css_document_style_flush(CssDocumentStyle *d)
{ return css_document_style_flush_at(d,d?aster_render_now_ns(d->owner):0); }
AsterStatus css_document_style_get(CssDocumentStyle *d,AsterNode *node,const CssComputed **out)
{
    if (out) *out=NULL;
    if (!d || !node || !out || node->document!=d->document) return ASTER_INVALID;
    AsterNode *top=dom_tree_root(node,true);
    if (top!=d->document->root) return ASTER_NOT_FOUND;
    AsterStatus status=css_document_style_flush(d); if (status!=ASTER_OK) return status;
    while (node && node->type!=ASTER_NODE_ELEMENT) node=dom_flat_parent(node);
    NodeStyle *data=node ? node->style_data : NULL;
    if((!data || data->generation!=d->generation) && d->document->view_query_node){
        status=d->document->view_query_node(d->document->view,node);
        if(status!=ASTER_OK)return status;
        data=node?node->style_data:NULL;
    }
    if (!data || data->generation!=d->generation) return ASTER_NOT_FOUND;
    *out=data->computed; return ASTER_OK;
}

uint64_t css_document_style_version(const AsterNode *node)
{
    const NodeStyle *data=node ? node->style_data : NULL;
    return data ? data->computed_version : 0;
}

uint64_t css_document_visual_style_version(const AsterNode *node)
{
    const NodeStyle *data=node ? node->style_data : NULL;
    return data ? (data->visual_version ? data->visual_version : data->computed_version) : 0;
}

AsterStatus css_document_pseudo_get(CssDocumentStyle *d,AsterNode *node,CssPseudo pseudo,bool query,const CssComputed **out)
{
    if(out)*out=NULL;
    if(!d || !node || !out || node->document!=d->document || node->type!=ASTER_NODE_ELEMENT ||
        (pseudo!=CSS_PSEUDO_BEFORE && pseudo!=CSS_PSEUDO_AFTER && pseudo!=CSS_PSEUDO_PLACEHOLDER && pseudo!=CSS_PSEUDO_SPIN_BUTTON && pseudo!=CSS_PSEUDO_FILE_BUTTON && pseudo!=CSS_PSEUDO_BACKDROP && pseudo!=CSS_PSEUDO_DETAILS_CONTENT && pseudo!=CSS_PSEUDO_MARKER && pseudo!=CSS_PSEUDO_SELECTION))return ASTER_INVALID;
    if(pseudo==CSS_PSEUDO_DETAILS_CONTENT && dom_is(node,"details") && dom_shadow_root(node) && dom_shadow_root(node)->last)
        return css_document_style_get(d,dom_shadow_root(node)->last,out);
    const CssComputed *normal;AsterStatus status=css_document_style_get(d,node,&normal);if(status!=ASTER_OK)return status;
    NodeStyle *origin=node->style_data,*data=pseudo_entry(origin,pseudo);
    if(!data && query){
        if(d->document->view_invalidate){status=d->document->view_invalidate(d->document->view);if(status!=ASTER_OK)return status;}
        status=add_pseudo(d,origin,pseudo,&data);if(status!=ASTER_OK)return status;
        d->dirty=true;status=css_document_style_flush(d);if(status!=ASTER_OK)return status;}
    if(!data || data->generation!=d->generation)return ASTER_NOT_FOUND;
    *out=data->computed;return ASTER_OK;
}
