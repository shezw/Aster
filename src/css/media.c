/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "media.h"
#include "serialize.h"
#include "../core/internal.h"
#include <math.h>

/* MQ4 uses three-valued logic. Invalid top-level grammar rejects the query;
 * an unrecognized parenthesized operand can still participate as unknown. */
typedef enum { NO, UNKNOWN, YES, INVALID } Match;
typedef enum { EQ, LT, LE, GT, GE } Comparison;
typedef struct { uint32_t start, end; Comparison op; } Operator;
typedef struct {
    const CssComputeEnvironment *env;
    double width,height;
    bool container,has_block;
} QueryEnv;

static bool word(const CssSyntax *s,uint32_t at,const char *text)
{ return s->tokens[at].kind==CSS_IDENT && css_equal(s,s->tokens[at].text,text,true); }
static Match negate(Match value)
{ return value==YES ? NO : value==NO ? YES : value; }
static Match truth(bool value)
{ return value ? YES : NO; }
static CssRange trimmed(const CssSyntax *s,CssRange r)
{
    r.begin=css_space(s,r.begin,r.end);
    while(r.end>r.begin && s->tokens[r.end-1].kind==CSS_SPACE)--r.end;
    return r;
}
static bool length(const CssSyntax *s,CssRange r,const CssComputeEnvironment *env,double *value)
{
    double font=env->initial_font_size>0 ? env->initial_font_size : 16;
    CssNumericContext context={.font_size=font,.root_font_size=font,.ex=font*.5,.ch=font*.5,.cap=font*.7,.ic=font,
        .line_height=font*1.2,.root_line_height=font*1.2,.viewport_width=env->width,.viewport_height=env->height};
    CssNumeric number;
    if(!css_numeric(s,r,CSS_LENGTH_VALUE,false,&context,&number) || !isfinite(number.value))return false;
    *value=number.value;
    return true;
}
static bool compare(double left,Comparison op,double right)
{
    switch(op){
        case LT:return left<right;
        case LE:return left<=right;
        case GT:return left>right;
        case GE:return left>=right;
        case EQ:return left==right;
    }
    return false;
}
static bool viewport_value(const CssSyntax *s,CssRange r,const QueryEnv *q,double *value)
{
    r=trimmed(s,r);
    if(r.end-r.begin!=1)return false;
    if(word(s,r.begin,"width") || (q->container && word(s,r.begin,"inline-size"))){ *value=q->width; return true; }
    if(word(s,r.begin,"height") || (q->container && word(s,r.begin,"block-size"))){
        if(q->container && !q->has_block)return false;
        *value=q->height; return true;
    }
    if(!q->container && word(s,r.begin,"resolution")){ *value=q->env->device_pixel_ratio>0?q->env->device_pixel_ratio:1; return true; }
    return false;
}
static bool resolution(const CssSyntax *s,CssRange range,double *out)
{
    range=trimmed(s,range);
    if(range.end-range.begin!=1)return false;
    const CssToken *token=&s->tokens[range.begin];
    if(token->kind!=CSS_DIMENSION || !isfinite(token->number))return false;
    double n=token->number;
    if(css_equal(s,token->text,"dpi",true))n/=96;
    else if(css_equal(s,token->text,"dpcm",true))n*=2.54/96;
    else if(!css_equal(s,token->text,"dppx",true) && !css_equal(s,token->text,"x",true))return false;
    *out=n;return true;
}
static bool operand(const CssSyntax *s,CssRange feature,CssRange value,const QueryEnv *q,double *out)
{
    feature=trimmed(s,feature);
    return !q->container && word(s,feature.begin,"resolution")?resolution(s,value,out):length(s,value,q->env,out);
}
static bool read_operator(const CssSyntax *s,uint32_t i,uint32_t end,Operator *out)
{
    if(s->tokens[i].kind!=CSS_DELIM)return false;
    CssSpan t=s->tokens[i].text;
    Comparison op;
    if(css_equal(s,t,"<",false))op=LT;
    else if(css_equal(s,t,">",false))op=GT;
    else if(css_equal(s,t,"=",false))op=EQ;
    else return false;
    *out=(Operator){i,i+1,op};
    if(op!=EQ && out->end<end && s->tokens[out->end].kind==CSS_DELIM && css_equal(s,s->tokens[out->end].text,"=",false)){
        out->op=op==LT ? LE : GE;
        ++out->end;
    }
    return true;
}
static Match range_feature(const CssSyntax *s,CssRange r,const QueryEnv *q)
{
    Operator ops[2];size_t count=0;
    for(uint32_t i=r.begin;i<r.end;){
        Operator op;
        if(read_operator(s,i,r.end,&op)){
            if(count==2)return UNKNOWN;
            ops[count++]=op;
            i=op.end;
        }else i=css_skip(s,i);
    }
    if(!count)return UNKNOWN;
    CssRange first={r.begin,ops[0].start};
    CssRange second={ops[0].end,count==2 ? ops[1].start : r.end};
    double a,b,c;
    if(count==1){
        if(viewport_value(s,first,q,&a) && operand(s,first,second,q,&b))return truth(compare(a,ops[0].op,b));
        if(viewport_value(s,second,q,&b) && operand(s,second,first,q,&a))return truth(compare(a,ops[0].op,b));
        return UNKNOWN;
    }
    bool ascending=ops[0].op==LT || ops[0].op==LE;
    bool next_ascending=ops[1].op==LT || ops[1].op==LE;
    if(ops[0].op==EQ || ops[1].op==EQ || ascending!=next_ascending)return UNKNOWN;
    if(!viewport_value(s,second,q,&b) || !operand(s,second,first,q,&a) ||
       !operand(s,second,(CssRange){ops[1].end,r.end},q,&c))return UNKNOWN;
    return truth(compare(a,ops[0].op,b) && compare(b,ops[1].op,c));
}
static Match feature(const CssSyntax *s,CssRange r,const QueryEnv *q)
{
    const CssComputeEnvironment *env=q->env;
    uint32_t first=r.begin;
    if(first==r.end)return UNKNOWN;
    uint32_t next=css_space(s,first+1,r.end);
    if(s->tokens[first].kind!=CSS_IDENT || (next<r.end && s->tokens[next].kind!=CSS_COLON))return range_feature(s,r,q);
    if(!q->container && word(s,first,"scripting")){
        if(next==r.end)return truth(env->scripting);
        CssRange value=trimmed(s,(CssRange){next+1,r.end});
        if(value.end-value.begin!=1)return UNKNOWN;
        if(word(s,value.begin,"enabled"))return truth(env->scripting);
        if(word(s,value.begin,"none"))return truth(!env->scripting);
        if(word(s,value.begin,"initial-only"))return NO;
        return UNKNOWN;
    }
    bool motion=!q->container && word(s,first,"prefers-reduced-motion");
    if(!q->container && (motion || word(s,first,"prefers-color-scheme"))){
        bool active=motion?s->owner->config.prefers_reduced_motion:s->owner->config.prefers_dark_color_scheme;
        if(next==r.end)return truth(!motion || active);
        CssRange value=trimmed(s,(CssRange){next+1,r.end});
        if(value.end-value.begin!=1)return UNKNOWN;
        if(word(s,value.begin,motion?"reduce":"dark"))return truth(active);
        if(word(s,value.begin,motion?"no-preference":"light"))return truth(!active);
        return UNKNOWN;
    }
    if(!q->container && (word(s,first,"pointer") || word(s,first,"any-pointer"))){
        AsterFormFactor ff=s->owner->config.platform.identity.form_factor;
        bool coarse=(ff==ASTER_FORM_MOBILE || ff==ASTER_FORM_EMBEDDED);
        if(next==r.end)return YES;
        CssRange value=trimmed(s,(CssRange){next+1,r.end});
        if(value.end-value.begin!=1)return UNKNOWN;
        if(word(s,value.begin,"coarse"))return truth(coarse);
        if(word(s,value.begin,"fine"))return truth(!coarse);
        if(word(s,value.begin,"none"))return NO;
        return UNKNOWN;
    }
    if(!q->container && (word(s,first,"hover") || word(s,first,"any-hover"))){
        AsterFormFactor ff=s->owner->config.platform.identity.form_factor;
        bool coarse=(ff==ASTER_FORM_MOBILE || ff==ASTER_FORM_EMBEDDED);
        if(next==r.end)return truth(!coarse);
        CssRange value=trimmed(s,(CssRange){next+1,r.end});
        if(value.end-value.begin!=1)return UNKNOWN;
        if(word(s,value.begin,"hover"))return truth(!coarse);
        if(word(s,value.begin,"none"))return truth(coarse);
        return UNKNOWN;
    }
    if(next==r.end){
        double value;
        if(viewport_value(s,r,q,&value))return truth(value>0);
        return word(s,first,"orientation") && (!q->container || q->has_block) ? YES : UNKNOWN;
    }
    CssRange rhs=trimmed(s,(CssRange){next+1,r.end});
    if(word(s,first,"orientation")){
        if(q->container && !q->has_block)return UNKNOWN;
        if(rhs.end-rhs.begin!=1)return UNKNOWN;
        if(word(s,rhs.begin,"portrait"))return truth(q->height>=q->width);
        if(word(s,rhs.begin,"landscape"))return truth(q->width>q->height);
        return UNKNOWN;
    }
    if(!q->container && (word(s,first,"resolution") || word(s,first,"min-resolution") || word(s,first,"max-resolution"))){
        double value;
        if(!resolution(s,rhs,&value))return UNKNOWN;
        double actual=env->device_pixel_ratio>0?env->device_pixel_ratio:1;
        return truth(compare(actual,word(s,first,"min-resolution")?GE:word(s,first,"max-resolution")?LE:EQ,value));
    }
    bool width=word(s,first,"width") || word(s,first,"min-width") || word(s,first,"max-width") ||
        (q->container && (word(s,first,"inline-size") || word(s,first,"min-inline-size") || word(s,first,"max-inline-size")));
    bool height=word(s,first,"height") || word(s,first,"min-height") || word(s,first,"max-height") ||
        (q->container && (word(s,first,"block-size") || word(s,first,"min-block-size") || word(s,first,"max-block-size")));
    if(height && q->container && !q->has_block)return UNKNOWN;
    double value;
    if((!width && !height) || !length(s,rhs,env,&value))return UNKNOWN;
    double actual=width ? q->width : q->height;
    if(word(s,first,"min-width") || word(s,first,"min-height") || word(s,first,"min-inline-size") || word(s,first,"min-block-size"))return truth(actual>=value);
    if(word(s,first,"max-width") || word(s,first,"max-height") || word(s,first,"max-inline-size") || word(s,first,"max-block-size"))return truth(actual<=value);
    return truth(actual==value);
}
/* Use the tokenizer's matching delimiters to skip functions and redundant
 * parentheses. Only nested logical groups need a frame. Common queries fit
 * on the MCU stack; deeper expressions use the instance allocator. */
typedef struct {
    uint32_t at,end;
    Match result;
    bool invert,has_operand,joined,disjunction,allow_or;
} ConditionFrame;
static ConditionFrame frame(const CssSyntax *s,CssRange r,bool allow_or)
{
    uint32_t at=css_space(s,r.begin,r.end);
    bool invert=at<r.end && word(s,at,"not");
    return (ConditionFrame){.at=invert ? css_space(s,at+1,r.end) : at,
        .end=r.end,.invert=invert,.allow_or=allow_or};
}
static bool inner_condition(const CssSyntax *s,CssRange body)
{
    if(body.begin==body.end)return false;
    if(s->tokens[body.begin].kind==CSS_OPEN_PAREN || word(s,body.begin,"not"))return true;
    if(s->tokens[body.begin].kind!=CSS_FUNCTION)return false;
    uint32_t after=css_space(s,css_skip(s,body.begin),body.end);
    return after<body.end && (word(s,after,"and") || word(s,after,"or"));
}
static Match condition(const CssSyntax *s,CssRange r,const QueryEnv *q,bool allow_or)
{
    ConditionFrame local[4],*frames=local;
    size_t capacity=sizeof(local)/sizeof(*local),depth=1;
    local[0]=frame(s,r,allow_or);
    Match value=INVALID;
    bool returning=false;
    while(depth){
        ConditionFrame *f=&frames[depth-1];
        if(!returning){
            uint32_t at=f->at;
            if(at>=f->end || (s->tokens[at].kind!=CSS_OPEN_PAREN && s->tokens[at].kind!=CSS_FUNCTION) ||
               s->tokens[at].match>=f->end){
                value=INVALID;--depth;returning=true;continue;
            }
            f->at=css_space(s,css_skip(s,at),f->end);
            value=UNKNOWN;
            if(s->tokens[at].kind==CSS_OPEN_PAREN){
                CssRange body=trimmed(s,(CssRange){at+1,s->tokens[at].match});
                while(body.begin<body.end && s->tokens[body.begin].kind==CSS_OPEN_PAREN && css_skip(s,body.begin)==body.end)
                    body=trimmed(s,(CssRange){body.begin+1,body.end-1});
                if(inner_condition(s,body)){
                    if(depth==capacity){
                        if(capacity>SIZE_MAX/2/sizeof(*frames)){value=INVALID;break;}
                        size_t bytes=capacity*sizeof(*frames);
                        ConditionFrame *larger=aster_allocate(s->owner,2*bytes);
                        if(!larger){value=INVALID;break;}
                        memcpy(larger,frames,bytes);
                        if(frames!=local)aster_free(s->owner,frames);
                        frames=larger;capacity*=2;
                    }
                    frames[depth++]=frame(s,body,true);
                    continue;
                }
                value=feature(s,body,q);
            }
        }
        /* A malformed inner condition is a general-enclosed, hence unknown. */
        if(value==INVALID)value=UNKNOWN;
        if(!f->has_operand)f->result=value;
        else if(f->disjunction){if(value>f->result)f->result=value;}
        else if(value<f->result)f->result=value;
        f->has_operand=true;
        if(f->at==f->end){
            value=f->invert ? negate(f->result) : f->result;
            --depth;returning=true;continue;
        }
        bool use_or=word(s,f->at,"or");
        if(f->invert || (!use_or && !word(s,f->at,"and")) || (use_or && !f->allow_or) ||
           (f->joined && use_or!=f->disjunction)){
            value=INVALID;--depth;returning=true;continue;
        }
        f->joined=true;f->disjunction=use_or;
        f->at=css_space(s,f->at+1,f->end);
        returning=false;
    }
    if(frames!=local)aster_free(s->owner,frames);
    return value;
}
static Match query(const CssSyntax *s,CssRange r,const CssComputeEnvironment *env)
{
    QueryEnv q={.env=env,.width=env->width,.height=env->height,.container=false,.has_block=true};
    r=trimmed(s,r);
    if(r.begin==r.end)return INVALID;
    uint32_t at=r.begin;
    bool invert=word(s,at,"not"),only=word(s,at,"only");
    if(invert || only)at=css_space(s,at+1,r.end);
    if(at==r.end)return INVALID;
    if(s->tokens[at].kind!=CSS_IDENT)return only?INVALID:condition(s,r,&q,true);
    if(word(s,at,"and") || word(s,at,"or") || word(s,at,"not") || word(s,at,"only") || word(s,at,"layer"))return INVALID;
    Match result=truth(word(s,at,"screen") || word(s,at,"all"));
    at=css_space(s,at+1,r.end);
    if(at<r.end){
        if(!word(s,at,"and"))return INVALID;
        Match v=condition(s,(CssRange){at+1,r.end},&q,false);
        if(v==INVALID)return INVALID;
        if(v<result)result=v;
    }
    return invert?negate(result):result;
}
bool css_container_parse_prelude(const CssSyntax *s,CssRange r,AsterStringView *name,CssRange *cond)
{
    r=trimmed(s,r);
    if(name)*name=(AsterStringView){0};
    if(cond)*cond=r;
    if(r.begin==r.end)return false;
    uint32_t at=r.begin;
    if(s->tokens[at].kind==CSS_IDENT && !word(s,at,"not") && !word(s,at,"and") && !word(s,at,"or") && !word(s,at,"none")){
        if(name)*name=css_text(s,s->tokens[at].text);
        at=css_space(s,at+1,r.end);
    }
    if(at>=r.end)return false;
    if(cond)*cond=(CssRange){at,r.end};
    return true;
}
bool css_container_matches(const CssSyntax *s,CssRange cond,double width,double height,bool has_block,const CssComputeEnvironment *env)
{
    QueryEnv q={.env=env,.width=width,.height=height,.container=true,.has_block=has_block};
    return condition(s,cond,&q,true)==YES;
}
bool css_media_matches(const CssSyntax *s,CssRange r,const CssComputeEnvironment *env)
{
    uint32_t begin=css_space(s,r.begin,r.end);
    if(begin==r.end)return true;
    for(uint32_t i=begin;i<r.end;i=css_skip(s,i))if(s->tokens[i].kind==CSS_COMMA){
        if(query(s,(CssRange){begin,i},env)==YES)return true;
        begin=i+1;
    }
    return query(s,(CssRange){begin,r.end},env)==YES;
}
void css_sheet_evaluate_conditions(CssSheet *s,const CssComputeEnvironment *env)
{
    if(!s->has_conditions)return;
    CssMediaInputs *last=&s->media_inputs;
    bool dark=s->owner->config.prefers_dark_color_scheme,reduced=s->owner->config.prefers_reduced_motion;
    if(s->conditions_ready && last->width==env->width && last->height==env->height &&
       last->initial_font_size==env->initial_font_size && last->device_pixel_ratio==env->device_pixel_ratio &&
       last->scripting==env->scripting && last->dark==dark && last->reduced==reduced)return;

    /* The parser emits parents before children. A group can exclude every
     * descendant, including rules inside a nested layer or @supports block. */
    for(size_t i=0;i<s->rule_count;++i){
        CssRule *r=&s->rules[i];
        bool excluded=r->parent!=UINT32_MAX && s->rules[r->parent].excluded_by_group;
        if(!excluded && r->kind==CSS_MEDIA_RULE)excluded=!css_media_matches(&s->syntax,r->prelude,env);
        if(r->kind==CSS_SUPPORTS_RULE && !r->condition_matches)excluded=true;
        r->excluded_by_group=excluded;
    }
    *last=(CssMediaInputs){.width=env->width,.height=env->height,.initial_font_size=env->initial_font_size,
        .device_pixel_ratio=env->device_pixel_ratio,.scripting=env->scripting,.dark=dark,.reduced=reduced};
    s->conditions_ready=true;
}
AsterStatus css_media_text(Aster *a,const CssSyntax *s,CssRange r,HtmlBuffer *out)
{
    CssComputeEnvironment env={0};
    if(css_space(s,r.begin,r.end)==r.end)return ASTER_OK;
    for(uint32_t begin=r.begin;;){
        uint32_t end=begin;
        while(end<r.end && s->tokens[end].kind!=CSS_COMMA)end=css_skip(s,end);
        if(end>r.end)end=r.end;
        CssRange item=trimmed(s,(CssRange){begin,end});
        if(query(s,item,&env)==INVALID){
            if(!html_buffer_append(a,out,"not all",7))return ASTER_NOMEM;
        }else{
            if(word(s,item.begin,"all")){
                uint32_t join=css_space(s,item.begin+1,item.end);
                if(join<item.end && word(s,join,"and"))item.begin=css_space(s,join+1,item.end);
            }
            AsterStatus st=css_serialize_media_tokens(a,s,item,out);if(st!=ASTER_OK)return st;
        }
        if(end>=r.end)return ASTER_OK;
        if(!html_buffer_append(a,out,", ",2))return ASTER_NOMEM;
        begin=end+1;
    }
}
