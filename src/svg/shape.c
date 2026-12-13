/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "shape.h"
#include "element.h"
#include "length.h"
#include "style.h"
#include <math.h>
#include <string.h>

enum { SVG_PATH_CACHE_SLOTS = 32, SVG_PATH_CACHE_MAX_LEN = 2048, SVG_PATH_CACHE_MAX_CMDS = 256 };
typedef struct {
    uint64_t hash;
    size_t d_len;
    char *d_text;
    AsterPathCommand *commands;
    size_t count;
    SvgBounds bounds;
    bool valid;
} SvgPathCacheEntry;

typedef struct {
    SvgPathCacheEntry slots[SVG_PATH_CACHE_SLOTS];
} SvgPathCache;

void svg_path_cache_free(Aster *owner,void *opaque)
{
    SvgPathCache *cache=(SvgPathCache *)opaque;
    if(!cache)return;
    for(unsigned i=0;i<SVG_PATH_CACHE_SLOTS;++i){
        aster_free(owner,cache->slots[i].d_text);
        aster_free(owner,cache->slots[i].commands);
    }
    aster_free(owner,cache);
}

static uint64_t svg_path_hash(const char *s,size_t len)
{
    uint64_t h=UINT64_C(14695981039346656037);
    for(size_t i=0;i<len;++i){h^=(unsigned char)s[i];h*=UINT64_C(1099511628211);}
    return h;
}

static AsterStatus svg_path_parse_cached(Aster *owner,void **cache_slot,AsterStringView data,SvgGeometry *g,SvgBounds *bounds)
{
    if(!cache_slot || !data.length || data.length>SVG_PATH_CACHE_MAX_LEN){
        AsterStatus st=svg_path_parse(owner,data.data,data.length,g);
        if(bounds)*bounds=svg_geometry_object_bounds(g);
        return st;
    }
    uint64_t h=svg_path_hash(data.data,data.length);
    SvgPathCache *cache=(SvgPathCache *)(*cache_slot);
    if(cache){
        SvgPathCacheEntry *e=&cache->slots[h & (SVG_PATH_CACHE_SLOTS-1)];
        if(e->valid && e->hash==h && e->d_len==data.length && !memcmp(e->d_text,data.data,data.length)){
            *g=(SvgGeometry){.owner=owner};
            if(e->count){
                g->commands=aster_allocate(owner,e->count*sizeof(*g->commands));
                if(!g->commands)return ASTER_NOMEM;
                memcpy(g->commands,e->commands,e->count*sizeof(*g->commands));
                g->count=g->capacity=e->count;
            }
            if(bounds)*bounds=e->bounds;
            return ASTER_OK;
        }
    }
    AsterStatus st=svg_path_parse(owner,data.data,data.length,g);
    SvgBounds b=svg_geometry_object_bounds(g);
    if(bounds)*bounds=b;
    if(st!=ASTER_OK || g->count>SVG_PATH_CACHE_MAX_CMDS)return st;
    if(!cache){
        cache=aster_allocate(owner,sizeof(*cache));
        if(!cache)return st;
        memset(cache,0,sizeof(*cache));
        *cache_slot=cache;
    }
    SvgPathCacheEntry *e=&cache->slots[h & (SVG_PATH_CACHE_SLOTS-1)];
    char *copy_d=aster_allocate(owner,data.length);
    AsterPathCommand *copy_c=g->count?aster_allocate(owner,g->count*sizeof(*copy_c)):NULL;
    if(!copy_d || (g->count && !copy_c)){
        aster_free(owner,copy_d);aster_free(owner,copy_c);
        return st;
    }
    memcpy(copy_d,data.data,data.length);
    if(g->count)memcpy(copy_c,g->commands,g->count*sizeof(*copy_c));
    aster_free(owner,e->d_text);
    aster_free(owner,e->commands);
    *e=(SvgPathCacheEntry){.hash=h,.d_len=data.length,.d_text=copy_d,.commands=copy_c,.count=g->count,.bounds=b,.valid=true};
    return st;
}
AsterPathStyle svg_shape_style(const CssComputed *s,SvgViewport vp)
{
    AsterPathStyle style={
        .stroke_width=(float)css_computed_length(s,CSS_STROKE_WIDTH,hypot(vp.width,vp.height)/sqrt(2),0),
        .miter_limit=(float)svg_style_value(s,CSS_STROKE_MITERLIMIT)->data.number,
        .rule=css_computed_keyword(s,CSS_FILL_RULE,"evenodd")?ASTER_FILL_EVENODD:ASTER_FILL_NONZERO,
        .cap=(AsterLineCap)svg_style_value(s,CSS_STROKE_LINECAP)->keyword,
        .join=(AsterLineJoin)svg_style_value(s,CSS_STROKE_LINEJOIN)->keyword};
    /* Graphics uses zero for its default miter limit; SVG ratios below one
     * instead always exceed the limit and therefore produce a bevel. */
    if(style.miter_limit<1 && style.join==ASTER_JOIN_MITER)style.join=ASTER_JOIN_BEVEL;
    return style;
}
static AsterStatus shape(const SvgGeometryContext *r,AsterNode *n,const CssComputed *s,SvgViewport vp,bool query,void **cache_slot,SvgGeometry *g,SvgBounds *bounds)
{
    if(bounds)*bounds=(SvgBounds){0};
    AsterStringView data;
    if(svg_element(n,"path")){data=aster_node_attribute(n,"d",NULL);
        return svg_path_parse_cached(r->owner,cache_slot,data,g,bounds);}
    if(svg_element(n,"polyline") || svg_element(n,"polygon")){data=aster_node_attribute(n,"points",NULL);
        AsterStatus status=svg_geometry_points(r->owner,data.data,data.length,svg_element(n,"polygon"),g);if(bounds)*bounds=svg_geometry_object_bounds(g);return status;}
    CssNumericContext c=svg_length_context(s,r->root_style,r->css_width,r->css_height);AsterStatus status=ASTER_OK;double p[6]={0};
    const char *names[6];double basis[6]={vp.width,vp.height,vp.width,vp.height,vp.width,vp.height};unsigned count=0;
    bool rect=svg_element(n,"rect"),circle=svg_element(n,"circle"),ellipse=svg_element(n,"ellipse"),line=svg_element(n,"line");
    if(rect){names[0]="x";names[1]="y";names[2]="rx";names[3]="ry";count=4;}
    else if(circle || ellipse){names[0]="cx";names[1]="cy";names[2]=circle?"r":"rx";names[3]="ry";count=circle?3:4;if(circle)basis[2]=hypot(vp.width,vp.height)/sqrt(2);}
    else if(line){names[0]="x1";names[1]="y1";names[2]="x2";names[3]="y2";count=4;}
    else return ASTER_NOT_FOUND;
    for(unsigned i=0;i<count && status==ASTER_OK;++i)status=svg_attribute_length(r->owner,n,names[i],&c,basis[i],i>=2 && (rect || ellipse)?NAN:0,p+i);
    if(status!=ASTER_OK)return status;
    if(rect || ellipse){if(isnan(p[2]))p[2]=isnan(p[3])?0:p[3];if(isnan(p[3]))p[3]=p[2];}
    if(rect){double w=css_computed_length(s,CSS_WIDTH,vp.width,0),h=css_computed_length(s,CSS_HEIGHT,vp.height,0);
        if(isnan(w))w=0;if(isnan(h))h=0;if(bounds && w>=0 && h>=0)*bounds=(SvgBounds){p[0],p[1],w,h,true};
        return query?svg_geometry_rect_path(r->owner,p[0],p[1],w,h,p[2],p[3],g):svg_geometry_rect(r->owner,p[0],p[1],w,h,p[2],p[3],g);}
    if(circle || ellipse){double rx=p[2],ry=circle?p[2]:p[3];
        if(bounds && rx>=0 && ry>=0)*bounds=(SvgBounds){p[0]-rx,p[1]-ry,2*rx,2*ry,true};
        return svg_geometry_ellipse(r->owner,p[0],p[1],rx,ry,g);}
    *g=(SvgGeometry){.owner=r->owner};status=svg_geometry_emit(g,ASTER_MOVE,p,2);
    if(status==ASTER_OK)status=svg_geometry_emit(g,ASTER_LINE,p+2,2);if(bounds)*bounds=svg_geometry_object_bounds(g);return status;
}
AsterStatus svg_shape_measure(const SvgGeometryContext *r,AsterNode *n,const CssComputed *s,SvgViewport vp,SvgGeometry *g,SvgBounds *bounds)
{return shape(r,n,s,vp,false,NULL,g,bounds);}
AsterStatus svg_shape_measure_cached(const SvgGeometryContext *r,AsterNode *n,const CssComputed *s,SvgViewport vp,void **cache_slot,SvgGeometry *g,SvgBounds *bounds)
{return shape(r,n,s,vp,false,cache_slot,g,bounds);}
AsterStatus svg_shape(const SvgGeometryContext *r,AsterNode *n,const CssComputed *s,SvgViewport vp,SvgGeometry *g)
{return shape(r,n,s,vp,false,NULL,g,NULL);}
AsterStatus svg_shape_query(const SvgGeometryContext *r,AsterNode *n,const CssComputed *s,SvgViewport vp,SvgGeometry *g)
{return shape(r,n,s,vp,true,NULL,g,NULL);}
SvgBounds svg_bounds_union(SvgBounds x,SvgBounds y)
{
    if(!x.valid)return y;if(!y.valid)return x;double right=fmax(x.x+x.width,y.x+y.width),bottom=fmax(x.y+x.height,y.y+y.height);
    x.x=fmin(x.x,y.x);x.y=fmin(x.y,y.y);x.width=right-x.x;x.height=bottom-x.y;return x;
}
SvgBounds svg_bounds_transform(SvgBounds b,SvgMatrix m)
{
    if(!b.valid)return b;double xs[]={b.x,b.x+b.width},ys[]={b.y,b.y+b.height};SvgBounds out={0};
    for(unsigned x=0;x<2;++x)for(unsigned y=0;y<2;++y)out=svg_bounds_union(out,(SvgBounds){m.a*xs[x]+m.c*ys[y]+m.e,m.b*xs[x]+m.d*ys[y]+m.f,0,0,true});return out;
}
SvgMatrix svg_style_matrix(const CssComputed *s,SvgViewport vp,SvgBounds b)
{
    bool fill=css_computed_keyword(s,CSS_TRANSFORM_BOX,"fill-box") || css_computed_keyword(s,CSS_TRANSFORM_BOX,"content-box");
    double w=fill?b.width:vp.width,h=fill?b.height:vp.height,origin[3];
    css_transform_origin(s->values[CSS_TRANSFORM_ORIGIN].data.transform,w,h,origin);
    CssAffine t=css_transform_matrix(s->values[CSS_TRANSFORM].data.transform,w,h);
    t=css_affine_multiply(css_transform_matrix(s->values[CSS_SCALE].data.transform,w,h),t);
    t=css_affine_multiply(css_transform_matrix(s->values[CSS_ROTATE].data.transform,w,h),t);
    t=css_affine_multiply(css_transform_matrix(s->values[CSS_TRANSLATE].data.transform,w,h),t);
    double x=origin[0]+(fill?b.x:0),y=origin[1]+(fill?b.y:0);t.e+=x-t.a*x-t.c*y;t.f+=y-t.b*x-t.d*y;
    return (SvgMatrix){t.a,t.b,t.c,t.d,t.e,t.f};
}
