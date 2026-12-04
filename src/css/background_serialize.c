/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "background.h"
#include "serialize.h"
static AsterStatus put(Aster *a,HtmlBuffer *out,const char *text)
{return html_buffer_append(a,out,text,strlen(text))?ASTER_OK:ASTER_NOMEM;}
static bool word(const CssSyntax *s,CssRange r,const char *text)
{return r.end==r.begin+1&&s->tokens[r.begin].kind==CSS_IDENT&&css_equal(s,s->tokens[r.begin].text,text,true);}
static AsterStatus specified_item(Aster *a,CssProperty p,const CssSyntax *s,CssRange r,HtmlBuffer *out)
{
    if(r.begin==r.end)return put(a,out,css_property_initial(p));
    p=css_layer_grammar(p);
    if(p==CSS_BACKGROUND_IMAGE){AsterStringView url;
        if(css_background_image_url(s,r,&url)){AsterStatus status=put(a,out,"url(");
            if(status==ASTER_OK)status=css_serialize_string(a,url,out);return status==ASTER_OK?put(a,out,")"):status;}
        if(s->tokens[r.begin].kind==CSS_FUNCTION)return css_gradient_specified(a,s,r,out);}
    if(p==CSS_BACKGROUND_REPEAT){uint8_t repeat[2];if(!css_background_repeat_parse(s,r,repeat))return ASTER_INVALID;
        return css_background_repeat_serialize(a,repeat,out);}
    if(p==CSS_BACKGROUND_POSITION)return css_position_specified(a,s,r,out);
    if(p==CSS_BACKGROUND_SIZE){uint32_t end=css_skip(s,r.begin),second=css_space(s,end,r.end);
        CssRange first={r.begin,end},last={second,r.end};
        if(word(s,first,"contain")||word(s,first,"cover")||(word(s,first,"auto")&&(second==r.end||word(s,last,"auto"))))return css_length_specified(a,s,first,out);
        AsterStatus status=css_length_specified(a,s,first,out);if(status==ASTER_OK)status=put(a,out," ");
        if(status==ASTER_OK)status=second==r.end?put(a,out,"auto"):css_length_specified(a,s,last,out);return status;}
    return css_serialize_tokens(a,s,r,true,false,out);
}
AsterStatus css_background_specified(Aster *a,const CssSyntax *s,const CssAssignment *v,HtmlBuffer *out)
{
    CssRange r=v->value,item;bool last,comma=false;AsterStatus status;
    while((status=css_background_next(s,&r,&item,&last))==ASTER_OK){
        if(v->source==CSS_BACKGROUND){CssRange parts[8];if(!css_background_layer(s,item,last,parts))return ASTER_INVALID;item=parts[v->property-CSS_BACKGROUND_IMAGE];}
        else if(v->source==CSS_MASK){CssRange parts[6];if(!css_mask_layer(s,item,parts))return ASTER_INVALID;item=parts[v->property-CSS_MASK_IMAGE];}
        if(comma){status=put(a,out,", ");if(status!=ASTER_OK)return status;}comma=true;
        status=specified_item(a,v->property,s,item,out);if(status!=ASTER_OK)return status;
    }
    return status==ASTER_NOT_FOUND&&comma?ASTER_OK:ASTER_INVALID;
}
static bool initial(unsigned slot,const CssSyntax *s,CssRange r)
{
    const char *const names[]={"none",NULL,"auto","repeat","scroll","padding-box","border-box","transparent"};
    if(slot==1){unsigned n=0;for(uint32_t at=r.begin;at<r.end;at=css_space(s,at+1,r.end)){
            const CssToken *t=s->tokens+at;if(t->kind!=CSS_PERCENTAGE||t->number!=0)return false;++n;}return n==2;}
    if(slot==7){CssColor color;float rgba[4];if(!css_color(s,r,&color)||color.space==CSS_CURRENT_COLOR)return false;
        css_color_rgba(&color,NULL,rgba);return rgba[0]==0&&rgba[1]==0&&rgba[2]==0&&rgba[3]==0;}
    return word(s,r,names[slot]);
}
static AsterStatus part(Aster *a,const CssSyntax *s,CssRange r,bool *any,HtmlBuffer *out)
{
    AsterStatus status=*any?put(a,out," "):ASTER_OK;*any=true;
    /* Values were already serialized by their longhand. Reformatting their
     * numbers here would change color() precision/exponent spelling. */
    return status==ASTER_OK?css_serialize_tokens(a,s,r,true,true,out):status;
}
AsterStatus css_background_join(Aster *a,const HtmlBuffer values[8],bool computed,HtmlBuffer *out)
{
    CssSyntax syntax[8]={0};CssRange remaining[8]={0};size_t counts[8]={0};AsterStatus status=ASTER_OK;
    for(unsigned i=0;i<8&&status==ASTER_OK;++i){status=css_tokenize(a,html_string(values+i),values[i].length,false,syntax+i);if(status!=ASTER_OK)break;
        remaining[i]=(CssRange){0,(uint32_t)syntax[i].count-1};CssRange r=remaining[i],item;bool last;
        while((status=css_background_next(syntax+i,&r,&item,&last))==ASTER_OK)++counts[i];
        if(status!=ASTER_NOT_FOUND)break;status=ASTER_OK;
        /* Specified lists with different lengths cannot be expressed as one
         * shorthand without changing their independent CSSOM values. */
        if(!counts[i]||(!computed&&i<7&&counts[i]!=counts[0])||(i==7&&counts[i]!=1))goto done;
    }
    for(size_t layer=0;layer<counts[0]&&status==ASTER_OK;++layer){CssRange items[8];bool last,any=false;
        for(unsigned i=0;i<7;++i){if(layer&&layer%counts[i]==0)remaining[i]=(CssRange){0,(uint32_t)syntax[i].count-1};
            status=css_background_next(syntax+i,remaining+i,items+i,&last);if(status!=ASTER_OK)break;}
        if(status!=ASTER_OK)break;items[7]=(CssRange){0,(uint32_t)syntax[7].count-1};
        if(layer)status=put(a,out,", ");bool final=layer+1==counts[0];
        if(computed){const unsigned order[]={7,0,3,4,1,2,5,6};
            for(unsigned k=0;k<8&&status==ASTER_OK;++k){unsigned i=order[k];if(i==7&&!final)continue;
                if(i==2){status=put(a,out," /");}if(status==ASTER_OK)status=part(a,syntax+i,items[i],&any,out);}
        }else{bool show[8];for(unsigned i=0;i<8;++i)show[i]=!initial(i,syntax+i,items[i]);
            show[1]|=show[2];show[7]&=final;
            if(show[5]||show[6]){show[5]=true;show[6]=!word(syntax+6,items[6],word(syntax+5,items[5],"border-box")?"border-box":word(syntax+5,items[5],"padding-box")?"padding-box":"content-box");}
            for(unsigned i=0;i<8&&status==ASTER_OK;++i){if(!show[i])continue;if(i==2)status=put(a,out," /");
                if(status==ASTER_OK)status=part(a,syntax+i,items[i],&any,out);}
            if(status==ASTER_OK&&!any)status=put(a,out,"none");
        }
    }
done:
    for(unsigned i=0;i<8;++i)css_syntax_destroy(syntax+i);return status;
}
static bool mask_initial(unsigned slot,const CssSyntax *s,CssRange r)
{
    const char *const names[]={"none",NULL,"auto","repeat","border-box","border-box"};
    if(slot==1){unsigned n=0;for(uint32_t at=r.begin;at<r.end;at=css_space(s,at+1,r.end)){
            const CssToken *t=s->tokens+at;if(t->kind!=CSS_PERCENTAGE||t->number!=0)return false;++n;}return n==2;}
    return word(s,r,names[slot]);
}
AsterStatus css_mask_join(Aster *a,const HtmlBuffer values[6],bool computed,HtmlBuffer *out)
{
    CssSyntax syntax[6]={0};CssRange remaining[6]={0};size_t counts[6]={0};AsterStatus status=ASTER_OK;
    for(unsigned i=0;i<6&&status==ASTER_OK;++i){status=css_tokenize(a,html_string(values+i),values[i].length,false,syntax+i);if(status!=ASTER_OK)break;
        remaining[i]=(CssRange){0,(uint32_t)syntax[i].count-1};CssRange r=remaining[i],item;bool last;
        while((status=css_background_next(syntax+i,&r,&item,&last))==ASTER_OK)++counts[i];
        if(status!=ASTER_NOT_FOUND)break;status=ASTER_OK;
        if(!counts[i]||(!computed&&counts[i]!=counts[0]))goto done;
    }
    for(size_t layer=0;layer<counts[0]&&status==ASTER_OK;++layer){CssRange items[6];bool last,any=false;
        for(unsigned i=0;i<6;++i){if(layer&&layer%counts[i]==0)remaining[i]=(CssRange){0,(uint32_t)syntax[i].count-1};
            status=css_background_next(syntax+i,remaining+i,items+i,&last);if(status!=ASTER_OK)break;}
        if(status!=ASTER_OK)break;
        if(layer)status=put(a,out,", ");
        if(computed){const unsigned order[]={0,1,2,3,4,5};
            for(unsigned k=0;k<6&&status==ASTER_OK;++k){unsigned i=order[k];
                if(i==2){status=put(a,out," /");}if(status==ASTER_OK)status=part(a,syntax+i,items[i],&any,out);}
        }else{bool show[6];for(unsigned i=0;i<6;++i)show[i]=!mask_initial(i,syntax+i,items[i]);
            show[1]|=show[2];
            if(show[4]||show[5]){show[4]=true;show[5]=!word(syntax+5,items[5],word(syntax+4,items[4],"border-box")?"border-box":word(syntax+4,items[4],"padding-box")?"padding-box":"content-box");}
            for(unsigned i=0;i<6&&status==ASTER_OK;++i){if(!show[i])continue;if(i==2)status=put(a,out," /");
                if(status==ASTER_OK)status=part(a,syntax+i,items[i],&any,out);}
            if(status==ASTER_OK&&!any)status=put(a,out,"none");
        }
    }
done:
    for(unsigned i=0;i<6;++i)css_syntax_destroy(syntax+i);return status;
}
