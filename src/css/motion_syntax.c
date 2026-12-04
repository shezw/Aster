/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "motion.h"
#include "serialize.h"
static CssRange trim(const CssSyntax *s,CssRange r)
{ r.begin=css_space(s,r.begin,r.end);while(r.end>r.begin && s->tokens[r.end-1].kind==CSS_SPACE)--r.end;return r; }
static uint32_t boundary(const CssSyntax *s,uint32_t at,uint32_t end)
{ while(at<end && s->tokens[at].kind!=CSS_COMMA){uint32_t next=css_skip(s,at);if(next>end)return end;at=next;}return at; }
static bool word(const CssSyntax *s,CssRange r,const char *name)
{ r=trim(s,r);return r.end==r.begin+1 && s->tokens[r.begin].kind==CSS_IDENT && css_equal(s,s->tokens[r.begin].text,name,true); }
static CssProperty first(CssProperty source)
{ return source==CSS_TRANSITION?CSS_TRANSITION_PROPERTY:CSS_ANIMATION_NAME; }
static size_t size(CssProperty source){return source==CSS_TRANSITION?4:8;}
/* Empty ranges are defaults. Parse non-name keywords before custom names.
 * A negative time can match delay but not duration. No token copies/heap. */
static bool group(CssProperty source,const CssSyntax *s,CssRange r,CssRange out[8])
{
    if(source!=CSS_TRANSITION && source!=CSS_ANIMATION)return false;
    memset(out,0,8*sizeof(*out));r=trim(s,r);if(r.begin==r.end)return false;
    CssProperty base=first(source),duration=(CssProperty)(base+1),delay=(CssProperty)(base+3);
    static const unsigned order[]={2,4,5,6,7,0};
    const CssNumericContext context={.font_size=16,.root_font_size=16,.ex=8,.ch=8,.cap=12,.ic=16,.line_height=19.2,.root_line_height=19.2,.viewport_width=800,.viewport_height=480};
    for(uint32_t at=r.begin;at<r.end;){
        uint32_t end=css_skip(s,at);if(end>r.end)return false;CssRange value={at,end};CssNumeric time;
        if(css_numeric(s,value,CSS_TIME_VALUE,false,&context,&time)){
            unsigned slot=!out[1].end && css_motion_valid(duration,s,value)?1:3;
            if(out[slot].end || !css_motion_valid(slot==1?duration:delay,s,value))return false;
            out[slot]=value;
        }else{
            bool found=false;
            for(size_t i=0;i<sizeof(order)/sizeof(*order);++i){unsigned slot=order[i];
                if(slot>=size(source) || out[slot].end)continue;
                if(css_motion_valid((CssProperty)(base+slot),s,value)){out[slot]=value;found=true;break;}}
            if(!found)return false;
        }
        at=css_space(s,end,r.end);
    }
    return true;
}
bool css_motion_project(CssProperty source,CssProperty p,const CssSyntax *s,CssRange r,CssRange *out)
{
    if(source==p){*out=r;return true;}
    if(source!=CSS_TRANSITION && source!=CSS_ANIMATION)return false;
    CssProperty base=first(source);if(p<base || p>=base+size(source))return false;
    CssRange parts[8];if(!group(source,s,r,parts))return false;*out=parts[p-base];return true;
}
bool css_motion_shorthand_valid(CssProperty source,const CssSyntax *s,CssRange r)
{
    r=trim(s,r);if(r.begin==r.end)return false;
    for(uint32_t at=r.begin;at<r.end;){
        uint32_t end=boundary(s,at,r.end);CssRange parts[8];
        if(!group(source,s,(CssRange){at,end},parts))return false;
        if(source==CSS_TRANSITION && word(s,parts[0],"none") && (at!=r.begin || end!=r.end))return false;
        if(end==r.end)break;at=css_space(s,end+1,r.end);if(at==r.end)return false;
    }
    return true;
}
static AsterStatus put(Aster *a,HtmlBuffer *out,const char *text)
{ return html_buffer_append(a,out,text,strlen(text))?ASTER_OK:ASTER_NOMEM; }
static AsterStatus specified_item(Aster *a,CssProperty p,const CssSyntax *s,CssRange r,HtmlBuffer *out)
{
    r=trim(s,r);if(r.begin==r.end)return put(a,out,css_property_initial(p));
    const CssToken *t=&s->tokens[r.begin];
    if(p==CSS_ANIMATION_NAME || p==CSS_TRANSITION_PROPERTY){
        AsterStringView name=css_text(s,t->text);bool quoted=t->kind==CSS_STRING;
        if(!quoted && (word(s,r,"none") || (p==CSS_TRANSITION_PROPERTY && word(s,r,"all"))))
            return put(a,out,word(s,r,"none")?"none":"all");
        CssProperty named=css_property_find(name);
        if(p==CSS_TRANSITION_PROPERTY && named!=CSS_UNKNOWN_PROPERTY && named!=CSS_CUSTOM_PROPERTY)
            return put(a,out,css_property_name(named));
        return css_motion_name_serialize(a,name,quoted,out);
    }
    /* Specified times retain ms/s and authored numbers; only computed values
     * normalize units and clamp ranges. Easing aliases have a canonical form. */
    if(p!=CSS_ANIMATION_TIMING_FUNCTION && p!=CSS_TRANSITION_TIMING_FUNCTION)
        return css_serialize_tokens(a,s,r,true,false,out);
    bool math=false;
    for(uint32_t i=r.begin;i<r.end;++i)if(s->tokens[i].kind==CSS_FUNCTION &&
        !css_equal(s,s->tokens[i].text,"steps",true) && !css_equal(s,s->tokens[i].text,"cubic-bezier",true))math=true;
    if(math)return css_serialize_tokens(a,s,r,true,false,out);
    CssEasing easing;if(!css_easing_parse(s,r,&easing))return ASTER_INVALID;
    return css_easing_serialize(a,&easing,out);
}
AsterStatus css_motion_specified(Aster *a,const CssSyntax *s,const CssAssignment *assignment,HtmlBuffer *out)
{
    CssRange r=trim(s,assignment->value);AsterStatus status=ASTER_OK;bool comma=false;
    for(uint32_t at=r.begin;at<r.end && status==ASTER_OK;){
        uint32_t end=boundary(s,at,r.end);CssRange projected;
        if(!css_motion_project(assignment->source,assignment->property,s,(CssRange){at,end},&projected))return ASTER_INVALID;
        if(comma)status=put(a,out,", ");comma=true;
        if(status==ASTER_OK)status=specified_item(a,assignment->property,s,projected,out);
        at=css_space(s,end<r.end?end+1:end,r.end);
    }
    return status;
}
static size_t list_count(const CssSyntax *s)
{
    size_t n=0;uint32_t end=(uint32_t)s->count-1;
    for(uint32_t at=css_space(s,0,end);at<end;){++n;at=boundary(s,at,end);if(at<end)++at;at=css_space(s,at,end);}return n;
}
AsterStatus css_motion_join(Aster *a,CssProperty source,const HtmlBuffer *parts,size_t count,HtmlBuffer *out)
{
    if((source!=CSS_TRANSITION && source!=CSS_ANIMATION) || count!=size(source))return ASTER_INVALID;
    CssSyntax syntax[8]={0};uint32_t positions[8]={0};AsterStatus status=ASTER_OK;size_t length=0;
    for(size_t i=0;i<count && status==ASTER_OK;++i){
        status=css_tokenize(a,html_string(&parts[i]),parts[i].length,false,&syntax[i]);
        if(status!=ASTER_OK)break;size_t n=list_count(&syntax[i]);
        if(!i)length=n;else if(n!=length)goto done;
    }
    for(size_t item=0;item<length && status==ASTER_OK;++item){
        CssRange ranges[8];bool emit[8]={false};unsigned order[8]={0,1,2,3,4,5,6,7};
        for(size_t i=0;i<count;++i){uint32_t end=(uint32_t)syntax[i].count-1,begin=css_space(&syntax[i],positions[i],end);
            uint32_t stop=boundary(&syntax[i],begin,end);ranges[i]=trim(&syntax[i],(CssRange){begin,stop});positions[i]=stop<end?stop+1:stop;}
        if(source==CSS_ANIMATION){
            /* The animation specification explicitly allows these defaults;
             * name last preserves names such as ease, normal and backwards. */
            for(unsigned i=0;i<8;++i){emit[i]=true;order[i]=(i+1)%8;}
        }else{
            emit[0]=!word(&syntax[0],ranges[0],"all");
            emit[2]=!word(&syntax[2],ranges[2],"ease");
            for(unsigned i=1;i<=3;i+=2){CssNumeric number;CssNumericContext context={0};
                emit[i]=!css_numeric(&syntax[i],ranges[i],CSS_TIME_VALUE,false,&context,&number) || number.math || number.value!=0;}
            emit[1]|=emit[3];if(!emit[0] && !emit[1] && !emit[2] && !emit[3])emit[0]=true;
            /* Unknown property names may themselves be easing keywords. */
            if(css_motion_valid(CSS_TRANSITION_TIMING_FUNCTION,&syntax[0],ranges[0])){
                emit[2]=true;order[0]=1;order[1]=2;order[2]=3;order[3]=0;}
            if(word(&syntax[0],ranges[0],"none") && length>1)goto done;
        }
        if(item)status=put(a,out,", ");bool space=false;
        for(size_t j=0;j<count && status==ASTER_OK;++j){unsigned i=order[j];if(!emit[i])continue;
            if(space)status=put(a,out," ");space=true;
            if(status==ASTER_OK){CssRange r=ranges[i];const CssSyntax *s=&syntax[i];
                size_t begin=s->tokens[r.begin].start,end=s->tokens[r.end-1].end;
                if(!html_buffer_append(a,out,s->input.data+begin,end-begin))status=ASTER_NOMEM;}}
    }
done:
    for(size_t i=0;i<8;++i)css_syntax_destroy(&syntax[i]);return status;
}
