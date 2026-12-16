/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "clip.h"
#include "../graphics/gfx_internal.h"
#include "instance.h"
#include "style.h"
#include "length.h"
#include "viewport.h"
#include <math.h>
typedef struct Chain {AsterNode *node;const struct Chain *parent;} Chain;
typedef struct {const SvgClipContext *context;const Chain *chain;AsterNode *cycle;size_t visited;} Builder;
static AsterStatus resolve(Builder *,const CssComputed *,SvgViewport,SvgBounds,unsigned,AsterClip **);
static bool basic(AsterNode *n)
{return svg_element(n,"path") || svg_element(n,"rect") || svg_element(n,"circle") || svg_element(n,"ellipse") || svg_element(n,"line") || svg_element(n,"polyline") || svg_element(n,"polygon");}
static AsterStatus transform(AsterClip **clip,SvgMatrix m)
{
    if(!*clip || (m.a==1 && !m.b && !m.c && m.d==1 && !m.e && !m.f))return ASTER_OK;
    AsterClip *next=NULL;
    AsterStatus status=aster_clip_transform(*clip,(AsterTransform){(float)m.a,(float)m.b,(float)m.c,(float)m.d,(float)m.e,(float)m.f},&next);
    if(status!=ASTER_OK){aster_clip_release_tree(*clip);*clip=NULL;return status;}
    *clip=next;return ASTER_OK;
}
static AsterStatus intersect(Builder *b,AsterClip **clip,const CssComputed *style,SvgViewport vp,SvgBounds bounds,unsigned depth)
{
    AsterClip *other=NULL;AsterStatus status=resolve(b,style,vp,bounds,depth+1,&other);
    if(b->cycle && b->chain && b->chain->node==b->cycle)b->cycle=NULL;
    if(status==ASTER_OK && other){
        AsterClip *parts[]={*clip,other},*next=NULL;
        status=aster_clip_combine(b->context->graphics,ASTER_CLIP_INTERSECTION,parts,2,&next);
        if(status!=ASTER_OK){aster_clip_release_tree(*clip);aster_clip_release_tree(other);*clip=NULL;return status;}
        *clip=next;
    }else if(status!=ASTER_OK){
        aster_clip_release_tree(*clip);aster_clip_release_tree(other);*clip=NULL;
    }
    return status;
}
static AsterStatus child(Builder *b,AsterNode *node,const CssComputed *parent,const CssSelectorTree *tree,SvgViewport vp,unsigned depth,AsterClip **out,SvgBounds *bounds)
{
    *out=NULL;*bounds=(SvgBounds){0};if(++b->visited>65536 || depth>64)return ASTER_LIMIT;
    if(!basic(node) && !svg_element(node,"use"))return ASTER_OK;
    const SvgClipContext *c=b->context;CssComputed *owned=NULL;const CssComputed *style=NULL;AsterStatus status;
    if(tree){status=svg_instance_style(c->styles,node,tree,parent,&owned);style=owned;}
    else status=css_document_style_get(c->styles,node,&style);
    if(status!=ASTER_OK || css_computed_keyword(style,CSS_DISPLAY,"none")){css_computed_destroy(owned);return status;}
    SvgMatrix placement=SVG_IDENTITY;
    if(svg_element(node,"use")){
        AsterNode *target=NULL;status=svg_reference_find(c->references,svg_href(node),&target);
        if(status==ASTER_NOT_FOUND || status==ASTER_INVALID || status==ASTER_DENIED)status=ASTER_OK;
        else if(status==ASTER_UNSUPPORTED && !target)status=ASTER_OK;
        else if(status==ASTER_OK && target){
            if(!basic(target))status=ASTER_UNSUPPORTED;
            else {CssSelectorTree instance={.root=target,.host=node,.parent=tree};status=child(b,target,style,&instance,vp,depth+1,out,bounds);}
        }
        CssNumericContext numeric=svg_length_context(style,c->geometry.root_style,c->geometry.css_width,c->geometry.css_height);
        if(status==ASTER_OK)status=svg_attribute_length(c->geometry.owner,node,"x",&numeric,vp.width,0,&placement.e);
        if(status==ASTER_OK)status=svg_attribute_length(c->geometry.owner,node,"y",&numeric,vp.height,0,&placement.f);
    }else if(css_computed_keyword(style,CSS_VISIBILITY,"visible")){
        SvgGeometry geometry={0};status=svg_shape(&c->geometry,node,style,vp,&geometry);
        if(status==ASTER_INVALID)status=ASTER_OK;
        *bounds=svg_geometry_bounds(&geometry);AsterPath *path=NULL;
        if(status==ASTER_OK)status=aster_path_create(c->graphics,&path);
        if(status==ASTER_OK)status=aster_path_set(path,geometry.commands,geometry.count);
        if(status==ASTER_OK)status=aster_clip_path(c->graphics,path,css_computed_keyword(style,CSS_CLIP_RULE,"evenodd")?ASTER_FILL_EVENODD:ASTER_FILL_NONZERO,out);
        if(status!=ASTER_OK && path && !path->users)(void)aster_path_destroy(path);
        svg_geometry_free(&geometry);
    }
    if(status==ASTER_OK && *out)status=intersect(b,out,style,vp,*bounds,depth);
    SvgMatrix matrix=svg_matrix_multiply(svg_style_matrix(style,vp,*bounds),placement);
    if(status==ASTER_OK)status=transform(out,matrix);*bounds=svg_bounds_transform(*bounds,matrix);
    if(status!=ASTER_OK){aster_clip_release_tree(*out);*out=NULL;}
    css_computed_destroy(owned);return status;
}
static AsterStatus contents(Builder *b,AsterNode *target,const CssComputed *style,SvgViewport vp,unsigned depth,AsterClip **out,SvgBounds *bounds)
{
    Aster *owner=b->context->geometry.owner;AsterClip **parts=NULL;size_t count=0,capacity=0;AsterStatus status=ASTER_OK;
    *bounds=(SvgBounds){0};
    for(AsterNode *n=target->first;n && status==ASTER_OK;n=n->next){
        AsterClip *part=NULL;SvgBounds box;status=child(b,n,style,NULL,vp,depth+1,&part,&box);
        if(status!=ASTER_OK || !part){if(part)aster_clip_release_tree(part);continue;}
        if(count==4096){aster_clip_release_tree(part);status=ASTER_LIMIT;break;}
        if(count==capacity){size_t next=capacity?capacity*2:8;AsterClip **memory=aster_reallocate(owner,parts,next*sizeof(*parts));
            if(!memory){aster_clip_release_tree(part);status=ASTER_NOMEM;break;}parts=memory;capacity=next;}
        parts[count++]=part;*bounds=svg_bounds_union(*bounds,box);
    }
    if(status==ASTER_OK)status=aster_clip_combine(b->context->graphics,ASTER_CLIP_UNION,parts,count,out);
    if(status!=ASTER_OK)for(size_t i=0;i<count;++i)aster_clip_release_tree(parts[i]);
    aster_free(owner,parts);return status;
}
static AsterStatus resolve(Builder *b,const CssComputed *source,SvgViewport vp,SvgBounds bounds,unsigned depth,AsterClip **out)
{
    *out=NULL;if(++b->visited>65536 || depth>64)return ASTER_LIMIT;
    const CssComputedValue *value=css_computed_value(source,CSS_CLIP_PATH);
    if(value->kind!=CSS_COMPUTED_PAINT)return ASTER_OK;
    const SvgComputedPaint *paint=value->data.paint;AsterNode *target=NULL;
    AsterStatus status=svg_reference_find(b->context->references,(AsterStringView){paint->url,paint->length},&target);
    if(status==ASTER_NOT_FOUND || status==ASTER_INVALID || status==ASTER_UNSUPPORTED || status==ASTER_DENIED)return ASTER_OK;
    if(status!=ASTER_OK)return status;if(!svg_element(target,"clipPath"))return ASTER_OK;
    for(const Chain *p=b->chain;p;p=p->parent)if(p->node==target){b->cycle=target;return ASTER_OK;}
    const CssComputed *style=NULL;status=css_document_style_get(b->context->styles,target,&style);if(status!=ASTER_OK)return status;
    Chain chain={target,b->chain};b->chain=&chain;SvgMatrix units=SVG_IDENTITY;
    AsterStringView unit=aster_node_attribute(target,"clipPathUnits",NULL);
    bool box=unit.length==17 && !memcmp(unit.data,"objectBoundingBox",17);
    /* Bounding-box units add a coordinate transform, not a new SVG viewport.
     * Percentages inside clip content still use the existing viewport. */
    SvgViewport local=vp;status=svg_ancestor_viewport(&b->context->geometry,b->context->styles,target,b->context->viewport,b->context->viewport_context,&local);
    if(status!=ASTER_OK){b->chain=chain.parent;return status;}
    SvgBounds content={0};
    if(box && (!bounds.valid || bounds.width<=0 || bounds.height<=0))
        status=ASTER_OK; /* SVG2 8.11: ignore the effect on a degenerate box. */
    else {
        status=contents(b,target,style,local,depth,out,&content);
        if(status==ASTER_OK)status=intersect(b,out,style,local,content,depth);
        if(box)units=(SvgMatrix){bounds.width,0,0,bounds.height,bounds.x,bounds.y};
        /* A clipPath's transform reference box comes from clipPathUnits,
         * unlike the geometry bounding box of an ordinary graphics element. */
        double w=box?1:vp.width,h=box?1:vp.height,origin[3];
        CssAffine affine=css_transform_matrix(style->values[CSS_TRANSFORM].data.transform,w,h);
        css_transform_origin(style->values[CSS_TRANSFORM_ORIGIN].data.transform,w,h,origin);
        SvgMatrix m={affine.a,affine.b,affine.c,affine.d,
            affine.e+origin[0]-affine.a*origin[0]-affine.c*origin[1],affine.f+origin[1]-affine.b*origin[0]-affine.d*origin[1]};
        if(status==ASTER_OK)status=transform(out,svg_matrix_multiply(units,m));
    }
    b->chain=chain.parent;
    /* Ignore the recursive dependency, including intervening references,
     * while preserving the first clip's own non-recursive silhouette. */
    if(b->cycle){if(b->cycle==target)b->cycle=NULL;else{aster_clip_release_tree(*out);*out=NULL;}}
    /* CSS Masking: indirect use targets violate the clipPath content model;
     * ignore this clip reference rather than treating it as an empty region. */
    if(status==ASTER_UNSUPPORTED){aster_clip_release_tree(*out);*out=NULL;return ASTER_OK;}
    if(status!=ASTER_OK){aster_clip_release_tree(*out);*out=NULL;}
    return status;
}
AsterStatus svg_clip_resolve(const SvgClipContext *c,const CssComputed *style,SvgViewport vp,SvgBounds bounds,AsterClip **out)
{
    if(out)*out=NULL;if(!c || !c->graphics || !c->styles || !c->references || !style || !out)return ASTER_INVALID;
    Builder b={.context=c};return resolve(&b,style,vp,bounds,0,out);
}
