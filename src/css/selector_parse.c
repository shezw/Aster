/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "selector_internal.h"
#include "internal.h"
typedef struct { AsterSelector *out; CssSyntax *syntax; AsterStatus status; unsigned depth,relative_depth; bool strict,style_attribute,sibling_dependency; bool part_argument; } Parser;
static uint32_t append(Parser *p,void **array,size_t *count,size_t *capacity,size_t size,const void *value)
{
    if (p->status!=ASTER_OK) return SEL_NONE;
    if (*count==*capacity) {
        size_t cap=*capacity ? *capacity*2 : 8;
        if (cap>UINT32_MAX/size) { p->status=ASTER_LIMIT; return SEL_NONE; }
        void *data=aster_reallocate(p->out->owner,*array,cap*size);
        if (!data) { p->status=ASTER_NOMEM; return SEL_NONE; }
        *array=data; *capacity=cap;
    }
    uint32_t index=(uint32_t)(*count)++; memcpy((char *)*array+index*size,value,size); return index;
}
#define PUSH_FUNCTION(field,type,count,capacity) \
static uint32_t push_##field(Parser *p,const type *value) { \
    void *array=p->out->field; \
    uint32_t index=append(p,&array,&p->out->count,&p->out->capacity,sizeof(*value),value); \
    p->out->field=array; return index; \
}
PUSH_FUNCTION(tests,SelTest,test_count,test_capacity)
PUSH_FUNCTION(compounds,SelCompound,compound_count,compound_capacity)
PUSH_FUNCTION(branches,SelBranch,branch_count,branch_capacity)
PUSH_FUNCTION(lists,SelList,list_count,list_capacity)
#define PUSH(p,field,count,capacity,value) push_##field(p,&(value))
static bool delim(Parser *p,uint32_t i,const char *value)
{ return i<p->syntax->count && p->syntax->tokens[i].kind==CSS_DELIM && css_equal(p->syntax,p->syntax->tokens[i].text,value,false); }
static uint32_t list(Parser *,CssRange,bool);
static SelKind pseudo(Parser *p,CssSpan name)
{
    static const struct { const char *name; SelKind kind; } names[]={
        {"has",SEL_HAS},{"not",SEL_NOT},{"is",SEL_IS},{"where",SEL_WHERE},{"root",SEL_ROOT},{"scope",SEL_SCOPE},{"host",SEL_HOST},{"empty",SEL_EMPTY},
        {"first-child",SEL_FIRST_CHILD},{"last-child",SEL_LAST_CHILD},{"only-child",SEL_ONLY_CHILD},
        {"first-of-type",SEL_FIRST_TYPE},{"last-of-type",SEL_LAST_TYPE},{"only-of-type",SEL_ONLY_TYPE},
        {"nth-child",SEL_NTH_CHILD},{"nth-last-child",SEL_NTH_LAST_CHILD},{"nth-of-type",SEL_NTH_TYPE},{"nth-last-of-type",SEL_NTH_LAST_TYPE},
        {"hover",SEL_HOVER},{"active",SEL_ACTIVE},{"focus",SEL_FOCUS},{"focus-visible",SEL_FOCUS_VISIBLE},{"focus-within",SEL_FOCUS_WITHIN},
        {"modal",SEL_MODAL},{"open",SEL_OPEN},{"popover-open",SEL_POPOVER_OPEN},{"default",SEL_DEFAULT},{"in-range",SEL_IN_RANGE},{"out-of-range",SEL_OUT_OF_RANGE},
        {"paused",SEL_PAUSED},{"playing",SEL_PLAYING},{"user-valid",SEL_USER_VALID},{"user-invalid",SEL_USER_INVALID},
        {"enabled",SEL_ENABLED},{"disabled",SEL_DISABLED},{"valid",SEL_VALID},{"invalid",SEL_INVALID},{"placeholder-shown",SEL_PLACEHOLDER_SHOWN},{"checked",SEL_CHECKED},{"indeterminate",SEL_INDETERMINATE},
        {"required",SEL_REQUIRED},{"optional",SEL_OPTIONAL},{"read-only",SEL_READ_ONLY},{"read-write",SEL_READ_WRITE},
        {"defined",SEL_DEFINED},{"link",SEL_LINK},{"any-link",SEL_LINK},{"visited",SEL_VISITED},{"lang",SEL_LANG},{"dir",SEL_DIR},{"state",SEL_STATE},{"target",SEL_TARGET}
    };
    for (size_t i=0;i<sizeof(names)/sizeof(*names);++i) if (css_equal(p->syntax,name,names[i].name,true)) return names[i].kind;
    return SEL_PSEUDO_ELEMENT;
}
static bool attribute(Parser *p,CssRange r,SelTest *test)
{
    CssSyntax *s=p->syntax; uint32_t i=css_space(s,r.begin,r.end);
    test->kind=SEL_ATTRIBUTE; test->ns=1; /* unprefixed attributes have no namespace */
    if (i<r.end && delim(p,i,"*")) { if (i+1>=r.end || !delim(p,i+1,"|")) return false; test->ns=0; i+=2; }
    else if (i<r.end && delim(p,i,"|")) ++i;
    if (i==r.end || s->tokens[i].kind!=CSS_IDENT) return false;
    test->name=s->tokens[i++].text; i=css_space(s,i,r.end);
    if(css_equal(s,test->name,"style",true))p->style_attribute=true;
    if (i==r.end) return true;
    if (delim(p,i,"=")) test->op='=';
    else {
        if (!(delim(p,i,"~") || delim(p,i,"|") || delim(p,i,"^") || delim(p,i,"$") || delim(p,i,"*"))) return false;
        test->op=(unsigned char)css_text(s,s->tokens[i].text).data[0];
        if (++i==r.end || !delim(p,i,"=")) return false;
    }
    i=css_space(s,i+1,r.end);
    if (i==r.end || (s->tokens[i].kind!=CSS_IDENT && s->tokens[i].kind!=CSS_STRING)) return false;
    test->value=s->tokens[i++].text; i=css_space(s,i,r.end);
    if (i<r.end) {
        if (s->tokens[i].kind!=CSS_IDENT) return false;
        if (css_equal(s,s->tokens[i].text,"i",true)) test->fold=1;
        else if (css_equal(s,s->tokens[i].text,"s",true)) test->fold=2;
        else return false;
        i=css_space(s,i+1,r.end);
    }
    return i==r.end;
}
/* NUL-separated decoded identifiers retain escapes and token boundaries
 * independently of the tokenizer's lifetime. */
static bool part_names(Parser *p,uint32_t from,uint32_t end,SelTest *test)
{
    CssSyntax *s=p->syntax;
    HtmlBuffer names={0};
    uint32_t i=css_space(s,from,end);
    bool valid=i<end;
    while(valid && i<end){
        if(s->tokens[i].kind!=CSS_IDENT){valid=false;break;}
        AsterStringView name=css_text(s,s->tokens[i].text);
        if(!html_buffer_append(p->out->owner,&names,name.data,name.length) ||
           !html_buffer_append(p->out->owner,&names,"\0",1)){p->status=ASTER_NOMEM;valid=false;break;}
        ++i;
        i=css_space(s,i,end);
    }
    if(valid){
        if(s->strings.length>UINT32_MAX || names.length>UINT32_MAX-s->strings.length){p->status=ASTER_LIMIT;valid=false;}
        else{
            test->value=(CssSpan){.offset=(uint32_t)s->strings.length,.length=(uint32_t)names.length};
            if(!html_buffer_append(p->out->owner,&s->strings,names.data,names.length)){p->status=ASTER_NOMEM;valid=false;}
        }
    }
    html_buffer_free(p->out->owner,&names);return valid;
}
static bool after_part(SelKind k)
{
    return (k>=SEL_HOVER && k<=SEL_VISITED) || k==SEL_DEFINED || k==SEL_MODAL ||
        k==SEL_LANG || k==SEL_DIR || k==SEL_STATE || k==SEL_TARGET || k==SEL_IS || k==SEL_NOT || k==SEL_WHERE ||
        k==SEL_PSEUDO_ELEMENT;
}
static bool pseudo_test(Parser *p,uint32_t *at,uint32_t end,SelTest *test,uint64_t *specificity)
{
    CssSyntax *s=p->syntax; uint32_t i=*at; bool element=i<end && s->tokens[i].kind==CSS_COLON;
    if (element) ++i;
    if (i==end || (s->tokens[i].kind!=CSS_IDENT && s->tokens[i].kind!=CSS_FUNCTION)) return false;
    CssToken token=s->tokens[i++]; test->kind=pseudo(p,token.text);
    if (test->kind==SEL_PSEUDO_ELEMENT) {
        if(element && p->depth==1 && token.kind==CSS_FUNCTION && css_equal(s,token.text,"part",true)){
            if(token.match>end || !part_names(p,i,token.match,test))return false;
            test->kind=SEL_PART;
            *at=token.match<end?token.match+1:end;
            *specificity=1;return true;
        }
        /* DOM selector APIs may parse ::slotted without implementing a shadow
         * tree: pseudo-elements themselves never appear in query results. */
        if (element && p->depth==1 && token.kind==CSS_FUNCTION && css_equal(s,token.text,"slotted",true)) {
            if (token.match>end || (s->tokens[token.match].kind!=CSS_CLOSE_PAREN && s->tokens[token.match].kind!=CSS_EOF)) return false;
            uint32_t nested=list(p,(CssRange){i,token.match},false);
            if (nested==SEL_NONE) return false;
            uint32_t member=p->out->lists[nested].first;
            if (member==SEL_NONE || p->out->branches[member].next!=SEL_NONE || p->out->compounds[p->out->branches[member].last].previous!=SEL_NONE) return false;
            *at=token.match<end ? token.match+1 : end;
            *specificity=sel_add_specificity(1,p->out->lists[nested].specificity); return true;
        }
        static const char *const names[]={"before","after","first-line","first-letter","selection","marker","placeholder","file-selector-button","backdrop","details-content","-webkit-inner-spin-button"};
        bool found=false;
        for (size_t n=0;n<sizeof(names)/sizeof(*names);++n) if (css_equal(s,token.text,names[n],true) && (element || n<4)) found=true;
        if (!found || token.kind!=CSS_IDENT || p->depth>1) return false;
        test->a=css_equal(s,token.text,"before",true)?CSS_PSEUDO_BEFORE:
            css_equal(s,token.text,"after",true)?CSS_PSEUDO_AFTER:
            css_equal(s,token.text,"placeholder",true)?CSS_PSEUDO_PLACEHOLDER:
            css_equal(s,token.text,"-webkit-inner-spin-button",true)?CSS_PSEUDO_SPIN_BUTTON:
            css_equal(s,token.text,"file-selector-button",true)?CSS_PSEUDO_FILE_BUTTON:
            css_equal(s,token.text,"backdrop",true)?CSS_PSEUDO_BACKDROP:
            css_equal(s,token.text,"details-content",true)?CSS_PSEUDO_DETAILS_CONTENT:
            css_equal(s,token.text,"marker",true)?CSS_PSEUDO_MARKER:
            css_equal(s,token.text,"selection",true)?CSS_PSEUDO_SELECTION:CSS_PSEUDO_NONE;
        if(test->a)p->out->pseudo_mask|=1u<<test->a;
        *specificity=1; *at=i; return true;
    }
    if (element) return false;
    *specificity=UINT64_C(1)<<16;
    bool function=test->kind==SEL_HAS || test->kind==SEL_NOT || test->kind==SEL_IS || test->kind==SEL_WHERE ||
        (test->kind>=SEL_NTH_CHILD && test->kind<=SEL_NTH_LAST_TYPE) || test->kind==SEL_LANG || test->kind==SEL_DIR || test->kind==SEL_STATE;
    if(test->kind==SEL_HOST && token.kind==CSS_FUNCTION){
        if(token.match>end)return false;
        uint32_t member=list(p,(CssRange){i,token.match},false);
        if(member==SEL_NONE)return false;
        SelList *args=&p->out->lists[member];SelBranch *branch=&p->out->branches[args->first];
        if(branch->next!=SEL_NONE || p->out->compounds[branch->last].previous!=SEL_NONE)return false;
        test->sublist=member;
        *specificity=sel_add_specificity(*specificity,args->specificity);
        *at=token.match<end?token.match+1:end;return true;
    }
    if (function!=(token.kind==CSS_FUNCTION)) return false;
    if (!function) { *at=i; return true; }
    if (token.match>end || (s->tokens[token.match].kind!=CSS_CLOSE_PAREN && s->tokens[token.match].kind!=CSS_EOF)) return false;
    CssRange r={i,token.match}; *at=token.match<end ? token.match+1 : end;
    if (test->kind==SEL_HAS) {
        if (p->relative_depth) return false;
        p->relative_depth=p->depth+1;
        test->sublist=list(p,r,false);
        p->relative_depth=0;
        if (test->sublist==SEL_NONE) return false;
        *specificity=p->out->lists[test->sublist].specificity;
        return true;
    }
    if (test->kind==SEL_NOT || test->kind==SEL_IS || test->kind==SEL_WHERE) {
        test->sublist=list(p,r,test->kind!=SEL_NOT);
        if (test->sublist==SEL_NONE) return false;
        *specificity=test->kind==SEL_WHERE ? 0 : p->out->lists[test->sublist].specificity; return true;
    }
    if (test->kind>=SEL_NTH_CHILD && test->kind<=SEL_NTH_LAST_TYPE) {
        uint32_t of=r.begin;
        while (of<r.end && !(s->tokens[of].kind==CSS_IDENT && css_equal(s,s->tokens[of].text,"of",true))) of=css_skip(s,of);
        if (!css_anb(s,(CssRange){r.begin,of},&test->a,&test->b)) return false;
        if (of<r.end) {
            if (test->kind==SEL_NTH_TYPE || test->kind==SEL_NTH_LAST_TYPE) return false;
            p->sibling_dependency=true;
            test->sublist=list(p,(CssRange){of+1,r.end},false);
            if (test->sublist==SEL_NONE) return false;
            *specificity=sel_add_specificity(*specificity,p->out->lists[test->sublist].specificity);
        }
        return true;
    }
    i=css_space(s,r.begin,r.end);
    if (i==r.end || (test->kind==SEL_STATE ? s->tokens[i].kind!=CSS_IDENT : (s->tokens[i].kind!=CSS_IDENT && s->tokens[i].kind!=CSS_STRING))) return false;
    test->value=s->tokens[i++].text;
    if (test->kind==SEL_DIR && !css_equal(s,test->value,"ltr",true) && !css_equal(s,test->value,"rtl",true)) return false;
    return css_space(s,i,r.end)==r.end;
}
static uint32_t compound(Parser *p,uint32_t *at,uint32_t end,uint32_t previous,unsigned char relation)
{
    CssSyntax *s=p->syntax; uint32_t i=*at; SelCompound result={.first=SEL_NONE,.previous=previous,.relation=relation,.depth=1};
    uint32_t tail=SEL_NONE; bool any=false,part=false;
    while (i<end) {
        SelTest test={.next=SEL_NONE,.sublist=SEL_NONE}; uint64_t specificity=UINT64_C(1)<<16; bool valid=true;
        CssToken token=s->tokens[i++];
        if (!any && (token.kind==CSS_IDENT || (token.kind==CSS_DELIM && (css_equal(s,token.text,"*",false) || css_equal(s,token.text,"|",false))))) {
            test.kind=token.kind==CSS_IDENT ? SEL_TYPE : SEL_UNIVERSAL; test.name=token.text; specificity=test.kind==SEL_TYPE;
            if (delim(p,i-1,"|")) {
                test.ns=1;
                if (i==end || (s->tokens[i].kind!=CSS_IDENT && !delim(p,i,"*"))) return SEL_NONE;
                test.kind=s->tokens[i].kind==CSS_IDENT ? SEL_TYPE : SEL_UNIVERSAL; test.name=s->tokens[i++].text; specificity=test.kind==SEL_TYPE;
            } else if (i<end && delim(p,i,"|")) {
                if (token.kind==CSS_IDENT || i+1==end) return SEL_NONE; /* named @namespace bindings are not enabled */
                ++i; if (s->tokens[i].kind!=CSS_IDENT && !delim(p,i,"*")) return SEL_NONE;
                test.kind=s->tokens[i].kind==CSS_IDENT ? SEL_TYPE : SEL_UNIVERSAL; test.name=s->tokens[i++].text; specificity=test.kind==SEL_TYPE;
            }
        } else if (token.kind==CSS_HASH && (token.flags&CSS_HASH_ID)) { test.kind=SEL_ID; test.name=token.text; specificity=UINT64_C(1)<<32; }
        else if (token.kind==CSS_DELIM && css_equal(s,token.text,".",false)) {
            if (i==end || s->tokens[i].kind!=CSS_IDENT) return SEL_NONE;
            test.kind=SEL_CLASS; test.name=s->tokens[i++].text;
        } else if (token.kind==CSS_OPEN_SQUARE) {
            if (token.match>end || (s->tokens[token.match].kind!=CSS_CLOSE_SQUARE && s->tokens[token.match].kind!=CSS_EOF)) return SEL_NONE;
            valid=attribute(p,(CssRange){i,token.match},&test); i=token.match<end ? token.match+1 : end;
        } else if (token.kind==CSS_COLON) {
            bool enclosing=p->part_argument;
            p->part_argument=enclosing || part;
            valid=pseudo_test(p,&i,end,&test,&specificity);
            p->part_argument=enclosing;
        }
        else { --i; break; }
        if (!valid || ((part || p->part_argument) && !after_part(test.kind))) return SEL_NONE;
        if(test.kind==SEL_PART)part=true;
        if (test.kind==SEL_ATTRIBUTE)
            p->out->observed_attributes|=css_selector_feature(SEL_ATTRIBUTE,css_text(s,test.name));
        if (test.sublist!=SEL_NONE && test.kind>=SEL_FIRST_CHILD && test.kind<=SEL_NTH_LAST_TYPE)
            p->sibling_dependency=true;
        if (p->relative_depth) {
            if (test.kind==SEL_PLACEHOLDER_SHOWN)
                p->out->relational_attributes|=css_selector_feature(SEL_ATTRIBUTE,(AsterStringView){"placeholder",11}) |
                    css_selector_feature(SEL_ATTRIBUTE,(AsterStringView){"type",4}) |
                    css_selector_feature(SEL_ATTRIBUTE,(AsterStringView){"value",5});
            if (test.kind==SEL_CLASS)
                p->out->relational_attributes|=css_selector_feature(SEL_ATTRIBUTE,(AsterStringView){"class",5});
            if (test.kind==SEL_ATTRIBUTE)
                p->out->relational_attributes|=css_selector_feature(SEL_ATTRIBUTE,css_text(s,test.name));
        }
        if (test.sublist!=SEL_NONE && p->out->lists[test.sublist].depth+1>result.depth) result.depth=p->out->lists[test.sublist].depth+1;
        uint32_t index=PUSH(p,tests,test_count,test_capacity,test); if (index==SEL_NONE) return SEL_NONE;
        if (tail==SEL_NONE) result.first=index; else p->out->tests[tail].next=index;
        tail=index; any=true; result.specificity=sel_add_specificity(result.specificity,specificity);
        if (test.kind==SEL_PSEUDO_ELEMENT && i<end && s->tokens[i].kind!=CSS_SPACE) return SEL_NONE;
    }
    if (!any) return SEL_NONE;
    if (previous!=SEL_NONE && p->out->compounds[previous].depth+1>result.depth) result.depth=p->out->compounds[previous].depth+1;
    if (result.depth>128) { p->status=ASTER_LIMIT; return SEL_NONE; }
    *at=i; return PUSH(p,compounds,compound_count,compound_capacity,result);
}
static uint32_t branch(Parser *p,CssRange r)
{
    CssSyntax *s=p->syntax; uint32_t i=css_space(s,r.begin,r.end),previous=SEL_NONE; unsigned char relation=0;
    SelBranch result={.next=SEL_NONE};
    if (p->depth==p->relative_depth) {
        relation=' ';
        if (i<r.end && (delim(p,i,">") || delim(p,i,"+") || delim(p,i,"~"))) {
            relation=(unsigned char)css_text(s,s->tokens[i].text).data[0];
            i=css_space(s,i+1,r.end);
        }
        result.axis=relation;
        result.following=relation=='~';
        result.subtree=relation==' ';
    }
    uint64_t specificity=0; unsigned length=0;
    while (i<r.end) {
        if (++length>128) { p->status=ASTER_LIMIT; return SEL_NONE; }
        uint32_t part=compound(p,&i,r.end,previous,relation); if (part==SEL_NONE) return SEL_NONE;
        previous=part; specificity=sel_add_specificity(specificity,p->out->compounds[part].specificity);
        uint32_t next=css_space(s,i,r.end); relation=next>i ? ' ' : 0; i=next;
        if (i==r.end) break;
        if(p->part_argument)return SEL_NONE;
        for(uint32_t t=p->out->compounds[part].first;t!=SEL_NONE;t=p->out->tests[t].next)
            if(p->out->tests[t].kind==SEL_PSEUDO_ELEMENT || p->out->tests[t].kind==SEL_PART)return SEL_NONE;
        if (delim(p,i,">") || delim(p,i,"+") || delim(p,i,"~")) {
            relation=(unsigned char)css_text(s,s->tokens[i].text).data[0]; i=css_space(s,i+1,r.end);
            if(relation!='>')p->sibling_dependency=true;
            if (i==r.end) return SEL_NONE;
        }
        if (!relation) return SEL_NONE;
        if (result.axis) {
            if (relation==' ' || relation=='>') result.subtree=true;
            else if (!result.subtree && result.axis=='+') result.following=true;
        }
    }
    if (previous==SEL_NONE) return SEL_NONE;
    result.last=previous;
    result.specificity=specificity;
    result.depth=p->out->compounds[previous].depth;
    return PUSH(p,branches,branch_count,branch_capacity,result);
}
static uint32_t list(Parser *p,CssRange r,bool forgiving)
{
    if (++p->depth>128) { --p->depth; p->status=ASTER_LIMIT; return SEL_NONE; }
    SelList result={.first=SEL_NONE}; uint32_t tail=SEL_NONE,begin=r.begin;
    for (;;) {
        uint32_t end=begin;
        while (end<r.end && p->syntax->tokens[end].kind!=CSS_COMMA) end=css_skip(p->syntax,end);
        if (end>r.end) end=r.end;
        uint32_t member=branch(p,(CssRange){begin,end});
        if (member==SEL_NONE) { if (!forgiving || p->strict || p->status!=ASTER_OK) { --p->depth; return SEL_NONE; } }
        else {
            if (tail==SEL_NONE) result.first=member; else p->out->branches[tail].next=member;
            tail=member;
            if (p->out->branches[member].depth>result.depth) result.depth=p->out->branches[member].depth;
            if (p->out->branches[member].specificity>result.specificity) result.specificity=p->out->branches[member].specificity;
        }
        if (end==r.end) break;
        begin=end+1;
    }
    --p->depth; return PUSH(p,lists,list_count,list_capacity,result);
}
static AsterStatus compile(Aster *a,const char *source,size_t length,bool strict,AsterSelector **out)
{
    if (out) *out=NULL;
    if (!a || !out || (!source && length)) return ASTER_INVALID;
    if (a->closed) return ASTER_CLOSED;
    CssSyntax syntax; AsterStatus status=css_tokenize(a,source,length,false,&syntax);
    if (status!=ASTER_OK) { css_syntax_destroy(&syntax); return status; }
    AsterSelector *selector=aster_allocate(a,sizeof(*selector));
    if (!selector) { css_syntax_destroy(&syntax); return ASTER_NOMEM; }
    *selector=(AsterSelector){.owner=a}; Parser parser={.out=selector,.syntax=&syntax,.strict=strict};
    selector->root=list(&parser,(CssRange){0,(uint32_t)syntax.count-1},false);
    status=parser.status;
    if (status==ASTER_OK && selector->root==SEL_NONE) status=ASTER_INVALID;
    selector->strings=syntax.strings; syntax.strings=(HtmlBuffer){0}; css_syntax_destroy(&syntax);
    if (status!=ASTER_OK) { aster_selector_destroy(selector); return status; }
    for(size_t i=0;i<selector->test_count;++i)if(selector->tests[i].kind>=SEL_HOVER)selector->interaction_sensitive=true;
    css_selector_compute_static_flags(selector);
    for(size_t i=0;i<selector->branch_count;++i){SelBranch *b=&selector->branches[i];
        for(uint32_t at=selector->compounds[b->last].first;at!=SEL_NONE;at=selector->tests[at].next){
            const SelTest *t=&selector->tests[at];
            if(t->kind==SEL_PART){b->targets_part=true;selector->has_parts=true;}
            if(t->kind==SEL_TYPE || t->kind==SEL_ID || t->kind==SEL_CLASS)b->required_features|=css_selector_feature(t->kind,sel_text(selector,t->name));}}
    /* Sibling axes leave the strict ancestor chain. Nested selector lists can
     * have alternatives, so only a direct class test is required here. */
    selector->needs_ancestor_class=true;
    for(uint32_t i=selector->lists[selector->root].first;i!=SEL_NONE;i=selector->branches[i].next){
        SelBranch *branch=&selector->branches[i];
        const SelCompound *part=&selector->compounds[branch->last];
        while(!branch->ancestor_class && part->previous!=SEL_NONE &&
              (part->relation==' ' || part->relation=='>')){
            part=&selector->compounds[part->previous];
            for(uint32_t j=part->first;j!=SEL_NONE;j=selector->tests[j].next){
                const SelTest *test=&selector->tests[j];
                if(test->kind==SEL_CLASS){
                    branch->ancestor_class=css_ancestor_class_bit(sel_text(selector,test->name));
                    break;
                }
            }
        }
        if(!branch->ancestor_class)selector->needs_ancestor_class=false;
    }
    /* A state in a non-subject compound or a nested selector can affect
     * other elements. The matcher records the source of these state reads. */
    size_t direct[5]={0},all[5]={0};
    for(size_t i=0;i<selector->test_count;++i){
        SelKind kind=selector->tests[i].kind;
        if(kind>=SEL_HOVER && kind<=SEL_FOCUS_WITHIN)++all[kind-SEL_HOVER];
    }
    for(uint32_t i=selector->lists[selector->root].first;i!=SEL_NONE;i=selector->branches[i].next){
        const SelCompound *subject=&selector->compounds[selector->branches[i].last];
        for(uint32_t j=subject->first;j!=SEL_NONE;j=selector->tests[j].next){
            SelKind kind=selector->tests[j].kind;
            if(kind>=SEL_HOVER && kind<=SEL_FOCUS_WITHIN)++direct[kind-SEL_HOVER];
        }
    }
    for(unsigned i=0;i<5;++i){
        if(direct[i])selector->subject_states|=1u<<i;
        if(all[i]>direct[i] || (all[i] && selector->pseudo_mask))selector->related_states|=1u<<i;
    }
    /* Nested selector lists and filtered sibling indices share this parser.
     * A conservative flag per rule also covers dependencies across branches. */
    selector->style_attribute_siblings=parser.style_attribute && parser.sibling_dependency;
    selector->sibling_dependency=parser.sibling_dependency;
    *out=selector; return ASTER_OK;
}
AsterStatus aster_selector_compile(Aster *a,const char *source,size_t length,AsterSelector **out)
{ return compile(a,source,length,false,out); }
AsterStatus css_selector_compile_strict(Aster *a,const char *source,size_t length,AsterSelector **out)
{ return compile(a,source,length,true,out); }
void aster_selector_destroy(AsterSelector *s)
{
    if (!s) return;
    Aster *a=s->owner;
    aster_free(a,s->tests); aster_free(a,s->compounds); aster_free(a,s->branches); aster_free(a,s->lists);
    html_buffer_free(a,&s->strings); aster_free(a,s);
}
