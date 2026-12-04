/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "paint_server.h"
#include "instance.h"
#include "length.h"
#include "style.h"
#include <math.h>
#include <float.h>
typedef struct {AsterNode *attributes[9],*content;bool radial;} Definition;
static const char *const linear_names[]={"gradientUnits","gradientTransform","spreadMethod","x1","y1","x2","y2"};
static const char *const radial_names[]={"gradientUnits","gradientTransform","spreadMethod","cx","cy","r","fx","fy","fr"};
static bool gradient(const AsterNode *n){return svg_element(n,"linearGradient") || svg_element(n,"radialGradient");}
static AsterStatus definition(const SvgPaintContext *c,AsterNode *node,Definition *out)
{
    *out=(Definition){.radial=svg_element(node,"radialGradient")};AsterNode *seen[64];size_t count=0;
    const char *const *names=out->radial?radial_names:linear_names;unsigned attributes=out->radial?9:7;
    while(node){
        if(count==64)return ASTER_LIMIT;seen[count++]=node;
        for(unsigned i=0;i<attributes;++i)if(!out->attributes[i] && (i<3 || out->radial==svg_element(node,"radialGradient"))){
            bool present=false;(void)aster_node_attribute(node,names[i],&present);if(present)out->attributes[i]=node;}
        if(!out->content)for(AsterNode *child=node->first;child;child=child->next){
            if(child->type==ASTER_NODE_ELEMENT && !svg_element(child,"title") && !svg_element(child,"desc") && !svg_element(child,"metadata")){out->content=node;break;}}
        AsterNode *next=NULL;AsterStatus status=svg_reference_find(c->references,svg_href(node),&next);
        if(status==ASTER_NOMEM || status==ASTER_LIMIT)return status;
        if(status!=ASTER_OK || !gradient(next))break;
        for(size_t i=0;i<count;++i)if(seen[i]==next)return ASTER_OK;
        node=next;
    }
    return ASTER_OK;
}
static AsterColor color(const CssComputed *s,const CssComputedValue *v,double opacity)
{
    if(v->kind==CSS_COMPUTED_CURRENT_COLOR)v=&s->values[CSS_COLOR];
    if(v->kind!=CSS_COMPUTED_COLOR)return (AsterColor){0};const float *p=css_used_rgba(v,(float[4]){0});
    return (AsterColor){(uint8_t)lround(fmax(0,fmin(1,p[0]))*255),(uint8_t)lround(fmax(0,fmin(1,p[1]))*255),
        (uint8_t)lround(fmax(0,fmin(1,p[2]))*255),(uint8_t)lround(fmax(0,fmin(1,p[3]*opacity))*255)};
}
static AsterStatus stop_offset(AsterNode *n,double *out)
{
    *out=0;AsterStringView text=aster_node_attribute(n,"offset",NULL);if(text.length>SVG_ATTRIBUTE_BYTE_LIMIT)return ASTER_LIMIT;
    SvgScan scan={text.data,text.length,0};svg_space(&scan);double value=0;if(!svg_number(&scan,&value))return ASTER_OK;
    if(scan.at<scan.length && scan.data[scan.at]=='%'){value/=100;++scan.at;}svg_space(&scan);
    if(scan.at==scan.length)*out=fmax(0,fmin(1,value));return ASTER_OK;
}
static AsterStatus stops(const SvgPaintContext *c,AsterNode *host,const CssComputed *host_style,const Definition *d,double opacity,SvgPaint *out)
{
    if(!d->content)return ASTER_OK;size_t count=0,visited=0;
    for(AsterNode *n=d->content->first;n;n=n->next){if(++visited>65536)return ASTER_LIMIT;if(svg_element(n,"stop") && ++count>4096)return ASTER_LIMIT;}
    if(!count)return ASTER_OK;out->stops=aster_allocate(out->owner,count*sizeof(*out->stops));if(!out->stops)return ASTER_NOMEM;
    CssSelectorTree tree={.root=d->content,.host=host,.children=true};double previous=0;
    for(AsterNode *n=d->content->first;n;n=n->next){
        if(!svg_element(n,"stop"))continue;CssComputed *owned=NULL;const CssComputed *style=NULL;AsterStatus status;
        if(d->content==host)status=css_document_style_get(c->styles,n,&style);
        else {status=svg_instance_style(c->styles,n,&tree,host_style,&owned);style=owned;}
        double offset=0;if(status==ASTER_OK)status=stop_offset(n,&offset);
        if(status==ASTER_OK){previous=fmax(previous,offset);out->stops[out->brush.stop_count++]=(AsterColorStop){(float)previous,
                color(style,svg_style_value(style,CSS_STOP_COLOR),opacity*svg_style_value(style,CSS_STOP_OPACITY)->data.number)};}
        css_computed_destroy(owned);if(status!=ASTER_OK)return status;
    }
    out->brush.stops=out->stops;return ASTER_OK;
}
static bool equals(AsterStringView value,const char *word)
{return value.length==strlen(word) && !memcmp(value.data,word,value.length);}
static AsterStringView attribute(const Definition *d,unsigned index,const char *name)
{return d->attributes[index]?aster_node_attribute(d->attributes[index],name,NULL):(AsterStringView){"",0};}
static void average_color(SvgPaint *paint)
{
    double sum[4]={0};float previous=0;AsterColor left=paint->stops[0].color;
    for(size_t i=0;i<=paint->brush.stop_count;++i){
        AsterColor right=i<paint->brush.stop_count?paint->stops[i].color:left;
        float offset=i<paint->brush.stop_count?paint->stops[i].offset:1;
        double weight=(offset-previous)*.5;
        sum[0]+=(left.r+right.r)*weight;sum[1]+=(left.g+right.g)*weight;
        sum[2]+=(left.b+right.b)*weight;sum[3]+=(left.a+right.a)*weight;
        previous=offset;left=right;
    }
    paint->average=(AsterColor){(uint8_t)lround(sum[0]),(uint8_t)lround(sum[1]),(uint8_t)lround(sum[2]),(uint8_t)lround(sum[3])};
}
static AsterStatus coordinates(const SvgPaintContext *c,const CssComputed *style,const Definition *d,SvgBounds bounds,SvgPaint *out)
{
    bool user=equals(attribute(d,0,"gradientUnits"),"userSpaceOnUse");
    if(!user && (!bounds.valid || !bounds.width || !bounds.height)){out->brush.kind=ASTER_BRUSH_NONE;return ASTER_OK;}
    double width=user?c->width:1,height=user?c->height:1,diagonal=hypot(width,height)/sqrt(2);
    SvgMatrix transform=SVG_IDENTITY;AsterStringView text=attribute(d,1,"gradientTransform");
    AsterStatus status=ASTER_OK;
    if(style->svg_transform_specified || style->animation_active&(1u<<css_motion_slot(CSS_TRANSFORM))){
        CssAffine t=css_transform_matrix(style->values[CSS_TRANSFORM].data.transform,width,height);
        transform=(SvgMatrix){t.a,t.b,t.c,t.d,t.e,t.f};
    }else {status=svg_transform_parse(text.data,text.length,&transform);if(status==ASTER_INVALID)status=ASTER_OK;}
    if(status!=ASTER_OK)return status;
    double origin[3];css_transform_origin(style->values[CSS_TRANSFORM_ORIGIN].data.transform,width,height,origin);
    transform.e+=origin[0]-transform.a*origin[0]-transform.c*origin[1];
    transform.f+=origin[1]-transform.b*origin[0]-transform.d*origin[1];
    if(!user)transform=svg_matrix_multiply((SvgMatrix){bounds.width,0,0,bounds.height,bounds.x,bounds.y},transform);
    double components[]={transform.a,transform.b,transform.c,transform.d,transform.e,transform.f};
    for(unsigned i=0;i<6;++i)if(!isfinite(components[i]) || fabs(components[i])>FLT_MAX)return ASTER_LIMIT;
    if(transform.a*transform.d==transform.b*transform.c){out->brush.kind=ASTER_BRUSH_NONE;return ASTER_OK;}
    out->options.has_transform=true;out->options.transform=(AsterTransform){(float)transform.a,(float)transform.b,(float)transform.c,(float)transform.d,(float)transform.e,(float)transform.f};
    text=attribute(d,2,"spreadMethod");out->options.spread=equals(text,"reflect")?ASTER_SPREAD_REFLECT:equals(text,"repeat")?ASTER_SPREAD_REPEAT:ASTER_SPREAD_PAD;
    const char *const *names=d->radial?radial_names:linear_names;double values[6]={0},basis[6]={width,height,width,height,width,height};
    unsigned count=d->radial?6:4;
    if(d->radial){values[0]=width/2;values[1]=height/2;values[2]=diagonal/2;basis[2]=basis[5]=diagonal;basis[3]=width;basis[4]=height;}
    else values[2]=width;
    CssNumericContext numeric=svg_length_context(style,c->root_style,c->css_width,c->css_height);
    for(unsigned i=0;i<count;++i){
        if(d->radial && i==3)values[3]=values[0];if(d->radial && i==4)values[4]=values[1];
        if(d->attributes[i+3])status=svg_attribute_length(out->owner,d->attributes[i+3],names[i+3],&numeric,basis[i],values[i],values+i);
        if(status!=ASTER_OK)return status;
    }
    out->brush.x1=(float)values[0];out->brush.y1=(float)values[1];out->brush.gradient=&out->options;
    if(d->radial){
        if(values[2]<0 || values[5]<0){out->brush.kind=ASTER_BRUSH_NONE;return ASTER_OK;}
        out->brush.kind=ASTER_BRUSH_RADIAL;out->brush.radius=(float)values[2];
        out->options.has_focal=true;out->options.focal_x=(float)values[3];out->options.focal_y=(float)values[4];out->options.focal_radius=(float)values[5];
        double dx=values[0]-values[3],dy=values[1]-values[4];
        if(values[2]>0 && !values[5] && out->options.spread==ASTER_SPREAD_REPEAT && hypot(dx,dy)==values[2]){
            double determinant=transform.a*transform.d-transform.b*transform.c;
            double nx=(dx*transform.d-dy*transform.b)/determinant,ny=(dy*transform.a-dx*transform.c)/determinant;
            double fx=transform.a*values[3]+transform.c*values[4]+transform.e,fy=transform.b*values[3]+transform.d*values[4]+transform.f;
            out->outside_plane[0]=nx;out->outside_plane[1]=ny;out->outside_plane[2]=nx*fx+ny*fy;
            if(!isfinite(nx) || !isfinite(ny) || !isfinite(out->outside_plane[2]))return ASTER_LIMIT;
            out->outside_average=true;average_color(out);
        }
    }else {out->brush.kind=ASTER_BRUSH_LINEAR;out->brush.x2=(float)values[2];out->brush.y2=(float)values[3];}
    bool zero=d->radial?!values[2]:(values[0]==values[2] && values[1]==values[3]);
    if(out->brush.stop_count==1 || zero){out->brush.kind=ASTER_BRUSH_SOLID;out->brush.color=out->stops[out->brush.stop_count-1].color;out->outside_average=false;}
    return ASTER_OK;
}
AsterStatus svg_paint_server(const SvgPaintContext *c,const CssComputed *s,CssProperty property,CssProperty opacity,SvgBounds bounds,SvgPaint *out)
{
    *out=(SvgPaint){.owner=c->references->document->owner};const CssComputedValue *v=svg_style_value(s,property);double alpha=svg_style_value(s,opacity)->data.number;
    if(v->kind==CSS_COMPUTED_PAINT){
        const SvgComputedPaint *p=v->data.paint;AsterNode *target=NULL;AsterStatus status=svg_reference_find(c->references,(AsterStringView){p->url,p->length},&target);
        if(status==ASTER_NOMEM || status==ASTER_LIMIT)return status;
        if(status==ASTER_OK && gradient(target)){
            Definition def;status=definition(c,target,&def);const CssComputed *style=NULL;
            if(status==ASTER_OK)status=css_document_style_get(c->styles,target,&style);
            if(status==ASTER_OK)status=stops(c,target,style,&def,alpha,out);
            if(status==ASTER_OK && out->brush.stop_count)status=coordinates(c,style,&def,bounds,out);
            return status;
        }
        if(!p->has_fallback)return ASTER_OK;v=&p->fallback;
    }
    if(v->kind==CSS_COMPUTED_COLOR || v->kind==CSS_COMPUTED_CURRENT_COLOR){out->brush.kind=ASTER_BRUSH_SOLID;out->brush.color=color(s,v,alpha);}
    return ASTER_OK;
}
void svg_paint_server_destroy(SvgPaint *paint)
{if(paint){aster_free(paint->owner,paint->stops);*paint=(SvgPaint){0};}}
