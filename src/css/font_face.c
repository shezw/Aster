/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "font_face.h"
#include <math.h>
bool css_font_format_supported(const CssSyntax *s,const CssToken *token)
{
    bool fold=token->kind==CSS_IDENT;
    if(!fold && token->kind!=CSS_STRING)return false;
    return css_equal(s,token->text,"truetype",fold) || css_equal(s,token->text,"opentype",fold)
        || (WOFF2_ENABLE && css_equal(s,token->text,"woff2",fold));
}
static CssRange trim(const CssSyntax *s,CssRange r)
{r.begin=css_space(s,r.begin,r.end);while(r.end>r.begin && s->tokens[r.end-1].kind==CSS_SPACE)--r.end;return r;}
bool css_font_tech_supported(const CssSyntax *s,const CssToken *token)
{
    return !MCU_OPTIMIZE && token->kind==CSS_IDENT && css_equal(s,token->text,"features-opentype",true);
}
static bool word(const CssSyntax *s,uint32_t at,const char *value)
{return s->tokens[at].kind==CSS_IDENT && css_equal(s,s->tokens[at].text,value,true);}
static bool reserved(const CssSyntax *s,uint32_t at)
{
    const char *names[]={"inherit","initial","unset","revert","revert-layer","default","serif","sans-serif","monospace",
        "cursive","fantasy","system-ui","ui-serif","ui-sans-serif","ui-monospace","ui-rounded","emoji","math","fangsong"};
    for(size_t i=0;i<sizeof(names)/sizeof(*names);++i)if(word(s,at,names[i]))return true;return false;
}
static AsterStatus family(const CssSyntax *s,CssRange r,HtmlBuffer *out)
{
    r=trim(s,r);if(r.begin==r.end)return ASTER_INVALID;
    if(s->tokens[r.begin].kind==CSS_STRING){
        if(r.end!=r.begin+1)return ASTER_INVALID;
        AsterStringView value=css_text(s,s->tokens[r.begin].text);
        return html_buffer_append(s->owner,out,value.data,value.length)?ASTER_OK:ASTER_NOMEM;
    }
    for(uint32_t at=r.begin;at<r.end;at=css_space(s,at+1,r.end)){
        if(s->tokens[at].kind!=CSS_IDENT || (r.end==r.begin+1 && reserved(s,at)))return ASTER_INVALID;
        AsterStringView value=css_text(s,s->tokens[at].text);
        if((out->length && !html_buffer_cp(s->owner,out,' ')) || !html_buffer_append(s->owner,out,value.data,value.length))return ASTER_NOMEM;
    }
    return ASTER_OK;
}
static void sources_free(Aster *a,CssFontSource *sources,size_t count)
{for(size_t i=0;i<count;++i)html_buffer_free(a,&sources[i].value);aster_free(a,sources);}
static AsterStatus source(const CssSyntax *s,CssRange r,CssFontSource *out)
{
    r=trim(s,r);if(r.begin==r.end)return ASTER_INVALID;uint32_t at=r.begin;const CssToken *t=&s->tokens[at];
    out->supported=true;
    if(t->kind==CSS_URL){AsterStringView value=css_text(s,t->text);
        if(!html_buffer_append(s->owner,&out->value,value.data,value.length))return ASTER_NOMEM;++at;}
    else if(t->kind==CSS_FUNCTION && t->match<=r.end && (css_equal(s,t->text,"url",true) || css_equal(s,t->text,"local",true))){
        out->local=css_equal(s,t->text,"local",true);CssRange inner=trim(s,(CssRange){at+1,t->match});
        AsterStatus status;
        if(out->local)status=family(s,inner,&out->value);
        else if(inner.end==inner.begin+1 && s->tokens[inner.begin].kind==CSS_STRING){
            AsterStringView value=css_text(s,s->tokens[inner.begin].text);
            status=html_buffer_append(s->owner,&out->value,value.data,value.length)?ASTER_OK:ASTER_NOMEM;
        }else status=ASTER_INVALID;
        if(status!=ASTER_OK)return status;at=t->match<r.end?t->match+1:r.end;
    }else return ASTER_INVALID;
    bool format=false,tech=false;
    while((at=css_space(s,at,r.end))<r.end){
        t=&s->tokens[at];if(out->local || t->kind!=CSS_FUNCTION || t->match>r.end)return ASTER_INVALID;
        CssRange inner=trim(s,(CssRange){at+1,t->match});
        if(css_equal(s,t->text,"format",true) && !format && !tech){
            format=true;
            if(inner.end!=inner.begin+1 || (s->tokens[inner.begin].kind!=CSS_IDENT && s->tokens[inner.begin].kind!=CSS_STRING))return ASTER_INVALID;
            out->supported&=css_font_format_supported(s,&s->tokens[inner.begin]);
        }else if(css_equal(s,t->text,"tech",true) && !tech){
            tech=true;if(inner.begin==inner.end)return ASTER_INVALID;
            for(uint32_t p=inner.begin;p<inner.end;){
                if(s->tokens[p].kind!=CSS_IDENT)return ASTER_INVALID;
                out->supported&=css_font_tech_supported(s,&s->tokens[p]);p=css_space(s,p+1,inner.end);
                if(p==inner.end)break;if(s->tokens[p].kind!=CSS_COMMA)return ASTER_INVALID;
                p=css_space(s,p+1,inner.end);if(p==inner.end)return ASTER_INVALID;
            }
        }else return ASTER_INVALID;
        at=t->match<r.end?t->match+1:r.end;
    }
    return ASTER_OK;
}
static AsterStatus sources(const CssSyntax *s,CssRange r,CssFontSource **out,size_t *count)
{
    *out=NULL;*count=0;AsterStatus status=ASTER_OK;
    for(uint32_t at=r.begin;at<r.end;){
        uint32_t end=at;while(end<r.end && s->tokens[end].kind!=CSS_COMMA)end=css_skip(s,end);
        CssFontSource entry={0};status=source(s,(CssRange){at,end},&entry);
        if(status==ASTER_OK && entry.supported){
            if(*count>=64)status=ASTER_LIMIT;
            else {CssFontSource *next=aster_reallocate(s->owner,*out,(*count+1)*sizeof(*next));
                if(!next)status=ASTER_NOMEM;else {*out=next;next[(*count)++]=entry;entry=(CssFontSource){0};}}
        }
        html_buffer_free(s->owner,&entry.value);
        /* CSS Fonts 4 src is forgiving per comma-separated source. */
        if(status==ASTER_INVALID)status=ASTER_OK;if(status!=ASTER_OK)break;
        at=end<r.end?end+1:r.end;
    }
    if(status!=ASTER_OK){sources_free(s->owner,*out,*count);*out=NULL;*count=0;}return status;
}
static bool number(const CssSyntax *s,uint32_t at,unsigned kind,double *out)
{
    const CssToken *t=&s->tokens[at];double value=t->number;
    if(kind==0){if(word(s,at,"normal"))value=400;else if(word(s,at,"bold"))value=700;
        else if(t->kind!=CSS_NUMBER)return false;
        if(value<1 || value>1000)return false;
    }else if(kind==1){
        if(t->kind!=CSS_DIMENSION)return false;
        else if(css_equal(s,t->text,"rad",true))value*=180/3.14159265358979323846;
        else if(css_equal(s,t->text,"grad",true))value*=.9;
        else if(css_equal(s,t->text,"turn",true))value*=360;
        else if(!css_equal(s,t->text,"deg",true))return false;
        if(value< -90 || value>90)return false;
    }else{
        const char *names[]={"ultra-condensed","extra-condensed","condensed","semi-condensed","normal","semi-expanded","expanded","extra-expanded","ultra-expanded"};
        const double values[]={50,62.5,75,87.5,100,112.5,125,150,200};
        bool found=false;for(size_t i=0;i<9;++i)if(word(s,at,names[i])){value=values[i];found=true;break;}
        if(!found && t->kind!=CSS_PERCENTAGE)return false;if(value<0)return false;
    }
    if(!isfinite(value))return false;*out=value;return true;
}
static bool interval(const CssSyntax *s,CssRange r,unsigned kind,double out[2])
{
    r=trim(s,r);if(r.begin==r.end || !number(s,r.begin,kind,&out[0]))return false;
    uint32_t at=css_space(s,r.begin+1,r.end);out[1]=out[0];
    if(at<r.end){
        if(s->tokens[r.begin].kind==CSS_IDENT || s->tokens[at].kind==CSS_IDENT || !number(s,at,kind,&out[1]) || css_space(s,at+1,r.end)!=r.end || out[1]<out[0])return false;
    }
    return true;
}
static AsterStatus ranges(const CssSyntax *s,CssRange r,CssFontRange **out,size_t *count)
{
    *out=NULL;*count=0;if(r.begin==r.end)return ASTER_INVALID;
    /* Unicode-range is retokenized only in this descriptor context. */
    uint32_t first=s->tokens[r.begin].start,last=s->tokens[r.end].start;CssSyntax u={0};
    AsterStatus status=css_tokenize(s->owner,s->input.data+first,last-first,true,&u);
    uint32_t at=css_space(&u,0,(uint32_t)u.count);
    while(status==ASTER_OK && at+1<u.count){
        const CssToken *t=&u.tokens[at];
        if(t->kind!=CSS_UNICODE_RANGE || t->range_start>t->range_end || t->range_end>0x10ffff){status=ASTER_INVALID;break;}
        if(*count>=256){status=ASTER_LIMIT;break;}
        CssFontRange *next=aster_reallocate(s->owner,*out,(*count+1)*sizeof(*next));
        if(!next){status=ASTER_NOMEM;break;}*out=next;next[(*count)++]=(CssFontRange){t->range_start,t->range_end};
        at=css_space(&u,at+1,(uint32_t)u.count-1);if(at+1==u.count)break;
        if(u.tokens[at].kind!=CSS_COMMA){status=ASTER_INVALID;break;}
        at=css_space(&u,at+1,(uint32_t)u.count-1);if(at+1==u.count){status=ASTER_INVALID;break;}
    }
    if(status==ASTER_OK && !*count)status=ASTER_INVALID;
    css_syntax_destroy(&u);if(status!=ASTER_OK){aster_free(s->owner,*out);*out=NULL;*count=0;}return status;
}
void css_font_face_destroy(CssFontFace *face)
{
    if(!face)return;html_buffer_free(face->owner,&face->family);sources_free(face->owner,face->sources,face->source_count);
    aster_free(face->owner,face->ranges);*face=(CssFontFace){0};
}
static const char *const descriptor_names[]={"font-family","src","font-weight","font-style","font-stretch","unicode-range","font-display"};
static AsterStatus descriptor(CssFontFace *face,CssFaceDescriptor key,const CssSyntax *s,CssRange range)
{
    CssRange r=trim(s,range);
    if(r.begin==r.end)return ASTER_INVALID;
    if(key==CSS_FACE_FAMILY){
        HtmlBuffer next={0};AsterStatus status=family(s,r,&next);
        if(status!=ASTER_OK){html_buffer_free(s->owner,&next);return status;}
        html_buffer_free(s->owner,&face->family);face->family=next;
    }else if(key==CSS_FACE_SRC){
        CssFontSource *items=NULL;size_t count=0;AsterStatus status=sources(s,r,&items,&count);
        if(status!=ASTER_OK)return status;if(!count)return ASTER_INVALID;
        sources_free(s->owner,face->sources,face->source_count);face->sources=items;face->source_count=count;
    }else if(key==CSS_FACE_RANGE){
        CssFontRange *items=NULL;size_t count=0;AsterStatus status=ranges(s,r,&items,&count);
        if(status!=ASTER_OK)return status;aster_free(s->owner,face->ranges);face->ranges=items;face->range_count=count;
    }else if(key==CSS_FACE_WEIGHT || key==CSS_FACE_STRETCH){
        double values[2];if(!interval(s,r,key==CSS_FACE_WEIGHT?0:2,values))return ASTER_INVALID;
        memcpy(key==CSS_FACE_WEIGHT?face->weight:face->stretch,values,sizeof(values));
    }else if(key==CSS_FACE_STYLE){
        if(r.end==r.begin+1 && (word(s,r.begin,"normal") || word(s,r.begin,"italic"))){
            face->style=word(s,r.begin,"normal")?CSS_FACE_NORMAL:CSS_FACE_ITALIC;face->angle[0]=face->angle[1]=0;
        }else{
            double values[2]={14,14};
            if(!word(s,r.begin,"oblique") || (r.end!=r.begin+1 && !interval(s,(CssRange){r.begin+1,r.end},1,values)))return ASTER_INVALID;
            face->style=CSS_FACE_OBLIQUE;memcpy(face->angle,values,sizeof(values));
        }
    }else if(key==CSS_FACE_DISPLAY && r.end==r.begin+1){
        const char *names[]={"auto","block","swap","fallback","optional"};
        for(unsigned n=0;n<5;++n)if(word(s,r.begin,names[n])){face->display=(CssFontDisplay)n;return ASTER_OK;}
        return ASTER_INVALID;
    }else return ASTER_INVALID;
    return ASTER_OK;
}
AsterStatus css_font_descriptor(CssFontFace *face,CssFaceDescriptor key,AsterStringView value)
{
    CssSyntax s={0};AsterStatus status=css_tokenize(face->owner,value.data,value.length,false,&s);
    if(status==ASTER_OK)status=descriptor(face,key,&s,(CssRange){0,(uint32_t)s.count-1});
    css_syntax_destroy(&s);return status;
}
AsterStatus css_font_face_parse(const CssSheet *sheet,uint32_t index,CssFontFace *out)
{
    if(out)*out=(CssFontFace){0};if(!sheet || !out || index>=sheet->rule_count || sheet->rules[index].kind!=CSS_FONT_FACE_RULE)return ASTER_INVALID;
    *out=(CssFontFace){.owner=sheet->owner,.weight={400,400},.stretch={100,100}};
    const CssRule *rule=&sheet->rules[index];const CssSyntax *s=&sheet->syntax;
    if(trim(s,rule->prelude).begin!=trim(s,rule->prelude).end)return ASTER_OK;
    bool have_family=false;
    for(size_t i=0;i<rule->declaration_count;++i){
        const CssDeclaration *d=&sheet->declarations[rule->first_declaration+i];if(d->important)continue;
        for(unsigned key=0;key<CSS_FACE_DESCRIPTOR_COUNT;++key){
            if(!css_equal(s,d->name,descriptor_names[key],true) &&
               !(key==CSS_FACE_STRETCH && css_equal(s,d->name,"font-width",true)))continue;
            AsterStatus status=descriptor(out,(CssFaceDescriptor)key,s,d->value);
            if(status!=ASTER_OK && status!=ASTER_INVALID){css_font_face_destroy(out);return status;}
            if(key==CSS_FACE_FAMILY && status==ASTER_OK)have_family=true;
            break;
        }
    }
    out->valid=have_family && out->source_count;return ASTER_OK;
}
