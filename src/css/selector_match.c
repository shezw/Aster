/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "selector_internal.h"
#include "dom_internal.h"
#include "validation.h"
#include "edit.h"
typedef struct {
    const AsterNode *scope,*host,*subject;
    const CssPartTarget *part;
    CssInputReads *reads;
    uint8_t related_inputs;
    AsterStatus *status;
    DomValidityMemo *validity;
    uint32_t (*state)(void *,const AsterNode *);
    void *context;
#if SVG_ENABLE
    const CssSelectorTree *tree;
#endif
} MatchContext;
#if SVG_ENABLE
#define INSTANCE(ctx) ((ctx) && (ctx)->tree)
static bool instance_root(const AsterNode *n,const CssSelectorTree *tree)
{return tree && (tree->children?n->parent==tree->root:n==tree->root);}
#else
#define INSTANCE(ctx) false
#endif
static const AsterNode *parent(const AsterNode *n,const MatchContext *ctx)
{
#if SVG_ENABLE
    if(INSTANCE(ctx) && instance_root(n,ctx->tree))return NULL;
#else
    (void)ctx;
#endif
    if(ctx && ctx->host){
        if(n==ctx->host)return NULL;
        if(dom_shadow_host(n->parent)==ctx->host)return ctx->host;
    }
    return n->parent;
}
static const AsterNode *sibling(const AsterNode *n,const MatchContext *ctx,bool after)
{
#if SVG_ENABLE
    if(INSTANCE(ctx) && !ctx->tree->children && n==ctx->tree->root)return NULL;
#else
    (void)ctx;
#endif
    return after?n->next:n->prev;
}
#if SVG_ENABLE
static const AsterNode *inherited_parent(const AsterNode *n,const CssSelectorTree **tree)
{
    if(instance_root(n,*tree)){const AsterNode *host=(*tree)->host;*tree=(*tree)->parent;return host;}
    return n->parent;
}
static const AsterNode *direction_parent(const AsterNode *n,void *cursor)
{return inherited_parent(n,cursor);}
#endif
static unsigned lower(unsigned c) { return c>='A' && c<='Z' ? c+32 : c; }
static bool equal(AsterStringView a,AsterStringView b,bool fold)
{
    if (a.length!=b.length) return false;
    for (size_t i=0;i<a.length;++i) {
        unsigned x=(unsigned char)a.data[i],y=(unsigned char)b.data[i];
        if ((fold ? lower(x) : x)!=(fold ? lower(y) : y)) return false;
    }
    return true;
}
static bool literal(AsterStringView a,const char *b)
{ return equal(a,(AsterStringView){b,strlen(b)},true); }
static bool space(unsigned c) { return c==9 || c==10 || c==12 || c==13 || c==32; }
static uint32_t identifier_hash(uint32_t hash,AsterStringView value)
{
    for(size_t i=0;i<value.length;++i){
        hash^=lower((unsigned char)value.data[i]);
        hash*=UINT32_C(16777619);
    }
    return hash;
}
static AsterStringView next_class(AsterStringView value,size_t *at)
{
    while(*at<value.length && space((unsigned char)value.data[*at]))++*at;
    size_t start=*at;
    while(*at<value.length && !space((unsigned char)value.data[*at]))++*at;
    return (AsterStringView){value.data+start,*at-start};
}
uint8_t css_ancestor_class_bit(AsterStringView name)
{
    uint32_t hash=identifier_hash(UINT32_C(2166136261),name);
    uint8_t bit=(uint8_t)(hash^(hash>>16));
    return bit?bit:255;
}
bool css_selector_may_match_ancestors(const AsterSelector *s,const AsterNode *n,CssAncestorFilter *filter)
{
    if(!s->needs_ancestor_class)return true;
    if(!filter->ready){
        enum { MAX_FILTER_DEPTH=64 };
        unsigned depth=0;
        for(const AsterNode *p=n->parent;p;p=p->parent){
            /* Bound speculative work on deep trees. Unexamined ancestors
             * may supply any class, so leave every bit possible. */
            if(depth++==MAX_FILTER_DEPTH){
                memset(filter->classes,0xff,sizeof(filter->classes));
                break;
            }
            AsterStringView value=aster_node_attribute(p,"class",NULL);
            for(size_t at=0;at<value.length;){
                AsterStringView name=next_class(value,&at);
                if(name.length){
                    uint8_t bit=css_ancestor_class_bit(name);
                    filter->classes[bit/64]|=UINT64_C(1)<<(bit%64);
                }
            }
        }
        filter->ready=true;
    }
    for(uint32_t i=s->lists[s->root].first;i!=SEL_NONE;i=s->branches[i].next){
        uint8_t bit=s->branches[i].ancestor_class;
        if(filter->classes[bit/64] & (UINT64_C(1)<<(bit%64)))return true;
    }
    return false;
}
uint64_t css_selector_feature(SelKind kind,AsterStringView value)
{
    uint32_t hash=identifier_hash(UINT32_C(2166136261)^(unsigned)kind,value);
    return (UINT64_C(1)<<(hash&63)) | (UINT64_C(1)<<((hash>>6)&63));
}
uint64_t css_selector_node_features(const AsterNode *n)
{
    uint64_t features=css_selector_feature(SEL_TYPE,(AsterStringView){html_string(&n->name),n->name.length});
    AsterStringView id=aster_node_attribute(n,"id",NULL),classes=aster_node_attribute(n,"class",NULL);
    if(id.length)features|=css_selector_feature(SEL_ID,id);
    for(size_t i=0;i<classes.length;){
        AsterStringView name=next_class(classes,&i);
        if(name.length)features|=css_selector_feature(SEL_CLASS,name);
    }
    return features;
}
/* css_selector_candidate is inline in selector_internal.h */
static bool present(const AsterNode *n,const char *name)
{ bool found=false; (void)aster_node_attribute(n,name,&found); return found; }
static bool control(const AsterNode *n)
{ return n->ns==ASTER_NS_HTML && dom_name_in(n,"button input select textarea optgroup option fieldset"); }
static bool disabled(const AsterNode *n){return dom_control_disabled(n); }
static bool required_control(const AsterNode *n)
{
    if (n->ns!=ASTER_NS_HTML) return false;
    if (dom_is(n,"select") || dom_is(n,"textarea")) return true;
    if (!dom_is(n,"input")) return false;
    AsterStringView type=dom_control_attr(n,"type",NULL);
    return !(literal(type,"hidden") || literal(type,"range") || literal(type,"color") ||
        literal(type,"submit") || literal(type,"reset") || literal(type,"button") || literal(type,"image"));
}
static bool writable(const AsterNode *n)
{
    if (n->ns!=ASTER_NS_HTML) return false;
    if (dom_is(n,"textarea")) return !disabled(n) && !present(n,"readonly");
    if (dom_is(n,"input")) {
        AsterStringView type=dom_control_attr(n,"type",NULL);
        if (literal(type,"checkbox") || literal(type,"radio") || literal(type,"file") || !required_control(n)) return false;
        return !disabled(n) && !present(n,"readonly");
    }
    return dom_content_editable(n);
}
static bool same_type(const AsterNode *a,const AsterNode *b)
{ return a->ns==b->ns && a->name.length==b->name.length && !memcmp(html_string(&a->name),html_string(&b->name),a->name.length); }
static bool match_list(const AsterSelector *,uint32_t,const AsterNode *,const MatchContext *);
static bool match_relative(const AsterSelector *,uint32_t,const AsterNode *,const MatchContext *);
static bool attribute(const AsterSelector *s,const SelTest *t,const AsterNode *n)
{
    AsterStringView name=sel_text(s,t->name),wanted=sel_text(s,t->value);
    for (size_t i=0;i<n->attribute_count;++i) {
        const DomAttribute *attr=&n->attributes[i];
        if (t->ns && attr->ns!=ASTER_NS_NONE) continue;
        if (!equal((AsterStringView){html_string(&attr->name),attr->name.length},name,dom_html_element(n))) continue;
        if (!t->op) return true;
        AsterStringView value={html_string(&attr->value),attr->value.length};
        bool fold=t->fold==1;
        if (!t->fold && n->ns==ASTER_NS_HTML) {
            static const char *const insensitive[]={"accept","accept-charset","align","alink","axis","bgcolor","charset","clear","codetype","color","compact","declare","defer","dir","direction","disabled","enctype","face","frame","hreflang","http-equiv","lang","language","link","media","method","multiple","nohref","noresize","noshade","nowrap","readonly","rel","rev","rules","scope","scrolling","selected","shape","target","text","type","valign","valuetype","vlink"};
            for (size_t j=0;j<sizeof(insensitive)/sizeof(*insensitive);++j) if (literal(name,insensitive[j])) { fold=true; break; }
        }
        bool matches=false;
        if (t->op=='=') matches=equal(value,wanted,fold);
        else if (t->op=='~') matches=dom_contains_token(value,wanted,fold);
        else if (t->op=='|') matches=value.length>=wanted.length && equal((AsterStringView){value.data,wanted.length},wanted,fold) &&
            (value.length==wanted.length || value.data[wanted.length]=='-');
        else if (wanted.length && value.length>=wanted.length) {
            if (t->op=='^') matches=equal((AsterStringView){value.data,wanted.length},wanted,fold);
            else if (t->op=='$') matches=equal((AsterStringView){value.data+value.length-wanted.length,wanted.length},wanted,fold);
            else for (size_t j=0;j<=value.length-wanted.length && !matches;++j) matches=equal((AsterStringView){value.data+j,wanted.length},wanted,fold);
        }
        if (matches) return true;
    }
    return false;
}
static bool input_state(const AsterNode *n,const MatchContext *ctx,uint8_t bit)
{
    if (INSTANCE(ctx)) return false;
    uint32_t state=0;
    if(ctx && ctx->state)state=ctx->state(ctx->context,n);
    else if(n->document->view_state)state=n->document->view_state(n->document->view,n);
    if(ctx && ctx->reads){
        /* An earlier sibling may inspect this node before it has a style
         * entry. Keep the conservative source bits with the DOM node. */
        if(ctx->related_inputs & bit)((AsterNode *)n)->related_input_reads|=bit;
        if(n==ctx->subject){
            ctx->reads->own|=bit;
            ctx->reads->values=(ctx->reads->values & ~bit) | (state & bit);
        }else{
            ctx->reads->external|=bit;
        }
    }
    return (state & bit)!=0;
}
static bool test(const AsterSelector *s,const SelTest *t,const AsterNode *n,const MatchContext *ctx)
{
    switch (t->kind) {
    case SEL_TYPE: return (!t->ns || n->ns==ASTER_NS_NONE) && equal((AsterStringView){html_string(&n->name),n->name.length},sel_text(s,t->name),dom_html_element(n));
    case SEL_UNIVERSAL: return !t->ns || n->ns==ASTER_NS_NONE;
    case SEL_ID: return equal(aster_node_attribute(n,"id",NULL),sel_text(s,t->name),n->document->mode==ASTER_QUIRKS);
    case SEL_CLASS: return dom_contains_token(aster_node_attribute(n,"class",NULL),sel_text(s,t->name),n->document->mode==ASTER_QUIRKS);
    case SEL_ATTRIBUTE: return attribute(s,t,n);
    case SEL_HAS: return match_relative(s,t->sublist,n,ctx);
    case SEL_NOT: return !match_list(s,t->sublist,n,ctx);
    case SEL_IS: case SEL_WHERE: return match_list(s,t->sublist,n,ctx);
    case SEL_ROOT: {const AsterNode *p=parent(n,ctx);return p && p->type==ASTER_NODE_DOCUMENT;}
    case SEL_HOST:{
        if(!ctx || !ctx->host || n!=ctx->host)return false;
        if(t->sublist==SEL_NONE)return true;
        MatchContext outer=*ctx;outer.host=NULL;return match_list(s,t->sublist,n,&outer);
    }
    case SEL_SCOPE: {
        if(INSTANCE(ctx))return false;
        const AsterNode *scope=ctx && ctx->scope ? ctx->scope : n->document->root;
        if (scope->type==ASTER_NODE_DOCUMENT) { scope=scope->first; while (scope && scope->type!=ASTER_NODE_ELEMENT) scope=scope->next; }
        return n==scope;
    }
    case SEL_EMPTY:
        for (AsterNode *child=n->first;child;child=child->next)
            if (child->type==ASTER_NODE_ELEMENT || ((child->type==ASTER_NODE_TEXT || child->type==ASTER_NODE_CDATA) && child->data.length)) return false;
        return true;
    case SEL_FIRST_CHILD: case SEL_LAST_CHILD: case SEL_ONLY_CHILD:
    case SEL_FIRST_TYPE: case SEL_LAST_TYPE: case SEL_ONLY_TYPE:
    case SEL_NTH_CHILD: case SEL_NTH_LAST_CHILD: case SEL_NTH_TYPE: case SEL_NTH_LAST_TYPE: {
        bool of_type=t->kind==SEL_FIRST_TYPE || t->kind==SEL_LAST_TYPE || t->kind==SEL_ONLY_TYPE || t->kind==SEL_NTH_TYPE || t->kind==SEL_NTH_LAST_TYPE;
        bool backwards=t->kind==SEL_LAST_CHILD || t->kind==SEL_LAST_TYPE || t->kind==SEL_NTH_LAST_CHILD || t->kind==SEL_NTH_LAST_TYPE;
        bool only=t->kind==SEL_ONLY_CHILD || t->kind==SEL_ONLY_TYPE;
        if (t->sublist!=SEL_NONE && !match_list(s,t->sublist,n,ctx)) return false;
        int64_t before=0,after=0;
        for (const AsterNode *p=sibling(n,ctx,false);p;p=sibling(p,ctx,false)) if (p->type==ASTER_NODE_ELEMENT && (!of_type || same_type(p,n)) &&
            (t->sublist==SEL_NONE || match_list(s,t->sublist,p,ctx))) ++before;
        for (const AsterNode *p=sibling(n,ctx,true);p;p=sibling(p,ctx,true)) if (p->type==ASTER_NODE_ELEMENT && (!of_type || same_type(p,n)) &&
            (t->sublist==SEL_NONE || match_list(s,t->sublist,p,ctx))) ++after;
        if (only) return !before && !after;
        int64_t index=(backwards ? after : before)+1;
        if (t->kind<SEL_NTH_CHILD) return index==1;
        int64_t difference=index-t->b;
        return t->a ? difference/t->a>=0 && difference%t->a==0 : !difference;
    }
    case SEL_HOVER: return input_state(n,ctx,ASTER_STATE_HOVER);
    case SEL_ACTIVE: return input_state(n,ctx,ASTER_STATE_ACTIVE);
    case SEL_FOCUS: return input_state(n,ctx,ASTER_STATE_FOCUS);
    case SEL_FOCUS_VISIBLE: return input_state(n,ctx,ASTER_STATE_FOCUS_VISIBLE);
    case SEL_FOCUS_WITHIN: return input_state(n,ctx,ASTER_STATE_FOCUS_WITHIN);
    case SEL_MODAL: return dom_modal(n);
    case SEL_OPEN:
        if (dom_is(n,"details")) return present(n,"open");
        if (dom_is(n,"dialog")) return dom_dialog_open((AsterNode *)n);
        return dom_popover_open(n);
    case SEL_POPOVER_OPEN: return dom_popover_open(n);
    case SEL_DEFAULT:
        if (dom_is(n,"option")) return present(n,"selected");
        if (dom_is(n,"input")) {
            AsterStringView type=dom_control_attr(n,"type",NULL);
            if (literal(type,"checkbox") || literal(type,"radio")) return present(n,"checked");
        }
        if (dom_submit_button(n) && n->form_owner) {
            for (AsterNode *c=dom_form_next_control(n->form_owner,NULL);c;c=dom_form_next_control(n->form_owner,c))
                if (dom_submit_button(c)) return c==n;
        }
        return false;
    case SEL_IN_RANGE: case SEL_OUT_OF_RANGE: {
        int range=0;
        if (*ctx->status==ASTER_OK) *ctx->status=dom_selector_range((AsterNode *)n,&range);
        return range==(t->kind==SEL_IN_RANGE?1:2);
    }
    case SEL_PAUSED: return (n->script_flags & DOM_MEDIA_ELEMENT)!=0 && !n->media_playing;
    case SEL_PLAYING: return (n->script_flags & DOM_MEDIA_ELEMENT)!=0 && n->media_playing;
    case SEL_STATE: return dom_custom_state_has(n,sel_text(s,t->value));
    case SEL_ENABLED: return control(n) && !disabled(n);
    case SEL_DISABLED: return disabled(n);
    case SEL_VALID: case SEL_INVALID: {
        if(*ctx->status!=ASTER_OK)return false;
        DomValidity state;
        *ctx->status=dom_selector_validity((AsterNode *)n,ctx->validity,&state);
        return state==(t->kind==SEL_VALID?DOM_VALIDITY_VALID:DOM_VALIDITY_INVALID);
    }
    case SEL_USER_VALID: case SEL_USER_INVALID: {
        if(!n->user_interacted || *ctx->status!=ASTER_OK)return false;
        DomValidity state;
        *ctx->status=dom_selector_validity((AsterNode *)n,ctx->validity,&state);
        return state==(t->kind==SEL_USER_VALID?DOM_VALIDITY_VALID:DOM_VALIDITY_INVALID);
    }
    case SEL_PLACEHOLDER_SHOWN: {
        bool shown=false;
        if(*ctx->status==ASTER_OK)*ctx->status=dom_placeholder_shown((AsterNode *)n,&shown);
        return shown;
    }
    case SEL_CHECKED:
        if (dom_is(n,"option")) return n->selected;
        if (dom_is(n,"input")) {
            AsterStringView type=dom_control_attr(n,"type",NULL);
            return (literal(type,"radio") || literal(type,"checkbox")) && n->checked;
        }
        return false;
    case SEL_INDETERMINATE:
        if(dom_is(n,"input")){
            AsterStringView type=dom_control_attr(n,"type",NULL);
            if(literal(type,"checkbox"))return n->indeterminate;
            if(literal(type,"radio"))return dom_radio_checked((AsterNode *)n)==NULL;
        }
        if(dom_is(n,"progress"))return !present(n,"value");
        return input_state(n,ctx,ASTER_STATE_INDETERMINATE);
    case SEL_REQUIRED: return required_control(n) && present(n,"required");
    case SEL_OPTIONAL: return required_control(n) && !present(n,"required");
    case SEL_DEFINED: return n->custom_status==DOM_UNCUSTOMIZED || n->custom_status==DOM_CUSTOM;
    case SEL_READ_ONLY: return !writable(n);
    case SEL_READ_WRITE: return writable(n);
    case SEL_LINK: return n->ns==ASTER_NS_HTML && dom_name_in(n,"a area") && present(n,"href");
    case SEL_TARGET: {
        if(INSTANCE(ctx))return false;
        AsterStringView fragment={html_string(&n->document->fragment),n->document->fragment.length};
        if (!fragment.length || (!equal(aster_node_attribute(n,"id",NULL),fragment,false) &&
            !(dom_is(n,"a") && equal(aster_node_attribute(n,"name",NULL),fragment,false)))) return false;
        return dom_fragment_element(n->document,fragment.data,fragment.length)==n;
    }
    case SEL_VISITED: case SEL_PART: case SEL_PSEUDO_ELEMENT: return false;
    case SEL_DIR: {
        DomDirection dir;
#if SVG_ENABLE
        const CssSelectorTree *tree=ctx?ctx->tree:NULL;
        dir=dom_direction(n,tree?direction_parent:NULL,&tree,ctx->status);
#else
        dir=dom_direction(n,NULL,NULL,ctx->status);
#endif
        return *ctx->status==ASTER_OK && literal(sel_text(s,t->value),dir==DOM_DIR_RTL?"rtl":"ltr");
    }
    case SEL_LANG: {
        AsterStringView wanted=sel_text(s,t->value);
#if SVG_ENABLE
        const CssSelectorTree *tree=ctx?ctx->tree:NULL;
        for (const AsterNode *p=n;p;p=inherited_parent(p,&tree)) {
#else
        for (const AsterNode *p=n;p;p=p->parent) {
#endif
            bool found; AsterStringView value=aster_node_attribute(p,"lang",&found);
            if (found) return value.length>=wanted.length &&
                equal((AsterStringView){value.data,wanted.length},wanted,true) && (value.length==wanted.length || value.data[wanted.length]=='-');
        }
        return false;
    }
    }
    return false;
}
static bool match_compound(const AsterSelector *s,uint32_t index,const AsterNode *n,const MatchContext *ctx,CssPseudo pseudo,const AsterNode *anchor)
{
    if (!n || n==anchor || n->type!=ASTER_NODE_ELEMENT) return false;
    const SelCompound *compound=&s->compounds[index];
    bool generated=false,host_test=false;
    const AsterNode *subject=n;
    for (uint32_t i=compound->first;i!=SEL_NONE;i=s->tests[i].next) {
        const SelTest *t=&s->tests[i];
        if(t->kind==SEL_HOST)host_test=true;
        if(t->kind==SEL_PART){
            if(!ctx || !ctx->part || n!=ctx->part->origin)return false;
            AsterStringView required=sel_text(s,t->value);
            for(size_t j=0;j<required.length;){
                const char *word=required.data+j;
                size_t len=strlen(word);
                if(!dom_contains_token(ctx->part->names,(AsterStringView){word,len},false))return false;
                j+=len+1;
            }
            subject=ctx->part->element;
        }else if(t->kind==SEL_PSEUDO_ELEMENT){if(!pseudo || t->a!=(int)pseudo)return false;generated=true;}
        else if(!test(s,t,subject,ctx))return false;
    }
    if(ctx && n==ctx->host && !host_test)return false;
    if(pseudo && !generated)return false;
    if (compound->previous==SEL_NONE) {
        if (!anchor) return true;
        if (compound->relation=='>') return parent(n,ctx)==anchor;
        if (compound->relation==' ') {
            for (const AsterNode *p=parent(n,ctx);p;p=parent(p,ctx)) if (p==anchor) return true;
        } else {
            for (const AsterNode *p=sibling(n,ctx,false);p;p=sibling(p,ctx,false)) {
                if (p==anchor) return true;
                if (p->type==ASTER_NODE_ELEMENT && compound->relation=='+') break;
            }
        }
        return false;
    }
    if (compound->relation=='>') return match_compound(s,compound->previous,parent(n,ctx),ctx,CSS_PSEUDO_NONE,anchor);
    if (compound->relation==' ') {
        for (const AsterNode *p=parent(n,ctx);p;p=parent(p,ctx)) if (match_compound(s,compound->previous,p,ctx,CSS_PSEUDO_NONE,anchor)) return true;
    } else {
        for (const AsterNode *p=sibling(n,ctx,false);p;p=sibling(p,ctx,false)) if (p->type==ASTER_NODE_ELEMENT) {
            if (match_compound(s,compound->previous,p,ctx,CSS_PSEUDO_NONE,anchor)) return true;
            if (compound->relation=='+') break;
        }
    }
    return false;
}
/* The leading combinator bounds candidate roots. Later sibling steps may
 * widen '+' before the first descent. Check chains right-to-left against
 * their anchor without materializing a candidate list or recursing on DOM depth. */
static bool match_relative(const AsterSelector *s,uint32_t list,const AsterNode *anchor,const MatchContext *ctx)
{
    bool host=ctx && ctx->host==anchor;
    for (uint32_t i=s->lists[list].first;i!=SEL_NONE;i=s->branches[i].next) {
        const SelBranch *branch=&s->branches[i];
        bool lateral=branch->axis=='+' || branch->axis=='~';
        if (host && lateral) continue;
        const AsterNode *container=host?dom_shadow_root(anchor):anchor;
        if (!container) continue;
        const AsterNode *root=lateral?sibling(anchor,ctx,true):container->first;
        /* A one-compound branch is already anchored by the traversal. */
        const AsterNode *boundary=s->compounds[branch->last].previous==SEL_NONE?NULL:anchor;
        for (;root;root=sibling(root,ctx,true)) {
            if (root->type!=ASTER_NODE_ELEMENT) continue;
            const AsterNode *n=root;
            while (n) {
                if (match_compound(s,branch->last,n,ctx,CSS_PSEUDO_NONE,boundary)) return true;
                if (!branch->subtree) break;
                if (n->first) n=n->first;
                else {
                    while (n!=root && !n->next) n=n->parent;
                    n=n==root?NULL:n->next;
                }
            }
            if (lateral && !branch->following) break;
        }
    }
    return false;
}
static bool match_list(const AsterSelector *s,uint32_t index,const AsterNode *n,const MatchContext *ctx)
{
    for (uint32_t i=s->lists[index].first;i!=SEL_NONE;i=s->branches[i].next)
        if (match_compound(s,s->branches[i].last,n,ctx,CSS_PSEUDO_NONE,NULL)) return true;
    return false;
}
AsterStatus css_selector_test(const AsterSelector *s,const AsterNode *n,const AsterSelectorContext *ctx,DomValidityMemo *memo,bool *matched)
{
    if(!matched)return ASTER_INVALID;
    *matched=false;
    if(!s || !n)return ASTER_INVALID;
    AsterStatus status=ASTER_OK;
    MatchContext context={.scope=ctx?ctx->scope:NULL,.state=ctx?ctx->state:NULL,
                          .context=ctx?ctx->context:NULL,.status=&status,.validity=memo};
    *matched=match_list(s,s->root,n,&context) && status==ASTER_OK;
    return status;
}
AsterStatus aster_selector_test(const AsterSelector *s,const AsterNode *n,const AsterSelectorContext *ctx,bool *matched)
{return css_selector_test(s,n,ctx,NULL,matched);}
bool aster_selector_matches(const AsterSelector *s,const AsterNode *n,const AsterSelectorContext *ctx)
{
    bool matched;
    return aster_selector_test(s,n,ctx,&matched)==ASTER_OK && matched;
}
static bool specificity(const CssPartTarget *part,const AsterSelector *s,const AsterNode *n,const AsterSelectorContext *ctx,
                          const AsterNode *host,const struct CssSelectorTree *tree,CssPseudo pseudo,
                          DomValidityMemo *memo,CssInputReads *reads,uint64_t *out,AsterStatus *status)
{
    if(!s || !n || !out)return false;
    MatchContext context={.scope=ctx?ctx->scope:NULL,.state=ctx?ctx->state:NULL,
                          .context=ctx?ctx->context:NULL,.host=host,.status=status,.validity=memo,
                          .subject=part?part->element:n,.part=part,.reads=reads,.related_inputs=part?UINT8_MAX:s->related_states};
#if SVG_ENABLE
    context.tree=tree;
#else
    (void)tree;
#endif
    *out=0;
    bool found=false;
    for(uint32_t i=s->lists[s->root].first;i!=SEL_NONE;i=s->branches[i].next){
        if(s->branches[i].targets_part!=(part!=NULL))continue;
        if(match_compound(s,s->branches[i].last,n,&context,pseudo,NULL)){
            found=true;
            if(s->branches[i].specificity>*out)*out=s->branches[i].specificity;
        }
        if(*status!=ASTER_OK){*out=0;return false;}
    }
    return found;
}
bool css_part_specificity(const AsterSelector *s,const CssPartTarget *part,const AsterSelectorContext *ctx,
                          const AsterNode *host,CssPseudo pseudo,DomValidityMemo *memo,CssInputReads *reads,
                          uint64_t *out,AsterStatus *status)
{
    return specificity(part,s,part->origin,ctx,host,NULL,pseudo,memo,reads,out,status);
}
bool css_rule_specificity(const AsterSelector *s,const AsterNode *n,const AsterSelectorContext *ctx,
                          const AsterNode *host,const struct CssSelectorTree *tree,CssPseudo pseudo,
                          DomValidityMemo *memo,CssInputReads *reads,uint64_t *out,AsterStatus *status)
{
    return specificity(NULL,s,n,ctx,host,tree,pseudo,memo,reads,out,status);
}
bool aster_selector_specificity(const AsterSelector *s,const AsterNode *n,const AsterSelectorContext *ctx,uint64_t *out)
{
    AsterStatus status=ASTER_OK;
    return css_rule_specificity(s,n,ctx,NULL,NULL,CSS_PSEUDO_NONE,NULL,NULL,out,&status);
}
