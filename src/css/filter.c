/* Aster | A S T E R | 2026-11-20
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "filter.h"
#include "serialize.h"
#include "shadow.h"
#include <math.h>

static const char *const names[]={"blur","brightness","contrast","grayscale","hue-rotate","invert","opacity","saturate","sepia","drop-shadow"};

static size_t operation(const CssSyntax *s,const CssToken *token)
{
    size_t k=0;
    while (k<sizeof(names)/sizeof(*names) && !css_equal(s,token->text,names[k],true)) ++k;
    return k;
}

static bool bounded_amount(size_t kind)
{
    return kind==ASTER_FILTER_OPACITY || kind==ASTER_FILTER_SEPIA || kind==ASTER_FILTER_INVERT || kind==ASTER_FILTER_GRAYSCALE;
}

static AsterStatus scan(const CssSyntax *s,CssRange range,const CssNumericContext *context,AsterFilterOp *ops,size_t *count)
{
    *count=0;
    CssNumericContext ctx=*context;ctx.percent_basis=1;
    for (uint32_t at=css_space(s,range.begin,range.end);at<range.end;) {
        const CssToken *t=&s->tokens[at];
        if (t->kind!=CSS_FUNCTION || t->match>range.end ||
            (t->match==range.end && s->tokens[range.end].kind!=CSS_EOF)) return ASTER_INVALID;
        size_t k=operation(s,t);
        if (k==sizeof(names)/sizeof(*names)) return ASTER_INVALID;
        CssRange arg={css_space(s,at+1,t->match),t->match};
        while (arg.end>arg.begin && s->tokens[arg.end-1].kind==CSS_SPACE) --arg.end;
        bool scalar=k!=ASTER_FILTER_BLUR && k!=ASTER_FILTER_HUE_ROTATE;
        double amount=scalar?1:0;
        AsterFilterOp op={.kind=(AsterFilterKind)k};
        if (k==ASTER_FILTER_DROP_SHADOW) {
            CssShadow shadow;
            if (!css_drop_shadow(s,arg,&ctx,&shadow)) return ASTER_INVALID;
            op.offset_x=shadow.lengths[0];op.offset_y=shadow.lengths[1];amount=shadow.lengths[2];
            memcpy(op.color,shadow.color,sizeof(op.color));op.current_color=shadow.current_color;
        } else if (arg.begin!=arg.end) {
            CssNumeric number;
            CssNumericType type=scalar?CSS_NUMBER_OR_PERCENTAGE_VALUE:k==ASTER_FILTER_BLUR?CSS_LENGTH_VALUE:CSS_ANGLE_VALUE;
            if (!css_numeric(s,arg,type,scalar,&ctx,&number)) {
                if (type!=CSS_ANGLE_VALUE || arg.end!=arg.begin+1 || s->tokens[arg.begin].kind!=CSS_NUMBER ||
                    s->tokens[arg.begin].number!=0) return ASTER_INVALID;
            } else {
                if (k!=ASTER_FILTER_HUE_ROTATE && !number.math && number.value<0) return ASTER_INVALID;
                amount=isnan(number.value)?0:fmax(-1e9,fmin(1e9,number.value));
                if (k!=ASTER_FILTER_HUE_ROTATE) amount=fmax(0,amount);
                if (bounded_amount(k)) amount=fmin(1,amount);
            }
        }
        op.amount=amount;
        if (ops) ops[*count]=op;
        ++*count;
        at=t->match==range.end?range.end:css_space(s,t->match+1,range.end);
    }
    return *count?ASTER_OK:ASTER_INVALID;
}

bool css_filter_valid(const CssSyntax *s,CssRange r)
{
    const CssNumericContext ctx={.font_size=16,.root_font_size=16,.ex=8,.ch=8,.cap=12,.ic=16,
        .line_height=20,.root_line_height=20,.viewport_width=800,.viewport_height=480};
    size_t count;
    return scan(s,r,&ctx,NULL,&count)==ASTER_OK;
}

AsterStatus css_filter_specified(Aster *owner,const CssSyntax *s,CssRange r,HtmlBuffer *out)
{
    uint32_t start=css_space(s,r.begin,r.end);
    if (start>=r.end || s->tokens[start].kind!=CSS_FUNCTION) return css_serialize_tokens(owner,s,r,true,false,out);
    for (uint32_t at=start;at<r.end;) {
        const CssToken *t=&s->tokens[at];size_t k=operation(s,t);
        if (k>=sizeof(names)/sizeof(*names) || t->kind!=CSS_FUNCTION || t->match>r.end) return ASTER_INVALID;
        if ((at!=start && !html_buffer_append(owner,out," ",1)) || !html_buffer_append(owner,out,names[k],strlen(names[k])) ||
            !html_buffer_append(owner,out,"(",1)) return ASTER_NOMEM;
        CssRange arg={css_space(s,at+1,t->match),t->match};
        while (arg.end>arg.begin && s->tokens[arg.end-1].kind==CSS_SPACE) --arg.end;
        if (arg.begin<arg.end) {
            AsterStatus status;
            const CssToken *first=&s->tokens[arg.begin];
            bool percent=first->kind==CSS_PERCENTAGE;
            if (k==ASTER_FILTER_DROP_SHADOW) status=css_text_shadow_specified(owner,s,arg,out);
            else if (first->kind==CSS_NUMBER && first->number==0 && (k==ASTER_FILTER_BLUR || k==ASTER_FILTER_HUE_ROTATE)) {
                const char *zero=k==ASTER_FILTER_BLUR?"0px":"0deg";
                status=html_buffer_append(owner,out,zero,strlen(zero))?ASTER_OK:ASTER_NOMEM;
            } else if (bounded_amount(k) && (percent || first->kind==CSS_NUMBER) && first->number>(percent?100:1)) {
                const char *max=percent?"100%":"1";
                status=html_buffer_append(owner,out,max,strlen(max))?ASTER_OK:ASTER_NOMEM;
            } else if (first->kind==CSS_FUNCTION) {
                CssNumericType type=k==ASTER_FILTER_BLUR?CSS_LENGTH_VALUE:k==ASTER_FILTER_HUE_ROTATE?CSS_ANGLE_VALUE:CSS_NUMBER_OR_PERCENTAGE_VALUE;
                status=css_numeric_specified(owner,s,arg,type,type==CSS_NUMBER_OR_PERCENTAGE_VALUE,out);
            } else status=css_serialize_tokens(owner,s,arg,true,false,out);
            if (status!=ASTER_OK) return status;
        }
        if (!html_buffer_append(owner,out,")",1)) return ASTER_NOMEM;
        at=t->match==r.end?r.end:css_space(s,t->match+1,r.end);
    }
    return ASTER_OK;
}

AsterStatus css_filter_compute(Aster *owner,const CssSyntax *s,CssRange r,const CssNumericContext *context,CssFilterList **out)
{
    *out=NULL;
    size_t count;
    AsterStatus status=scan(s,r,context,NULL,&count);
    if (status!=ASTER_OK) return status;
    if (count>256 || count>(SIZE_MAX-sizeof(CssFilterList))/sizeof(AsterFilterOp)) return ASTER_LIMIT;
    CssFilterList *list=aster_allocate(owner,sizeof(*list)+count*sizeof(*list->ops));
    if (!list) return ASTER_NOMEM;
    *list=(CssFilterList){.owner=owner,.references=1,.count=count};
    status=scan(s,r,context,list->ops,&count);
    if (status!=ASTER_OK) aster_free(owner,list);
    else *out=list;
    return status;
}

AsterStatus css_filter_serialize(const CssFilterList *list,const float current[4],HtmlBuffer *out)
{
    for (size_t i=0;i<list->count;++i) {
        const AsterFilterOp *op=&list->ops[i];
        const char *name=names[op->kind];
        if ((i && !html_buffer_append(list->owner,out," ",1)) ||
            !html_buffer_append(list->owner,out,name,strlen(name)) || !html_buffer_append(list->owner,out,"(",1))
            return ASTER_NOMEM;
        AsterStatus status=ASTER_OK;
        if (op->kind==ASTER_FILTER_DROP_SHADOW) {
            status=css_shadow_color(list->owner,op->current_color?current:op->color,out);
            double offsets[2]={op->offset_x,op->offset_y};
            for (unsigned axis=0;axis<2 && status==ASTER_OK;++axis) {
                if (!html_buffer_append(list->owner,out," ",1)) return ASTER_NOMEM;
                status=css_serialize_number(list->owner,offsets[axis],out);
                if (status==ASTER_OK && !html_buffer_append(list->owner,out,"px",2)) return ASTER_NOMEM;
            }
            if (status==ASTER_OK && !html_buffer_append(list->owner,out," ",1)) return ASTER_NOMEM;
        }
        if (status==ASTER_OK) status=css_serialize_number(list->owner,op->amount,out);
        if (status!=ASTER_OK) return status;
        const char *end=(op->kind==ASTER_FILTER_BLUR || op->kind==ASTER_FILTER_DROP_SHADOW)?"px)":op->kind==ASTER_FILTER_HUE_ROTATE?"deg)":")";
        if (!html_buffer_append(list->owner,out,end,strlen(end))) return ASTER_NOMEM;
    }
    return ASTER_OK;
}
