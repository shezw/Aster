/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "values.h"
#include "ok_color.h"
#include <math.h>
#include <float.h>
static const struct { const char *name; uint32_t rgb; } named[]={
#include "color_names.inc"
};
static float clamp(double value) { return isnan(value) ? 0.f : (float)fmax(0,fmin(1,value)); }
static bool hex_color(AsterStringView text,CssColor *color)
{
    size_t length=text.length;
    if (length!=3 && length!=4 && length!=6 && length!=8) return false;
    uint32_t value=0;
    for (size_t i=0;i<length;++i) {
        unsigned c=(unsigned char)text.data[i];
        unsigned d=c>='0' && c<='9' ? c-'0' : c>='a' && c<='f' ? c-'a'+10 : c>='A' && c<='F' ? c-'A'+10 : 16;
        if (d==16) return false;
        value=(value<<4)|d;
    }
    if (length<5) {
        if (length==3) value=(value<<4)|15;
        color->c[0]=((value>>12)&15)/15.f; color->c[1]=((value>>8)&15)/15.f;
        color->c[2]=((value>>4)&15)/15.f; color->alpha=(value&15)/15.f;
    } else {
        if (length==6) value=(value<<8)|255;
        color->c[0]=((value>>24)&255)/255.f; color->c[1]=((value>>16)&255)/255.f;
        color->c[2]=((value>>8)&255)/255.f; color->alpha=(value&255)/255.f;
    }
    return true;
}
static bool ident(const CssSyntax *s,const CssToken *t,const char *value)
{ return t->kind==CSS_IDENT && css_equal(s,t->text,value,true); }
static bool component(const CssSyntax *s,uint32_t *pos,uint32_t end,CssColorSpace space,unsigned channel,bool legacy,float *out,bool *missing,bool *is_percentage)
{
    uint32_t start=*pos,stop=css_skip(s,start);
    if (stop>end) return false;
    *pos=stop;
    const CssToken *t=&s->tokens[start];
    if (is_percentage) *is_percentage=false;
    if (!legacy && ident(s,t,"none")) { *out=0; *missing=true; return true; }
    bool angle_channel=((space==CSS_HSL || space==CSS_HWB) && channel==0) || (space==CSS_OKLCH && channel==2);
    double value=0;
    bool pct=false;
    if (t->kind==CSS_FUNCTION) {
        CssNumeric n;
        if (angle_channel) {
            if (!css_numeric(s,(CssRange){start,stop},CSS_ANGLE_VALUE,false,NULL,&n) &&
                !css_numeric(s,(CssRange){start,stop},CSS_NUMBER_VALUE,false,NULL,&n)) return false;
            value=isfinite(n.value) ? fmod(n.value,360) : 0;
            if (value<0) value+=360;
            *out=(float)value;
            return true;
        }
        const CssNumericContext ctx={.percent_basis=100.0};
        if (!css_numeric(s,(CssRange){start,stop},CSS_NUMBER_OR_PERCENTAGE_VALUE,true,&ctx,&n)) return false;
        value=n.value;
        pct=n.percentage;
    } else if (angle_channel) {
        value=t->number;
        if (t->kind==CSS_DIMENSION) {
            if (css_equal(s,t->text,"turn",true)) value=fmod(value,1)*360;
            else if (css_equal(s,t->text,"rad",true)) value=fmod(value,6.2831853071795864769)*180/3.14159265358979323846;
            else if (css_equal(s,t->text,"grad",true)) value=fmod(value,400)*0.9;
            else if (!css_equal(s,t->text,"deg",true)) return false;
        } else if (t->kind!=CSS_NUMBER) return false;
        value=isfinite(value) ? fmod(value,360) : 0;
        if (value<0) value+=360;
        *out=(float)value;
        return true;
    } else {
        if (t->kind!=CSS_NUMBER && t->kind!=CSS_PERCENTAGE) return false;
        value=t->number;
        pct=t->kind==CSS_PERCENTAGE;
    }
    if (is_percentage) *is_percentage=pct;
    if (channel==3) {
        *out=clamp(pct ? value/100 : value); return true;
    }
    if (css_ok_space(space)) {
        if (channel==0) *out=clamp(pct ? value/100 : value);
        else {
            if (pct) value*=0.004;
            if (isnan(value)) value=0;
            if (space==CSS_OKLCH) value=fmax(0,value);
            *out=(float)fmin(FLT_MAX,fmax(-FLT_MAX,value));
        }
        return true;
    }
    if (legacy && space==CSS_HSL && !pct) return false;
    if (space==CSS_HWB) {
        if (isnan(value)) value=0;
        *out=(float)fmin(FLT_MAX,fmax(0,value/100));
    } else *out=clamp(value/(space!=CSS_SRGB || pct ? 100 : 255));
    return true;
}
bool css_color_for_scheme(const CssSyntax *s,CssRange r,bool dark,CssColor *out)
{
    uint32_t i=css_space(s,r.begin,r.end); while (r.end>i && s->tokens[r.end-1].kind==CSS_SPACE) --r.end;
    if (i==r.end) return false;
    CssColor color={.alpha=1}; const CssToken *token=&s->tokens[i++];
    if (i==r.end) {
        if (token->kind==CSS_HASH) { if (!hex_color(css_text(s,token->text),&color)) return false; }
        else if (ident(s,token,"currentcolor")) color.space=CSS_CURRENT_COLOR;
        else if (ident(s,token,"transparent")) color.alpha=0;
        else if (token->kind==CSS_IDENT) {
            bool found=false;
            for (size_t n=0;n<sizeof(named)/sizeof(*named);++n) if (css_equal(s,token->text,named[n].name,true)) {
                color.c[0]=((named[n].rgb>>16)&255)/255.f; color.c[1]=((named[n].rgb>>8)&255)/255.f;
                color.c[2]=(named[n].rgb&255)/255.f; found=true; break;
            }
            if (!found) return false;
        } else return false;
        *out=color; return true;
    }
    if (token->kind!=CSS_FUNCTION || token->match>r.end ||
        (token->match<r.end && css_space(s,token->match+1,r.end)!=r.end)) return false;
    if (css_equal(s,token->text,"light-dark",true)) {
        uint32_t end=token->match,comma=end;
        for (uint32_t at=i;at<end;at=css_skip(s,at)) {
            if (s->tokens[at].kind==CSS_COMMA) {
                if (comma!=end) return false;
                comma=at;
            }
        }
        if (comma==end) return false;
        CssColor light_c,dark_c;
        if (!css_color_for_scheme(s,(CssRange){i,comma},false,&light_c)) return false;
        if (!css_color_for_scheme(s,(CssRange){comma+1,end},true,&dark_c)) return false;
        *out=dark ? dark_c : light_c;
        return true;
    }
    if (css_equal(s,token->text,"rgb",true) || css_equal(s,token->text,"rgba",true)) color.space=CSS_SRGB;
    else if (css_equal(s,token->text,"hsl",true) || css_equal(s,token->text,"hsla",true)) color.space=CSS_HSL;
    else if (css_equal(s,token->text,"oklab",true)) color.space=CSS_OKLAB;
    else if (css_equal(s,token->text,"oklch",true)) color.space=CSS_OKLCH;
    else if (css_equal(s,token->text,"hwb",true)) color.space=CSS_HWB;
    else return false;
    uint32_t end=token->match; i=css_space(s,i,end);
    bool legacy=false;
    for (uint32_t at=i;at<end;at=css_skip(s,at)) if (s->tokens[at].kind==CSS_COMMA) legacy=true;
    if (legacy && (color.space==CSS_HWB || css_ok_space(color.space))) return false;
    bool first_pct=false;
    for (unsigned channel=0;channel<3;++channel) {
        if (i==end) return false;
        bool missing=false,is_pct=false;
        if (!component(s,&i,end,color.space,channel,legacy,&color.c[channel],&missing,&is_pct)) return false;
        if (color.space==CSS_SRGB && legacy) {
            if (!channel) first_pct=is_pct; else if (first_pct!=is_pct) return false;
        }
        if (missing) color.missing|=1u<<channel;
        uint32_t next=css_space(s,i,end);
        if (channel<2) {
            if (legacy) { if (next==end || s->tokens[next].kind!=CSS_COMMA) return false; i=css_space(s,next+1,end); }
            else i=next; /* Grammar separates tokens, not necessarily whitespace. */
        } else i=next;
    }
    if (i<end) {
        if (legacy ? s->tokens[i].kind!=CSS_COMMA : !(s->tokens[i].kind==CSS_DELIM && css_equal(s,s->tokens[i].text,"/",false))) return false;
        i=css_space(s,i+1,end); if (i==end) return false; bool missing=false;
        if (!component(s,&i,end,color.space,3,legacy,&color.alpha,&missing,NULL)) return false;
        if (missing) color.missing|=8;
        i=css_space(s,i,end);
    }
    if (i!=end) return false;
    *out=color; return true;
}
bool css_color(const CssSyntax *s,CssRange r,CssColor *out)
{ return css_color_for_scheme(s,r,false,out); }
static float hue_channel(float hue,float saturation,float lightness,float offset)
{
    float k=fmodf(offset+hue/30,12),a=saturation*fminf(lightness,1-lightness);
    return lightness-a*fmaxf(-1,fminf(fminf(k-3,9-k),1));
}
void css_color_rgba(const CssColor *color,const float current[4],float out[4])
{
    if (color->space==CSS_CURRENT_COLOR) { memcpy(out,current,4*sizeof(*out)); return; }
    out[3]=color->alpha;
    if (css_ok_space(color->space)) {
        float lab[3]; const float *channels=color->c;
        if (color->space==CSS_OKLCH) { css_oklch_to_oklab(channels,lab); channels=lab; }
        css_oklab_to_surface(channels,out);
        return;
    }
    if (color->space==CSS_SRGB) { memcpy(out,color->c,3*sizeof(*out)); return; }
    if (color->space==CSS_HWB && color->c[1]+color->c[2]>=1) {
        out[0]=out[1]=out[2]=(float)(color->c[1]/((double)color->c[1]+color->c[2])); return;
    }
    float s=color->space==CSS_HSL ? color->c[1] : 1,l=color->space==CSS_HSL ? color->c[2] : 0.5f;
    out[0]=hue_channel(color->c[0],s,l,0); out[1]=hue_channel(color->c[0],s,l,8); out[2]=hue_channel(color->c[0],s,l,4);
    if (color->space==CSS_HWB) for (unsigned i=0;i<3;++i) out[i]=out[i]*(1-color->c[1]-color->c[2])+color->c[1];
}
