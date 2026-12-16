/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "control.h"
#include "number.h"
#include "ui_theme.h"
#include "../css/sparse_style.h"
#include <math.h>
AsterStringView view_control_attr(const AsterNode *n,const char *name,bool *present)
{
    if(present)*present=false;
    for(size_t i=0;i<n->attribute_count;++i){const DomAttribute *a=&n->attributes[i];
        if(a->ns==ASTER_NS_NONE&&!a->prefix.length&&!strcmp(html_string(&a->name),name)){if(present)*present=true;return (AsterStringView){html_string(&a->value),a->value.length};}}
    return (AsterStringView){"",0};
}
bool view_choice(const AsterNode *n)
{return n&&dom_is(n,"input")&&(dom_input_type(n)==DOM_INPUT_CHECKBOX||dom_input_type(n)==DOM_INPUT_RADIO);}
bool view_choice_native(const ViewNode *n)
{return n&&!n->pseudo&&n->style&&view_choice(n->node)&&!css_computed_keyword(n->style,CSS_APPEARANCE,"none");}
double view_choice_native_radius(const ViewNode *n,double width,double height)
{
    double min_dim=fmin(width,height);
    if(min_dim<=0)return 0;
    return dom_input_type(n->node)==DOM_INPUT_RADIO ? min_dim*0.5 : fmin(4.0,min_dim*0.5);
}
bool view_input_button(const AsterNode *node)
{
    if (!node || !dom_is(node,"input")) return false;
    DomInputType type=dom_input_type(node);
    return type==DOM_INPUT_BUTTON || type==DOM_INPUT_SUBMIT || type==DOM_INPUT_RESET;
}
static AsterStringView button_label(const AsterNode *node)
{
    bool present;
    AsterStringView value=view_control_attr(node,"value",&present);
    if (present) return value;
    switch (dom_input_type(node)) {
    case DOM_INPUT_SUBMIT: return (AsterStringView){"Submit",6};
    case DOM_INPUT_RESET: return (AsterStringView){"Reset",5};
    default: return value;
    }
}
bool view_control_supported(const AsterNode *n)
{ return n&&(dom_edit_text_field(n)||view_value_field(n)||view_choice(n)||view_range(n)||view_media_audio(n)||dom_name_in(n,"select progress")||view_input_button(n)); }
static unsigned dimension(const AsterNode *n,const char *name,unsigned fallback)
{
    AsterStringView a=view_control_attr(n,name,NULL);size_t i=0;uint64_t value=0;
    while(i<a.length&&(a.data[i]==' '||(a.data[i]>=9&&a.data[i]<=13)))++i;
    if(i<a.length&&a.data[i]=='+')++i;size_t start=i;
    while(i<a.length&&a.data[i]>='0'&&a.data[i]<='9'){value=value*10+(unsigned)(a.data[i++]-'0');if(value>INT32_MAX)return fallback;}
    return i==start||!value?fallback:(unsigned)value;
}
static AsterStatus font(AsterView *v,ViewNode *n,uint32_t ids[32],AsterTextStyle *s,AsterFontMetrics *metrics)
{
    AsterStatus status=view_fonts_require_metrics(v->fonts,n->style);
    if(status==ASTER_OK)status=view_fonts_style(v->fonts,n->style,NULL,ids,32,s);
    if(status==ASTER_OK&&metrics)status=aster_text_font_metrics(v->text,ids[0],s->size,metrics);
    return status;
}
AsterStatus view_control_intrinsics(AsterView *v,ViewNode *n)
{
    if(dom_is(n->node,"select"))return view_select_intrinsics(v,n);
    if(view_choice(n->node)){double size=view_choice_native(n)?16:0;n->min_content=n->max_content=size;n->intrinsics_valid=true;return ASTER_OK;}
    if(dom_is(n->node,"progress")){
        n->min_content=n->max_content=10*n->style->values[CSS_FONT_SIZE].data.number;
        n->intrinsics_valid=true;return ASTER_OK;
    }
    if(view_range(n->node)){n->min_content=n->max_content=129;n->intrinsics_valid=true;return ASTER_OK;}
    if(view_media_audio(n->node)){n->min_content=n->max_content=300;n->intrinsics_valid=true;return ASTER_OK;}
    bool field=view_value_field(n->node);
    if(field && dom_input_type(n->node)==DOM_INPUT_COLOR){
        n->min_content=n->max_content=42;n->intrinsics_valid=true;return ASTER_OK;
    }
    uint32_t ids[32];AsterTextStyle s;AsterFontMetrics m;AsterStatus status=font(v,n,ids,&s,&m);if(status!=ASTER_OK)return status;
    if (field || view_input_button(n->node)) {
        HtmlBuffer text={0};
        AsterTextLayout *layout=NULL;
        s.pixel_metrics=true;
        s.nowrap=true;
        s.max_width=0;
        if(field){
            AsterStringView raw;
            status=dom_edit_get(n->node,&raw);
            if(status==ASTER_OK)status=view_field_text(n->node,raw,true,&text);
        }else status=view_control_display(v->owner,button_label(n->node),false,&text);
        if (status==ASTER_OK)
            status=view_fonts_layout(v->fonts,n->style,html_string(&text),text.length,&s,&layout);
        if (status==ASTER_OK) {
            n->min_content=n->max_content=aster_text_metrics(layout).width+(field?20:0);
            n->intrinsics_valid=true;
        }
        aster_text_layout_destroy(layout);
        html_buffer_free(v->owner,&text);
        return status;
    }
    bool area=dom_is(n->node,"textarea");unsigned count=dimension(n->node,area?"cols":"size",20);
    n->min_content=n->max_content=area?count*m.average:(count-1)*m.average+m.max_advance;
    if(dom_number_input(n->node)){
        double spin=0;
        status=view_spin_width(v,n,&spin);
        if(status!=ASTER_OK)return status;
        n->min_content+=spin;n->max_content+=spin;
    }
    n->intrinsics_valid=true;return ASTER_OK;
}
/* DOM strings are canonical WTF-8. Preserve UTF-16 indexing while presenting
 * unpaired surrogates/NUL as replacement glyphs and single-line breaks as space. */
static size_t chunk(const char *p,size_t available,bool area,uint32_t *cp,size_t *rendered)
{
    unsigned char c=(unsigned char)*p;size_t length=c<128?1:c<224?2:c<240?3:4;
    if(length>available)length=1;*cp=c<128?c:c&((1u<<(7-length))-1);
    for(size_t i=1;i<length;++i)*cp=(*cp<<6)|((unsigned char)p[i]&63u);
    *rendered=length;
    if(!*cp||(*cp>=0xd800&&*cp<=0xdfff)){*cp=0xfffd;*rendered=3;}
    else if(!area&&(*cp==9||*cp==10||*cp==11||*cp==12||*cp==13||*cp==0x85||*cp==0x2028||*cp==0x2029)){*cp=' ';*rendered=1;}
    return length;
}
AsterStatus view_control_display(Aster *a,AsterStringView raw,bool area,HtmlBuffer *out)
{
    for(size_t i=0;i<raw.length;){uint32_t cp;size_t rendered;i+=chunk(raw.data+i,raw.length-i,area,&cp,&rendered);
        if(!html_buffer_cp(a,out,cp))return ASTER_NOMEM;}
    return ASTER_OK;
}
typedef struct { Aster *owner;ViewControl *control;const HtmlBuffer *source;HtmlBuffer masked;uint32_t units; } Mask;
static AsterStatus mask(void *opaque,uint32_t begin,uint32_t end)
{
    Mask *m=opaque;ViewControl *c=m->control;
    if(c->mask_count>=UINT32_MAX/3)return ASTER_LIMIT;
    if(c->mask_count+2>c->mask_capacity){size_t next=c->mask_capacity?c->mask_capacity*2:16;
        if(next<c->mask_capacity||next>SIZE_MAX/sizeof(*c->mask_units))return ASTER_LIMIT;
        uint32_t *p=aster_reallocate(m->owner,c->mask_units,next*sizeof(*p));if(!p)return ASTER_NOMEM;c->mask_units=p;c->mask_capacity=next;}
    c->mask_units[c->mask_count]=m->units;m->units+=dom_string_units(m->source->data+begin,end-begin);
    c->mask_units[++c->mask_count]=m->units;
    return html_buffer_cp(m->owner,&m->masked,0x2022)?ASTER_OK:ASTER_NOMEM;
}
void view_control_free(AsterView *v,ViewNode *n)
{
    if(!n->control)return;aster_text_layout_destroy(n->control->layout);aster_text_layout_destroy(n->control->placeholder);aster_free(v->owner,n->control->mask_units);
    aster_free(v->owner,n->control);n->control=NULL;
}
static AsterStatus control_text_layout(AsterView *v,const ViewNode *n,const CssComputed *style,
                                       AsterTextStyle *s,const HtmlBuffer *text,bool area,bool editable,
                                       AsterTextLayout **layout)
{
    s->pixel_metrics=true;
    s->caret_mapping=editable;
    s->nowrap=!area || css_computed_keyword(style,CSS_WHITE_SPACE,"pre") ||
        css_computed_keyword(style,CSS_WHITE_SPACE,"nowrap");
    s->max_width=(float)fmax(.001,n->box.content_width-view_spin_text_inset(n)-view_field_end_width(n));
    bool rtl=s->direction==ASTER_DIRECTION_RTL;
    if(css_computed_keyword(style,CSS_TEXT_ALIGN,"center"))s->align=ASTER_TEXT_CENTER;
    else if(css_computed_keyword(style,CSS_TEXT_ALIGN,"right") ||
            (css_computed_keyword(style,CSS_TEXT_ALIGN,"start") && rtl) ||
            (css_computed_keyword(style,CSS_TEXT_ALIGN,"end") && !rtl))s->align=ASTER_TEXT_RIGHT;
    return view_fonts_layout(v->fonts,style,html_string(text),text->length,s,layout);
}
/* The hint is independent of the empty editable line. Its typography cannot
 * move the caret, determine the input baseline or introduce selection stops. */
static AsterStatus layout_placeholder(AsterView *v,ViewNode *n,AsterStringView raw,bool area)
{
    const CssComputed *style;
    AsterStatus status=css_document_pseudo_get(v->styles,n->node,CSS_PSEUDO_PLACEHOLDER,false,&style);
    if(status!=ASTER_OK)return status;
    uint32_t ids[32];
    AsterTextStyle s;
    status=view_fonts_require_metrics(v->fonts,style);
    if(status==ASTER_OK)status=view_fonts_style(v->fonts,style,NULL,ids,32,&s);
    HtmlBuffer text={0};
    if(status==ASTER_OK)status=view_control_display(v->owner,raw,area,&text);
    if(status==ASTER_OK)status=control_text_layout(v,n,style,&s,&text,area,false,&n->control->placeholder);
    html_buffer_free(v->owner,&text);
    return status;
}
AsterStatus view_control_layout(AsterView *v,ViewNode *n,double containing_height,const ViewOverride *override)
{
    if(dom_is(n->node,"select"))return view_select_layout(v,n,containing_height,override);
    bool progress=dom_is(n->node,"progress");
    bool field=view_value_field(n->node);
    bool color=field && dom_input_type(n->node)==DOM_INPUT_COLOR;
    if(color||progress||view_choice(n->node)||view_range(n->node)||view_media_audio(n->node)){
        ViewControl *c=aster_allocate(v->owner,sizeof(*c));if(!c)return ASTER_NOMEM;*c=(ViewControl){0};n->control=c;
        double height=view_media_audio(n->node)?44:color?24:progress?n->style->values[CSS_FONT_SIZE].data.number:view_range(n->node)?VIEW_RANGE_THUMB_SIZE:(view_choice_native(n)?16:0);
        if(override&&override->measure_height)n->box.content_height=height;
        else if(!override||isnan(override->height))view_box_height(n->style,containing_height,height,&n->box);
        n->first_baseline=n->baseline=view_box_border_height(&n->box);n->has_baseline=true;return ASTER_OK;
    }
    bool button=view_input_button(n->node);
    AsterStringView raw;
    AsterStatus status=ASTER_OK;
    if (button) raw=button_label(n->node);
    else status=dom_edit_get(n->node,&raw);
    if(status!=ASTER_OK)return status;
    if(!button && n->node->edit)raw=dom_edit_visible(n->node->edit);
    ViewControl *c=aster_allocate(v->owner,sizeof(*c));if(!c)return ASTER_NOMEM;*c=(ViewControl){0};n->control=c;
    bool area=dom_is(n->node,"textarea");uint32_t ids[32];AsterTextStyle s;AsterFontMetrics m;
    status=font(v,n,ids,&s,&m);if(status!=ASTER_OK)return status;
    double natural_height=(area?dimension(n->node,"rows",2):1)*s.line_height;
    if(override&&override->measure_height)n->box.content_height=natural_height;
    else if(!override||isnan(override->height))view_box_height(n->style,containing_height,natural_height,&n->box);
    c->x=n->box.border[VIEW_LEFT]+n->box.padding[VIEW_LEFT];c->y=n->box.border[VIEW_TOP]+n->box.padding[VIEW_TOP];
    if(dom_number_input(n->node)){
        double spin=0;
        status=view_spin_width(v,n,&spin);
        if(status!=ASTER_OK)return status;
        double pw=n->box.content_width+n->box.padding[VIEW_LEFT]+n->box.padding[VIEW_RIGHT];
        c->spin_width=(float)fmin(pw,spin);
        if(css_computed_keyword(n->style,CSS_DIRECTION,"rtl"))c->x+=view_spin_text_inset(n);
    }
    if(field && css_computed_keyword(n->style,CSS_DIRECTION,"rtl"))c->x+=view_field_end_width(n);
    if(!area)c->y+=fmax(0,(n->box.content_height-s.line_height)/2);
    HtmlBuffer text={0};status=field?view_field_text(n->node,raw,false,&text):view_control_display(v->owner,raw,area,&text);
    if(status==ASTER_OK&&dom_input_type(n->node)==DOM_INPUT_PASSWORD&&raw.length){
        Mask masking={.owner=v->owner,.control=c,.source=&text};status=aster_text_graphemes(v->text,html_string(&text),text.length,mask,&masking);
        html_buffer_free(v->owner,&text);text=masking.masked;
    }
    if(status==ASTER_OK)status=control_text_layout(v,n,n->style,&s,&text,area,!button&&!field,&c->layout);
    html_buffer_free(v->owner,&text);
    if(status!=ASTER_OK)return status;
    if(!button && !field && !raw.length){
        AsterStringView hint=view_control_attr(n->node,"placeholder",NULL);
        if(hint.length){
            status=layout_placeholder(v,n,hint,area);
            if(status!=ASTER_OK)return status;
        }
    }
    n->first_baseline=n->baseline=area?view_box_border_height(&n->box):c->y+aster_text_metrics(c->layout).first_baseline;
    n->has_baseline=true;return ASTER_OK;
}
uint32_t view_control_byte(const ViewNode *n,uint32_t units,bool after)
{
    const ViewControl *c=n->control;if(!c||c->placeholder)return 0;
    if(c->mask_units){size_t i=0;while(i<c->mask_count&&c->mask_units[i+1]<=units)++i;
        if(after&&i<c->mask_count&&units>c->mask_units[i])++i;return (uint32_t)i*3;}
    AsterStringView value=dom_edit_visible(n->node->edit);uint32_t cursor=0,byte=0;
    for(size_t i=0;i<value.length;){uint32_t cp;size_t rendered,step=chunk(value.data+i,value.length-i,dom_is(n->node,"textarea"),&cp,&rendered);
        uint32_t width=cp>0xffff?2:1;if(cursor>=units||(!after&&cursor+width>units))break;
        byte+=(uint32_t)rendered;cursor+=width;i+=step;}
    return byte;
}
uint32_t view_control_units(const ViewNode *n,uint32_t byte)
{
    const ViewControl *c=n->control;if(!c||c->placeholder)return 0;
    if(c->mask_units){size_t at=byte/3;return c->mask_units[at<c->mask_count?at:c->mask_count];}
    AsterStringView value=dom_edit_visible(n->node->edit);uint32_t cursor=0,units=0;
    for(size_t i=0;i<value.length&&cursor<byte;){uint32_t cp;size_t rendered;i+=chunk(value.data+i,value.length-i,dom_is(n->node,"textarea"),&cp,&rendered);
        cursor+=(uint32_t)rendered;units+=cp>0xffff?2:1;}
    return units;
}
static AsterColor foreground(const ViewNode *n)
{
    const float *c=css_used_rgba(&n->style->values[CSS_COLOR], (float[4]){0});
    return (AsterColor){(uint8_t)lroundf(c[0]*255),(uint8_t)lroundf(c[1]*255),(uint8_t)lroundf(c[2]*255),(uint8_t)lroundf(c[3]*255)};
}
static AsterColor sparse_ui_color(const ViewNode *n,CssProperty prop,bool *bind_color)
{
    const CssComputedValue *v=css_sparse_value(n->style,prop);
    if(v->kind==CSS_COMPUTED_COLOR){
        if(bind_color)*bind_color=false;
        const float *c=css_used_rgba(v,(float[4]){0});
        return (AsterColor){(uint8_t)lroundf(c[0]*255),(uint8_t)lroundf(c[1]*255),(uint8_t)lroundf(c[2]*255),(uint8_t)lroundf(c[3]*255)};
    }
    if(bind_color)*bind_color=true;
    return foreground(n);
}
AsterColor view_accent_color(const ViewNode *n,bool *bind_color)
{ return sparse_ui_color(n,CSS_ACCENT_COLOR,bind_color); }
AsterStatus view_fill_rectangle(AsterView *v,AsterDrawNode *group,double x,double y,double width,double height,AsterColor color,uint32_t index)
{
    if(width<=0||height<=0)return ASTER_OK;AsterPath *path=NULL;AsterDrawNode *draw=NULL;
    AsterStatus status=aster_path_create(v->graphics,&path);
    if(status==ASTER_OK)status=aster_path_round_rect(path,(float)x,(float)y,(float)width,(float)height,0);
    AsterPathStyle style={.fill={.kind=ASTER_BRUSH_SOLID,.color=color}};
    if(status==ASTER_OK)status=aster_draw_path(v->graphics,path,&style,&draw);
    if(status==ASTER_OK)status=aster_draw_append(group,draw);
    if(status==ASTER_OK && index!=UINT32_MAX)status=view_paint_bind_fill(v,draw,index,CSS_COLOR,0);
    return status;
}
static AsterStatus fill_rounded(AsterView *v,AsterDrawNode *group,double x,double y,double width,double height,double radius,AsterColor color,uint32_t index)
{
    if(width<=0||height<=0)return ASTER_OK;AsterPath *path=NULL;AsterDrawNode *draw=NULL;
    AsterStatus status=aster_path_create(v->graphics,&path);
    if(status==ASTER_OK)status=aster_path_round_rect(path,(float)x,(float)y,(float)width,(float)height,(float)radius);
    AsterPathStyle style={.fill={.kind=ASTER_BRUSH_SOLID,.color=color}};
    if(status==ASTER_OK)status=aster_draw_path(v->graphics,path,&style,&draw);
    if(status==ASTER_OK)status=aster_draw_append(group,draw);
    if(status==ASTER_OK && index!=UINT32_MAX)status=view_paint_bind_fill(v,draw,index,CSS_COLOR,0);
    return status;
}
static AsterStatus progress_paint(AsterView *v, ViewNode *n, AsterDrawNode *parent)
{
    DomProgress progress;
    AsterStatus status = dom_progress_values(n->node, &progress);
    if (status != ASTER_OK) return status;
    const AsterUiTheme *t = aster_ui_theme_for_node(v, n);
    double width = n->box.content_width;
    double height = n->box.content_height;
    double thickness = fmin(6.0, fmax(4.0, height * .5));
    double x = n->x + n->box.border[VIEW_LEFT] + n->box.padding[VIEW_LEFT];
    double y = n->y + n->box.border[VIEW_TOP] + n->box.padding[VIEW_TOP] + fmax(0.0, (height - thickness) * .5);
    double radius = thickness * .5;
    status = fill_rounded(v, parent, x, y, width, thickness, radius, t->surface_recessed, UINT32_MAX);
    if (status != ASTER_OK) return status;
    bool bind = true;
    AsterColor ink = view_accent_color(n, &bind);
    uint32_t index = bind ? (uint32_t)(n - v->nodes) : UINT32_MAX;
    bool rtl = css_computed_keyword(n->style, CSS_DIRECTION, "rtl");
    if (progress.position < 0) {
        double seg = width / 3.0;
        double sx = rtl ? x + width - seg : x;
        return fill_rounded(v, parent, sx, y, seg, thickness, radius, ink, index);
    }
    double filled = width * progress.position;
    if (rtl) x += width - filled;
    return fill_rounded(v, parent, x, y, filled, thickness, radius, ink, index);
}

static AsterStatus choice_paint(AsterView *v,ViewNode *n,AsterDrawNode *parent)
{
    if(!view_choice_native(n))return ASTER_OK;
    float bx=(float)n->x,by=(float)n->y;
    float bw=(float)view_box_border_width(&n->box),bh=(float)view_box_border_height(&n->box);
    if(bw<=0||bh<=0)return ASTER_OK;
    bool radio=dom_input_type(n->node)==DOM_INPUT_RADIO;
    bool active=n->node->checked||(!radio&&n->node->indeterminate);
    bool disabled=view_disabled(n->node);
    uint32_t state=disabled?0:view_input_state(v,n->node);
    bool highlighted=(state&(ASTER_STATE_HOVER|ASTER_STATE_FOCUS))!=0;
    const AsterUiTheme *t=aster_ui_theme_for_node(v,n);
    AsterDrawNode *target=parent;
    AsterStatus status=ASTER_OK;
    if(disabled){
        status=aster_draw_group(v->graphics,&target);
        if(status==ASTER_OK)status=aster_draw_append(parent,target);
        if(status==ASTER_OK)status=aster_draw_opacity(target,(uint8_t)lround(0.45*255.0));
        if(status!=ASTER_OK)return status;
    }
    float radius=(float)view_choice_native_radius(n,bw,bh);
    if(!active){
        AsterColor fill=disabled?t->surface_recessed:t->surface;
        AsterColor border=disabled?t->outline:(highlighted?t->primary:t->outline_strong);
        AsterPath *box_path=NULL;AsterDrawNode *box_draw=NULL;
        status=aster_path_create(v->graphics,&box_path);
        if(status==ASTER_OK){
            if(bw>1.f&&bh>1.f){
                float sr=fmaxf(0.f,radius-.5f);
                status=aster_path_round_rect(box_path,bx+.5f,by+.5f,bw-1.f,bh-1.f,sr);
                AsterPathStyle style={
                    .fill={.kind=ASTER_BRUSH_SOLID,.color=fill},
                    .stroke={.kind=ASTER_BRUSH_SOLID,.color=border},
                    .stroke_width=1.f,
                };
                if(status==ASTER_OK)status=aster_draw_path(v->graphics,box_path,&style,&box_draw);
            }else{
                status=aster_path_round_rect(box_path,bx,by,bw,bh,radius);
                AsterPathStyle style={.fill={.kind=ASTER_BRUSH_SOLID,.color=border}};
                if(status==ASTER_OK)status=aster_draw_path(v->graphics,box_path,&style,&box_draw);
            }
        }
        if(status==ASTER_OK)status=aster_draw_append(target,box_draw);
        return status;
    }
    bool bind=true;
    AsterColor accent=view_accent_color(n,&bind);
    AsterColor fill=bind?t->primary:accent;
    status=fill_rounded(v,target,bx,by,bw,bh,radius,fill,UINT32_MAX);
    if(status!=ASTER_OK)return status;
    float inset=(bw>2.f&&bh>2.f)?1.f:0.f;
    float x=bx+inset,y=by+inset,w=bw-2.f*inset,h=bh-2.f*inset;
    if(w<=0||h<=0)return ASTER_OK;
    AsterColor ink=t->on_primary;
    AsterPath *path=NULL;AsterDrawNode *draw=NULL;
    status=aster_path_create(v->graphics,&path);
    if(status!=ASTER_OK)return status;
    if(radio){
        float d=fminf(fminf(w,h),fmaxf(4.f,fminf(w,h)*.42f));
        status=aster_path_round_rect(path,x+(w-d)*.5f,y+(h-d)*.5f,d,d,d*.5f);
        AsterPathStyle style={.fill={.kind=ASTER_BRUSH_SOLID,.color=ink}};
        if(status==ASTER_OK)status=aster_draw_path(v->graphics,path,&style,&draw);
        if(status==ASTER_OK)status=aster_draw_append(target,draw);
        return status;
    }
    if(n->node->indeterminate){
        float dw=w*.56f,dh=fmaxf(1.8f,h*.14f);
        status=aster_path_round_rect(path,x+(w-dw)*.5f,y+(h-dh)*.5f,dw,dh,dh*.5f);
        AsterPathStyle style={.fill={.kind=ASTER_BRUSH_SOLID,.color=ink}};
        if(status==ASTER_OK)status=aster_draw_path(v->graphics,path,&style,&draw);
        if(status==ASTER_OK)status=aster_draw_append(target,draw);
        return status;
    }
    AsterPathCommand check[]={
        {.op=ASTER_MOVE,.p={x+w*.22f,y+h*.52f}},
        {.op=ASTER_LINE,.p={x+w*.41f,y+h*.71f}},
        {.op=ASTER_LINE,.p={x+w*.78f,y+h*.30f}},
    };
    AsterPathStyle style={
        .stroke={.kind=ASTER_BRUSH_SOLID,.color=ink},
        .stroke_width=fmaxf(1.5f,fminf(w,h)*.135f),
        .cap=ASTER_CAP_ROUND,
        .join=ASTER_JOIN_ROUND,
    };
    status=aster_path_set(path,check,3);
    if(status==ASTER_OK)status=aster_draw_path(v->graphics,path,&style,&draw);
    if(status==ASTER_OK)status=aster_draw_append(target,draw);
    return status;
}
typedef struct { AsterView *view;AsterDrawNode *group;const AsterUiTheme *theme;double x,y;AsterStatus status;bool underline; } Selection;
static bool selection(void *opaque,const AsterTextSelectionRect *r)
{
    Selection *s=opaque;
    AsterColor color=s->underline?s->theme->primary:s->theme->primary_tint;
    s->status=view_fill_rectangle(s->view,s->group,s->x+r->x,s->y+r->y+(s->underline?fmax(0,r->height-1):0),r->width,s->underline?1:r->height,color,UINT32_MAX);
    return s->status==ASTER_OK;
}
static AsterStatus paint_placeholder(AsterView *v,uint32_t index,AsterDrawNode *group,
                                     AsterRect clip,double x,double y,double content_top)
{
    ViewNode *n=&v->nodes[index];
    const CssComputed *style;
    AsterStatus status=css_document_pseudo_get(v->styles,n->node,CSS_PSEUDO_PLACEHOLDER,false,&style);
    if(status!=ASTER_OK || !css_computed_keyword(style,CSS_VISIBILITY,"visible"))return status;
    double opacity=style->values[CSS_OPACITY].data.number;
    if(opacity<=0)return ASTER_OK;
    AsterDrawNode *hint=group;
    if(opacity<1){
        status=aster_draw_group(v->graphics,&hint);
        if(status==ASTER_OK)status=aster_draw_append(group,hint);
        if(status==ASTER_OK)status=aster_draw_opacity(hint,(uint8_t)lround(opacity*255));
    }
    AsterTextLayout *layout=n->control->placeholder;
    double height=aster_text_metrics(layout).height;
    double offset=dom_is(n->node,"textarea")?0:
        fmax(0,(n->box.content_height-height)/2)-(n->control->y-content_top);
    y+=offset;
    clip.y-=offset;
    AsterColor background=view_paint_color(style,CSS_BACKGROUND_COLOR);
    if(status==ASTER_OK && background.a)
        status=view_fill_rectangle(v,hint,x,y,n->box.content_width,height,background,UINT32_MAX);
    if(status==ASTER_OK)status=view_paint_styled_label(v,index,hint,layout,false,
        style,view_paint_color(style,CSS_COLOR),false,clip,x,y);
    return status;
}
AsterStatus view_control_paint(AsterView *v,uint32_t index,AsterDrawNode *parent)
{
    ViewNode *n=&v->nodes[index];ViewControl *c=n->control;
    if(!css_computed_keyword(n->style,CSS_VISIBILITY,"visible"))return ASTER_OK;
    if(dom_is(n->node,"select"))return view_select_paint(v,index,parent);
    if(view_choice(n->node))return choice_paint(v,n,parent);
    if(dom_is(n->node,"progress"))return progress_paint(v,n,parent);
    if(view_range(n->node))return view_range_paint(v,n,parent);
    if(view_media_audio(n->node))return view_media_audio_paint(v,n,parent);
    bool field=view_value_field(n->node);
    if(field){
        AsterStatus status=view_field_decoration(v,n,parent);
        if(status!=ASTER_OK || dom_input_type(n->node)==DOM_INPUT_COLOR)return status;
    }
    double sx,sy;view_scroll_offset(v,index,&sx,&sy);
    double cy=n->box.border[VIEW_TOP]+n->box.padding[VIEW_TOP];
    AsterRect clip={sx,sy+cy-c->y,fmax(0,n->box.content_width-view_spin_text_inset(n)-view_field_end_width(n)),n->box.content_height};
    double x=n->x+c->x,y=n->y+c->y;AsterDrawNode *group=NULL;AsterPath *path=NULL;
    AsterStatus status=aster_draw_group(v->graphics,&group);
    if(status==ASTER_OK)status=aster_draw_append(parent,group);
    if(status==ASTER_OK)status=aster_path_create(v->graphics,&path);
    if(status==ASTER_OK)status=aster_path_round_rect(path,(float)(x+clip.x),(float)(y+clip.y),(float)clip.width,(float)clip.height,0);
    if(status==ASTER_OK)status=aster_draw_clip(group,path,ASTER_FILL_NONZERO);
    if(status==ASTER_OK && c->spin_width>0)status=view_spin_paint(v,n,parent,sx,sy);
    if (field || view_input_button(n->node)) {
        if (status!=ASTER_OK) return status;
        return view_paint_label(v,index,group,c->layout,false,foreground(n),true,clip,x,y);
    }
    struct DomEdit *e=n->node->edit;bool active=v->focus==n->node&&v->window_focused;
    const AsterUiTheme *t=aster_ui_theme_for_node(v,n);
    if(status==ASTER_OK&&active&&!c->placeholder&&e->start!=e->end){
        Selection s={v,group,t,x,y,ASTER_OK,false};status=aster_text_selection(c->layout,view_control_byte(n,e->start,false),view_control_byte(n,e->end,true),selection,&s);if(status==ASTER_OK)status=s.status;
    }
    if(status==ASTER_OK && c->placeholder)
        status=paint_placeholder(v,index,group,clip,x,y,cy);
    else if(status==ASTER_OK)
        status=view_paint_label(v,index,group,c->layout,false,foreground(n),true,clip,x,y);
    uint32_t begin,end;
    if(status==ASTER_OK&&view_composition_range(v,n->node,&begin,&end)){
        Selection s={v,group,t,x,y,ASTER_OK,true};status=aster_text_selection(c->layout,view_control_byte(n,begin,false),view_control_byte(n,end,true),selection,&s);if(status==ASTER_OK)status=s.status;
    }
    bool readonly=false;view_control_attr(n->node,"readonly",&readonly);
    if(status==ASTER_OK&&active&&!readonly&&e->start==e->end){
        AsterTextCaret caret;status=aster_text_caret(c->layout,(AsterTextPosition){view_control_byte(n,e->end,true),ASTER_TEXT_DOWNSTREAM},&caret);
        bool bind=true;
        AsterColor ink=sparse_ui_color(n,CSS_CARET_COLOR,&bind);
        double caret_x=caret.x;
        if(caret_x>=clip.x-0.5 && caret_x<=clip.x+clip.width+0.5){
            if(caret_x+VIEW_CARET_WIDTH>clip.x+clip.width)
                caret_x=fmax(clip.x,clip.x+clip.width-VIEW_CARET_WIDTH);
            if(caret_x<clip.x)caret_x=clip.x;
        }
        if(status==ASTER_OK)status=view_fill_rectangle(v,group,x+caret_x,y+caret.y,VIEW_CARET_WIDTH,caret.height,ink,bind?index:UINT32_MAX);
    }
    return status;
}
