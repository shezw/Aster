/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "motion.h"
#include "serialize.h"
#include "internal.h"
#include <math.h>
typedef struct { uint32_t offset,length;bool quoted;uint16_t property_id; } Name;
_Static_assert(CSS_UNKNOWN_PROPERTY<=UINT16_MAX,"motion property ID storage");
struct CssMotionList { Aster *owner;size_t references;uint32_t count;uint8_t kind;_Alignas(double) unsigned char data[]; };
enum { NAMES,NUMBERS,EASINGS,KEYWORDS };
static const CssProperty animated[CSS_MOTION_VALUE_COUNT]={CSS_OPACITY,CSS_TRANSFORM,CSS_COLOR,CSS_BACKGROUND_COLOR,
    CSS_BORDER_TOP_COLOR,CSS_BORDER_RIGHT_COLOR,CSS_BORDER_BOTTOM_COLOR,CSS_BORDER_LEFT_COLOR,CSS_WIDTH,CSS_HEIGHT,CSS_TRANSLATE,CSS_FILTER};
int css_motion_slot(CssProperty p)
{ for(int i=0;i<CSS_MOTION_VALUE_COUNT;++i)if(animated[i]==p)return i;return -1; }
CssProperty css_motion_property(unsigned slot)
{ return slot<CSS_MOTION_VALUE_COUNT?animated[slot]:CSS_UNKNOWN_PROPERTY; }
typedef struct { double number;CssEasing easing;AsterStringView name;unsigned keyword;bool quoted; } Item;
static unsigned kind(CssProperty p)
{
    if(p==CSS_ANIMATION_NAME || p==CSS_TRANSITION_PROPERTY)return NAMES;
    if(p==CSS_ANIMATION_TIMING_FUNCTION || p==CSS_TRANSITION_TIMING_FUNCTION)return EASINGS;
    return p>=CSS_ANIMATION_DIRECTION?KEYWORDS:NUMBERS;
}
static bool time_property(CssProperty p)
{ return p==CSS_TRANSITION_DURATION || p==CSS_TRANSITION_DELAY || p==CSS_ANIMATION_DURATION || p==CSS_ANIMATION_DELAY; }
static CssRange trim(const CssSyntax *s,CssRange r)
{ r.begin=css_space(s,r.begin,r.end);while(r.end>r.begin && s->tokens[r.end-1].kind==CSS_SPACE)--r.end;return r; }
static bool word(const CssSyntax *s,CssRange r,const char *name)
{ return r.end==r.begin+1 && s->tokens[r.begin].kind==CSS_IDENT && css_equal(s,s->tokens[r.begin].text,name,true); }
static bool equal(AsterStringView a,const char *b)
{ return a.length==strlen(b) && !memcmp(a.data,b,a.length); }
static bool item(CssProperty p,const CssSyntax *s,CssRange r,const CssNumericContext *context,Item *out)
{
    r=trim(s,r);if(r.begin==r.end)return false;*out=(Item){0};unsigned k=kind(p);
    if(k==NAMES){
        if(r.end!=r.begin+1)return false;const CssToken *t=&s->tokens[r.begin];
        out->quoted=t->kind==CSS_STRING;
        if(out->quoted){if(p!=CSS_ANIMATION_NAME)return false;}
        else if(t->kind!=CSS_IDENT || css_wide(s,r)!=CSS_WIDE_NONE || word(s,r,"default"))return false;
        out->name=css_text(s,t->text);
        if(!out->quoted && word(s,r,"none"))out->name=(AsterStringView){"none",4};
        if(p==CSS_TRANSITION_PROPERTY && word(s,r,"all"))out->name=(AsterStringView){"all",3};
        return true;
    }
    if(k==EASINGS)return css_easing_compute(s,r,context,&out->easing);
    if(k==KEYWORDS){
        if(r.end!=r.begin+1 || s->tokens[r.begin].kind!=CSS_IDENT)return false;
        AsterStringView name=css_text(s,s->tokens[r.begin].text);unsigned index=0;
        for(const char *at=css_property_info(p)->keywords;*at;){
            const char *end=strchr(at,' ');size_t length=end?(size_t)(end-at):strlen(at);
            if(name.length==length){size_t i=0;for(;i<length;++i){unsigned char c=(unsigned char)name.data[i];if(c>='A' && c<='Z')c+=32;if(c!=(unsigned char)at[i])break;}
                if(i==length){out->keyword=index;return true;}}
            ++index;if(!end)break;at=end+1;
        }
        return false;
    }
    if(p==CSS_ANIMATION_ITERATION_COUNT && word(s,r,"infinite")){out->number=INFINITY;return true;}
    CssNumeric n;if(!css_numeric(s,r,time_property(p)?CSS_TIME_VALUE:CSS_NUMBER_VALUE,false,context,&n))return false;
    bool nonnegative=p!=CSS_ANIMATION_DELAY && p!=CSS_TRANSITION_DELAY;
    if(nonnegative && !n.math && n.value<0)return false;
    out->number=isnan(n.value)?0:fmax(-1e9,fmin(1e9,n.value));
    if(nonnegative)out->number=fmax(0,out->number);
    /* Keep time in nanoseconds to share the runtime's clock and avoid repeated
     * seconds/milliseconds conversions at exact iteration boundaries. */
    if(time_property(p))out->number*=1e9;
    return true;
}
static uint32_t boundary(const CssSyntax *s,uint32_t at,uint32_t end)
{
    while(at<end && s->tokens[at].kind!=CSS_COMMA){uint32_t next=css_skip(s,at);if(next>end)return end;at=next;}
    return at;
}
static bool projected(CssProperty p,CssProperty source,const CssSyntax *s,CssRange r,const CssNumericContext *context,Item *out)
{
    if(!css_motion_project(source,p,s,r,&r))return false;
    if(r.begin!=r.end)return item(p,s,r,context,out);
    *out=(Item){.number=p==CSS_ANIMATION_ITERATION_COUNT?1:0,.easing={.kind=CSS_EASE}};
    if(kind(p)==NAMES)out->name=p==CSS_ANIMATION_NAME?(AsterStringView){"none",4}:(AsterStringView){"all",3};
    return true;
}
static bool scan(CssProperty p,CssProperty source,const CssSyntax *s,CssRange r,const CssNumericContext *context,uint32_t *count,size_t *names,Item *first_out)
{
    *count=0;*names=0;r=trim(s,r);if(r.begin==r.end)return false;
    for(uint32_t at=r.begin;at<r.end;){
        uint32_t end=boundary(s,at,r.end);Item value;if(!projected(p,source,s,(CssRange){at,end},context,&value))return false;
        if(p==CSS_TRANSITION_PROPERTY && equal(value.name,"none") && (at!=r.begin || end!=r.end))return false;
        if(*count==UINT32_MAX || value.name.length>UINT32_MAX-*names)return false;
        if(*count==0 && first_out)*first_out=value;
        ++*count;*names+=value.name.length;if(end==r.end)break;
        at=css_space(s,end+1,r.end);if(at==r.end)return false;
    }
    return true;
}
bool css_motion_valid(CssProperty p,const CssSyntax *s,CssRange r)
{
    if(p<CSS_CORE_PROPERTY_COUNT || p>=CSS_MOTION_PROPERTY_END)return false;
    const CssNumericContext context={.font_size=16,.root_font_size=16,.ex=8,.ch=8,.cap=12,.ic=16,.line_height=19.2,.root_line_height=19.2,.viewport_width=800,.viewport_height=480};
    uint32_t count;size_t names;return scan(p,p,s,r,&context,&count,&names,NULL);
}
static bool initial(CssProperty p,const Item *v)
{
    switch(kind(p)){
    case NAMES:return !v->quoted && equal(v->name,p==CSS_ANIMATION_NAME?"none":"all");
    case NUMBERS:return v->number==(p==CSS_ANIMATION_ITERATION_COUNT?1:0);
    case EASINGS:return v->easing.kind==CSS_EASE;
    default:return v->keyword==0;
    }
}
AsterStatus css_motion_compute(Aster *a,CssProperty p,CssProperty source,const CssSyntax *s,CssRange r,const CssNumericContext *context,CssMotionList **out)
{
    *out=NULL;if(p<CSS_CORE_PROPERTY_COUNT || p>=CSS_MOTION_PROPERTY_END)return ASTER_INVALID;
    uint32_t count;size_t names;Item first={0};
    if(!scan(p,source,s,r,context,&count,&names,&first))return ASTER_INVALID;
    if(count==1 && initial(p,&first))return ASTER_OK;
    r=trim(s,r);
    unsigned k=kind(p);size_t size=k==NAMES?sizeof(Name):k==EASINGS?sizeof(CssEasing):k==NUMBERS?sizeof(double):sizeof(uint8_t);
    if(names>SIZE_MAX-sizeof(CssMotionList) || count>(SIZE_MAX-sizeof(CssMotionList)-names)/size)return ASTER_LIMIT;
    if(count*size+names>UINT32_MAX)return ASTER_LIMIT;
    CssMotionList *list=aster_allocate(a,sizeof(*list)+count*size+names);if(!list)return ASTER_NOMEM;
    *list=(CssMotionList){.owner=a,.references=1,.count=count,.kind=(uint8_t)k};size_t offset=count*size;uint32_t at=r.begin;
    for(uint32_t i=0;i<count;++i){
        uint32_t end=count==1?r.end:boundary(s,at,r.end);Item v;
        if(i==0)v=first; else projected(p,source,s,(CssRange){at,end},context,&v);
        if(k==NAMES){
            CssProperty named=css_property_find(v.name);
            ((Name *)list->data)[i]=(Name){(uint32_t)offset,(uint32_t)v.name.length,v.quoted,(uint16_t)named};
            for(size_t j=0;j<v.name.length;++j){unsigned char c=(unsigned char)v.name.data[j];
                if(p==CSS_TRANSITION_PROPERTY && named!=CSS_UNKNOWN_PROPERTY && named!=CSS_CUSTOM_PROPERTY && c>='A' && c<='Z')c+=32;
                list->data[offset++]=c;}
        }else if(k==NUMBERS)((double *)list->data)[i]=v.number;
        else if(k==EASINGS)((CssEasing *)list->data)[i]=v.easing;
        else list->data[i]=(uint8_t)v.keyword;
        at=css_space(s,end<r.end?end+1:end,r.end);
    }
    *out=list;return ASTER_OK;
}
void css_motion_retain(CssMotionList *list){if(list)++list->references;}
void css_motion_release(CssMotionList *list){if(list && --list->references==0)aster_free(list->owner,list);}
size_t css_motion_count(const CssMotionList *list){return list?list->count:1;}
CssProperty css_motion_transition_property(const CssMotionList *names,size_t index)
{ return names?(CssProperty)((const Name *)names->data)[index].property_id:CSS_ALL; }
double css_motion_number(const CssMotionList *list,CssProperty p,size_t i)
{ return list?((double *)list->data)[i%list->count]:p==CSS_ANIMATION_ITERATION_COUNT?1:0; }
CssEasing css_motion_easing(const CssMotionList *list,size_t i)
{ return list?((CssEasing *)list->data)[i%list->count]:(CssEasing){.kind=CSS_EASE}; }
unsigned css_motion_keyword(const CssMotionList *list,size_t i)
{ return list?list->data[i%list->count]:0; }
AsterStringView css_motion_name(const CssMotionList *list,CssProperty p,size_t i,bool *quoted)
{
    if(!list){*quoted=false;return p==CSS_ANIMATION_NAME?(AsterStringView){"none",4}:(AsterStringView){"all",3};}
    const Name *name=&((Name *)list->data)[i%list->count];*quoted=name->quoted;
    return (AsterStringView){(const char *)list->data+name->offset,name->length};
}
static AsterStatus put(Aster *a,HtmlBuffer *out,const char *text)
{ return html_buffer_append(a,out,text,strlen(text))?ASTER_OK:ASTER_NOMEM; }
static bool quote_name(AsterStringView name)
{
    if(!name.length)return true;
    static const char *const reserved[]={"none","initial","inherit","unset","revert","revert-layer","default"};
    for(size_t k=0;k<sizeof(reserved)/sizeof(*reserved);++k){
        if(name.length!=strlen(reserved[k]))continue;size_t i=0;
        for(;i<name.length;++i){unsigned char c=(unsigned char)name.data[i];if(c>='A' && c<='Z')c+=32;if(c!=(unsigned char)reserved[k][i])break;}
        if(i==name.length)return true;
    }
    return false;
}
AsterStatus css_motion_name_serialize(Aster *a,AsterStringView name,bool quoted,HtmlBuffer *out)
{ return quoted && quote_name(name)?css_serialize_string(a,name,out):css_serialize_identifier(a,name,out); }
AsterStatus css_motion_serialize(Aster *a,const CssMotionList *list,CssProperty p,HtmlBuffer *out)
{
    if(!list)return put(a,out,css_property_initial(p));AsterStatus status=ASTER_OK;
    for(uint32_t i=0;i<list->count && status==ASTER_OK;++i){
        if(i)status=put(a,out,", ");if(status!=ASTER_OK)break;
        if(list->kind==NAMES){bool quoted;AsterStringView name=css_motion_name(list,p,i,&quoted);
            status=css_motion_name_serialize(a,name,quoted,out);
        }else if(list->kind==EASINGS){CssEasing easing=css_motion_easing(list,i);status=css_easing_serialize(a,&easing,out);}
        else if(list->kind==NUMBERS){double number=css_motion_number(list,p,i);bool time=time_property(p);
            status=isinf(number)?put(a,out,"infinite"):css_serialize_number(a,time?number/1e9:number,out);
            if(status==ASTER_OK && time)status=put(a,out,"s");
        }else{
            const char *at=css_property_info(p)->keywords;unsigned count=css_motion_keyword(list,i);
            while(count--){at=strchr(at,' ')+1;}const char *end=strchr(at,' ');
            if(!html_buffer_append(a,out,at,end?(size_t)(end-at):strlen(at)))status=ASTER_NOMEM;
        }
    }
    return status;
}
