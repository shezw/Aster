/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "box.h"
#include <math.h>
static double dimension(const CssComputed *s,CssProperty property,double basis,double decoration,
                        double minimum,double maximum,double available)
{
    const CssComputedValue *v=&s->values[property];
    if (v->kind==CSS_COMPUTED_KEYWORD) {
        if (v->keyword==1) return minimum;
        if (v->keyword==2) return maximum;
        if (v->keyword==3) return fmin(maximum,fmax(minimum,available));
        return NAN;
    }
    double value=css_computed_length(s,property,basis,0);
    if (isnan(value)) return value;
    return fmax(0,value-(s->values[CSS_BOX_SIZING].keyword==1 ? decoration : 0));
}
static double clamp_size(double value,double minimum,double maximum)
{
    if (isnan(minimum)) minimum=0;
    if (isnan(maximum)) maximum=INFINITY;
    return fmax(minimum,fmin(maximum,value));
}
double view_preferred_ratio(const CssComputed *s,double natural,bool *use_border_box)
{
    const CssComputedValue *v=s->values+CSS_ASPECT_RATIO;
    if(use_border_box)*use_border_box=false;
    if(v->kind!=CSS_COMPUTED_RATIO || (v->modifier && natural>0))return natural;
    double numerator=v->data.ratio[0],denominator=v->data.ratio[1];
    if(numerator<=0 || denominator<=0)return natural;
    double ratio=numerator/denominator;
    if(!isfinite(ratio) || ratio<=0)return natural;
    if(use_border_box)*use_border_box=!v->modifier && s->values[CSS_BOX_SIZING].keyword==1;
    return ratio;
}
double view_ratio_size(double source,double ratio,bool to_width,double dx,double dy,bool border_box)
{
    if(border_box)source+=to_width?dy:dx;
    double result=to_width?source*ratio:source/ratio;
    if(border_box)result-=to_width?dx:dy;
    /* Same finite CSS pixel range as computed lengths. */
    return fmin(1e9,fmax(0,result));
}
void view_box_height(const CssComputed *s,double containing,double content,ViewBox *box)
{
    double sb_h=(double)box->scrollbar[VIEW_TOP]+(double)box->scrollbar[VIEW_BOTTOM];
    double decoration=box->padding[VIEW_TOP]+box->padding[VIEW_BOTTOM]+box->border[VIEW_TOP]+box->border[VIEW_BOTTOM];
    double height=dimension(s,CSS_HEIGHT,containing,decoration,content,content,containing);
    bool indefinite=isnan(height);
    box->height_definite=!indefinite && s->values[CSS_HEIGHT].kind!=CSS_COMPUTED_KEYWORD;
    if (indefinite) {
        bool border_box;
        double ratio=view_preferred_ratio(s,0,&border_box);
        if(ratio>0){
            double dx=box->padding[VIEW_LEFT]+box->padding[VIEW_RIGHT]+box->border[VIEW_LEFT]+box->border[VIEW_RIGHT];
            height=view_ratio_size(view_box_outer_content_width(box),ratio,false,dx,decoration,border_box);
            if(s->values[CSS_MIN_HEIGHT].kind==CSS_COMPUTED_KEYWORD && s->values[CSS_MIN_HEIGHT].keyword==0 &&
               (s->values[CSS_OVERFLOW_Y].keyword==0 || s->values[CSS_OVERFLOW_Y].keyword==2))
                height=fmax(content,height);
            box->height_definite=true;
            indefinite=false;
        }else height=content;
    }
    double minimum=dimension(s,CSS_MIN_HEIGHT,containing,decoration,content,content,containing);
    double maximum=dimension(s,CSS_MAX_HEIGHT,containing,decoration,content,content,containing);
    if (sb_h>0) {
        double target=clamp_size(indefinite ? content+sb_h : height,minimum,maximum);
        double alloc=fmin(target,sb_h);
        box->scrollbar[VIEW_TOP]=0;
        box->scrollbar[VIEW_BOTTOM]=(float)alloc;
        box->content_height=fmax(0,target-(double)box->scrollbar[VIEW_BOTTOM]);
        return;
    }
    box->content_height=clamp_size(height,minimum,maximum);
}
AsterStatus view_box_width(const CssComputed *s,double containing_width,double containing_height,
    double min_content,double max_content,bool inline_block,bool containing_rtl,ViewBox *out)
{
    if (!s || !out || !isfinite(containing_width) || containing_width<0 ||
        (!isnan(containing_height) && (!isfinite(containing_height) || containing_height<0)) ||
        !isfinite(min_content) || !isfinite(max_content) || min_content<0 || max_content<min_content) return ASTER_INVALID;
    *out=(ViewBox){0};
    for (unsigned side=0;side<4;++side) {
        out->margin[side]=css_computed_length(s,(CssProperty)(CSS_MARGIN_TOP+side),containing_width,0);
        out->padding[side]=css_computed_length(s,(CssProperty)(CSS_PADDING_TOP+side),containing_width,0);
        out->border[side]=css_computed_length(s,(CssProperty)(CSS_BORDER_TOP_WIDTH+side),containing_width,0);
    }
    if (isnan(out->margin[VIEW_TOP])) out->margin[VIEW_TOP]=0;
    if (isnan(out->margin[VIEW_BOTTOM])) out->margin[VIEW_BOTTOM]=0;
    bool left_auto=isnan(out->margin[VIEW_LEFT]),right_auto=isnan(out->margin[VIEW_RIGHT]);
    if (left_auto) out->margin[VIEW_LEFT]=0;
    if (right_auto) out->margin[VIEW_RIGHT]=0;
    double decoration=out->padding[VIEW_LEFT]+out->padding[VIEW_RIGHT]+out->border[VIEW_LEFT]+out->border[VIEW_RIGHT];
    double available=containing_width-decoration-out->margin[VIEW_LEFT]-out->margin[VIEW_RIGHT];
    double width=dimension(s,CSS_WIDTH,containing_width,decoration,min_content,max_content,available);
    double minimum=dimension(s,CSS_MIN_WIDTH,containing_width,decoration,min_content,max_content,available);
    double maximum=dimension(s,CSS_MAX_WIDTH,containing_width,decoration,min_content,max_content,available);
    bool border_box;double ratio=view_preferred_ratio(s,0,&border_box);
    if(ratio>0 && (isnan(width) || s->values[CSS_WIDTH].kind==CSS_COMPUTED_KEYWORD)){
        double dy=out->padding[VIEW_TOP]+out->padding[VIEW_BOTTOM]+out->border[VIEW_TOP]+out->border[VIEW_BOTTOM];
        double h=dimension(s,CSS_HEIGHT,containing_height,dy,NAN,NAN,NAN);
        double low=dimension(s,CSS_MIN_HEIGHT,containing_height,dy,NAN,NAN,NAN);
        double high=dimension(s,CSS_MAX_HEIGHT,containing_height,dy,NAN,NAN,NAN);
        if(isfinite(h)){
            h=clamp_size(h,low,high);
            double preferred=view_ratio_size(h,ratio,true,decoration,dy,border_box);
            if(isnan(width))width=preferred;
            else width=fmax(width,preferred);
            if(isnan(minimum) && (s->values[CSS_OVERFLOW_X].keyword==0 ||
                                  s->values[CSS_OVERFLOW_X].keyword==2))minimum=fmin(min_content,maximum);
        }
        /* Opposite-axis constraints transfer through the ratio. Explicit
         * limits in the destination axis have priority over transferred ones. */
        if(isfinite(low)){
            double transferred=view_ratio_size(low,ratio,true,decoration,dy,border_box);
            minimum=fmax(minimum,isnan(maximum)?transferred:fmin(transferred,maximum));
        }
        if(isfinite(high)){
            double transferred=view_ratio_size(high,ratio,true,decoration,dy,border_box);
            maximum=fmin(maximum,isnan(minimum)?transferred:fmax(transferred,minimum));
        }
    }
    if(isnan(width))width=inline_block ? fmin(max_content,fmax(min_content,available)) : fmax(0,available);
    out->content_width=clamp_size(width,minimum,maximum);
    if (!inline_block) {
        double extra=available-out->content_width;
        if (extra>=0 && (left_auto || right_auto)) {
            if (left_auto && right_auto) out->margin[VIEW_LEFT]=out->margin[VIEW_RIGHT]=extra*.5;
            else out->margin[left_auto ? VIEW_LEFT : VIEW_RIGHT]=extra;
        } else out->margin[containing_rtl ? VIEW_LEFT : VIEW_RIGHT]+=extra;
    }
    view_box_height(s,containing_height,0,out); return ASTER_OK;
}
double view_box_border_width(const ViewBox *box)
{ return box->content_width+(double)box->scrollbar[VIEW_LEFT]+(double)box->scrollbar[VIEW_RIGHT]+box->padding[VIEW_LEFT]+box->padding[VIEW_RIGHT]+box->border[VIEW_LEFT]+box->border[VIEW_RIGHT]; }
double view_box_border_height(const ViewBox *box)
{ return box->content_height+(double)box->scrollbar[VIEW_TOP]+(double)box->scrollbar[VIEW_BOTTOM]+box->padding[VIEW_TOP]+box->padding[VIEW_BOTTOM]+box->border[VIEW_TOP]+box->border[VIEW_BOTTOM]; }
