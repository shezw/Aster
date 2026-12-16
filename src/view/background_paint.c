/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "background_paint.h"
#include "background_sample.h"
#if SVG_ENABLE && XML_ENABLE
#include "background_vector.h"
#endif
#include <math.h>
typedef struct ViewBackgroundDraw {
    struct ViewBackgroundDraw *next;
    ViewBackgroundSample source;
    CssGradient *gradient;
    AsterDrawNode *draw,*tile,*gradient_draw;
    double gradient_x,gradient_y;
    uint32_t node;
    double origin[2];
    float current[4];
    bool canvas,fixed,vector,native_color,dynamic_gradient;
} ViewBackgroundDraw;
static CssBackgroundItem item(const CssComputed *s,CssProperty property,size_t layer)
{
    const CssBackgroundList *list=view_background_list(s,property);
    if(list && list->count)return list->items[layer%list->count];
    CssBackgroundItem out={0};
    if(css_layer_grammar(property)==CSS_BACKGROUND_SIZE)out.size.automatic[0]=out.size.automatic[1]=true;
    else if(property==CSS_BACKGROUND_ORIGIN)out.keyword=CSS_BACKGROUND_PADDING_BOX;
    return out;
}
static size_t layers(const CssComputed *s)
{const CssBackgroundList *list=view_background_list(s,CSS_BACKGROUND_IMAGE);return list&&list->images?list->images->count:1;}
bool view_background_border_clip(const CssComputed *s)
{size_t layer=layers(s)-1;return item(s,CSS_BACKGROUND_CLIP,layer).keyword==CSS_BACKGROUND_BORDER_BOX &&
    item(s,CSS_BACKGROUND_ATTACHMENT,layer).keyword!=CSS_BACKGROUND_LOCAL;}
static AsterRect area(const ViewNode *n,uint8_t box,double inset[4])
{
    for(unsigned side=0;side<4;++side)inset[side]=box==CSS_BACKGROUND_BORDER_BOX?0:n->box.border[side]+(box==CSS_BACKGROUND_CONTENT_BOX?(double)n->box.scrollbar[side]+n->box.padding[side]:0);
    return (AsterRect){n->x+inset[VIEW_LEFT],n->y+inset[VIEW_TOP],
        fmax(0,view_box_border_width(&n->box)-inset[VIEW_LEFT]-inset[VIEW_RIGHT]),
        fmax(0,view_box_border_height(&n->box)-inset[VIEW_TOP]-inset[VIEW_BOTTOM])};
}
static AsterStatus shape(AsterView *v,const ViewNode *n,double radius[4][2],uint8_t box,bool canvas,AsterPath **out)
{
    double inset[4],r[4][2];AsterRect rect=area(n,box,inset);
    if(canvas){rect=(AsterRect){0,0,v->width,v->height};memset(r,0,sizeof(r));}
    else {const unsigned h[]={VIEW_LEFT,VIEW_RIGHT,VIEW_RIGHT,VIEW_LEFT},y[]={VIEW_TOP,VIEW_TOP,VIEW_BOTTOM,VIEW_BOTTOM};
        for(unsigned i=0;i<4;++i){r[i][0]=fmax(0,radius[i][0]-inset[h[i]]);r[i][1]=fmax(0,radius[i][1]-inset[y[i]]);}}
    if(rect.width<=0 || rect.height<=0)return aster_path_create(v->graphics,out);
    AsterPathCommand commands[10];size_t count=view_round_rect(commands,rect.x,rect.y,rect.width,rect.height,r);
    AsterStatus status=aster_path_create(v->graphics,out);return status==ASTER_OK?aster_path_set(*out,commands,count):status;
}
static bool transformed(const AsterView *v,uint32_t index)
{for(uint32_t i=index;i && i!=UINT32_MAX;i=v->nodes[i].parent)if(v->nodes[i].transform)return true;return false;}
static bool ancestor_scrollable(const AsterView *v,uint32_t index,unsigned axis)
{for(uint32_t i=v->nodes[index].parent;i!=UINT32_MAX;i=v->nodes[i].parent)if(view_user_scrollable(v,i,axis))return true;return false;}
static AsterStatus placement(AsterView *v,const ViewNode *n,uint32_t index,AsterDrawNode **parent,double radius[4][2],bool canvas,size_t layer,ViewNode *box,uint8_t *clip,bool *scrolling)
{
    const CssComputed *style=v->nodes[index].style;*box=*n;*clip=item(style,CSS_BACKGROUND_CLIP,layer).keyword;*scrolling=false;
    AsterRect scroll;
    if(canvas || item(style,CSS_BACKGROUND_ATTACHMENT,layer).keyword!=CSS_BACKGROUND_LOCAL || !view_scroll_area(v,index,&scroll))return ASTER_OK;
    /* The stationary scrollport clips a background attached to the scrolling
     * padding area. Content clipping moves too, including its start/end padding. */
    bool rounded=false;for(unsigned i=0;i<4;++i)rounded|=radius[i][0]>0 && radius[i][1]>0;
    /* Rounded background-clip remains a stationary corner clip; the local
     * painting rectangle below it still scrolls. This also applies when
     * shrinking to content-box makes the inner corner radius zero. */
    uint8_t stationary=rounded && *clip==CSS_BACKGROUND_CONTENT_BOX?CSS_BACKGROUND_CONTENT_BOX:CSS_BACKGROUND_PADDING_BOX;
    AsterDrawNode *outer=NULL,*moving=NULL;AsterPath *p=NULL;AsterStatus status=shape(v,n,radius,stationary,false,&p);
    if(status==ASTER_OK)status=aster_draw_group(v->graphics,&outer);
    if(status==ASTER_OK)status=aster_draw_append(*parent,outer);
    if(status==ASTER_OK)status=aster_draw_clip(outer,p,ASTER_FILL_NONZERO);
    if(status==ASTER_OK)status=aster_draw_group(v->graphics,&moving);
    if(status==ASTER_OK)status=aster_draw_append(outer,moving);
    if(status==ASTER_OK)status=view_paint_bind_scroll(v,moving,index);
    if(status!=ASTER_OK)return status;*parent=moving;*scrolling=true;
    memset(box->box.scrollbar,0,sizeof(box->box.scrollbar));
    box->x=scroll.x-n->box.border[VIEW_LEFT];box->y=scroll.y-n->box.border[VIEW_TOP];
    box->box.content_width=fmax(0,scroll.width-n->box.padding[VIEW_LEFT]-n->box.padding[VIEW_RIGHT]);
    box->box.content_height=fmax(0,scroll.height-n->box.padding[VIEW_TOP]-n->box.padding[VIEW_BOTTOM]);
    if(*clip==CSS_BACKGROUND_BORDER_BOX)*clip=CSS_BACKGROUND_PADDING_BOX;
    return ASTER_OK;
}
static CssAffine mapping(AsterView *v,const ViewBackgroundDraw *r)
{
    CssAffine m=CSS_AFFINE_IDENTITY;
    if(r->fixed){if(!r->canvas)m=view_client_matrix(v,r->node);}
    else {m.e=-r->origin[0];m.f=-r->origin[1];
        /* Canvas backgrounds use the root box but ignore root/body transforms.
         * Their scroll attachment follows the document scrolling area. */
        if(r->canvas){double x,y;view_scroll_offset(v,0,&x,&y);m.e+=x;m.f+=y;}}
    return m;
}
static void release(AsterView *v,ViewBackgroundDraw *r)
{css_gradient_used_clear(&r->source.gradient);css_gradient_release(r->gradient);aster_bitmap_release(r->source.bitmap);aster_vector_texture_destroy(r->source.vector);aster_free(v->owner,r);}
void view_background_clear(AsterView *v)
{while(v->background_draws){ViewBackgroundDraw *r=v->background_draws;v->background_draws=r->next;release(v,r);}}
void view_background_unlink_range(AsterView *v,uint32_t first,uint32_t end)
{
    ViewBackgroundDraw **link=&v->background_draws;
    while(*link){
        ViewBackgroundDraw *r=*link;
        if(r->node>=first && r->node<end){*link=r->next;release(v,r);}
        else link=&r->next;
    }
}
void view_background_remap_nodes(AsterView *v,uint32_t pos,int32_t delta)
{
    for(ViewBackgroundDraw *r=v->background_draws;r;r=r->next)if(r->node>=pos)r->node=(uint32_t)((int32_t)r->node+delta);
}
static AsterStatus gradient_style(AsterGraphics *,AsterPath *,const CssGradientUsed *,double,double,AsterDrawNode **,bool);
static AsterColor stop_color(const float c[4]);
static bool ordinary_stops(const CssGradientUsed *g);
AsterStatus view_background_tile_map(AsterDrawNode *draw,const CssBackgroundGeometry *geometry,CssAffine map)
{
    CssAffine inverse;
    if(!css_affine_inverse(map,&inverse))return aster_draw_transform(draw,(AsterTransform){0});
    CssAffine tile=CSS_AFFINE_IDENTITY;tile.e=geometry->origin[0];tile.f=geometry->origin[1];
    CssAffine m=css_affine_multiply(inverse,tile);
    return aster_draw_transform(draw,(AsterTransform){m.a,m.b,m.c,m.d,m.e,m.f});
}
AsterStatus view_background_motion(AsterView *v)
{
    uint8_t handled_grad=0;
    for(ViewBackgroundDraw *r=v->background_draws;r;r=r->next){CssAffine map=mapping(v,r);bool changed=memcmp(&map,&r->source.map,sizeof(map))!=0;
        r->source.map=map;
        const float *current=css_used_rgba(&v->nodes[r->node].style->values[CSS_COLOR], (float[4]){0});
        bool replaced_grad=false;
        if(r->dynamic_gradient && r->gradient_draw){
            const CssBackgroundList *list=view_background_list(v->nodes[r->node].style,CSS_BACKGROUND_IMAGE);
            CssGradient *ng=(list && list->images && list->count==1 && !list->images->items[0].has_url) ? list->images->items[0].gradient : NULL;
            if(!ng){v->paint_dirty=true;continue;}
            for(unsigned k=0;k<v->bg_grad_count;++k)if(v->bg_grad_nodes[k]==r->node)handled_grad|=(uint8_t)(1u<<k);
            if(ng!=r->gradient){
                CssGradientUsed next_used={0};
                AsterStatus status=css_gradient_resolve(ng,r->source.geometry.size[0],r->source.geometry.size[1],current,&next_used);
                if(status!=ASTER_OK)return status;
                if(!next_used.conic && !next_used.repeating && ordinary_stops(&next_used)){
                    css_gradient_used_clear(&r->source.gradient);
                    r->source.gradient=next_used;
                    css_gradient_retain(ng);
                    css_gradient_release(r->gradient);
                    r->gradient=ng;
                    memcpy(r->current,current,sizeof(r->current));
                    status=gradient_style(v->graphics,NULL,&r->source.gradient,r->gradient_x,r->gradient_y,&r->gradient_draw,true);
                    if(status!=ASTER_OK)return status;
                    replaced_grad=true;
                }else{
                    css_gradient_used_clear(&next_used);
                    v->paint_dirty=true;
                    continue;
                }
            }
        }
        if(!replaced_grad && r->gradient && memcmp(current,r->current,sizeof(r->current))){
            bool uses_cc=false;
            for(size_t i=0;i<r->gradient->count;++i)if(r->gradient->stops[i].current_color){uses_cc=true;break;}
            if(!uses_cc){
                memcpy(r->current,current,sizeof(r->current));
            }else{
                css_gradient_current_color(r->gradient,current,&r->source.gradient);
                if(r->source.gradient.conic){
                    v->paint_dirty=true;
                    memcpy(r->current,current,sizeof(r->current));
                    continue;
                }
                if(r->source.vector && r->gradient_draw){
                    AsterGraphics *scene=aster_vector_texture_scene(r->source.vector);
                    AsterStatus status=gradient_style(scene,NULL,&r->source.gradient,0,0,&r->gradient_draw,true);
                    if(status!=ASTER_OK)return status;
                    aster_vector_texture_invalidate(r->source.vector);
                    if(v->nodes[r->node].style->animation_active&4)r->source.version=0;
                    else if(r->source.compositor)view_compositor_source(&v->compositor,&r->source,r->gradient,current);
                    changed=true;
                }else if(r->native_color){
                    AsterPathStyle style={.fill={.kind=ASTER_BRUSH_SOLID,.color=stop_color(r->source.gradient.stops[0].color)}};
                    AsterStatus status=aster_draw_style(r->draw,&style);
                    if(status!=ASTER_OK)return status;
                }else if(r->gradient_draw){
                    AsterStatus status=gradient_style(v->graphics,NULL,&r->source.gradient,r->gradient_x,r->gradient_y,&r->gradient_draw,true);
                    if(status!=ASTER_OK)return status;
                }else{
                    if(v->nodes[r->node].style->animation_active&4)r->source.version=0;
                    else if(r->source.version)view_compositor_source(&v->compositor,&r->source,r->gradient,current);
                    changed=true;
                }
                memcpy(r->current,current,sizeof(r->current));
            }
        }
        if(changed){AsterStatus status;
#if SVG_ENABLE && XML_ENABLE
            if(r->vector)status=view_background_tile_map(r->draw,&r->source.geometry,map);
            else
#endif
            if(r->tile)status=view_background_tile_map(r->tile,&r->source.geometry,map);
            else {AsterRasterSource source={&r->source,view_background_sample};status=aster_draw_raster_update(r->draw,&source);}
            if(status!=ASTER_OK)return status;}
    }
    if(v->bg_grad_count){
        for(unsigned k=0;k<v->bg_grad_count;++k)if(!(handled_grad&(1u<<k))){v->paint_dirty=true;break;}
        v->bg_grad_count=0;
    }
    return ASTER_OK;
}
/* CSS placement is in positioning-area coordinates. Only submit a single
 * native source when its tile covers the entire painting clip. This also
 * covers the common implicit background-repeat with a box-sized image. */
static bool single_tile(const ViewBackgroundDraw *r,AsterRect clip,double *x,double *y)
{
    if(r->fixed || r->canvas)return false;
    const CssBackgroundGeometry *g=&r->source.geometry;
    double offset[2]={clip.x,clip.y},extent[2]={clip.width,clip.height};
    double start[2];
    for(unsigned axis=0;axis<2;axis++){
        start[axis]=r->origin[axis]+g->origin[axis];
        if(g->repeat[axis] && g->step[axis]>0)
            start[axis]+=floor((offset[axis]-start[axis])/g->step[axis])*g->step[axis];
        if(offset[axis]<start[axis] || offset[axis]+extent[axis]>start[axis]+g->size[axis])return false;
    }
    *x=start[0];*y=start[1];return true;
}
static uint8_t component(double value)
{return (uint8_t)lround(255*fmin(1,fmax(0,value)));}
static AsterColor stop_color(const float c[4])
{
    if(c[3]==0)return (AsterColor){0};
    return (AsterColor){component(c[0]/c[3]),component(c[1]/c[3]),component(c[2]/c[3]),component(c[3])};
}
/* Compute CSS color stops once, then let the vendor interpolate and
 * rasterize the native brush. CSS interpolation hints and missing color
 * components belong to the style layer. */
static size_t subdivisions(const CssGradientUsed *g,size_t i)
{
    const CssGradientUsedStop *a=g->stops+i,*b=a+1;
    if(b->position<=a->position)return 1;
    bool alpha_curve=a->color[3]!=b->color[3] && a->color[3]>0 && b->color[3]>0;
    return g->pairs || a->exponent!=1 || alpha_curve?64:1;
}
static AsterStatus conic_draw(AsterGraphics *graphics,AsterPath *clip,const CssGradientUsed *g,
                              double x,double y,AsterDrawNode **out)
{
    AsterDrawNode *group=NULL;
    AsterStatus status=aster_draw_group(graphics,&group);
    if(status==ASTER_OK)status=aster_draw_clip(group,clip,ASTER_FILL_NONZERO);
    if(status!=ASTER_OK)return status;
    double cx=x+g->x,cy=y+g->y;
    double dx=fmax(fabs(g->x),fabs(g->rx-g->x)),dy=fmax(fabs(g->y),fabs(g->ry-g->y));
    double radius=fmax(8.0,hypot(dx,dy)*1.5+8.0);
    double cuts[260];size_t cut_count=0;
    cuts[cut_count++]=0.0;cuts[cut_count++]=360.0;
    double first=g->stops[0].position,last=g->stops[g->count-1].position;
    if(!g->repeating){
        for(size_t i=0;i<g->count && cut_count<258;++i){
            double p=g->stops[i].position;
            if(p>0.0 && p<360.0)cuts[cut_count++]=p;
        }
    }else if(last>first+1e-4){
        double period=last-first;
        double start_k=floor((0.0-last)/period),end_k=ceil((360.0-first)/period);
        if(end_k-start_k<=128){
            for(double k=start_k;k<=end_k && cut_count<258;k+=1.0)
                for(size_t i=0;i<g->count && cut_count<258;++i){
                    double p=k*period+g->stops[i].position;
                    if(p>0.0 && p<360.0)cuts[cut_count++]=p;
                }
        }
    }
    for(size_t i=1;i<cut_count;++i){
        double key=cuts[i];size_t j=i;
        while(j>0 && cuts[j-1]>key){cuts[j]=cuts[j-1];--j;}
        cuts[j]=key;
    }
    size_t uniq=0;
    for(size_t i=0;i<cut_count;++i)
        if(!uniq || cuts[i]-cuts[uniq-1]>1e-6)cuts[uniq++]=cuts[i];
    const double deg2rad=3.14159265358979323846/180.0;
    for(size_t i=0;i+1<uniq && status==ASTER_OK;++i){
        double a=cuts[i],b=cuts[i+1],span=b-a;
        if(span<=1e-6)continue;
        float ca[4],cb[4];
        css_gradient_sample_line(g,a+fmin(1e-5,span*.25),ca);
        css_gradient_sample_line(g,b-fmin(1e-5,span*.25),cb);
        bool flat=!g->nonlinear && fabs(ca[0]-cb[0])<1e-4f && fabs(ca[1]-cb[1])<1e-4f &&
            fabs(ca[2]-cb[2])<1e-4f && fabs(ca[3]-cb[3])<1e-4f;
        if(flat){
            AsterColor fill=stop_color(ca);
            if(!fill.a)continue;
            /* Emit one continuous convex fan polygon per constant-color sector
             * so there are zero interior antialiased seams. */
            size_t arcs=(size_t)ceil(span/45.0);
            if(arcs<1)arcs=1;
            if(arcs>10)arcs=10;
            AsterPathCommand cmds[14];
            size_t ncmd=0;
            cmds[ncmd++]=(AsterPathCommand){ASTER_MOVE,{(float)cx,(float)cy}};
            for(size_t k=0;k<=arcs;++k){
                double rad=(g->angle+a+span*(double)k/arcs)*deg2rad;
                cmds[ncmd++]=(AsterPathCommand){ASTER_LINE,{(float)(cx+radius*sin(rad)),(float)(cy-radius*cos(rad))}};
            }
            cmds[ncmd++]=(AsterPathCommand){ASTER_CLOSE,{0}};
            AsterPath *sector=NULL;AsterDrawNode *node=NULL;
            status=aster_path_create(graphics,&sector);
            if(status==ASTER_OK)status=aster_path_set(sector,cmds,ncmd);
            AsterPathStyle ws={.rule=ASTER_FILL_NONZERO,.fill={.kind=ASTER_BRUSH_SOLID,.color=fill}};
            if(status==ASTER_OK)status=aster_draw_path(graphics,sector,&ws,&node);
            if(status==ASTER_OK)status=aster_draw_append(group,node);
            continue;
        }
        size_t steps=(size_t)ceil(span/1.5);
        if(steps<1)steps=1;
        if(steps>240)steps=240;
        double step_rad=(span/steps)*deg2rad;
        for(size_t s=0;s<steps && status==ASTER_OK;++s){
            double d0=a+span*(double)s/steps,d1=a+span*(double)(s+1)/steps;
            float cm[4];css_gradient_sample_line(g,.5*(d0+d1),cm);
            AsterColor fill=stop_color(cm);
            if(!fill.a)continue;
            double r0=(g->angle+d0)*deg2rad,r1=(g->angle+d1)*deg2rad;
            if(s+1<steps)r1+=step_rad*0.5;
            AsterPathCommand cmds[4]={
                {ASTER_MOVE,{(float)cx,(float)cy}},
                {ASTER_LINE,{(float)(cx+radius*sin(r0)),(float)(cy-radius*cos(r0))}},
                {ASTER_LINE,{(float)(cx+radius*sin(r1)),(float)(cy-radius*cos(r1))}},
                {ASTER_CLOSE,{0}}
            };
            AsterPath *wedge=NULL;AsterDrawNode *node=NULL;
            status=aster_path_create(graphics,&wedge);
            if(status==ASTER_OK)status=aster_path_set(wedge,cmds,4);
            AsterPathStyle ws={.rule=ASTER_FILL_NONZERO,.fill={.kind=ASTER_BRUSH_SOLID,.color=fill}};
            if(status==ASTER_OK)status=aster_draw_path(graphics,wedge,&ws,&node);
            if(status==ASTER_OK)status=aster_draw_append(group,node);
        }
    }
    if(status!=ASTER_OK){aster_draw_destroy(group);return status;}
    *out=group;return ASTER_OK;
}
static AsterStatus gradient_style(AsterGraphics *graphics,AsterPath *path,const CssGradientUsed *g,
                                  double x,double y,AsterDrawNode **draw,bool update)
{
    AsterPathStyle style={.rule=ASTER_FILL_NONZERO};
    AsterBrush *b=&style.fill;
    size_t last_index=g->count-1;
    double first=g->stops[0].position,last=g->stops[last_index].position;
    if(g->conic){
        if(g->solid || g->uniform || (g->repeating && !(last>first))){
            b->kind=ASTER_BRUSH_SOLID;
            b->color=stop_color(g->solid?g->average:g->stops[last_index].color);
            return update?aster_draw_style(*draw,&style):aster_draw_path(graphics,path,&style,draw);
        }
        return conic_draw(graphics,path,g,x,y,draw);
    }
    if(!g->solid && !g->repeating && first==last && !(g->radial && last<=0)){
        CssGradientUsedStop stops[]={g->stops[0],g->stops[0],g->stops[last_index],g->stops[last_index]};
        /* PAD supplies the exterior. A local interval preserves stop precision
         * in the vendor color table even on a very large CSS box. */
        stops[0].position=first-1;stops[3].position=last+1;
        CssGradientUsed extended=*g;extended.stops=stops;extended.count=4;extended.pairs=NULL;
        return gradient_style(graphics,path,&extended,x,y,draw,update);
    }
    if(g->solid || !(last>first) || (g->radial && !g->repeating && last<=0)){
        b->kind=ASTER_BRUSH_SOLID;
        b->color=stop_color(g->solid?g->average:g->stops[last_index].color);
        return update?aster_draw_style(*draw,&style):aster_draw_path(graphics,path,&style,draw);
    }
    /* A radial parameter is nonnegative. Trim negative stops for a padded
     * gradient; for repeat, extend the portion crossing radius zero to one
     * full cycle using a phase-adjusted stop list below. */
    double period=last-first;
    double origin=g->radial?fmax(0,first):first;
    bool phase=g->radial && g->repeating && first<0;
    if(phase){origin=0;last=period;}
    size_t capacity=2;
    for(size_t i=0;i<last_index;i++){
        size_t n=subdivisions(g,i);
        if(capacity>SIZE_MAX/sizeof(AsterColorStop)-n)return ASTER_LIMIT;
        capacity+=n;
    }
    if(phase){if(capacity>SIZE_MAX/sizeof(AsterColorStop)/2)return ASTER_LIMIT;capacity*=2;}
    AsterColorStop local[8],*stops=local;
    if(capacity>8 && !(stops=aster_allocate(g->owner,capacity*sizeof(*stops))))return ASTER_NOMEM;
    size_t count=0;
    double base=phase?floor(-first/period)*period:0;
    if(g->radial && first<0){float c[4];css_gradient_sample_line(g,0,c);stops[count++]=(AsterColorStop){0,stop_color(c)};}
    for(unsigned cycle=0;cycle<(phase?2u:1u);cycle++)for(size_t i=0;i<=last_index;i++){
        size_t n=i==last_index?1:subdivisions(g,i);
        for(size_t j=0;j<n;j++){
            const CssGradientUsedStop *s=g->stops+i;
            double at=s->position;
            float c[4];memcpy(c,s->color,sizeof(c));
            if(j){
                at+=(g->stops[i+1].position-at)*(double)j/n;
                css_gradient_sample_line(g,at,c);
            }
            double distance=base+cycle*period+at;
            if(distance<origin || distance>last)continue;
            AsterColor color=stop_color(c);
            if(!color.a && !j){
                size_t next=i==last_index?(i?i-1:0):i+1;
                color=stop_color(g->stops[next].color);color.a=0;
            }
            stops[count++]=(AsterColorStop){(float)((distance-origin)/(last-origin)),color};
        }
    }
    if(phase && (!count || stops[count-1].offset<1))stops[count++]=(AsterColorStop){1,stops[0].color};
    b->stops=stops;b->stop_count=count;
    AsterGradientOptions options={.spread=g->repeating?ASTER_SPREAD_REPEAT:ASTER_SPREAD_PAD};
    if(g->repeating)b->gradient=&options;
    if(g->radial){
        b->kind=ASTER_BRUSH_RADIAL;b->radius=last;b->gradient=&options;
        options.has_focal=origin>0;options.focal_radius=origin;
        options.has_transform=true;
        options.transform=(AsterTransform){1,0,0,g->ry/g->rx,x+g->x,y+g->y};
    }else{
        b->kind=ASTER_BRUSH_LINEAR;
        b->x1=x+g->x+first*g->dx;b->y1=y+g->y+first*g->dy;
        b->x2=x+g->x+last*g->dx;b->y2=y+g->y+last*g->dy;
    }
    AsterStatus status=update?aster_draw_style(*draw,&style):aster_draw_path(graphics,path,&style,draw);
    if(stops!=local)aster_free(g->owner,stops);
    return status;
}
AsterStatus view_background_gradient_path(AsterGraphics *graphics,AsterPath *path,const CssGradientUsed *g,
                                          double x,double y,AsterDrawNode **out)
{return gradient_style(graphics,path,g,x,y,out,false);}

/* Resolve narrow ramps at device-pixel coverage before promoting them to a
 * gradient brush. The two renderers sample a brush once at the pixel center. */
static bool ordinary_stops(const CssGradientUsed *g)
{
    if(g->solid || g->conic)return true;
    if(g->repeating || (g->radial && (g->rx<1 || g->ry<1)))return false;
    for(size_t i=1;i<g->count;i++)if(g->stops[i].position-g->stops[i-1].position<1)return false;
    return true;
}
static AsterStatus gradient_tile(ViewBackgroundDraw *r,AsterGraphics *graphics,AsterPath *path,double x,double y,AsterDrawNode **draw)
{
    const CssGradientUsed *g=&r->source.gradient;
    AsterStatus status=view_background_gradient_path(graphics,path,g,x,y,draw);
    if(r->gradient && !g->conic && status==ASTER_OK){r->gradient_draw=*draw;r->gradient_x=x;r->gradient_y=y;}
    return status;
}
/* Render only the populated portion of a virtual tile. Narrow color ramps
 * use native supersampling before the normal image area filter. */
AsterStatus view_background_gradient_texture(AsterGraphics *graphics,ViewBackgroundSample *s,AsterDrawNode **draw,bool immutable)
{
    const CssGradientUsed *g=&s->gradient;
    double w=s->geometry.size[0],h=s->geometry.size[1];
    AsterStatus status=aster_vector_texture_create(graphics,w,h,&s->vector);
    if(status!=ASTER_OK)return status;
    AsterGraphics *scene=aster_vector_texture_scene(s->vector);
    AsterPath *p=NULL;
    status=aster_path_create(scene,&p);
    if(status==ASTER_OK)status=aster_path_round_rect(p,0,0,w,h,0);
    *draw=NULL;
    if(immutable && status==ASTER_OK && g->repeating && !g->conic)
        status=view_background_bands(scene,p,g,(AsterRect){0,0,w,h},draw);
    if(status==ASTER_OK && !*draw)status=view_background_gradient_path(scene,p,g,0,0,draw);
    if(status==ASTER_OK)status=aster_draw_append(aster_graphics_root(scene),*draw);
    /* A one-dimensional hard edge stays discontinuous under a rotated
     * footprint. Keep its phase precision along the varying axis. */
    unsigned density=1;
    if(!ordinary_stops(g))
        density=!g->radial && (g->dx==0 || g->dy==0)?512:32;
    s->gradient_samples[0]=g->conic?1:(g->radial || g->dx!=0?density:1);
    s->gradient_samples[1]=g->conic?1:(g->radial || g->dy!=0?density:1);
    return status;
}
static AsterStatus bitmap_picture(AsterGraphics *graphics,AsterPath *clip,AsterBitmap *bitmap,
                                  AsterRect tile,AsterDrawNode **out)
{
    AsterImage *image=NULL;AsterDrawNode *picture=NULL;
    AsterImageSize size=aster_bitmap_size(bitmap);
    AsterStatus result=aster_draw_group(graphics,out);
    if(result==ASTER_OK)result=aster_draw_clip(*out,clip,ASTER_FILL_NONZERO);
    if(result==ASTER_OK)result=aster_image_from_bitmap(graphics,bitmap,&image);
    if(result==ASTER_OK)result=aster_draw_image(graphics,image,&picture);
    if(result==ASTER_OK)result=aster_draw_transform(picture,(AsterTransform){tile.width/size.width,0,0,tile.height/size.height,tile.x,tile.y});
    if(result==ASTER_OK)result=aster_draw_append(*out,picture);
    return result;
}
static AsterStatus image(AsterView *v,const ViewNode *n,uint32_t index,AsterDrawNode *parent,double radius[4][2],bool canvas,size_t layer,const CssBackgroundImages *images)
{
    const CssBackgroundImage *im=images->items+layer;DomImageAsset *asset=im->has_url?view_background_resource(v,images,layer):NULL;
    AsterBitmap *bitmap=dom_image_asset_bitmap(asset);
#if SVG_ENABLE && XML_ENABLE
    AsterDocument *vector=dom_image_asset_vector(asset);
    /* A referenced SVG mask element has its own coordinate and luminance
     * rules. Do not substitute the containing SVG image for that element. */
    if(images->mask_source && vector && vector->fragment.length)return ASTER_OK;
#else
    bool vector=false;
#endif
    if(!im->gradient && !bitmap && !vector)return ASTER_OK;
    const CssComputed *style=v->nodes[index].style;
    bool mask=images->mask_source;
    uint8_t attachment=mask?CSS_BACKGROUND_SCROLL:item(style,CSS_BACKGROUND_ATTACHMENT,layer).keyword;
    uint8_t clip;bool scrolling=false;ViewNode positioned;
    AsterStatus status=ASTER_OK;
    if(mask)clip=item(style,CSS_MASK_CLIP,layer).keyword;
    else{
        status=placement(v,n,index,&parent,radius,canvas,layer,&positioned,&clip,&scrolling);
        if(status!=ASTER_OK)return status;
        n=&positioned;
    }
    bool fixed=attachment==CSS_BACKGROUND_FIXED && (canvas || !transformed(v,index));
    double insets[4];AsterRect origin=fixed?(AsterRect){0,0,v->width,v->height}:area(n,item(style,mask?CSS_MASK_ORIGIN:CSS_BACKGROUND_ORIGIN,layer).keyword,insets);
    CssBackgroundItem size=item(style,mask?CSS_MASK_SIZE:CSS_BACKGROUND_SIZE,layer);
    CssBackgroundItem position=item(style,mask?CSS_MASK_POSITION:CSS_BACKGROUND_POSITION,layer);
    CssBackgroundItem repeat=item(style,mask?CSS_MASK_REPEAT:CSS_BACKGROUND_REPEAT,layer);
    AsterImageSize natural=aster_bitmap_natural_size(bitmap);CssImageDimensions dimensions=bitmap?(CssImageDimensions){natural.width,natural.height,(double)natural.width/natural.height}:(CssImageDimensions){NAN,NAN,NAN};
#if SVG_ENABLE && XML_ENABLE
    if(vector){status=view_background_vector_dimensions(v,images,layer,&dimensions);if(status!=ASTER_OK)return status;}
#endif
    CssBackgroundGeometry geometry;status=css_background_geometry(&size.size,&position.position,repeat.repeat,dimensions,origin.width,origin.height,&geometry);
    if(status!=ASTER_OK || !geometry.size[0] || !geometry.size[1])return status;
    if(bitmap && asset){
        double need_wd=ceil(geometry.size[0]*v->pixel_ratio),need_hd=ceil(geometry.size[1]*v->pixel_ratio);
        uint32_t need_w=need_wd>0?(need_wd>UINT32_MAX?UINT32_MAX:(uint32_t)need_wd):1u;
        uint32_t need_h=need_hd>0?(need_hd>UINT32_MAX?UINT32_MAX:(uint32_t)need_hd):1u;
        AsterBitmap *upgraded=dom_image_asset_ensure_resolution(asset,need_w,need_h);
        if(upgraded)bitmap=upgraded;
    }
    ViewBackgroundDraw *r=aster_allocate(v->owner,sizeof(*r));if(!r)return ASTER_NOMEM;
    *r=(ViewBackgroundDraw){.node=index,.origin={origin.x,origin.y},.canvas=canvas,.fixed=fixed,.vector=!!vector};r->source.geometry=geometry;
    if(bitmap){status=aster_bitmap_retain(bitmap);if(status==ASTER_OK)r->source.bitmap=bitmap;}
    else if(im->gradient){for(size_t i=0;i<im->gradient->count;++i)if(im->gradient->stops[i].current_color){r->gradient=im->gradient;css_gradient_retain(r->gradient);break;}
        memcpy(r->current,css_used_rgba(&style->values[CSS_COLOR], (float[4]){0}),sizeof(r->current));
        status=css_gradient_resolve(im->gradient,geometry.size[0],geometry.size[1],r->current,&r->source.gradient);}
    if(status!=ASTER_OK){release(v,r);return status;}
    /* Keep context alive even if graph submission fails part way through. */
    r->next=v->background_draws;v->background_draws=r;r->source.map=mapping(v,r);
    double square[4][2]={{0}};AsterPath *path=NULL;status=shape(v,n,scrolling?square:radius,clip,canvas,&path);
#if SVG_ENABLE && XML_ENABLE
    if(vector){
        if(!geometry.repeat[0] && !geometry.repeat[1])return status==ASTER_OK?view_background_vector(v,vector,path,parent,&geometry,r->source.map,&r->draw):status;
        r->vector=false; /* Repeated vectors use the common procedural fill. */
        if(status==ASTER_OK)status=view_background_vector_texture(v,vector,&geometry,&r->source.vector);
    }
#endif
    double tile_x=0,tile_y=0;
    bool finite=!geometry.repeat[0] && !geometry.repeat[1];
    bool covers=single_tile(r,area(n,clip,insets),&tile_x,&tile_y);
    bool solid_color=r->gradient!=NULL;
    if(r->gradient)for(size_t i=0;i<r->gradient->count;i++)
        if(!r->gradient->stops[i].hint && !r->gradient->stops[i].current_color)solid_color=false;
    if(status==ASTER_OK && covers && im->gradient && !r->gradient && !r->source.gradient.conic){
        AsterRect box={tile_x,tile_y,geometry.size[0],geometry.size[1]};
        status=view_background_bands(v->graphics,path,&r->source.gradient,box,&r->draw);
        if(status!=ASTER_OK)return status;
        if(r->draw){
            status=aster_draw_append(parent,r->draw);
            v->background_draws=r->next;release(v,r);
            return status;
        }
    }
    bool brush=im->gradient && (solid_color || ordinary_stops(&r->source.gradient));
    /* Use the texture span path for bitmaps in alpha surfaces. ThorVG's raw
     * picture path emits no coverage on its single-channel mask target. */
    bool picture=bitmap && !mask && finite && geometry.size[0]>=natural.width && geometry.size[1]>=natural.height;
    if(status==ASTER_OK && (covers || finite) && (brush || picture)){
        AsterDrawNode *target=parent;
        if(!covers){
            AsterDrawNode *clipped=NULL;
            status=aster_draw_group(v->graphics,&clipped);
            if(status==ASTER_OK)status=aster_draw_append(parent,clipped);
            if(status==ASTER_OK)status=aster_draw_clip(clipped,path,ASTER_FILL_NONZERO);
            if(status==ASTER_OK)status=aster_draw_group(v->graphics,&r->tile);
            if(status==ASTER_OK)status=aster_draw_append(clipped,r->tile);
            if(status==ASTER_OK)status=view_background_tile_map(r->tile,&geometry,r->source.map);
            if(status==ASTER_OK)status=aster_path_create(v->graphics,&path);
            if(status==ASTER_OK)status=aster_path_round_rect(path,0,0,geometry.size[0],geometry.size[1],0);
            target=r->tile;tile_x=tile_y=0;
        }
        if(status==ASTER_OK && solid_color){
            AsterPathStyle style={.fill={.kind=ASTER_BRUSH_SOLID,.color=stop_color(r->source.gradient.stops[0].color)}};
            status=aster_draw_path(v->graphics,path,&style,&r->draw);r->native_color=true;
        }else if(status==ASTER_OK && brush){
            if(covers && !mask && !canvas && !fixed && !r->tile && layers(style)==1 &&
               !im->gradient->conic && !im->gradient->repeating){
                if(!r->gradient){r->gradient=im->gradient;css_gradient_retain(r->gradient);}
                r->dynamic_gradient=true;
            }
            status=gradient_tile(r,v->graphics,path,tile_x,tile_y,&r->draw);
        }
        else if(status==ASTER_OK)status=bitmap_picture(v->graphics,path,bitmap,(AsterRect){tile_x,tile_y,geometry.size[0],geometry.size[1]},&r->draw);
        if(status==ASTER_OK)status=aster_draw_append(target,r->draw);
        if(!r->gradient && !(r->tile && (r->fixed || r->canvas))){
            v->background_draws=r->next;release(v,r);
        }
        return status;
    }
    /* Fast path for small border-spill native gradients (e.g. default
     * background-repeat on a box with a 1px border where clip=border-box
     * exceeds origin=padding-box by at most 1 tile per side: <=3 tiles/axis).
     * Repeating multi-tile patterns (>3 tiles/axis) and any fractional
     * device-space tile boundaries fall through to view_background_sample +
     * ViewRasterTile cache so tile seams never bleed or snap. */
    if(status==ASTER_OK && !r->fixed && !r->canvas && !r->gradient && !scrolling &&
       !transformed(v,index) && brush && !r->source.gradient.conic &&
       (!geometry.repeat[0] || geometry.step[0]==geometry.size[0]) &&
       (!geometry.repeat[1] || geometry.step[1]==geometry.size[1])){
        AsterRect clip_rect=area(n,clip,insets);
        double clip_off[2]={clip_rect.x,clip_rect.y},clip_ext[2]={clip_rect.width,clip_rect.height};
        double base_pos[2]={r->origin[0]+geometry.origin[0],r->origin[1]+geometry.origin[1]};
        CssAffine cm=view_client_matrix(v,index);
        double pr=v->pixel_ratio>0?v->pixel_ratio:1.0;
        bool inv_axis[2]={false,false};
        if(!r->source.gradient.radial){
            if(r->source.gradient.dx==0 && geometry.repeat[0])inv_axis[0]=true;
            if(r->source.gradient.dy==0 && geometry.repeat[1])inv_axis[1]=true;
        }
        double fk[2]={0,0},lk[2]={0,0};
        size_t ntiles[2]={1,1};
        bool tiled_ok=clip_rect.width>0 && clip_rect.height>0 &&
            fabs(cm.b)<=1e-5 && fabs(cm.c)<=1e-5 && cm.a>0 && cm.d>0;
        for(unsigned a=0;a<2 && tiled_ok;++a){
            if(inv_axis[a]){ntiles[a]=1;continue;}
            if(geometry.repeat[a] && geometry.step[a]>0){
                fk[a]=floor((clip_off[a]-base_pos[a])/geometry.step[a]);
                lk[a]=floor((clip_off[a]+clip_ext[a]-1e-9-base_pos[a])/geometry.step[a]);
                if(!isfinite(fk[a]) || !isfinite(lk[a]) || lk[a]<fk[a] || lk[a]-fk[a]>2){tiled_ok=false;break;}
                ntiles[a]=(size_t)(lk[a]-fk[a]+1);
                /* Multi-tile native paths require exact integer device-pixel tile
                 * seams so adjacent tiles never produce Porter-Duff AA bleed. */
                if(ntiles[a]>1){
                    double scale_a=(a==0?cm.a:cm.d)*pr;
                    double trans_a=(a==0?cm.e:cm.f)*pr;
                    double dpos=base_pos[a]*scale_a+trans_a;
                    double dsize=geometry.size[a]*scale_a;
                    if(fabs(dpos-round(dpos))>1e-4 || fabs(dsize-round(dsize))>1e-4 ||
                       (ancestor_scrollable(v,index,a) && fabs(scale_a-round(scale_a))>1e-4))
                        tiled_ok=false;
                }
            }
        }
        if(tiled_ok && ntiles[0]*ntiles[1]<=9){
            AsterDrawNode *group=NULL;
            status=aster_draw_group(v->graphics,&group);
            if(status==ASTER_OK)status=aster_draw_append(parent,group);
            if(status==ASTER_OK)status=aster_draw_clip(group,path,ASTER_FILL_NONZERO);
            for(size_t iy=0;iy<ntiles[1] && status==ASTER_OK;++iy){
                for(size_t ix=0;ix<ntiles[0] && status==ASTER_OK;++ix){
                    double tx=inv_axis[0]?clip_rect.x:(base_pos[0]+(fk[0]+(double)ix)*geometry.step[0]);
                    double ty=inv_axis[1]?clip_rect.y:(base_pos[1]+(fk[1]+(double)iy)*geometry.step[1]);
                    double tw=inv_axis[0]?clip_rect.width:geometry.size[0];
                    double th=inv_axis[1]?clip_rect.height:geometry.size[1];
                    AsterPath *tp=NULL;AsterDrawNode *td=NULL;
                    status=aster_path_create(v->graphics,&tp);
                    if(status==ASTER_OK)status=aster_path_round_rect(tp,tx,ty,tw,th,0);
                    if(status==ASTER_OK)status=gradient_tile(r,v->graphics,tp,tx,ty,&td);
                    if(status==ASTER_OK)status=aster_draw_append(group,td);
                }
            }
            if(status==ASTER_OK){v->background_draws=r->next;release(v,r);}
            return status;
        }
    }
    if(status==ASTER_OK && im->gradient)status=view_background_gradient_texture(v->graphics,&r->source,&r->gradient_draw,!r->gradient);
    if(im->gradient && !(r->gradient && (style->animation_active&4)))view_compositor_source(&v->compositor,&r->source,im->gradient,r->current);
    AsterRasterSource source={&r->source,view_background_sample};
    if(status==ASTER_OK)status=aster_draw_raster(v->graphics,path,ASTER_FILL_NONZERO,&source,&r->draw);
    return status==ASTER_OK?aster_draw_append(parent,r->draw):status;
}
bool view_has_mask(const CssComputed *style)
{
    const CssBackgroundList *list=view_background_list(style,CSS_MASK_IMAGE);
    return list && list->images && (list->count>1 || list->images->items[0].has_url || list->images->items[0].gradient);
}
AsterStatus view_paint_mask(AsterView *v,uint32_t index,AsterDrawNode *coverage)
{
    const ViewNode *n=&v->nodes[index];
    const CssBackgroundList *list=view_background_list(n->style,CSS_MASK_IMAGE);
    double radius[4][2];view_corner_radii(n,radius);
    AsterStatus status=ASTER_OK;
    for(size_t i=list->count;i && status==ASTER_OK;--i)
        status=image(v,n,index,coverage,radius,false,i-1,list->images);
    return status;
}
AsterStatus view_background_paint(AsterView *v,const ViewNode *n,uint32_t index,AsterDrawNode *parent,double radius[4][2],bool canvas)
{
    const CssComputed *style=v->nodes[index].style;AsterColor color=view_paint_color(style,CSS_BACKGROUND_COLOR);size_t count=layers(style);
    AsterStatus status=ASTER_OK;
    if(color.a || view_background_dynamic(n)){
        AsterPath *p=NULL;AsterDrawNode *draw=NULL,*target=parent;ViewNode positioned;uint8_t clip;bool scrolling;double square[4][2]={{0}};
        status=placement(v,n,index,&target,radius,canvas,count-1,&positioned,&clip,&scrolling);
        if(status==ASTER_OK)status=shape(v,&positioned,scrolling?square:radius,clip,canvas,&p);
        AsterPathStyle fill={.fill={.kind=ASTER_BRUSH_SOLID,.color=color},.rule=ASTER_FILL_NONZERO};
        if(status==ASTER_OK)status=aster_draw_path(v->graphics,p,&fill,&draw);
        if(status==ASTER_OK)status=aster_draw_append(target,draw);
        if(status==ASTER_OK)status=view_paint_bind_fill(v,draw,index,CSS_BACKGROUND_COLOR,0);
    }
    const CssBackgroundList *list=view_background_list(style,CSS_BACKGROUND_IMAGE);
    if(list && list->images)for(size_t i=count;i && status==ASTER_OK;--i)
        status=image(v,n,index,parent,radius,canvas,i-1,list->images);
    return status;
}
