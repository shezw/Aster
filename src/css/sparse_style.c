/* Aster | Sparse computed style data | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "sparse_style.h"
#include "background.h"
#include "computed_value.h"
#include "computed_store.h"
static const CssComputedValue initial={.kind=CSS_COMPUTED_KEYWORD};
static const CssComputedValue initial_current_color={.kind=CSS_COMPUTED_CURRENT_COLOR};
static const CssComputedValue *sparse_initial(CssProperty p)
{ return p==CSS_TEXT_DECORATION_COLOR ? &initial_current_color : &initial; }
_Static_assert(CSS_SPARSE_END-CSS_GRID_TEMPLATE_AREAS<64,"sparse property mask");
const CssComputedValue *css_sparse_value(const CssComputed *s,CssProperty p)
{
    if(!s || !s->sparse)return sparse_initial(p);
    uint64_t bit=UINT64_C(1)<<(unsigned)(p-CSS_GRID_TEMPLATE_AREAS);
    if(!(s->sparse->mask&bit))return sparse_initial(p);
    size_t index=0;
    for(uint64_t rest=s->sparse->mask&(bit-1);rest;rest&=rest-1)++index;
    return s->sparse->values+index;
}
void css_sparse_style_release(CssSparseStyle *g)
{
    if(!g || --g->references)return;
    for(size_t i=0;i<g->count;++i)css_value_release(g->values+i);
    aster_free(g->owner,g);
}
bool css_sparse_style_equal(const CssSparseStyle *a,const CssSparseStyle *b)
{
    if(a==b)return true;
    if(!a || !b || a->mask!=b->mask)return false;
    for(size_t i=0;i<a->count;++i)if(!css_computed_value_equal(a->values+i,b->values+i))return false;
    return true;
}
AsterStatus css_sparse_style_compute(CssComputed *s,const CssCascadeResult *cascade,const CssComputed *parent,const CssNumericContext *ctx,const AsterNode *element)
{
    if((!cascade || !(cascade->non_core_mask & 2u)) && (!parent || !parent->sparse))return ASTER_OK;
    CssComputedValue values[CSS_SPARSE_END-CSS_GRID_TEMPLATE_AREAS+1];
    size_t count=0;
    uint64_t mask=0;
    AsterStatus status=ASTER_OK;
    for(CssProperty p=CSS_GRID_TEMPLATE_AREAS;p<=CSS_SPARSE_END;++p){
        const CssCascadedValue *v=cascade ? cascade->values+p : NULL;
        CssWide wide=v ? v->wide : (parent && css_property_inherited(p) ? CSS_INHERIT : CSS_INITIAL);
        CssComputedValue value={0};
        if(wide==CSS_INHERIT){value=*css_sparse_value(parent,p);css_value_retain(&value);}
        else if(wide==CSS_WIDE_NONE){
            if(v->assignment.literal){
                if(!strcmp(v->assignment.literal,css_property_initial(p)))continue;
                CssSyntax parsed={0};
                status=css_tokenize(s->owner,v->assignment.literal,strlen(v->assignment.literal),false,&parsed);
                if(status==ASTER_OK)status=css_value_convert(s->owner,p,&parsed,(CssRange){0,parsed.count?(uint32_t)parsed.count-1:0},(CssRange){0},ctx,element,&value);
                css_syntax_destroy(&parsed);
                if(status!=ASTER_OK)break;
            }else if(css_background_property(p) && v->assignment.source==CSS_MASK){
                CssBackgroundList *list=NULL;
                status=css_background_compute(s->owner,p,true,v->syntax,v->assignment.value,ctx,element,&list);
                if(status==ASTER_OK)value=(CssComputedValue){.kind=CSS_COMPUTED_BACKGROUND,.data.background=list};
                else break;
            }else{
                status=css_value_convert(s->owner,p,v->syntax,v->assignment.value,v->assignment.second,ctx,element,&value);
                if(status!=ASTER_OK)break;
            }
        }else continue;
        if(css_computed_value_equal(&value,sparse_initial(p))){css_value_release(&value);continue;}
        values[count++]=value;mask|=UINT64_C(1)<<(unsigned)(p-CSS_GRID_TEMPLATE_AREAS);
    }
    if(status==ASTER_OK && count){
        CssSparseStyle *g=aster_allocate(s->owner,sizeof(*g)+count*sizeof(*values));
        if(g){*g=(CssSparseStyle){.owner=s->owner,.references=1,.count=count,.mask=mask};
            memcpy(g->values,values,count*sizeof(*values));s->sparse=g;return ASTER_OK;}
        status=ASTER_NOMEM;
    }
    for(size_t i=0;i<count;++i)css_value_release(values+i);
    return status;
}
