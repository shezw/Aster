/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "walk.h"
#include "element.h"
#include "style.h"
#include "length.h"
#include "query.h"
#include <math.h>
static AsterStatus group(Render *r,AsterDrawNode *parent,AsterDrawNode **out)
{if(!r->draw){*out=NULL;return ASTER_OK;}return r->draw->group(r,parent,out);}
static AsterStatus shape(Render *r,AsterNode *n,const CssComputed *s,Viewport vp,SvgGeometry *g)
{
    if(r->cached){*g=r->cached->nodes[r->current].geometry;return ASTER_OK;}
    SvgGeometryContext c={r->owner,r->root_style,r->css_width,r->css_height};
    if(r->record)return svg_shape_measure_cached(&c,n,s,vp,&r->record->path_cache,g,&r->record->nodes[r->current].bounds);
    return svg_shape_measure(&c,n,s,vp,g,NULL);
}
static AsterStatus begin_record(Render *r,AsterNode *n)
{
    const AsterNode *host=NULL;for(const CssSelectorTree *tree=r->instance;tree;tree=tree->parent)host=tree->host;
    if(r->record){AsterStatus status=svg_scene_append(r->record,n,host,r->parent,r->view_index,&r->current);
        if(status!=ASTER_OK)return status;r->parent=r->current;}
    else if(r->cached){
        if(r->cursor>=r->cached->count)return ASTER_INVALID;
        const SvgSceneNode *cached=&r->cached->nodes[r->cursor];
        if(cached->node!=n || cached->instance_host!=host)return ASTER_INVALID;r->current=r->cursor++;
    }
    return ASTER_OK;
}
static void hit_style(Render *r,const CssComputed *s,Viewport vp)
{
    SvgScene *scene=r->cached?r->cached:r->record;if(!scene)return;
    AsterPathStyle shape=svg_shape_style(s,vp);
    scene->nodes[r->current].hit=(SvgHitStyle){shape.stroke_width,shape.miter_limit,
        (uint8_t)shape.rule,(uint8_t)shape.cap,(uint8_t)shape.join,(uint8_t)s->values[CSS_POINTER_EVENTS].keyword,
        css_computed_keyword(s,CSS_VISIBILITY,"visible"),!css_computed_keyword(s,CSS_FILL,"none"),!css_computed_keyword(s,CSS_STROKE,"none")};
}
static AsterStatus apply_clip(Render *r,const CssComputed *s,Viewport vp,SvgBounds b,AsterDrawNode *draw)
{return r->draw?r->draw->clip(r,s,vp,b,draw):ASTER_OK;}
static AsterStatus children(Render *,AsterNode *,const CssComputed *,Viewport,AsterDrawNode *,unsigned,SvgBounds *);
static AsterStatus element(Render *,AsterNode *,const CssComputed *,const CssComputed *,Viewport,AsterDrawNode *,unsigned,SvgBounds *);
static AsterStatus viewport(Render *r,AsterNode *node,const CssComputed *s,double w,double h,AsterDrawNode *parent,unsigned depth,SvgBounds *bounds)
{
    SvgMatrix m;Viewport vp;bool paintable;
    AsterStatus status=svg_viewport_resolve(node,w,h,&vp,&m,&paintable);if(status!=ASTER_OK)return status;
    if(r->record){r->record->nodes[r->current].viewport=m;r->record->nodes[r->current].viewport_active=paintable;}
    if(r->cached)m=r->cached->nodes[r->current].viewport;
    if(!paintable && r->draw){if(r->cached)r->cursor=r->cached->nodes[r->current].end;return ASTER_OK;}
    AsterDrawNode *clip=NULL,*content=NULL;status=group(r,parent,&clip);
    if(status==ASTER_OK && r->draw && (!css_computed_keyword(s,CSS_OVERFLOW_X,"visible") || !css_computed_keyword(s,CSS_OVERFLOW_Y,"visible"))){
        status=r->draw->viewport_clip(r,clip,w,h);
    }
    if(status==ASTER_OK)status=group(r,clip,&content);
    if(status==ASTER_OK && r->cached)r->cached->nodes[r->current].draw=content;
    if(status==ASTER_OK && r->draw)status=r->draw->transform(content,m);
    if(status==ASTER_OK)status=children(r,node,s,vp,content,depth+1,bounds);
    if(status==ASTER_OK)status=apply_clip(r,s,vp,*bounds,content);
    *bounds=paintable?svg_bounds_transform(*bounds,m):(SvgBounds){0};return status;
}
static AsterStatus use(Render *r,AsterNode *n,const CssComputed *s,Viewport vp,AsterDrawNode *parent,unsigned depth,SvgBounds *bounds)
{
    AsterNode *target=NULL;AsterStatus status=svg_reference_find(&r->references,svg_href(n),&target);
    if(status==ASTER_NOT_FOUND || status==ASTER_UNSUPPORTED || status==ASTER_INVALID || status==ASTER_DENIED)return ASTER_OK;
    if(status!=ASTER_OK)return status;
    for(const Ancestor *a=r->ancestor;a;a=a->parent)if(a->node==target)return ASTER_OK;
    CssSelectorTree tree={.root=target,.host=n,.parent=r->instance};r->instance=&tree;
    status=element(r,target,s,s,vp,parent,depth+1,bounds);r->instance=tree.parent;return status;
}
static AsterStatus styled_element(Render *r,AsterNode *n,const CssComputed *s,const CssComputed *override,Viewport vp,AsterDrawNode *parent,unsigned depth,SvgBounds *bounds)
{
    bool query_symbol=r->query_target==n && svg_element(n,"symbol");
    if(css_computed_keyword(s,CSS_DISPLAY,"none") && r->query_target!=n)return ASTER_OK;
    bool container=svg_element(n,"g") || svg_element(n,"a") || query_symbol || (r->query_target==n && svg_element(n,"defs")),
        nested=svg_element(n,"svg") || (svg_element(n,"symbol") && !query_symbol),is_use=svg_element(n,"use");SvgGeometry geometry={0};
    if(!container && !nested && !is_use && !svg_element(n,"path") && !svg_element(n,"polyline") && !svg_element(n,"polygon") &&
       !svg_element(n,"rect") && !svg_element(n,"circle") && !svg_element(n,"ellipse") && !svg_element(n,"line"))return ASTER_OK;
    uint32_t saved_current=r->current,saved_parent=r->parent;AsterStatus status=begin_record(r,n);
    if(status!=ASTER_OK)return status;
    hit_style(r,s,vp);
    if(!container && !nested && !is_use){
        status=shape(r,n,s,vp,&geometry);
        if(status!=ASTER_OK && status!=ASTER_INVALID){if(!r->cached)svg_geometry_free(&geometry);r->current=saved_current;r->parent=saved_parent;return status;}
        *bounds=svg_geometry_bounds(&geometry);status=ASTER_OK;
    }
    AsterDrawNode *draw=NULL;status=group(r,parent,&draw);SvgMatrix placement=SVG_IDENTITY;
    if(status==ASTER_OK && r->cached)r->cached->nodes[r->current].draw=draw;
    if(status==ASTER_OK && container)status=children(r,n,s,vp,draw,depth+1,bounds);
    else if(status==ASTER_OK && (nested || is_use)){
        CssNumericContext c=svg_length_context(s,r->root_style,r->css_width,r->css_height);
        status=svg_attribute_length(r->owner,n,"x",&c,vp.width,0,&placement.e);
        if(status==ASTER_OK)status=svg_attribute_length(r->owner,n,"y",&c,vp.height,0,&placement.f);
        if(status==ASTER_OK && is_use)status=use(r,n,s,vp,draw,depth,bounds);
        else if(status==ASTER_OK){
            double w=css_computed_length(s,CSS_WIDTH,vp.width,0),h=css_computed_length(s,CSS_HEIGHT,vp.height,0);
            if(override){double ow=css_computed_length(override,CSS_WIDTH,vp.width,0),oh=css_computed_length(override,CSS_HEIGHT,vp.height,0);
                if(!isnan(ow))w=ow;if(!isnan(oh))h=oh;}
            status=viewport(r,n,s,isnan(w)?vp.width:w,isnan(h)?vp.height:h,draw,depth+1,bounds);
        }
    }else if(status==ASTER_OK && r->draw && geometry.count &&
        (css_computed_keyword(s,CSS_VISIBILITY,"visible") || (r->cached && r->cached->nodes[r->current].hit.policy==SVG_POINTER_PAINTED))){
        status=r->draw->shape(r,s,vp,*bounds,&geometry,draw);
    }
    if(status==ASTER_OK && !nested)status=apply_clip(r,s,vp,*bounds,draw);
    if(status==ASTER_OK && r->reference && !r->instance){
        bool fill=css_computed_keyword(s,CSS_TRANSFORM_BOX,"fill-box") || css_computed_keyword(s,CSS_TRANSFORM_BOX,"content-box");
        status=r->reference(r->context,n,fill?bounds->width:vp.width,fill?bounds->height:vp.height);
    }
    SvgMatrix m=svg_matrix_multiply(svg_style_matrix(s,vp,*bounds),placement);
    if(r->record && status==ASTER_OK){
        SvgSceneNode *record=&r->record->nodes[r->current];record->group=m;
        if(is_use){record->use_x=placement.e;record->use_y=placement.f;}
        bool fill=css_computed_keyword(s,CSS_TRANSFORM_BOX,"fill-box") || css_computed_keyword(s,CSS_TRANSFORM_BOX,"content-box");
        record->reference_width=fill?bounds->width:vp.width;record->reference_height=fill?bounds->height:vp.height;
        svg_scene_finish(r->record,r->current,container || nested || is_use?NULL:&geometry);
    }
    if(r->cached)m=r->cached->nodes[r->current].group;
    if(status==ASTER_OK && r->draw)status=r->draw->transform(draw,m);
    if(status==ASTER_OK && r->draw)status=r->draw->opacity(draw,s->values[CSS_OPACITY].data.number);
    if(!r->cached)svg_geometry_free(&geometry);r->current=saved_current;r->parent=saved_parent;
    *bounds=svg_bounds_transform(*bounds,m);return status;
}
static AsterStatus element(Render *r,AsterNode *n,const CssComputed *parent_style,const CssComputed *override,Viewport vp,AsterDrawNode *parent,unsigned depth,SvgBounds *bounds)
{
    if(++r->visited>65536 || depth>120)return ASTER_LIMIT;
    bool symbol=r->instance && r->instance->root==n && svg_element(n,"symbol");
    if(n->type!=ASTER_NODE_ELEMENT || n->ns!=ASTER_NS_SVG || (svg_definition(n) && !symbol && r->query_target!=n))return ASTER_OK;
    CssComputed *owned=NULL;const CssComputed *s=NULL;AsterStatus status;
    if(n==r->query_target && !r->instance && r->query_style){s=r->query_style;status=ASTER_OK;}
    else if(r->detached){status=svg_query_style(r->styles,n,r->instance,parent_style,r->root_style,&owned);s=owned;}
    else if(r->instance){status=svg_instance_style(r->styles,n,r->instance,parent_style,&owned);s=owned;}
    else status=css_document_style_get(r->styles,n,&s);
    Ancestor ancestor={n,r->ancestor};r->ancestor=&ancestor;
    if(status==ASTER_OK)status=styled_element(r,n,s,override,vp,parent,depth,bounds);
    r->ancestor=ancestor.parent;css_computed_destroy(owned);return status;
}
static AsterStatus children(Render *r,AsterNode *parent,const CssComputed *parent_style,Viewport vp,AsterDrawNode *target,unsigned depth,SvgBounds *bounds)
{
    for(AsterNode *n=parent->first;n;n=n->next){SvgBounds b={0};AsterStatus status=element(r,n,parent_style,NULL,vp,target,depth,&b);
        if(status!=ASTER_OK)return status;*bounds=svg_bounds_union(*bounds,b);}
    return ASTER_OK;
}
AsterStatus svg_walk_traverse(Render *r,AsterNode *root,double w,double h,AsterDrawNode *parent)
{
    if(!r->styles || !svg_element(root,"svg"))return ASTER_INVALID;
    r->owner=root->document->owner;const CssComputed *s;AsterStatus status=css_document_style_get(r->styles,root,&s);if(status!=ASTER_OK)return status;
    r->root_style=s;
    for(AsterNode *n=root->document->root->first;n;n=n->next)if(n->type==ASTER_NODE_ELEMENT){status=css_document_style_get(r->styles,n,&r->root_style);break;}
    SvgBounds bounds={0};Ancestor ancestor={root,NULL};r->ancestor=&ancestor;r->references.document=root->document;
    if(status==ASTER_OK)status=begin_record(r,root);
    if(status==ASTER_OK)hit_style(r,s,(Viewport){w,h});
#if XML_ENABLE
    if(r->image && css_computed_keyword(s,CSS_DISPLAY,"none"))return ASTER_OK;
    AsterDrawNode *content=parent;
    if(status==ASTER_OK && r->image)status=group(r,parent,&content);
    if(status==ASTER_OK)status=viewport(r,root,s,w,h,content,0,&bounds);
    if(status==ASTER_OK && r->image)status=r->draw->transform(content,svg_style_matrix(s,(Viewport){w,h},bounds));
    if(status==ASTER_OK && r->image)status=r->draw->opacity(content,s->values[CSS_OPACITY].data.number);
#else
    if(status==ASTER_OK)status=viewport(r,root,s,w,h,parent,0,&bounds);
#endif
    if(status==ASTER_OK && r->record)svg_scene_finish(r->record,r->current,NULL);
    svg_references_destroy(&r->references);r->ancestor=NULL;return status;
}
AsterStatus svg_measure(CssDocumentStyle *styles,AsterNode *root,double w,double h,double cw,double ch,SvgReferenceVisitor visitor,void *context)
{
    if(!visitor)return ASTER_INVALID;
    Render r={.styles=styles,.css_width=cw,.css_height=ch,.reference=visitor,.context=context};return svg_walk_traverse(&r,root,w,h,NULL);
}
AsterStatus svg_scene_measure(SvgScene *scene,uint32_t index,CssDocumentStyle *styles,AsterNode *root,double w,double h,double cw,double ch,SvgReferenceVisitor visitor,void *context)
{
    if(!scene || !visitor)return ASTER_INVALID;uint32_t first=(uint32_t)scene->count;
    Render r={.styles=styles,.css_width=cw,.css_height=ch,.reference=visitor,.context=context,.record=scene,
        .parent=UINT32_MAX,.current=UINT32_MAX,.view_index=index};
    AsterStatus status=svg_walk_traverse(&r,root,w,h,NULL);if(status==ASTER_OK)svg_scene_matrices(scene,first);return status;
}
AsterStatus svg_object_geometry(CssDocumentStyle *styles,AsterNode *node,double cw,double ch,SvgViewportVisitor visitor,void *context,size_t *work,SvgObjectGeometry *out)
{
    *out=(SvgObjectGeometry){.local=SVG_IDENTITY,.viewport=SVG_IDENTITY};SvgQueryContext query;
    AsterStatus status=svg_query_begin(styles,node,cw,ch,visitor,context,&query);
    if(status!=ASTER_OK){svg_query_end(&query);return status;}
    SvgScene scene={.owner=node->document->owner};
    Render r={.owner=scene.owner,.styles=styles,.root_style=query.geometry.root_style,.css_width=cw,.css_height=ch,
        .record=&scene,.current=UINT32_MAX,.parent=UINT32_MAX,.query_target=node,.query_style=query.style,
        .detached=query.detached,.visited=work?*work:0};
    r.references.document=node->document;SvgBounds ink={0};
    if(status==ASTER_OK)status=element(&r,node,query.parent,NULL,query.viewport,NULL,0,&ink);
    if(status==ASTER_OK && scene.count){out->bounds=scene.nodes[0].bounds;
        out->local=svg_scene_local_matrix(&scene.nodes[0]);out->viewport=scene.nodes[0].viewport;}
    if(work)*work=r.visited;
    svg_references_destroy(&r.references);svg_scene_free(&scene);svg_query_end(&query);return status;
}

AsterStatus svg_object_bounds(CssDocumentStyle *styles,AsterNode *node,double cw,double ch,SvgViewportVisitor visitor,void *context,SvgBounds *out)
{
    SvgObjectGeometry geometry;AsterStatus status=svg_object_geometry(styles,node,cw,ch,visitor,context,NULL,&geometry);
    *out=geometry.bounds;return status==ASTER_NOT_FOUND?ASTER_OK:status;
}
