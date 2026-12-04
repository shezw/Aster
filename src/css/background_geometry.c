/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "background_geometry.h"
#include <math.h>
static bool word(const CssSyntax *s,CssRange r,const char *text)
{return r.end==r.begin+1&&s->tokens[r.begin].kind==CSS_IDENT&&css_equal(s,s->tokens[r.begin].text,text,true);}
static unsigned components(const CssSyntax *s,CssRange r,CssRange out[2])
{
    unsigned n=0;for(uint32_t at=css_space(s,r.begin,r.end);at<r.end;){
        if(n==2)return 3;uint32_t end=css_skip(s,at);
        if(end>r.end&&s->tokens[at].match==r.end&&s->tokens[r.end].kind==CSS_EOF)end=r.end;
        if(end>r.end)return 3;out[n++]=(CssRange){at,end};at=css_space(s,end,r.end);
    }return n;
}
AsterStatus css_background_size_parse(Aster *a,const CssSyntax *s,CssRange r,const CssNumericContext *ctx,CssBackgroundSize *out)
{
    if(out)*out=(CssBackgroundSize){0};CssRange p[2];unsigned n=components(s,r,p);if(!n||n>2)return ASTER_INVALID;
    CssBackgroundSize size={.automatic={true,true}};AsterStatus status=ASTER_OK;
    if(n==1&&(word(s,p[0],"cover")||word(s,p[0],"contain")))size.mode=word(s,p[0],"cover")?CSS_BACKGROUND_COVER:CSS_BACKGROUND_CONTAIN;
    else for(unsigned i=0;i<n&&status==ASTER_OK;++i){size.automatic[i]=word(s,p[i],"auto");
        if(!size.automatic[i])status=css_length_parse(a,s,p[i],ctx,true,true,out?size.axis+i:NULL);}
    if(status!=ASTER_OK){css_background_size_clear(&size);return status;}if(out)*out=size;return ASTER_OK;
}
void css_background_size_clear(CssBackgroundSize *s)
{if(s){css_length_release(s->axis);css_length_release(s->axis+1);*s=(CssBackgroundSize){0};}}
static AsterStatus put(Aster *a,HtmlBuffer *out,const char *text)
{return html_buffer_append(a,out,text,strlen(text))?ASTER_OK:ASTER_NOMEM;}
AsterStatus css_background_size_serialize(Aster *a,const CssBackgroundSize *s,HtmlBuffer *out)
{
    if(s->mode)return put(a,out,s->mode==CSS_BACKGROUND_CONTAIN?"contain":"cover");
    if(s->automatic[0]&&s->automatic[1])return put(a,out,"auto");
    AsterStatus status=ASTER_OK;
    for(unsigned i=0;i<2&&status==ASTER_OK;++i){if(i)status=put(a,out," ");
        if(status==ASTER_OK)status=s->automatic[i]?put(a,out,"auto"):css_length_serialize(a,s->axis+i,out);}
    return status;
}
bool css_background_repeat_parse(const CssSyntax *s,CssRange r,uint8_t out[2])
{
    CssRange p[2];unsigned n=components(s,r,p);if(!n||n>2)return false;uint8_t value[2];
    if(n==1&&(word(s,p[0],"repeat-x")||word(s,p[0],"repeat-y"))){
        bool x=word(s,p[0],"repeat-x");value[0]=x?CSS_BACKGROUND_TILE_REPEAT:CSS_BACKGROUND_NO_REPEAT;value[1]=x?CSS_BACKGROUND_NO_REPEAT:CSS_BACKGROUND_TILE_REPEAT;
    }else{const char *const names[]={"repeat","no-repeat","space","round"};
        for(unsigned i=0;i<n;++i){unsigned k=0;while(k<4&&!word(s,p[i],names[k]))++k;if(k==4)return false;value[i]=(uint8_t)k;}
        if(n==1)value[1]=value[0];}
    if(out)memcpy(out,value,sizeof(value));return true;
}
AsterStatus css_background_repeat_serialize(Aster *a,const uint8_t repeat[2],HtmlBuffer *out)
{
    const char *const names[]={"repeat","no-repeat","space","round"};if(repeat[0]>3||repeat[1]>3)return ASTER_INVALID;
    if(repeat[0]==CSS_BACKGROUND_TILE_REPEAT&&repeat[1]==CSS_BACKGROUND_NO_REPEAT)return put(a,out,"repeat-x");
    if(repeat[1]==CSS_BACKGROUND_TILE_REPEAT&&repeat[0]==CSS_BACKGROUND_NO_REPEAT)return put(a,out,"repeat-y");
    AsterStatus status=put(a,out,names[repeat[0]]);if(status==ASTER_OK&&repeat[0]!=repeat[1]){
        status=put(a,out," ");if(status==ASTER_OK)status=put(a,out,names[repeat[1]]);}
    return status;
}
bool css_object_fit_pair(const CssSyntax *s,CssRange r,CssObjectFit *result)
{
    CssRange parts[2];
    if(components(s,r,parts)!=2)return false;
    unsigned other=word(s,parts[0],"scale-down")?1:0;
    if(!word(s,parts[1-other],"scale-down"))return false;
    CssObjectFit fit;
    if(word(s,parts[other],"contain"))fit=CSS_FIT_SCALE_DOWN;
    else if(word(s,parts[other],"cover"))fit=CSS_FIT_COVER_SCALE_DOWN;
    else return false;
    if(result)*result=fit;
    return true;
}
static void fit(double ratio,const double area[2],bool cover,double size[2])
{
    size[0]=area[0];size[1]=area[1];if(!(ratio>0))return;
    bool by_width=area[0]/ratio<area[1];if(cover)by_width=!by_width;
    if(by_width)size[1]=area[0]/ratio;else size[0]=area[1]*ratio;
}
static double used(const CssLengthValue *v,double basis)
{double x=css_length_resolve(v,basis);return isnan(x)?0:fmax(0,x);}
void css_image_concrete_size(CssObjectFit mode,CssImageDimensions natural,const double area[2],double size[2])
{
    double ratio=isfinite(natural.ratio)?natural.ratio:0;
    if(!(ratio>0) && natural.width>0 && natural.height>0)ratio=natural.width/natural.height;
    if(mode==CSS_FIT_FILL){size[0]=area[0];size[1]=area[1];return;}
    fit(ratio,area,mode==CSS_FIT_COVER || mode==CSS_FIT_COVER_SCALE_DOWN,size);
    if(mode==CSS_FIT_CONTAIN || mode==CSS_FIT_COVER)return;
    /* No specified dimensions: use natural dimensions when present. With only
     * a ratio, the default object size supplies a contain constraint. */
    if(isnan(natural.width) && isnan(natural.height)){
        if(mode==CSS_FIT_COVER_SCALE_DOWN)fit(ratio,area,false,size);
        return;
    }
    double width=natural.width,height=natural.height;
    if(isnan(width))width=ratio>0?height*ratio:area[0];
    if(isnan(height))height=ratio>0?width/ratio:area[1];
    if(mode==CSS_FIT_SCALE_DOWN || mode==CSS_FIT_COVER_SCALE_DOWN){size[0]=fmin(width,size[0]);size[1]=fmin(height,size[1]);}
    else {size[0]=width;size[1]=height;}
}
AsterStatus css_background_geometry(const CssBackgroundSize *s,const CssPosition *position,const uint8_t repeat[2],
    CssImageDimensions natural,double width,double height,CssBackgroundGeometry *out)
{
    if(!out)return ASTER_INVALID;*out=(CssBackgroundGeometry){0};
    if(!s||!position||!repeat||!isfinite(width)||!isfinite(height)||width<0||height<0||s->mode>CSS_BACKGROUND_COVER||repeat[0]>3||repeat[1]>3)return ASTER_INVALID;
    double area[2]={width,height},image[2]={natural.width,natural.height};bool present[2];
    for(unsigned i=0;i<2;++i){present[i]=!isnan(image[i]);if(present[i]&&(!isfinite(image[i])||image[i]<0))return ASTER_INVALID;}
    double ratio=isfinite(natural.ratio)&&natural.ratio>0?natural.ratio:0;
    if(!ratio&&present[0]&&present[1]&&image[0]>0&&image[1]>0)ratio=image[0]/image[1];
    CssBackgroundGeometry g={0};bool automatic[2]={s->automatic[0],s->automatic[1]};
    if(s->mode)css_image_concrete_size(s->mode==CSS_BACKGROUND_COVER?CSS_FIT_COVER:CSS_FIT_CONTAIN,natural,area,g.size);
    else if(!automatic[0]&&!automatic[1]){g.size[0]=used(s->axis,width);g.size[1]=used(s->axis+1,height);}
    else if(!automatic[0]||!automatic[1]){
        unsigned fixed=automatic[0]?1:0,other=1-fixed;g.size[fixed]=used(s->axis+fixed,area[fixed]);
        g.size[other]=ratio?(fixed?g.size[fixed]*ratio:g.size[fixed]/ratio):present[other]?image[other]:area[other];
    }else css_image_concrete_size(CSS_FIT_NONE,natural,area,g.size);
    for(unsigned i=0;i<2;++i)if(!isfinite(g.size[i])||g.size[i]>1e9||area[i]>1e9)return ASTER_LIMIT;
    double original[2]={g.size[0],g.size[1]};
    for(unsigned i=0;i<2;++i)if(repeat[i]==CSS_BACKGROUND_ROUND&&g.size[i]>0){
        double count=floor(area[i]/g.size[i]+.5);
        if(isfinite(count))g.size[i]=area[i]/fmax(1,count);
    }
    /* Restore the natural ratio only for an authored auto cross-axis. */
    if(!s->mode&&ratio)for(unsigned i=0;i<2;++i){unsigned other=1-i;
        if(repeat[i]==CSS_BACKGROUND_ROUND&&repeat[other]!=CSS_BACKGROUND_ROUND&&automatic[other]&&original[i]>0)
            g.size[other]=g.size[i]*(original[other]/original[i]);}
    for(unsigned i=0;i<2;++i){
        if(!isfinite(g.size[i])||g.size[i]>1e9)return ASTER_LIMIT;
        g.origin[i]=css_position_resolve(position,i,area[i]-g.size[i]);
        if(!isfinite(g.origin[i])||fabs(g.origin[i])>1e9)return ASTER_LIMIT;
        g.repeat[i]=repeat[i]!=CSS_BACKGROUND_NO_REPEAT;g.step[i]=g.size[i];
        if(repeat[i]==CSS_BACKGROUND_SPACE&&g.size[i]>0){double count=floor(area[i]/g.size[i]);
            if(count>=2){g.origin[i]=0;g.step[i]=isfinite(count)?(area[i]-g.size[i])/(count-1):g.size[i];}
            else g.repeat[i]=false;
        }
    }
    *out=g;return ASTER_OK;
}
bool css_background_point(const CssBackgroundGeometry *g,double x,double y,double out[2])
{
    if(!g||!out||!isfinite(x)||!isfinite(y))return false;double p[2]={x,y};
    for(unsigned i=0;i<2;++i){if(!(g->size[i]>0))return false;p[i]-=g->origin[i];
        if(g->repeat[i]){if(!(g->step[i]>0))return false;p[i]=fmod(p[i],g->step[i]);if(p[i]<0)p[i]+=g->step[i];}
        if(p[i]<0||p[i]>=g->size[i])return false;
    }
    memcpy(out,p,sizeof(p));return true;
}
