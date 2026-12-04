/* Aster | Local paint invalidation across display-list rebuilds | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "layer_content.h"
#include <math.h>

/* Signatures describe actual paint, including ordered ancestors and clips.
 * A rebuilt text image or path can be compared without keeping its old scene. */
static uint64_t bytes(uint64_t h,const void *p,size_t size)
{
    const unsigned char *s=p;
    while(size>=4){uint32_t w;memcpy(&w,s,4);h=(h^w)*UINT64_C(1099511628211);s+=4;size-=4;}
    while(size--){h=(h^*s++)*UINT64_C(1099511628211);}
    return h;
}
#define MIX(h,x) bytes(h,&(x),sizeof(x))
static uint64_t path_key(uint64_t h,const AsterPath *p)
{
    if(!p)return h;
    h=MIX(h,p->count);
    for(size_t i=0;i<p->count;i++){
        const AsterPathCommand *c=p->commands+i;
        h=MIX(h,c->op);
        size_t n=c->op==ASTER_CLOSE?0:c->op==ASTER_CUBIC?6:2;
        h=bytes(h,c->p,n*sizeof(*c->p));
    }
    return h;
}
static uint64_t brush_key(uint64_t h,const AsterBrush *b)
{
    h=MIX(h,b->kind);if(b->kind==ASTER_BRUSH_NONE)return h;
    h=MIX(h,b->color);if(b->kind==ASTER_BRUSH_SOLID)return h;
    h=bytes(h,&b->x1,5*sizeof(float));h=MIX(h,b->stop_count);
    h=bytes(h,b->stops,b->stop_count*sizeof(*b->stops));
    return b->gradient?MIX(h,*b->gradient):h;
}
static uint64_t style_key(uint64_t h,const AsterPathStyle *s)
{
    h=brush_key(brush_key(h,&s->fill),&s->stroke);
    h=MIX(h,s->rule);h=MIX(h,s->stroke_width);h=MIX(h,s->miter_limit);h=MIX(h,s->cap);h=MIX(h,s->join);
    if(s->dash){h=MIX(h,s->dash->offset);h=bytes(h,s->dash->lengths,s->dash->count*sizeof(double));}
    return h;
}
static uint64_t image_key(uint64_t h,AsterImage *i)
{
    if(i->layer_hash_revision!=i->revision || !i->layer_hash_valid){
        i->layer_hash=bytes(1,i->pixels,(size_t)i->width*i->height*4);
        i->layer_hash_revision=i->revision;i->layer_hash_valid=true;
    }
    h=MIX(h,i->width);h=MIX(h,i->height);return MIX(h,i->layer_hash);
}
static bool collect(AsterDrawNode *n,CssAffine parent,uint64_t h,LayerMark *marks,size_t *used,size_t *isolation,unsigned depth)
{
    if(depth>256 || n->clip_region || n->mask_source)return false;
    AsterTransform t=n->transform;CssAffine m=css_affine_multiply(parent,(CssAffine){t.a,t.b,t.c,t.d,t.e,t.f});
    h=MIX(h,n->kind);h=MIX(h,n->opacity);h=MIX(h,t);
    if(n->clip){h=MIX(h,n->clip_rule);h=path_key(h,n->clip);}
    if(n->kind==ASTER_NODE_GROUP){
        /* Identical translucent groups can overlap. Moving a child between
         * them changes blending even when both inherited opacities match. */
        if(n->opacity<255){++*isolation;h=MIX(h,*isolation);}
        for(AsterDrawNode *child=n->first;child;child=child->next)
            if(!collect(child,m,h,marks,used,isolation,depth+1))return false;
        return true;
    }
    if(n->path)h=path_key(h,n->path);
    if(n->kind==ASTER_NODE_RASTER){
        if(n->raster->sample!=view_background_sample)return false;
        const ViewBackgroundSample *s=n->raster->context;
        if(!s->version || !s->gradient.count || s->bitmap)return false;
        h=MIX(h,s->version);h=MIX(h,s->map);h=MIX(h,n->style.rule);
    }else if(n->kind==ASTER_NODE_IMAGE){
        h=image_key(h,n->image);h=MIX(h,n->image_sampling);
    }else h=style_key(h,&n->style);
    AsterBounds b=aster_node_local_bounds(n);
    AsterRect rect={0};
    if(b.valid)rect=view_matrix_rect(m,(AsterRect){b.x1,b.y1,b.x2-b.x1,b.y2-b.y1});
    marks[(*used)++]=(LayerMark){h,rect};
    return true;
}
static bool equal(const LayerMark *a,const LayerMark *b)
{return a->signature==b->signature && !memcmp(&a->bounds,&b->bounds,sizeof(AsterRect));}
static void damage(LayerChanges *changes,AsterRect r)
{
    if(r.width<=0 || r.height<=0)return;
    /* Merge touching ink. Keep distant edits separate until the bounded list fills. */
    for(unsigned i=0;i<changes->count;i++){
        AsterRect s=changes->rects[i];
        if((s.x>r.x+r.width || r.x>s.x+s.width || s.y>r.y+r.height || r.y>s.y+s.height) &&
           (changes->count<8 || i+1!=changes->count))continue;
        double x=fmin(r.x,s.x),y=fmin(r.y,s.y);
        changes->rects[i]=(AsterRect){x,y,fmax(r.x+r.width,s.x+s.width)-x,fmax(r.y+r.height,s.y+s.height)-y};return;
    }
    changes->rects[changes->count++]=r;
}
bool view_layer_changes(AsterView *v,AsterDrawNode *root,LayerContent *content,LayerChanges *changes)
{
    size_t count=0;uint64_t revision=v->graphics->path_epoch;
    for(AsterDrawNode *n=root->first;n;){
        revision+=n->revision;
        if(n->image)revision+=n->image->revision;
        if(n->kind!=ASTER_NODE_GROUP)++count;
        if(n->first){n=n->first;continue;}
        while(n!=root && !n->next)n=n->parent;
        if(n==root)break;
        n=n->next;
    }
    if(content->generation==v->paint_generation && content->marks && revision==content->revision &&
       content->count==count)return true;
    if(!count || count>SIZE_MAX/sizeof(LayerMark))return false;
    LayerMark *next=aster_allocate(v->owner,count*sizeof(*next));if(!next)return false;
    size_t used=0,isolation=0;
    for(AsterDrawNode *n=root->first;n;n=n->next)
        if(!collect(n,CSS_AFFINE_IDENTITY,1,next,&used,&isolation,0)){aster_free(v->owner,next);return false;}
    size_t begin=0,old_end=content->count,end=count;
    while(begin<old_end && begin<end && equal(content->marks+begin,next+begin))++begin;
    while(begin<old_end && begin<end && equal(content->marks+old_end-1,next+end-1)){--old_end;--end;}
    for(size_t i=begin;i<old_end || i<end;i++){
        if(i<old_end && i<end && equal(content->marks+i,next+i))continue;
        if(i<old_end)damage(changes,content->marks[i].bounds);
        if(i<end)damage(changes,next[i].bounds);
    }
    aster_free(v->owner,content->marks);*content=(LayerContent){next,count,v->paint_generation,revision};
    return true;
}
