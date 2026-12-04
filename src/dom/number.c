/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "number.h"
#include "dtoa.h"
#include <math.h>
static bool digit(char c){return c>='0'&&c<='9';}
typedef enum { NUMBER_ATTRIBUTE, NUMBER_STRICT, NUMBER_EDITOR } NumberSyntax;
static AsterStatus parse_number(Aster *a,AsterStringView raw,NumberSyntax syntax,double *out,bool *valid)
{
    bool strict=syntax!=NUMBER_ATTRIBUTE;
    *valid=false;*out=NAN;if(!raw.length)return ASTER_OK;size_t start=0,i=0;
    if(!strict)while(i<raw.length&&html_space((unsigned char)raw.data[i]))++i;
    start=i;if(i<raw.length&&(raw.data[i]=='-'||(!strict&&raw.data[i]=='+')))++i;
    size_t whole=i;while(i<raw.length&&digit(raw.data[i]))++i;bool digits=i>whole;
    if(i<raw.length&&raw.data[i]=='.'){
        size_t dot=i++;while(i<raw.length&&digit(raw.data[i]))++i;
        if(syntax==NUMBER_STRICT && i==dot+1)return ASTER_OK;digits|=i>dot+1;
    }
    if(!digits)return ASTER_OK;
    if(i<raw.length&&(raw.data[i]=='e'||raw.data[i]=='E')){
        size_t exponent=i++;if(i<raw.length&&(raw.data[i]=='+'||raw.data[i]=='-'))++i;
        size_t begin=i;while(i<raw.length&&digit(raw.data[i]))++i;
        if(i==begin){if(strict)return ASTER_OK;i=exponent;}
    }
    if(strict&&i!=raw.length)return ASTER_OK;
    size_t length=i-start;char small[256],*text=small;
    if(length>=sizeof(small)){if(length==SIZE_MAX)return ASTER_LIMIT;text=aster_allocate(a,length+1);if(!text)return ASTER_NOMEM;}
    memcpy(text,raw.data+start,length);text[length]=0;JSATODTempMem temporary;const char *end;
    double value=js_atod(text,&end,10,0,&temporary);*valid=(end==text+length)&&isfinite(value);if(*valid)*out=value==0?0:value;
    if(text!=small)aster_free(a,text);return ASTER_OK;
}
AsterStatus dom_number_parse(Aster *a,AsterStringView raw,bool strict,double *out,bool *valid)
{return parse_number(a,raw,strict?NUMBER_STRICT:NUMBER_ATTRIBUTE,out,valid);}
size_t dom_number_format(double value,char out[32])
{
    JSDTOATempMem temporary;int length=js_dtoa(out,value,10,0,JS_DTOA_FORMAT_FREE,&temporary);
    out[length]=0;return (size_t)length;
}

static AsterStatus attribute(AsterNode *n,const char *name,double *value,bool *valid)
{return dom_number_parse(n->document->owner,dom_control_attr(n,name,NULL),false,value,valid);}
AsterStatus dom_progress_maximum(AsterNode *node, double *maximum)
{
    bool valid;
    double parsed;
    AsterStatus status = attribute(node, "max", &parsed, &valid);
    if (status == ASTER_OK) *maximum = valid && parsed > 0 ? parsed : 1;
    return status;
}

AsterStatus dom_progress_values(AsterNode *node, DomProgress *progress)
{
    bool valid, present;
    double parsed;
    *progress = (DomProgress){ .position = -1 };
    AsterStatus status = dom_progress_maximum(node, &progress->maximum);
    if (status != ASTER_OK) return status;
    AsterStringView raw = dom_control_attr(node, "value", &present);
    if (!present) return ASTER_OK;
    status = dom_number_parse(node->document->owner, raw, false, &parsed, &valid);
    if (status != ASTER_OK) return status;
    if (valid && parsed > 0) progress->value = fmin(parsed, progress->maximum);
    progress->position = progress->value / progress->maximum;
    return ASTER_OK;
}

AsterStatus dom_number_constraints(AsterNode *n,DomNumberConstraints *c)
{
    *c=(DomNumberConstraints){.minimum=-INFINITY,.maximum=INFINITY,.step=1};
    AsterStatus status=attribute(n,"min",&c->minimum,&c->has_min);if(status!=ASTER_OK)return status;
    status=attribute(n,"max",&c->maximum,&c->has_max);if(status!=ASTER_OK)return status;
    if(!c->has_min)c->minimum=-INFINITY;if(!c->has_max)c->maximum=INFINITY;
    bool valid=false;double value;status=attribute(n,"value",&value,&valid);if(status!=ASTER_OK)return status;
    c->base=c->has_min?c->minimum:valid?value:0;
    AsterStringView step=dom_control_attr(n,"step",NULL);
    c->any=step.length==3&&html_lower((unsigned char)step.data[0])=='a'&&html_lower((unsigned char)step.data[1])=='n'&&html_lower((unsigned char)step.data[2])=='y';
    if(!c->any){status=dom_number_parse(n->document->owner,step,false,&value,&valid);if(status!=ASTER_OK)return status;if(valid&&value>0)c->step=value;}
    if(dom_input_type(n)==DOM_INPUT_RANGE){if(!c->has_min)c->minimum=0;if(!c->has_max)c->maximum=100;c->has_min=c->has_max=true;}
    return ASTER_OK;
}
/* Decimal places of the shortest round-trippable decimal representation.
 * Only remove binary arithmetic noise beyond the base/step precision. */
static int decimal_places(double value,int *magnitude)
{
    char text[32];size_t length=dom_number_format(value,text),start=text[0]=='-'?1:0,point=length,exponent_at=length;int exponent=0;
    for(size_t i=start;i<length;++i){if(text[i]=='.')point=i;if(text[i]=='e'){exponent_at=i;break;}}
    if(exponent_at<length){size_t i=exponent_at+1;bool negative=text[i]=='-';if(text[i]=='-'||text[i]=='+')++i;for(;i<length;++i)exponent=exponent*10+text[i]-'0';if(negative)exponent=-exponent;}
    if(point>exponent_at)point=exponent_at;
    int fraction=point<exponent_at?(int)(exponent_at-point-1):0;
    int leading=0;size_t i=start;while(i<exponent_at&&(text[i]=='0'||text[i]=='.')){if(text[i]!='.')++leading;++i;}
    *magnitude=value==0?0:(int)(point-start)-leading-1+exponent;
    return fraction-exponent;
}
static double decimal_round(double value,const DomNumberConstraints *c)
{
    if(!isfinite(value)||value==0)return value;int exponent,unused;
    (void)decimal_places(value,&exponent);int precision=decimal_places(c->step,&unused),base=decimal_places(c->base,&unused);if(base>precision)precision=base;
    int digits=exponent+precision+1;if(digits<1)digits=1;if(digits>17)digits=17;
    char text[64];JSDTOATempMem print;JSATODTempMem parse;
    int length=js_dtoa(text,value,10,digits,JS_DTOA_FORMAT_FIXED,&print);text[length]=0;
    return js_atod(text,NULL,10,0,&parse);
}
static double quotient(double value,const DomNumberConstraints *c)
{
    double difference=value-c->base;
    return isfinite(difference)?difference/c->step:value/c->step-c->base/c->step;
}
static double candidate(double q,const DomNumberConstraints *c)
{return decimal_round(fma(q,c->step,c->base),c);}
/* Division can put an exact decimal boundary just below/above its integer
 * quotient. Compare reconstructed values and inspect the adjacent lattice
 * point; a broad epsilon would accept tiny or large fractional mismatches. */
static double bound(double value,const DomNumberConstraints *c,bool up)
{
    double q=quotient(value,c);q=up?ceil(q):floor(q);
    double result=candidate(q,c);
    if(up?result<value:result>value)return candidate(q+(up?1:-1),c);
    double neighbor=candidate(q+(up?-1:1),c);
    if(up?neighbor>=value&&neighbor<result:neighbor<=value&&neighbor>result)result=neighbor;
    return result;
}
/* The shortest round-trippable decimal has at most 17 significant digits.
 * Reduce coefficients modulo the step before scaling across large exponents. */
typedef struct { int64_t coefficient; int exponent; } StepDecimal;

static StepDecimal step_decimal(double value)
{
    char text[32];
    size_t size=dom_number_format(value,text),i=text[0]=='-'?1:0;
    int64_t coefficient=0;
    int exponent=0,pending_zeros=0;
    bool fraction=false;
    for(;i<size && text[i]!='e';++i){
        if(text[i]=='.'){fraction=true;continue;}
        if(fraction)--exponent;
        if(text[i]=='0'){++pending_zeros;continue;}
        if(coefficient)while(pending_zeros>0){coefficient*=10;--pending_zeros;}
        pending_zeros=0;
        coefficient=coefficient*10+(text[i]-'0');
    }
    if(i<size){
        ++i;
        bool negative=text[i]=='-';
        if(negative || text[i]=='+')++i;
        int power=0;
        for(;i<size;++i)power=power*10+(text[i]-'0');
        exponent+=negative?-power:power;
    }
    exponent+=pending_zeros;
    return (StepDecimal){value<0?-coefficient:coefficient,exponent};
}

static int64_t step_remainder(StepDecimal number,StepDecimal step)
{
    int64_t remainder=number.coefficient%step.coefficient;
    if(remainder<0)remainder+=step.coefficient;
    for(int places=number.exponent-step.exponent;remainder && places>0;--places)
        remainder=remainder*10%step.coefficient;
    return remainder;
}

/* Retain the fractional residue even when the full quotient would lose
 * precision in binary64. Compute the integer and fractional parts separately
 * before division by the step's coefficient. */
static double step_fraction(StepDecimal n,StepDecimal step)
{
    if(n.exponent>=step.exponent)return (double)step_remainder(n,step)/step.coefficient;
    int places=step.exponent-n.exponent;
    if(places>17)return ((double)n.coefficient/step.coefficient)*pow(10,-places);
    int64_t scale=1;
    for(int i=0;i<places;++i)scale*=10;
    int64_t whole=(n.coefficient/scale)%step.coefficient;
    return (whole+(double)(n.coefficient%scale)/scale)/step.coefficient;
}

bool dom_number_on_step(double value,const DomNumberConstraints *c,bool real_step)
{
    if(c->any || value==c->base)return true;
    if(!isfinite(c->step))return false;
    /* Blink and WebKit admit roundoff on continuous numeric scales. Above
     * 2^53 steps even adjacent grid points can be indistinguishable. */
    if(real_step && fabs(value*0x1p-53-c->base*0x1p-53)>c->step)return true;
    const double tolerance=real_step?0x1p-24:0;
    /* Native date/time and whole-number fields normally take this path. */
    if(fabs(value)<=0x1p53 && fabs(c->base)<=0x1p53 && c->step<=0x1p53 &&
       trunc(value)==value && trunc(c->base)==c->base && trunc(c->step)==c->step){
        int64_t mod=((int64_t)value-(int64_t)c->base)%(int64_t)c->step;
        double distance=fabs((double)mod);
        return fmin(distance,c->step-distance)<=tolerance*c->step;
    }
    StepDecimal step=step_decimal(c->step),v=step_decimal(value),base=step_decimal(c->base);
    if(real_step){
        double fraction=step_fraction(v,step)-step_fraction(base,step);
        return fabs(remainder(fraction,1.0))<=tolerance;
    }
    if(!v.coefficient)v.exponent=step.exponent;
    if(!base.coefficient)base.exponent=step.exponent;
    if(v.exponent<step.exponent || base.exponent<step.exponent){
        /* At different precisions the finer operand's final nonzero digit
         * cannot cancel. Equal precisions can be subtracted in signed 64 bits. */
        if(v.exponent!=base.exponent)return false;
        v.coefficient-=base.coefficient;
        if(!v.coefficient)return true;
        while(v.exponent<step.exponent && v.coefficient%10==0){v.coefficient/=10;++v.exponent;}
        return v.exponent==step.exponent && v.coefficient%step.coefficient==0;
    }
    return step_remainder(v,step)==step_remainder(base,step);
}
static double sanitize_range(double value,const DomNumberConstraints *c)
{
    if(!isfinite(value))value=c->maximum<c->minimum?c->minimum:c->minimum/2+c->maximum/2;
    if(value<c->minimum)value=c->minimum;
    if(c->maximum>=c->minimum&&value>c->maximum)value=c->maximum;
    if(c->any)return value;double q=quotient(value,c);if(!isfinite(q)||candidate(round(q),c)==value)return value;
    double low=bound(value,c,false),high=bound(value,c,true);
    bool low_ok=low>=c->minimum&&(c->maximum<c->minimum||low<=c->maximum),high_ok=high>=c->minimum&&(c->maximum<c->minimum||high<=c->maximum);
    if(low_ok&&high_ok){DomNumberConstraints half=*c;half.step/=2;
        double middle=decimal_round(low/2+high/2,&half);return value<middle?low:high;}
    return high_ok?high:low_ok?low:value;
}
AsterStatus dom_number_sanitize(AsterNode *n,const char *text,size_t length,HtmlBuffer *out)
{
    double value;bool valid;AsterStatus status=dom_number_parse(n->document->owner,(AsterStringView){text,length},true,&value,&valid);if(status!=ASTER_OK)return status;
    if(dom_input_type(n)==DOM_INPUT_NUMBER)return !valid||html_buffer_append(n->document->owner,out,text,length)?ASTER_OK:ASTER_NOMEM;
    DomNumberConstraints c;status=dom_number_constraints(n,&c);if(status!=ASTER_OK)return status;
    double result=sanitize_range(value,&c);char formatted[32];
    if(valid&&result==value)return html_buffer_append(n->document->owner,out,text,length)?ASTER_OK:ASTER_NOMEM;
    size_t count=dom_number_format(result,formatted);return html_buffer_append(n->document->owner,out,formatted,count)?ASTER_OK:ASTER_NOMEM;
}
/* UI notation accepts a leading plus and a trailing decimal separator. Parse
 * the entire resulting token with the same finite-number rule as the IDL setter.
 * An incomplete exponent or sign produces an empty value and a visible draft. */
AsterStatus dom_number_edit_value(AsterNode *n,AsterStringView raw,HtmlBuffer *out)
{
    const char *p=raw.data;
    size_t length=raw.length;
    if(length && *p=='+'){
        ++p;--length;
        if(length && (*p=='-' || *p=='+'))return ASTER_OK;
    }
    if(length && p[length-1]=='.')--length;
    double number;
    bool valid;
    Aster *a=n->document->owner;
    AsterStatus status=parse_number(a,(AsterStringView){p,length},NUMBER_EDITOR,&number,&valid);
    if(status!=ASTER_OK || !valid)return status;
    /* In an HTML floating-point value a decimal point must be followed by
     * digits. Preserve "1.e2" on screen while submitting the valid "1e2". */
    const char *dot=memchr(p,'.',length);
    if(dot && dot+1<p+length && (dot[1]=='e' || dot[1]=='E')){
        if(!html_buffer_append(a,out,p,(size_t)(dot-p)))return ASTER_NOMEM;
        length-=(size_t)(dot+1-p);
        p=dot+1;
    }
    return html_buffer_append(a,out,p,length)?ASTER_OK:ASTER_NOMEM;
}
static DomInputType numeric_type(const AsterNode *n)
{return dom_is(n,"input")?dom_input_type(n):DOM_INPUT_TEXT;}
AsterStatus dom_number_get(AsterNode *n,double *value)
{
    DomInputType type=numeric_type(n);
    if(dom_temporal_type(type))return dom_temporal_get(n,type,false,value);
    *value=NAN;if(type!=DOM_INPUT_NUMBER && type!=DOM_INPUT_RANGE)return ASTER_UNSUPPORTED;AsterStringView text;AsterStatus status=dom_edit_get(n,&text);if(status!=ASTER_OK)return status;
    bool valid;return dom_number_parse(n->document->owner,text,false,value,&valid);
}
AsterStatus dom_number_set(AsterNode *n,double value)
{
    DomInputType type=numeric_type(n);
    if(dom_temporal_type(type))return dom_temporal_set(n,type,false,value);
    if(type!=DOM_INPUT_NUMBER && type!=DOM_INPUT_RANGE)return ASTER_UNSUPPORTED;if(isinf(value))return ASTER_INVALID;
    char text[32];size_t length=isnan(value)?0:dom_number_format(value,text);return dom_edit_set(n,text,length);
}
static AsterStatus step_value(AsterNode *n,int32_t count,bool down,bool user,double *out,bool *apply)
{
    *apply=false;
    DomInputType type=numeric_type(n);
    bool temporal=dom_temporal_type(type);
    if(!temporal && type!=DOM_INPUT_RANGE && type!=DOM_INPUT_NUMBER)return ASTER_UNSUPPORTED;
    DomNumberConstraints c;
    AsterStatus status=temporal?dom_temporal_constraints(n,type,true,&c):dom_number_constraints(n,&c);
    if(status!=ASTER_OK)return status;
    if(c.any && !user)return ASTER_UNSUPPORTED;
    if(temporal && !isfinite(c.step))return ASTER_OK;
    if(c.maximum<c.minimum)return ASTER_OK;
    double before;
    status=dom_number_get(n,&before);
    if(status!=ASTER_OK)return status;
    bool had_value=!isnan(before);
    if(!had_value)before=0;
    /* step=any has no validity grid. Keyboard stepping preserves the
     * fractional part and can reach either bound even off this local grid. */
    if(c.any){c.base=before;c.step=1;}
    double low=c.has_min?(c.any?c.minimum:bound(c.minimum,&c,true)):-INFINITY;
    double high=c.has_max?(c.any?c.maximum:bound(c.maximum,&c,false)):INFINITY;
    if(low>high)return ASTER_OK;
    double q=quotient(before,&c),value;
    if(!isfinite(q))return ASTER_OK;
    /* Negative counts reverse the requested direction (WebKit/Blink). Keep
     * the count signed in the arithmetic so INT32_MIN cannot overflow. */
    bool decreasing=down!=(count<0);
    if(candidate(round(q),&c)!=before)value=bound(before,&c,!decreasing);
    else value=candidate(round(q)+(down?-(double)count:(double)count),&c);
    if(value<low)value=low;if(value>high)value=high;
    if(!isfinite(value)||(had_value&&(decreasing?value>before:value<before)))return ASTER_OK;
    if(user && had_value && before==value)return ASTER_OK;
    *out=value;*apply=true;return ASTER_OK;
}
AsterStatus dom_number_step_value(AsterNode *n,int32_t count,bool down,double *out,bool *apply)
{return step_value(n,count,down,false,out,apply);}
AsterStatus dom_number_ui_step(AsterNode *n,bool down,double *out,bool *apply)
{return step_value(n,1,down,true,out,apply);}
AsterStatus dom_number_step(AsterNode *n,int32_t count,bool down)
{
    double value;bool apply;AsterStatus status=dom_number_step_value(n,count,down,&value,&apply);
    return status==ASTER_OK&&apply?dom_number_set(n,value):status;
}
