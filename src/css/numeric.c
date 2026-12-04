/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "numeric_internal.h"
#include <math.h>
typedef struct { double value; int length,angle,time,percent_power; uint32_t node; bool percentage; } Number;
typedef struct {
    const CssSyntax *syntax;
    const CssNumericContext *context;
    CssNumericType expected;
    bool valid,percent,specified;
    unsigned depth;
    CssNumericExpression *expression;
} NumericParser;
static double operation(ExprOp op,double a,double b)
{
    switch (op) {
    case EX_ADD: return a+b;
    case EX_SUBTRACT: return a-b;
    case EX_MULTIPLY: return a*b;
    case EX_DIVIDE: return b==0 ? (a==0 || isnan(a) ? NAN : copysign(INFINITY,a)*copysign(1,b)) : a/b;
    case EX_MIN: return isnan(a) || isnan(b) ? NAN : fmin(a,b);
    case EX_MAX: case EX_CLAMP: return isnan(a) || isnan(b) ? NAN : fmax(a,b);
    default: return a;
    }
}
static uint32_t expression_node(NumericParser *p,ExprOp op,uint32_t a,uint32_t b,double value)
{
    CssNumericExpression *e=p->expression; if (!e || e->status!=ASTER_OK) return 0;
    if (e->count>=16384) { e->status=ASTER_LIMIT; p->valid=false; return 0; }
    if (e->count==e->capacity) {
        size_t cap=e->capacity ? e->capacity*2 : 8;
        ExprNode *nodes=aster_reallocate(e->owner,e->nodes,cap*sizeof(*nodes));
        if (!nodes) { e->status=ASTER_NOMEM; p->valid=false; return 0; }
        e->nodes=nodes; e->capacity=cap;
    }
    CssSpan unit={0};
    if (op>EX_PERCENT && e->nodes[a].op==EX_CONSTANT && e->nodes[b].op==EX_CONSTANT) {
        bool fold=true;
        if(p->specified){const ExprNode *x=e->nodes+a,*y=e->nodes+b;
            bool scalar_x=!x->length&&!x->angle&&!x->time&&!x->percent_power;
            bool scalar_y=!y->length&&!y->angle&&!y->time&&!y->percent_power;
            if(x->unit.length||y->unit.length){
                if(op==EX_MULTIPLY&&scalar_x)unit=y->unit;
                else if((op==EX_MULTIPLY||op==EX_DIVIDE)&&scalar_y)unit=x->unit;
                else if(op==EX_ADD||op==EX_SUBTRACT||op==EX_MIN||op==EX_MAX||op==EX_CLAMP){
                    AsterStringView text=css_text(p->syntax,y->unit);
                    fold=x->unit.length==text.length;
                    for(size_t i=0;fold&&i<text.length;++i)fold=html_lower((unsigned char)css_text(p->syntax,x->unit).data[i])==html_lower((unsigned char)text.data[i]);
                    unit=x->unit;
                }else fold=false;
            }
        }
        if(fold){value=operation(op,e->nodes[a].value,e->nodes[b].value);op=EX_CONSTANT;}
    }
    uint32_t index=(uint32_t)e->count++; e->nodes[index]=(ExprNode){.value=value,.a=a,.b=b,.op=op,.unit=unit}; return index;
}
static bool same(Number a,Number b)
{ return a.length==b.length && a.angle==b.angle && a.time==b.time && a.percent_power==b.percent_power; }
static void dimensions(NumericParser *p,Number n)
{
    if (!p->expression || p->expression->status!=ASTER_OK || !p->valid) return;
    ExprNode *node=&p->expression->nodes[n.node];
    node->length=(int8_t)n.length; node->angle=(int8_t)n.angle; node->time=(int8_t)n.time; node->percent_power=(int8_t)n.percent_power;
}
static Number typed(double value,CssNumericType type)
{ return (Number){.value=value,.length=type==CSS_LENGTH_VALUE,.angle=type==CSS_ANGLE_VALUE,.time=type==CSS_TIME_VALUE}; }
static bool unit(const CssSyntax *s,CssSpan span,const char *text) { return css_equal(s,span,text,true); }
static Number dimension(NumericParser *p,const CssToken *t)
{
    const CssSyntax *s=p->syntax; const CssNumericContext *c=p->context;
    double factor=0; CssNumericType type=CSS_LENGTH_VALUE;
    if (unit(s,t->text,"px")) factor=1;
    else if (unit(s,t->text,"in")) factor=96;
    else if (unit(s,t->text,"cm")) factor=96/2.54;
    else if (unit(s,t->text,"mm")) factor=96/25.4;
    else if (unit(s,t->text,"q")) factor=96/101.6;
    else if (unit(s,t->text,"pt")) factor=96/72.;
    else if (unit(s,t->text,"pc")) factor=16;
    else if (unit(s,t->text,"deg")) { factor=1; type=CSS_ANGLE_VALUE; }
    else if (unit(s,t->text,"grad")) { factor=0.9; type=CSS_ANGLE_VALUE; }
    else if (unit(s,t->text,"turn")) { factor=360; type=CSS_ANGLE_VALUE; }
    else if (unit(s,t->text,"rad")) { factor=180/3.14159265358979323846; type=CSS_ANGLE_VALUE; }
    else if (unit(s,t->text,"s")) { factor=1; type=CSS_TIME_VALUE; }
    else if (unit(s,t->text,"ms")) { factor=.001; type=CSS_TIME_VALUE; }
    else if (!c) p->valid=false; /* Standalone geometry has no element or viewport. */
    else if (unit(s,t->text,"em")) factor=c->font_size;
    else if (unit(s,t->text,"rem")) factor=c->root_font_size;
    else if (unit(s,t->text,"ex")) factor=c->ex;
    else if (unit(s,t->text,"ch")) factor=c->ch;
    else if (unit(s,t->text,"cap")) factor=c->cap;
    else if (unit(s,t->text,"ic")) factor=c->ic;
    else if (unit(s,t->text,"lh")) factor=c->line_height;
    else if (unit(s,t->text,"rlh")) factor=c->root_line_height;
    else if (unit(s,t->text,"vw") || unit(s,t->text,"svw") || unit(s,t->text,"lvw") || unit(s,t->text,"dvw")) factor=c->viewport_width/100;
    else if (unit(s,t->text,"vh") || unit(s,t->text,"svh") || unit(s,t->text,"lvh") || unit(s,t->text,"dvh")) factor=c->viewport_height/100;
    else if (unit(s,t->text,"vmin")) factor=fmin(c->viewport_width,c->viewport_height)/100;
    else if (unit(s,t->text,"vmax")) factor=fmax(c->viewport_width,c->viewport_height)/100;
    else if (unit(s,t->text,"cqw") || unit(s,t->text,"cqi")) factor=(c->container_width>0?c->container_width:c->viewport_width)/100;
    else if (unit(s,t->text,"cqh") || unit(s,t->text,"cqb")) factor=(c->container_height>0?c->container_height:c->viewport_height)/100;
    else if (unit(s,t->text,"cqmin")) {
        double cw=c->container_width>0?c->container_width:c->viewport_width;
        double ch=c->container_height>0?c->container_height:c->viewport_height;
        factor=fmin(cw,ch)/100;
    }
    else if (unit(s,t->text,"cqmax")) {
        double cw=c->container_width>0?c->container_width:c->viewport_width;
        double ch=c->container_height>0?c->container_height:c->viewport_height;
        factor=fmax(cw,ch)/100;
    }
    else p->valid=false;
    return typed(t->number*factor,type);
}
static bool op(const CssSyntax *s,uint32_t i,char c)
{ return s->tokens[i].kind==CSS_DELIM && s->tokens[i].text.length==1 && css_text(s,s->tokens[i].text).data[0]==c; }
static Number sum(NumericParser *,uint32_t *,uint32_t);
static Number atom(NumericParser *p,uint32_t *at,uint32_t end)
{
    const CssSyntax *s=p->syntax; *at=css_space(s,*at,end); Number result={0};
    if (*at==end || p->depth>=64) { p->valid=false; return result; }
    ++p->depth;
    const CssToken *token=&s->tokens[(*at)++];
    if (token->kind==CSS_NUMBER) result.value=token->number;
    else if (token->kind==CSS_DIMENSION) result=dimension(p,token);
    else if (token->kind==CSS_PERCENTAGE) {
        if (!p->percent) p->valid=false;
        result=typed(token->number*(p->context?p->context->percent_basis:1)/100,p->expected); result.percentage=true; result.percent_power=p->expected==CSS_NUMBER_OR_PERCENTAGE_VALUE;
    } else if (token->kind==CSS_IDENT) {
        if (unit(s,token->text,"e")) result.value=2.71828182845904523536;
        else if (unit(s,token->text,"pi")) result.value=3.14159265358979323846;
        else if (unit(s,token->text,"infinity")) result.value=INFINITY;
        else if (unit(s,token->text,"-infinity")) result.value=-INFINITY;
        else if (unit(s,token->text,"nan")) result.value=NAN;
        else p->valid=false;
    } else if (token->kind==CSS_OPEN_PAREN || token->kind==CSS_FUNCTION) {
        if (token->match>end) { p->valid=false; --p->depth; return result; }
        bool calc=token->kind==CSS_OPEN_PAREN || unit(s,token->text,"calc");
        bool minimum=token->kind==CSS_FUNCTION && unit(s,token->text,"min");
        bool maximum=token->kind==CSS_FUNCTION && unit(s,token->text,"max");
        bool clamp=token->kind==CSS_FUNCTION && unit(s,token->text,"clamp");
        if (!calc && !minimum && !maximum && !clamp) { p->valid=false; --p->depth; return result; }
        uint32_t i=*at; result=sum(p,&i,token->match); unsigned count=1; double lower=result.value,center=0;
        uint32_t lower_node=result.node,center_node=0;
        for (;;) {
            i=css_space(s,i,token->match); if (i==token->match || !p->valid) break;
            if (s->tokens[i].kind!=CSS_COMMA || calc) { p->valid=false; break; }
            ++i; Number next=sum(p,&i,token->match);
            if (!same(result,next)) { p->valid=false; break; }
            ++count; result.percentage|=next.percentage;
            if (minimum || maximum) {
                ExprOp op=minimum ? EX_MIN : EX_MAX;
                result.node=expression_node(p,op,result.node,next.node,0); result.value=operation(op,result.value,next.value);
                dimensions(p,result);
            } else if (count==2) { center=next.value; center_node=next.node; }
            else if (count==3) {
                uint32_t min_node=expression_node(p,EX_MIN,center_node,next.node,0);
                Number middle=result; middle.node=min_node; dimensions(p,middle);
                result.node=expression_node(p,EX_CLAMP,lower_node,min_node,0);
                result.value=operation(EX_MAX,lower,operation(EX_MIN,center,next.value));
            }
        }
        if (clamp && count!=3) p->valid=false;
        *at=token->match<end ? token->match+1 : end;
    } else p->valid=false;
    if (token->kind!=CSS_FUNCTION && token->kind!=CSS_OPEN_PAREN){
        result.node=expression_node(p,token->kind==CSS_PERCENTAGE ? EX_PERCENT : EX_CONSTANT,0,0,
            token->kind==CSS_PERCENTAGE ? token->number/100 : result.value);
        if(p->specified&&p->expression->status==ASTER_OK&&token->kind==CSS_DIMENSION&&result.length){
            const char *const absolute[]={"px","in","cm","mm","q","pt","pc"};bool fixed=false;
            for(unsigned k=0;k<7;++k)fixed|=unit(s,token->text,absolute[k]);
            if(!fixed){p->expression->nodes[result.node].unit=token->text;p->expression->nodes[result.node].value=token->number;}
        }
    }
    dimensions(p,result); --p->depth; return result;
}
static Number product(NumericParser *p,uint32_t *at,uint32_t end)
{
    Number result=atom(p,at,end);
    while (p->valid) {
        uint32_t i=css_space(p->syntax,*at,end);
        if (i==end || (!op(p->syntax,i,'*') && !op(p->syntax,i,'/'))) break;
        bool divide=op(p->syntax,i,'/'); *at=i+1; Number right=atom(p,at,end);
        int sign=divide ? -1 : 1;
        result.length+=sign*right.length; result.angle+=sign*right.angle; result.time+=sign*right.time; result.percent_power+=sign*right.percent_power;
        if (result.length>16 || result.length < -16 || result.angle>16 || result.angle < -16 || result.time>16 || result.time < -16 || result.percent_power>16 || result.percent_power < -16) p->valid=false;
        result.percentage|=right.percentage;
        ExprOp operation_kind=divide ? EX_DIVIDE : EX_MULTIPLY;
        result.node=expression_node(p,operation_kind,result.node,right.node,0);
        dimensions(p,result);
        result.value=operation(operation_kind,result.value,right.value);
    }
    return result;
}
static Number sum(NumericParser *p,uint32_t *at,uint32_t end)
{
    Number result=product(p,at,end);
    while (p->valid) {
        uint32_t i=css_space(p->syntax,*at,end);
        if (i==end || (!op(p->syntax,i,'+') && !op(p->syntax,i,'-'))) break;
        if (i==*at || i+1==end || p->syntax->tokens[i+1].kind!=CSS_SPACE) { p->valid=false; break; }
        bool minus=op(p->syntax,i,'-'); *at=i+1; Number right=product(p,at,end);
        if (!same(result,right)) { p->valid=false; break; }
        result.percentage|=right.percentage;
        ExprOp operation_kind=minus ? EX_SUBTRACT : EX_ADD;
        result.node=expression_node(p,operation_kind,result.node,right.node,0);
        dimensions(p,result);
        result.value=operation(operation_kind,result.value,right.value);
    }
    return result;
}
static bool parse(const CssSyntax *s,CssRange r,CssNumericType type,bool percent,const CssNumericContext *context,CssNumeric *out,CssNumericExpression *expression,bool specified)
{
    uint32_t i=css_space(s,r.begin,r.end);
    if (i==r.end) return false;
    const CssToken *first=&s->tokens[i]; bool math=first->kind==CSS_FUNCTION;
    if (!math && first->kind!=CSS_NUMBER && first->kind!=CSS_DIMENSION && first->kind!=CSS_PERCENTAGE) return false;
    NumericParser parser={.syntax=s,.context=context,.expected=type,.percent=percent,.valid=true,.expression=expression,.specified=specified};
    Number result=atom(&parser,&i,r.end),expected=typed(0,type);
    if (!math && first->kind==CSS_NUMBER && first->number==0 && type==CSS_LENGTH_VALUE) result.length=1;
    dimensions(&parser,result);
    if (type==CSS_NUMBER_OR_PERCENTAGE_VALUE && result.percent_power==1) expected.percent_power=1;
    if (!parser.valid || css_space(s,i,r.end)!=r.end || !same(result,expected)) return false;
    if (expression) expression->root=result.node;
    *out=(CssNumeric){result.value,result.percentage,math}; return true;
}
bool css_numeric(const CssSyntax *s,CssRange r,CssNumericType type,bool percent,const CssNumericContext *context,CssNumeric *out)
{ return parse(s,r,type,percent,context,out,NULL,false); }
AsterStatus css_numeric_compile(Aster *owner,const CssSyntax *s,CssRange range,CssNumericType type,bool percent,const CssNumericContext *context,CssNumericExpression **out)
{
    if (out) *out=NULL;
    if (!owner || !out) return ASTER_INVALID;
    CssNumericExpression *e=aster_allocate(owner,sizeof(*e)); if (!e) return ASTER_NOMEM;
    *e=(CssNumericExpression){.owner=owner,.references=1}; CssNumeric value;
    if (!parse(s,range,type,percent,context,&value,e,false)) {
        AsterStatus status=e->status!=ASTER_OK ? e->status : ASTER_INVALID; css_numeric_release(e); return status;
    }
    *out=e; return ASTER_OK;
}
AsterStatus css_numeric_specified(Aster *a,const CssSyntax *s,CssRange r,CssNumericType type,bool percent,HtmlBuffer *out)
{
    const CssNumericContext context={.font_size=16,.root_font_size=16,.ex=8,.ch=8,.cap=12,.ic=16,
        .line_height=20,.root_line_height=20,.viewport_width=800,.viewport_height=480,.percent_basis=1};
    CssNumericExpression e={.owner=a};CssNumeric value;AsterStatus status=ASTER_OK;
    if(!parse(s,r,type,percent,&context,&value,&e,true))status=e.status!=ASTER_OK?e.status:ASTER_INVALID;
    if(status==ASTER_OK)status=css_numeric_serialize_specified(&e,s,out);
    aster_free(a,e.nodes);return status;
}
void css_numeric_retain(CssNumericExpression *e) { if (e) ++e->references; }
void css_numeric_release(CssNumericExpression *e)
{ if (e && --e->references==0) { aster_free(e->owner,e->nodes); aster_free(e->owner,e); } }
double css_numeric_evaluate(CssNumericExpression *e,double percent_basis)
{
    if (!e) return NAN;
    for (size_t i=0;i<e->count;++i) {
        ExprNode *n=&e->nodes[i];
        n->computed=n->op==EX_CONSTANT ? n->value : n->op==EX_PERCENT ? n->value*percent_basis :
            operation(n->op,e->nodes[n->a].computed,e->nodes[n->b].computed);
    }
    return e->nodes[e->root].computed;
}
