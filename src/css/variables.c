/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "variables.h"
/* Bounded expansion prevents exponential var() chains consuming the instance.
 * These are resource limits, not successful empty-value substitutions. */
enum { VARIABLE_TOKENS=16384, VARIABLE_DEPTH=128 };
typedef struct {
    char *name;
    size_t length;
    const CssSyntax *source;
    CssRange range;
    CssSyntax computed;
    uint32_t index,low,stack_previous;
    unsigned state;
    bool on_stack,cycle,self_edge,tainted;
} Variable;
struct CssVariables {
    Aster *owner;
    CssVariables *parent;
    Variable *entries;
    size_t count,references;
};
typedef struct { CssVariables *vars; uint32_t serial,top; } Graph;
typedef struct { CssSyntax syntax; uint32_t open; bool reject_tainted; } Builder;
static bool var_token(const CssSyntax *s,uint32_t i)
{ return s->tokens[i].kind==CSS_FUNCTION && css_equal(s,s->tokens[i].text,"var",true); }
static bool var_parts(const CssSyntax *s,uint32_t i,AsterStringView *name,CssRange *fallback,bool *has_fallback)
{
    uint32_t end=s->tokens[i].match,at=css_space(s,i+1,end);
    if (at==end || s->tokens[at].kind!=CSS_IDENT) return false;
    *name=css_text(s,s->tokens[at++].text);
    if (name->length<=2 || name->data[0]!='-' || name->data[1]!='-') return false;
    at=css_space(s,at,end); *has_fallback=at<end;
    if (at<end && s->tokens[at++].kind!=CSS_COMMA) return false;
    *fallback=(CssRange){at,end}; return true;
}
static bool top_valid(const CssSyntax *s,CssRange r)
{
    for (uint32_t i=r.begin;i<r.end;i=css_skip(s,i)) {
        const CssToken *t=&s->tokens[i];
        if (t->kind==CSS_SEMICOLON || (t->kind==CSS_DELIM && css_equal(s,t->text,"!",false))) return false;
    }
    return true;
}
bool css_variable_value(const CssSyntax *s,CssRange r,bool *has_variables)
{
    if (has_variables) *has_variables=false;
    if (!s || r.end>=s->count || r.begin>r.end) return false;
    if (!top_valid(s,r)) return false;
    for (uint32_t i=r.begin;i<r.end;++i) {
        const CssToken *t=&s->tokens[i];
        if (t->kind==CSS_BAD_STRING || t->kind==CSS_BAD_URL || t->kind==CSS_EOF) return false;
        if ((t->kind==CSS_CLOSE_PAREN || t->kind==CSS_CLOSE_SQUARE || t->kind==CSS_CLOSE_CURLY) &&
            (t->match==UINT32_MAX || t->match<r.begin)) return false;
        if (var_token(s,i)) {
            AsterStringView name; CssRange fallback; bool has;
            if (!var_parts(s,i,&name,&fallback,&has) || (has && !top_valid(s,fallback))) return false;
            if (has_variables) *has_variables=true;
        }
    }
    return true;
}
static uint32_t local(const CssVariables *v,AsterStringView name)
{
    for (uint32_t i=0;i<v->count;++i) if (v->entries[i].length==name.length && !memcmp(v->entries[i].name,name.data,name.length)) return i;
    return UINT32_MAX;
}
static size_t enumerate(const CssVariables *vars,size_t index,AsterStringView *out)
{
    size_t count=0;
    for (const CssVariables *v=vars;v;v=v->parent) for (size_t i=0;i<v->count;++i) {
        const Variable *entry=&v->entries[i]; AsterStringView name={entry->name,entry->length};
        if (!entry->computed.count || css_variables_get(vars,name)!=&entry->computed) continue;
        if (out && count==index) { *out=name; return count+1; }
        ++count;
    }
    return count;
}
size_t css_variables_count(const CssVariables *v) { return enumerate(v,0,NULL); }
AsterStringView css_variables_item(const CssVariables *v,size_t index)
{ AsterStringView out={"",0}; enumerate(v,index,&out); return out; }
size_t css_variables_own_count(const CssVariables *v) { return v ? v->count : 0; }
bool css_variables_own_entry(const CssVariables *v,size_t index,AsterStringView *name,const CssSyntax **value)
{
    if (!v || index>=v->count) return false;
    const Variable *entry=&v->entries[index];
    if (name) *name=(AsterStringView){entry->name,entry->length};
    if (value) *value=entry->computed.count ? &entry->computed : NULL;
    return true;
}
static bool syntax_equal(const CssSyntax *a,const CssSyntax *b)
{
    if (a->count!=b->count || a->input.length!=b->input.length || a->strings.length!=b->strings.length) return false;
    if (a->input.length && memcmp(html_string(&a->input),html_string(&b->input),a->input.length)!=0) return false;
    if (a->strings.length && memcmp(html_string(&a->strings),html_string(&b->strings),a->strings.length)!=0) return false;
    for (size_t i=0;i<a->count;++i) {
        const CssToken *ta=&a->tokens[i],*tb=&b->tokens[i];
        if (ta->kind!=tb->kind || ta->flags!=tb->flags ||
            ta->text.offset!=tb->text.offset || ta->text.length!=tb->text.length ||
            ta->representation.offset!=tb->representation.offset || ta->representation.length!=tb->representation.length)
            return false;
        if (ta->kind==CSS_UNICODE_RANGE) {
            if (ta->range_start!=tb->range_start || ta->range_end!=tb->range_end) return false;
        } else if (ta->kind==CSS_NUMBER || ta->kind==CSS_PERCENTAGE || ta->kind==CSS_DIMENSION) {
            if (ta->number!=tb->number) return false;
        }
    }
    return true;
}
bool css_variables_equal(const CssVariables *a,const CssVariables *b)
{
    if (a==b) return true;
    if (!a || !b || a->parent!=b->parent || a->count!=b->count) return false;
    for (size_t i=0;i<a->count;++i) {
        const Variable *va=&a->entries[i];
        const Variable *vb=&b->entries[i];
        if (va->length!=vb->length || memcmp(va->name,vb->name,va->length)!=0) {
            uint32_t at=local(b,(AsterStringView){va->name,va->length});
            if (at==UINT32_MAX) return false;
            vb=&b->entries[at];
        }
        if (va->tainted!=vb->tainted || va->cycle!=vb->cycle) return false;
        if (!syntax_equal(&va->computed,&vb->computed)) return false;
    }
    return true;
}
static AsterStatus visit(Graph *g,uint32_t at,unsigned depth)
{
    if (depth>=VARIABLE_DEPTH) return ASTER_LIMIT;
    Variable *v=&g->vars->entries[at]; v->index=v->low=++g->serial;
    v->on_stack=true; v->stack_previous=g->top; g->top=at;
    if (v->source) for (uint32_t i=v->range.begin;i<v->range.end;++i) if (var_token(v->source,i)) {
        AsterStringView name; CssRange fallback; bool has;
        if (!var_parts(v->source,i,&name,&fallback,&has)) return ASTER_INVALID;
        uint32_t next=local(g->vars,name); if (next==UINT32_MAX) continue;
        if (next==at) v->self_edge=true;
        Variable *w=&g->vars->entries[next];
        if (!w->index) {
            AsterStatus status=visit(g,next,depth+1); if (status!=ASTER_OK) return status;
            if (w->low<v->low) v->low=w->low;
        } else if (w->on_stack && w->index<v->low) v->low=w->index;
    }
    if (v->low==v->index) {
        bool cycle=g->top!=at || v->self_edge;
        for (;;) {
            uint32_t next=g->top; Variable *w=&g->vars->entries[next];
            w->on_stack=false; w->cycle=cycle; g->top=w->stack_previous;
            if (next==at) break;
        }
    }
    return ASTER_OK;
}
static AsterStatus append(Builder *b,const CssSyntax *source,const CssToken *token)
{
    CssSyntax *s=&b->syntax;
    if (s->count>=VARIABLE_TOKENS) return ASTER_LIMIT;
    if (s->count==s->capacity) {
        size_t cap=s->capacity ? s->capacity*2 : 8;
        CssToken *tokens=aster_reallocate(s->owner,s->tokens,cap*sizeof(*tokens)); if (!tokens) return ASTER_NOMEM;
        s->tokens=tokens; s->capacity=cap;
    }
    CssToken t=*token;
    if (source) {
        AsterStringView text=css_text(source,t.text),representation=css_text(source,t.representation);
        t.text.offset=(uint32_t)s->strings.length;
        if (!html_buffer_append(s->owner,&s->strings,text.data,text.length)) return ASTER_NOMEM;
        t.representation.offset=(uint32_t)s->strings.length;
        if (!html_buffer_append(s->owner,&s->strings,representation.data,representation.length)) return ASTER_NOMEM;
        t.start=(uint32_t)s->input.length;
        if (!html_buffer_append(s->owner,&s->input,html_string(&source->input)+token->start,token->end-token->start)) return ASTER_NOMEM;
        t.end=(uint32_t)s->input.length;
    } else t.start=t.end=(uint32_t)s->input.length;
    uint32_t index=(uint32_t)s->count; t.match=UINT32_MAX;
    if (css_open(t.kind)) { t.match=b->open; b->open=index; }
    else if (t.kind==CSS_CLOSE_PAREN || t.kind==CSS_CLOSE_SQUARE || t.kind==CSS_CLOSE_CURLY) {
        if (b->open==UINT32_MAX) return ASTER_INVALID;
        t.match=b->open; b->open=s->tokens[t.match].match; s->tokens[t.match].match=index;
    }
    s->tokens[s->count++]=t; return ASTER_OK;
}
static AsterStatus finish(Builder *b)
{
    while (b->open!=UINT32_MAX) {
        CssTokenKind open=b->syntax.tokens[b->open].kind;
        CssToken t={.kind=open==CSS_OPEN_SQUARE ? CSS_CLOSE_SQUARE : open==CSS_OPEN_CURLY ? CSS_CLOSE_CURLY : CSS_CLOSE_PAREN};
        AsterStatus status=append(b,NULL,&t); if (status!=ASTER_OK) return status;
    }
    CssToken eof={0}; return append(b,NULL,&eof);
}
static AsterStatus compute(CssVariables *,uint32_t,unsigned);
static AsterStatus substitute(Builder *b,CssVariables *v,const CssSyntax *s,CssRange r,unsigned depth,bool computing)
{
    if (depth>=VARIABLE_DEPTH) return ASTER_LIMIT;
    for (uint32_t i=r.begin;i<r.end;) {
        if (var_token(s,i)) {
            AsterStringView name; CssRange fallback; bool has;
            if (!var_parts(s,i,&name,&fallback,&has)) return ASTER_INVALID;
            if (v && computing) {
                uint32_t at=local(v,name);
                if (at!=UINT32_MAX) { AsterStatus status=compute(v,at,depth+1); if (status!=ASTER_OK) return status; }
            }
            const CssSyntax *value=b->reject_tainted && css_variables_tainted(v,name)?NULL:css_variables_get(v,name); AsterStatus status;
            if (value) status=substitute(b,v,value,(CssRange){0,(uint32_t)value->count-1},depth+1,false);
            else if (has) status=substitute(b,v,s,fallback,depth+1,computing);
            else return ASTER_INVALID;
            if (status!=ASTER_OK) return status;
            i=css_skip(s,i);
        } else {
            AsterStatus status=append(b,s,&s->tokens[i++]); if (status!=ASTER_OK) return status;
        }
    }
    return ASTER_OK;
}
static AsterStatus compute(CssVariables *vars,uint32_t index,unsigned depth)
{
    Variable *v=&vars->entries[index]; if (v->state==2) return ASTER_OK;
    if (depth>=VARIABLE_DEPTH) return ASTER_LIMIT;
    if (v->cycle || !v->source) { v->state=2; return ASTER_OK; }
    if (v->state==1) return ASTER_INVALID; /* Graph pass must have removed every cycle. */
    v->state=1; Builder b={.syntax={.owner=vars->owner},.open=UINT32_MAX};
    AsterStatus status=substitute(&b,vars,v->source,v->range,depth,true);
    if (status==ASTER_OK) status=finish(&b);
    if (status!=ASTER_OK) css_syntax_destroy(&b.syntax); else v->computed=b.syntax;
    v->state=2; return status==ASTER_INVALID ? ASTER_OK : status;
}
bool css_variables_tainted(const CssVariables *vars,AsterStringView name)
{
    for(;vars;vars=vars->parent){uint32_t at=local(vars,name);if(at!=UINT32_MAX)return vars->entries[at].tainted;}
    return false;
}
/* Include fallback references: taint is infectious even when that fallback is
 * not selected. Monotone bits converge without another allocated graph. */
static void taint_dependencies(CssVariables *vars)
{
    bool changed;
    do{changed=false;
        for(size_t k=0;k<vars->count;++k){Variable *v=&vars->entries[k];if(v->tainted || !v->source)continue;
            for(uint32_t i=v->range.begin;i<v->range.end;++i)if(var_token(v->source,i)){
                AsterStringView name;CssRange fallback;bool has;
                if(var_parts(v->source,i,&name,&fallback,&has) && css_variables_tainted(vars,name)){
                    v->tainted=true;changed=true;break;
                }
            }
        }
    }while(changed);
}
const CssSyntax *css_variables_get(const CssVariables *vars,AsterStringView name)
{
    for (;vars;vars=vars->parent) {
        uint32_t at=local(vars,name);
        if (at!=UINT32_MAX) return vars->entries[at].computed.count ? &vars->entries[at].computed : NULL;
    }
    return NULL;
}
void css_variables_retain(CssVariables *vars) { if (vars) ++vars->references; }
void css_variables_release(CssVariables *vars)
{
    /* Iterative release also handles a deep DOM whose variables are shared. */
    while (vars && --vars->references==0) {
        CssVariables *parent=vars->parent; Aster *owner=vars->owner;
        for (size_t i=0;i<vars->count;++i) { aster_free(owner,vars->entries[i].name); css_syntax_destroy(&vars->entries[i].computed); }
        aster_free(owner,vars->entries); aster_free(owner,vars); vars=parent;
    }
}
AsterStatus css_variables_create(Aster *owner,CssVariables *parent,const CssVariableInput *input,size_t count,CssVariables **out)
{
    if (out) *out=NULL;
    if (!owner || !out || (!input && count) || (parent && parent->owner!=owner)) return ASTER_INVALID;
    if (count>UINT32_MAX/sizeof(Variable)) return ASTER_LIMIT;
    if (!count) { css_variables_retain(parent); *out=parent; return ASTER_OK; }
    CssVariables *vars=aster_allocate(owner,sizeof(*vars)); if (!vars) return ASTER_NOMEM;
    *vars=(CssVariables){.owner=owner,.parent=parent,.references=1}; css_variables_retain(parent);
    vars->entries=aster_allocate(owner,count*sizeof(*vars->entries));
    AsterStatus status=vars->entries ? ASTER_OK : ASTER_NOMEM;
    if (status==ASTER_OK) memset(vars->entries,0,count*sizeof(*vars->entries));
    for (size_t i=0;i<count && status==ASTER_OK;++i) {
        const CssVariableInput *in=&input[i];
        if (in->name.length<=2 || !in->name.data || in->name.data[0]!='-' || in->name.data[1]!='-' ||
            local(vars,in->name)!=UINT32_MAX || (in->syntax && !css_variable_value(in->syntax,in->value,NULL))) { status=ASTER_INVALID; break; }
        Variable *v=&vars->entries[vars->count++]; v->length=in->name.length;
        v->name=aster_allocate(owner,in->name.length+1); if (!v->name) { status=ASTER_NOMEM; break; }
        memcpy(v->name,in->name.data,in->name.length); v->name[in->name.length]=0;
        v->source=in->syntax; v->range=in->value;v->tainted=in->tainted;
    }
    if(status==ASTER_OK)taint_dependencies(vars);
    Graph graph={.vars=vars,.top=UINT32_MAX};
    for (uint32_t i=0;i<vars->count && status==ASTER_OK;++i) if (!vars->entries[i].index) status=visit(&graph,i,0);
    for (uint32_t i=0;i<vars->count && status==ASTER_OK;++i) status=compute(vars,i,0);
    if (status!=ASTER_OK) { css_variables_release(vars); return status; }
    for (size_t i=0;i<vars->count;++i) vars->entries[i].source=NULL;
    *out=vars; return ASTER_OK;
}
AsterStatus css_variables_substitute_checked(Aster *owner,const CssVariables *vars,const CssSyntax *source,CssRange range,bool allow_tainted,CssSyntax *out)
{
    if (!owner || !out) return ASTER_INVALID;
    *out=(CssSyntax){0}; if (!css_variable_value(source,range,NULL)) return ASTER_INVALID;
    Builder b={.syntax={.owner=owner},.open=UINT32_MAX,.reject_tainted=!allow_tainted};
    AsterStatus status=substitute(&b,(CssVariables *)vars,source,range,0,false);
    if (status==ASTER_OK) status=finish(&b);
    if (status!=ASTER_OK) css_syntax_destroy(&b.syntax); else *out=b.syntax;
    return status;
}

AsterStatus css_variables_substitute(Aster *owner,const CssVariables *vars,const CssSyntax *source,CssRange range,CssSyntax *out)
{return css_variables_substitute_checked(owner,vars,source,range,true,out);}
