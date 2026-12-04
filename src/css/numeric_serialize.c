/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "numeric_internal.h"
#include "serialize.h"
#include <math.h>
#include <stdlib.h>
typedef struct { double constant,percent; unsigned terms; CssSpan unit; } Linear;
typedef struct { uint32_t node; unsigned phase; } Frame;
static AsterStatus put(Aster *a,HtmlBuffer *out,const char *s)
{ return html_buffer_append(a,out,s,strlen(s)) ? ASTER_OK : ASTER_NOMEM; }
static bool scalar(const ExprNode *n) { return !n->length && !n->angle && !n->time && !n->percent_power; }
static bool simple(const ExprNode *n)
{ return (!n->length && !n->angle && !n->time && n->percent_power==1) || (!n->percent_power && (scalar(n) || (n->length==1 && !n->angle && !n->time) || (!n->length && n->angle==1 && !n->time) || (!n->length && !n->angle && n->time==1))); }
static unsigned precedence(ExprOp op)
{ return op==EX_ADD || op==EX_SUBTRACT ? 1 : op==EX_MULTIPLY || op==EX_DIVIDE ? 2 : 0; }
static AsterStatus constant(Aster *a,const ExprNode *n,double value,HtmlBuffer *out)
{
    AsterStatus status=isfinite(value) ? css_serialize_number(a,value==0 ? 0 : value,out) : put(a,out,isnan(value) ? "NaN" : value<0 ? "-infinity" : "infinity");
    if (status!=ASTER_OK || scalar(n)) return status;
    if (!isfinite(value)) { status=put(a,out," * 1"); if (status!=ASTER_OK) return status; }
    if (simple(n)) return put(a,out,n->length ? "px" : n->angle ? "deg" : n->time ? "s" : "%");
    const int powers[]={n->length,n->angle,n->time,n->percent_power}; const char *units[]={"px","deg","s","%"};
    for (size_t i=0;i<4 && status==ASTER_OK;++i) for (int j=0;j<abs(powers[i]) && status==ASTER_OK;++j) {
        status=put(a,out,powers[i]>0 ? " * 1" : " / 1"); if (status==ASTER_OK) status=put(a,out,units[i]);
    }
    return status;
}
static bool same_unit(const CssSyntax *s,CssSpan a,CssSpan b)
{
    if(a.length!=b.length)return false;
    for(uint32_t i=0;i<a.length;++i)if(html_lower((unsigned char)css_text(s,a).data[i])!=html_lower((unsigned char)css_text(s,b).data[i]))return false;
    return true;
}
static void simplify(const CssNumericExpression *e,const CssSyntax *syntax,Linear *values)
{
    for (size_t i=0;i<e->count;++i) {
        const ExprNode *n=&e->nodes[i]; Linear v={0};
        if (n->op==EX_CONSTANT) v=(Linear){.constant=n->value,.terms=1,.unit=syntax?n->unit:(CssSpan){0}};
        else if (n->op==EX_PERCENT) v=(Linear){.percent=n->value,.terms=2};
        else {
            Linear a=values[n->a],b=values[n->b];
            if (a.terms && b.terms) {
                if ((n->op==EX_ADD || n->op==EX_SUBTRACT) &&
                    (!(a.terms&1)||!(b.terms&1)||same_unit(syntax,a.unit,b.unit))) {
                    double sign=n->op==EX_ADD ? 1 : -1;
                    v=(Linear){a.constant+sign*b.constant,a.percent+sign*b.percent,a.terms|b.terms,a.terms&1?a.unit:b.unit};
                } else if ((n->op==EX_MULTIPLY || n->op==EX_DIVIDE) && b.terms==1 && scalar(&e->nodes[n->b])) {
                    double factor=n->op==EX_MULTIPLY ? b.constant : 1/b.constant;
                    v=(Linear){a.constant*factor,a.percent*factor,a.terms,a.unit};
                } else if (n->op==EX_MULTIPLY && a.terms==1 && scalar(&e->nodes[n->a]))
                    v=(Linear){b.constant*a.constant,b.percent*a.constant,b.terms,b.unit};
            }
        }
        /* Nonfinite simplifications need CSS calculation-keyword semantics;
         * retain their operator tree instead of inventing a finite value. */
        if (!isfinite(v.constant) || !isfinite(v.percent)) v.terms=0;
        values[i]=v;
    }
}
static AsterStatus authored_constant(Aster *a,const ExprNode *n,double value,const CssSyntax *s,CssSpan unit,HtmlBuffer *out)
{
    if(!s||!unit.length)return constant(a,n,value,out);
    AsterStatus status=isfinite(value)?css_serialize_number(a,value==0?0:value,out):put(a,out,isnan(value)?"NaN":value<0?"-infinity":"infinity");
    if(status==ASTER_OK&&!isfinite(value))status=put(a,out," * 1");
    AsterStringView text=css_text(s,unit);
    for(size_t i=0;i<text.length&&status==ASTER_OK;++i){char c=(char)html_lower((unsigned char)text.data[i]);if(!html_buffer_append(a,out,&c,1))status=ASTER_NOMEM;}
    return status;
}
static AsterStatus linear(Aster *a,const ExprNode *n,Linear v,const CssSyntax *syntax,HtmlBuffer *out)
{
    AsterStatus status=ASTER_OK;
    if (v.terms&2) { status=css_serialize_number(a,v.percent*100,out); if (status==ASTER_OK) status=put(a,out,"%"); }
    if (status==ASTER_OK && (v.terms&1)) {
        if (v.terms&2) status=put(a,out,v.constant<0 ? " - " : " + ");
        if (status==ASTER_OK) status=authored_constant(a,n,v.terms&2 ? fabs(v.constant) : v.constant,syntax,v.unit,out);
    }
    return status;
}
AsterStatus css_numeric_affine(const CssNumericExpression *e,double *pixels,double *percent,bool *affine)
{
    if(!e || !e->count || !pixels || !percent || !affine)return ASTER_INVALID;
    *affine=false;Linear *values=aster_allocate(e->owner,e->count*sizeof(*values));
    if(!values)return ASTER_NOMEM;simplify(e,NULL,values);Linear root=values[e->root];
    if(root.terms){*pixels=root.constant;*percent=root.percent;*affine=true;}
    aster_free(e->owner,values);return ASTER_OK;
}
bool css_numeric_equal(const CssNumericExpression *a,const CssNumericExpression *b)
{
    if(a==b)return true;if(!a || !b || a->count!=b->count || a->root!=b->root)return false;
    for(size_t i=0;i<a->count;++i){const ExprNode *x=&a->nodes[i],*y=&b->nodes[i];
        if(x->op!=y->op || x->length!=y->length || x->angle!=y->angle || x->time!=y->time || x->percent_power!=y->percent_power)return false;
        if(x->op<=EX_PERCENT){if(memcmp(&x->value,&y->value,sizeof(double)))return false;}
        else if(x->a!=y->a || x->b!=y->b)return false;
    }
    return true;
}
static uint64_t hash_bytes(uint64_t h,const void *data,size_t n)
{const unsigned char *p=data;while(n--){h^=*p++;h*=UINT64_C(1099511628211);}return h;}
uint64_t css_numeric_hash(const CssNumericExpression *e)
{
    uint64_t h=UINT64_C(14695981039346656037);h=hash_bytes(h,&e->count,sizeof(e->count));h=hash_bytes(h,&e->root,sizeof(e->root));
    for(size_t i=0;i<e->count;++i){const ExprNode *n=e->nodes+i;
        const int fields[]={n->op,n->length,n->angle,n->time,n->percent_power};h=hash_bytes(h,fields,sizeof(fields));
        if(n->op<=EX_PERCENT)h=hash_bytes(h,&n->value,sizeof(n->value));
        else{h=hash_bytes(h,&n->a,sizeof(n->a));h=hash_bytes(h,&n->b,sizeof(n->b));}}
    return h;
}
typedef struct {uint32_t node;double weight;} SumFrame;
typedef struct {CssSpan unit;double value;bool percent;} SumTerm;
static int unit_order(const CssSyntax *s,const SumTerm *a,const SumTerm *b)
{
    if(a->percent!=b->percent)return a->percent?-1:1;
    AsterStringView x=a->unit.length?css_text(s,a->unit):(AsterStringView){"px",2};
    AsterStringView y=b->unit.length?css_text(s,b->unit):(AsterStringView){"px",2};
    size_t n=x.length<y.length?x.length:y.length;
    for(size_t i=0;i<n;++i){int d=(int)html_lower((unsigned char)x.data[i])-(int)html_lower((unsigned char)y.data[i]);if(d)return d;}
    return x.length<y.length?-1:x.length>y.length?1:0;
}
/* Collect affine authored lengths without freezing relative units. Storage is
 * temporary and budgeted; nonlinear/typed products keep their operator tree. */
static AsterStatus authored_sum(const CssNumericExpression *e,const CssSyntax *s,const Linear *values,HtmlBuffer *out,bool *handled)
{
    *handled=false;const ExprNode *root=e->nodes+e->root;
    if(values[e->root].terms||root->length!=1||root->angle||root->time||root->percent_power||root->op>=EX_MIN)return ASTER_OK;
    SumTerm *terms=aster_allocate(e->owner,e->count*(sizeof(SumTerm)+sizeof(SumFrame)));if(!terms)return ASTER_NOMEM;
    SumFrame *work=(SumFrame *)(terms+e->count);size_t depth=1,count=0;work[0]=(SumFrame){e->root,1};bool valid=true;
    while(depth&&valid){SumFrame f=work[--depth];const ExprNode *n=e->nodes+f.node;Linear v=values[f.node];
        if(v.terms){
            for(unsigned bit=1;bit<=2;bit*=2)if(v.terms&bit){SumTerm t={.unit=bit==1?v.unit:(CssSpan){0},.value=f.weight*(bit==1?v.constant:v.percent),.percent=bit==2};
                size_t i=0;while(i<count&&unit_order(s,terms+i,&t))++i;
                if(i==count){if(count==e->count){valid=false;break;}terms[count++]=t;}else terms[i].value+=t.value;
                if(!isfinite(terms[i].value))valid=false;}
        }else if(n->op==EX_ADD||n->op==EX_SUBTRACT){
            work[depth++]=(SumFrame){n->a,f.weight};work[depth++]=(SumFrame){n->b,n->op==EX_ADD?f.weight:-f.weight};
        }else if((n->op==EX_MULTIPLY||n->op==EX_DIVIDE)&&values[n->b].terms==1&&scalar(e->nodes+n->b)){
            double k=values[n->b].constant;work[depth++]=(SumFrame){n->a,f.weight*(n->op==EX_MULTIPLY?k:1/k)};
        }else if(n->op==EX_MULTIPLY&&values[n->a].terms==1&&scalar(e->nodes+n->a))
            work[depth++]=(SumFrame){n->b,f.weight*values[n->a].constant};
        else valid=false;
    }
    AsterStatus status=ASTER_OK;
    if(valid&&count){
        for(size_t i=1;i<count;++i){SumTerm t=terms[i];size_t j=i;while(j&&unit_order(s,&t,terms+j-1)<0){terms[j]=terms[j-1];--j;}terms[j]=t;}
        *handled=true;status=put(e->owner,out,"calc(");
        for(size_t i=0;i<count&&status==ASTER_OK;++i){SumTerm t=terms[i];if(i){status=put(e->owner,out,t.value<0?" - ":" + ");t.value=fabs(t.value);}
            if(status!=ASTER_OK)break;
            if(t.percent){status=css_serialize_number(e->owner,t.value*100,out);if(status==ASTER_OK)status=put(e->owner,out,"%");}
            else status=authored_constant(e->owner,root,t.value,s,t.unit,out);}
        if(status==ASTER_OK)status=put(e->owner,out,")");
    }
    aster_free(e->owner,terms);return status;
}
static AsterStatus serialize(const CssNumericExpression *e,const CssSyntax *syntax,bool computed_length,HtmlBuffer *out)
{
    if (!e || !out || !e->count) return ASTER_INVALID;
    /* Postorder simplification and explicit traversal avoid stack growth from
     * long flat sums/products. All temporary storage uses the instance budget. */
    Linear *values=aster_allocate(e->owner,e->count*(sizeof(Linear)+sizeof(Frame)));
    if (!values) return ASTER_NOMEM;
    Frame *stack=(Frame *)(values+e->count); simplify(e,syntax,values);
    if(syntax){bool handled=false;AsterStatus status=authored_sum(e,syntax,values,out,&handled);
        if(handled||status!=ASTER_OK){aster_free(e->owner,values);return status;}}
    size_t depth=1; stack[0]=(Frame){e->root,0}; const ExprNode *root=&e->nodes[e->root];
    bool calc=values[e->root].terms || root->op<EX_MIN;
    if(computed_length&&values[e->root].terms==2)calc=false;
    AsterStatus status=calc ? put(e->owner,out,"calc(") : ASTER_OK;
    while (depth && status==ASTER_OK) {
        Frame *f=&stack[depth-1]; const ExprNode *n=&e->nodes[f->node]; Linear v=values[f->node];
        ExprOp parent=depth>1 ? e->nodes[stack[depth-2].node].op : EX_CONSTANT;
        bool right=depth>1 && stack[depth-2].phase==2;
        if (v.terms) {
            bool brackets=(v.terms==3 && (precedence(parent)==2 || (parent==EX_SUBTRACT && right))) || (!simple(n) && precedence(parent)==2);
            if (brackets) status=put(e->owner,out,"(");
            if (status==ASTER_OK) status=linear(e->owner,n,v,syntax,out);
            if (status==ASTER_OK && brackets) status=put(e->owner,out,")");
            --depth; continue;
        }
        if (n->op<=EX_PERCENT) {
            if (n->op==EX_PERCENT) {
                const ExprNode dimensionless={0}; status=constant(e->owner,&dimensionless,n->value,out);
                if (status==ASTER_OK) status=put(e->owner,out," * 1%");
            } else status=authored_constant(e->owner,n,n->value,syntax,n->unit,out);
            --depth; continue;
        }
        bool function=n->op>=EX_MIN;
        bool brackets=function ? !(parent==n->op && (n->op==EX_MIN || n->op==EX_MAX)) :
            precedence(n->op)<precedence(parent) || (right && precedence(n->op)==precedence(parent) &&
                (parent==EX_SUBTRACT || parent==EX_DIVIDE || n->op==EX_SUBTRACT || n->op==EX_DIVIDE));
        if (!f->phase) {
            if (brackets) status=put(e->owner,out,n->op==EX_MIN ? "min(" : n->op==EX_MAX ? "max(" : n->op==EX_CLAMP ? "clamp(" : "(");
            f->phase=1; stack[depth++]=(Frame){n->a,0};
        } else if (f->phase==1) {
            status=put(e->owner,out,function ? ", " : n->op==EX_ADD ? " + " : n->op==EX_SUBTRACT ? " - " : n->op==EX_MULTIPLY ? " * " : " / ");
            f->phase=2; stack[depth++]=(Frame){n->op==EX_CLAMP ? e->nodes[n->b].a : n->b,0};
        } else if (f->phase==2 && n->op==EX_CLAMP) {
            status=put(e->owner,out,", "); f->phase=3; stack[depth++]=(Frame){e->nodes[n->b].b,0};
        } else { if (brackets) status=put(e->owner,out,")"); --depth; }
    }
    if (status==ASTER_OK && calc) status=put(e->owner,out,")");
    aster_free(e->owner,values); return status;
}
AsterStatus css_numeric_serialize(const CssNumericExpression *e,HtmlBuffer *out)
{return serialize(e,NULL,false,out);}
AsterStatus css_numeric_serialize_length(const CssNumericExpression *e,HtmlBuffer *out)
{return serialize(e,NULL,true,out);}
AsterStatus css_numeric_serialize_specified(const CssNumericExpression *e,const CssSyntax *s,HtmlBuffer *out)
{return serialize(e,s,false,out);}
