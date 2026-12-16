/* Aster | CSS Grid layout | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "computed_value.h"
#include "grid.h"
#include "paragraph.h"
#include "serialize.h"
#include <math.h>
typedef struct {
    double base,limit,growth,flex,start;
    bool intrinsic_min,intrinsic_max,automatic_min,minimum_is_max,maximum_is_min,stretch;
} Track;
typedef struct {
    ViewGridExtent extent;
    Track *tracks;
    double gap,size;
} Axis;
typedef struct ViewGridUsed {
    int first[2],count[2];
    double sizes[];
} ViewGridUsed;
static const CssGridTracks *track_list(const CssComputed *style,CssProperty p)
{
    const CssComputedValue *value=css_computed_value(style,p);
    return value->kind==CSS_COMPUTED_GRID_TRACKS?value->data.grid_tracks:NULL;
}
AsterStatus view_grid_used_value(void *context,AsterNode *element,unsigned pseudo,unsigned prop,HtmlBuffer *out)
{
    if(prop!=CSS_GRID_TEMPLATE_COLUMNS && prop!=CSS_GRID_TEMPLATE_ROWS)return ASTER_NOT_FOUND;
    AsterView *view=context;
    const ViewNode *node=NULL;
    if(!pseudo && element->view_slot && element->view_slot<=view->count){
        const ViewNode *candidate=view->nodes+element->view_slot-1;
        if(candidate->node==element && !candidate->pseudo)node=candidate;
    }else if(pseudo)for(size_t i=1;i<view->count;++i){
        const ViewNode *n=view->nodes+i;
        if(n->node==element && n->pseudo==pseudo && n->grid_used){node=n;break;}
    }
    if(!node || !node->grid_used)return ASTER_NOT_FOUND;
    unsigned axis=prop==CSS_GRID_TEMPLATE_ROWS;
    const ViewGridUsed *used=node->grid_used;
    if(!used->count[axis])return html_buffer_append(view->owner,out,"none",4)?ASTER_OK:ASTER_NOMEM;
    const CssGridTracks *list=track_list(node->style,(CssProperty)prop);
    size_t name=0,offset=axis?(size_t)used->count[0]:0;
    for(int i=0;i<=used->count[axis];++i){
        int line=used->first[axis]+i;bool opened=false;
        while(list && name<list->line_count && list->lines[name].line==line){
            const CssGridName *n=list->lines+name++;
            if(!opened && out->length && !html_buffer_append(view->owner,out," ",1))return ASTER_NOMEM;
            if(!html_buffer_append(view->owner,out,opened?" ":"[",1))return ASTER_NOMEM;
            AsterStatus st=css_serialize_identifier(view->owner,(AsterStringView){html_string(&list->names)+n->offset,n->length},out);
            if(st!=ASTER_OK)return st;
            opened=true;
        }
        if(opened && !html_buffer_append(view->owner,out,"]",1))return ASTER_NOMEM;
        if(i==used->count[axis])break;
        if(out->length && !html_buffer_append(view->owner,out," ",1))return ASTER_NOMEM;
        AsterStatus st=css_serialize_number(view->owner,used->sizes[offset+(size_t)i],out);
        if(st!=ASTER_OK)return st;
        if(!html_buffer_append(view->owner,out,"px",2))return ASTER_NOMEM;
    }
    return ASTER_OK;
}
static AsterStatus store_tracks(AsterView *v,ViewNode *p,const Axis axes[2])
{
    int counts[2]={axes[0].extent.end-axes[0].extent.first,axes[1].extent.end-axes[1].extent.first};
    size_t n=(size_t)counts[0]+(size_t)counts[1];
    if(n>(SIZE_MAX-sizeof(ViewGridUsed))/sizeof(double))return ASTER_LIMIT;
    ViewGridUsed *used=aster_allocate(v->owner,sizeof(*used)+n*sizeof(double));
    if(!used)return ASTER_NOMEM;
    size_t at=0;
    for(unsigned a=0;a<2;++a){
        used->first[a]=axes[a].extent.first;used->count[a]=counts[a];
        for(int i=0;i<counts[a];++i)used->sizes[at++]=axes[a].tracks[i].base;
    }
    p->grid_used=used;return ASTER_OK;
}
static double length(const CssGridBreadth *breadth,double basis)
{
    switch(breadth->kind){
    case GRID_LENGTH:return breadth->amount;
    case GRID_PERCENT:return basis*breadth->amount;
    case GRID_MATH:return isfinite(basis)?fmax(0,css_numeric_evaluate(breadth->expression,basis)):NAN;
    default:return NAN;
    }
}
static AsterStatus init_axis(AsterView *v,const CssComputed *style,Axis *axis,unsigned which,double size)
{
    int count=axis->extent.end-axis->extent.first;
    axis->size=size;
    axis->gap=fmax(0,css_computed_length(style,which==GRID_COLUMNS?CSS_COLUMN_GAP:CSS_ROW_GAP,size,0));
    if(!count)return ASTER_OK;
    if((size_t)count>SIZE_MAX/sizeof(Track))return ASTER_LIMIT;
    axis->tracks=aster_allocate(v->owner,(size_t)count*sizeof(Track));
    if(!axis->tracks)return ASTER_NOMEM;
    const CssGridTracks *list=track_list(style,which==GRID_COLUMNS?CSS_GRID_TEMPLATE_COLUMNS:CSS_GRID_TEMPLATE_ROWS);
    const CssGridTracks *implicit=track_list(style,which==GRID_COLUMNS?CSS_GRID_AUTO_COLUMNS:CSS_GRID_AUTO_ROWS);
    CssGridTrack automatic={0};
    for(int n=axis->extent.first;n<axis->extent.end;++n){
        const CssGridTrack *definition=&automatic;
        if(n>=0 && list && n<(int)list->count)definition=list->tracks+n;
        else if(implicit){
            int cycle=(int)implicit->count,offset=n<0?n:n-(list?(int)list->count:0);
            definition=implicit->tracks+((offset%cycle+cycle)%cycle);
        }
        double low=length(&definition->minimum,size),high=length(&definition->maximum,size);
        bool flex=definition->maximum.kind==GRID_FLEX;
        double base=fmax(0,low);
        axis->tracks[n-axis->extent.first]=(Track){
            .base=base,.limit=isfinite(high)?fmax(base,high):INFINITY,
            .growth=base,.flex=flex?definition->maximum.amount:0,
            .intrinsic_min=!isfinite(low),.intrinsic_max=!flex && !isfinite(high),
            .automatic_min=definition->minimum.kind==GRID_AUTO,
            .minimum_is_max=definition->minimum.kind==GRID_MAX_CONTENT,
            .maximum_is_min=definition->maximum.kind==GRID_MIN_CONTENT,
            .stretch=definition->maximum.kind==GRID_AUTO};
    }
    return ASTER_OK;
}
static double used(const Axis *a,ViewGridRange range)
{
    double size=a->gap*(range.span-1);
    for(int i=0;i<range.span;++i)size+=a->tracks[range.start-a->extent.first+i].base;
    return size;
}
static void contribution(Axis *a,ViewGridRange range,double minimum,double min_content,double maximum)
{
    Track *tracks=a->tracks+range.start-a->extent.first;
    double min_used=used(a,range),max_used=a->gap*(range.span-1);
    size_t minima=0,maxima=0;
    for(int j=0;j<range.span;++j){
        Track *t=tracks+j;minima+=t->intrinsic_min;maxima+=(t->intrinsic_max || (!isfinite(a->size) && t->flex>0));
        max_used+=fmax(t->base,t->growth);
    }
    for(int j=0;j<range.span;++j){
        Track *t=tracks+j;
        double target=t->minimum_is_max?maximum:min_content;
        if(t->automatic_min){
            target=isfinite(a->size)?minimum:fmax(minimum,fmin(min_content,t->limit));
        }
        if(t->intrinsic_min)t->base+=fmax(0,target-min_used)/minima;
        if(t->intrinsic_max || (!isfinite(a->size) && t->flex>0))t->growth+=fmax(0,(t->maximum_is_min?min_content:maximum)-max_used)/maxima;
        t->growth=fmax(t->growth,t->base);
    }
}
static void size_axis(Axis *a,const CssComputed *s,CssProperty align)
{
    int n=a->extent.end-a->extent.first;
    double occupied=fmax(0,n-1)*a->gap;
    for(int i=0;i<n;++i){
        Track *t=a->tracks+i;
        if(t->intrinsic_max)t->limit=t->growth;
        if(!isfinite(a->size))t->base=fmax(t->base,t->growth);
        occupied+=t->base;
    }
    double free=isfinite(a->size)?fmax(0,a->size-occupied):0;
    /* Maximize finite growth limits first. Re-distribute the share of
     * each saturated track before finding the common size of a flex unit. */
    while(free>1e-8){
        unsigned grow=0;
        for(int i=0;i<n;++i)if(isfinite(a->tracks[i].limit) && a->tracks[i].limit>a->tracks[i].base+1e-8)++grow;
        if(!grow)break;
        double share=free/grow;
        for(int i=0;i<n;++i){
            Track *t=a->tracks+i;
            if(isfinite(t->limit)){
                double add=fmin(share,fmax(0,t->limit-t->base));
                t->base+=add;free-=add;
            }
        }
    }
    double unit=0;
    if(isfinite(a->size)){
        double space=free,factors=0;
        for(int i=0;i<n;++i)if(a->tracks[i].flex>0){space+=a->tracks[i].base;factors+=a->tracks[i].flex;}
        unit=space/fmax(1,factors);
        for(;;){
            double remaining=space,weights=factors;
            for(int i=0;i<n;++i){
                Track *t=a->tracks+i;
                if(t->flex>0 && t->base>t->flex*unit){remaining-=t->base;weights-=t->flex;}
            }
            double next=fmax(0,remaining/fmax(1,weights));
            if(next>=unit-1e-8)break;
            unit=next;
        }
    }else for(int i=0;i<n;++i)if(a->tracks[i].flex>0)
        unit=fmax(unit,a->tracks[i].base/fmax(1,a->tracks[i].flex));
    unsigned stretch=0;
    for(int i=0;i<n;++i){
        Track *t=a->tracks+i;
        double add=fmax(0,unit*t->flex-t->base);t->base+=add;free-=add;stretch+=t->stretch;
    }
    double offset=0;
    if(stretch && (css_computed_keyword(s,align,"normal") || css_computed_keyword(s,align,"stretch"))){
        for(int i=0;i<n;++i)if(a->tracks[i].stretch)a->tracks[i].base+=fmax(0,free)/stretch;
    }else if(css_computed_keyword(s,align,"center"))offset=free/2;
    else if(css_computed_keyword(s,align,"end") || css_computed_keyword(s,align,"flex-end"))offset=free;
    else if(n>1 && css_computed_keyword(s,align,"space-between"))a->gap+=free/(n-1);
    else if(n && css_computed_keyword(s,align,"space-around")){offset=free/(2*n);a->gap+=free/n;}
    else if(n && css_computed_keyword(s,align,"space-evenly")){offset=free/(n+1);a->gap+=offset;}
    for(int i=0;i<n;++i){a->tracks[i].start=offset;offset+=a->tracks[i].base+a->gap;}
}
static AsterStatus column_contribution(AsterView *v,Axis *axis,const ViewGridItem *item,unsigned depth)
{
    ViewGridRange range=item->axis[GRID_COLUMNS];
    bool needed=false,has_auto_min=false,has_flex=false;
    for(int i=0;i<range.span;++i){
        Track *t=axis->tracks+range.start-axis->extent.first+i;
        needed|=t->intrinsic_min || t->intrinsic_max || (!isfinite(axis->size) && t->flex>0);
        has_auto_min|=t->automatic_min;
        has_flex|=t->flex>0;
    }
    if(!needed)return ASTER_OK;
    ViewNode *n=v->nodes+item->node;
    AsterStatus st=view_intrinsics(v,item->node,depth+1);
    if(st!=ASTER_OK)return st;
    double min_content=view_intrinsic_outer_width(n,VIEW_MIN_CONTENT_WIDTH);
    double max_content=view_intrinsic_outer_width(n,VIEW_MAX_CONTENT_WIDTH);
    bool content_based=css_computed_keyword(n->style,CSS_MIN_WIDTH,"auto") && has_auto_min &&
        (range.span==1 || !has_flex) && (css_computed_keyword(n->style,CSS_OVERFLOW_X,"visible") ||
                                        css_computed_keyword(n->style,CSS_OVERFLOW_X,"clip"));
    double minimum=content_based?min_content:view_intrinsic_outer_width(n,VIEW_MINIMUM_WIDTH);
    contribution(axis,range,minimum,min_content,max_content);
    return ASTER_OK;
}
static bool aligned(const ViewNode *parent,const ViewNode *item,bool horizontal,const char *key)
{
    CssProperty self=horizontal?CSS_JUSTIFY_SELF:CSS_ALIGN_SELF;
    if(!css_computed_keyword(item->style,self,"auto"))return css_computed_keyword(item->style,self,key);
    return css_computed_keyword(parent->style,horizontal?CSS_JUSTIFY_ITEMS:CSS_ALIGN_ITEMS,key);
}
static bool stretch_item(const ViewNode *parent,const ViewNode *item,bool horizontal)
{
    return aligned(parent,item,horizontal,"stretch") || (!view_replaced(item) &&
        (aligned(parent,item,horizontal,"normal") || aligned(parent,item,horizontal,"legacy")));
}
static double align_offset(const ViewNode *p,const ViewNode *n,bool horizontal,double space,bool rtl)
{
    CssProperty before=horizontal?CSS_MARGIN_LEFT:CSS_MARGIN_TOP,after=horizontal?CSS_MARGIN_RIGHT:CSS_MARGIN_BOTTOM;
    bool a=css_computed_keyword(n->style,before,"auto"),b=css_computed_keyword(n->style,after,"auto");
    if(a || b)return a?fmax(0,space)/(b?2:1):0;
    if(aligned(p,n,horizontal,"center"))return space*.5;
    bool end=aligned(p,n,horizontal,"end") || aligned(p,n,horizontal,"flex-end") || aligned(p,n,horizontal,"self-end");
    if(horizontal && aligned(p,n,true,"left"))return 0;
    if(horizontal && aligned(p,n,true,"right"))return space;
    return end!=rtl?space:0;
}
static double side_margin(const ViewNode *n,unsigned side,double width)
{ double m=css_computed_length(n->style,(CssProperty)(CSS_MARGIN_TOP+side),width,0);return isfinite(m)?m:0; }
static AsterStatus place_items(AsterView *v,ViewNode *p,ViewGridExtent extents[2],ViewGridItem **result,size_t *item_count)
{
    for(unsigned axis=0;axis<2;++axis){
        const CssGridTracks *list=track_list(p->style,axis?CSS_GRID_TEMPLATE_ROWS:CSS_GRID_TEMPLATE_COLUMNS);
        const CssComputedValue *value=css_computed_value(p->style,CSS_GRID_TEMPLATE_AREAS);
        const CssGridAreas *areas=value->kind==CSS_COMPUTED_GRID_AREAS?value->data.grid_areas:NULL;
        int area_size=areas?(axis?areas->rows:areas->columns):0;
        extents[axis]=(ViewGridExtent){.explicit_count=list?(int)list->count:0,.axis=axis,.list=list,.areas=areas};
        if(area_size>extents[axis].explicit_count)extents[axis].explicit_count=area_size;
    }
    size_t count=0;
    for(uint32_t i=p->first;i!=UINT32_MAX;i=v->nodes[i].next)if(!view_out_of_flow(v->nodes+i))++count;
    if(count>SIZE_MAX/sizeof(ViewGridItem))return ASTER_LIMIT;
    ViewGridItem *items=count?aster_allocate(v->owner,count*sizeof(*items)):NULL;
    if(count && !items)return ASTER_NOMEM;
    size_t at=0;
    for(uint32_t i=p->first;i!=UINT32_MAX;i=v->nodes[i].next){
        ViewNode *n=v->nodes+i;
        if(view_out_of_flow(n))continue;
        ViewGridItem *item=items+at++;item->node=i;
        item->order=(int)fmin(INT_MAX,fmax(INT_MIN,n->style->values[CSS_ORDER].data.number));
        item->axis[0]=view_grid_range(n->style,CSS_GRID_COLUMN_START,extents);
        item->axis[1]=view_grid_range(n->style,CSS_GRID_ROW_START,extents+1);
    }
    const CssComputedValue *flow=css_computed_value(p->style,CSS_GRID_AUTO_FLOW);
    AsterStatus st=view_grid_place(v->owner,items,count,extents,flow->keyword==1,flow->keyword==2 || flow->modifier);
    if(st!=ASTER_OK){aster_free(v->owner,items);return st;}
    *result=items;*item_count=count;return ASTER_OK;
}
static AsterStatus measure_columns(AsterView *v,Axis *axis,ViewGridItem *items,size_t count,unsigned depth)
{
    int span=1;
    while(span!=INT_MAX){
        int next=INT_MAX;
        for(size_t i=0;i<count;++i){
            int width=items[i].axis[GRID_COLUMNS].span;
            if(width==span){
                AsterStatus st=column_contribution(v,axis,items+i,depth);
                if(st!=ASTER_OK)return st;
            }else if(width>span && width<next)next=width;
        }
        span=next;
    }
    return ASTER_OK;
}
AsterStatus view_grid_intrinsics(AsterView *v,uint32_t index,unsigned depth)
{
    ViewNode *p=v->nodes+index;
    ViewGridExtent extents[2]={0};ViewGridItem *items=NULL;size_t count=0;
    AsterStatus st=place_items(v,p,extents,&items,&count);
    if(st!=ASTER_OK)return st;
    Axis axis={.extent=extents[0]};
    st=init_axis(v,p->style,&axis,GRID_COLUMNS,NAN);
    if(st==ASTER_OK)st=measure_columns(v,&axis,items,count,depth);
    if(st==ASTER_OK){
        ViewGridRange all={axis.extent.first,axis.extent.end-axis.extent.first};
        p->min_content=all.span?used(&axis,all):0;
        for(int i=0;i<all.span;++i)if(isfinite(axis.tracks[i].limit))axis.tracks[i].growth=axis.tracks[i].limit;
        size_axis(&axis,p->style,CSS_JUSTIFY_CONTENT);
        p->max_content=all.span?fmax(p->min_content,used(&axis,all)):0;
        p->intrinsics_valid=true;
    }
    aster_free(v->owner,axis.tracks);aster_free(v->owner,items);return st;
}
AsterStatus view_grid_layout(AsterView *v,uint32_t index,double containing_height,const ViewOverride *override,unsigned depth)
{
    ViewNode *p=v->nodes+index;
    Axis axes[2]={0};ViewGridExtent extents[2]={0};ViewGridItem *items=NULL;size_t count=0;
    AsterStatus st=place_items(v,p,extents,&items,&count);
    if(st!=ASTER_OK)return st;
    double left=p->box.border[VIEW_LEFT]+(double)p->box.scrollbar[VIEW_LEFT]+p->box.padding[VIEW_LEFT],top=p->box.border[VIEW_TOP]+(double)p->box.scrollbar[VIEW_TOP]+p->box.padding[VIEW_TOP];
    for(uint32_t i=p->first;i!=UINT32_MAX;i=v->nodes[i].next)if(view_out_of_flow(v->nodes+i)){
        ViewNode *n=v->nodes+i;n->positioning_parent=index;n->x=left;n->y=top;
    }
    bool definite=p->box.height_definite || (override && isfinite(override->height));
    for(unsigned a=0;a<2;++a){
        axes[a].extent=extents[a];
        st=init_axis(v,p->style,axes+a,a,a?(definite?p->box.content_height:NAN):p->box.content_width);
        if(st!=ASTER_OK)goto done;
    }
    st=measure_columns(v,axes,items,count,depth);if(st!=ASTER_OK)goto done;
    size_axis(axes,p->style,CSS_JUSTIFY_CONTENT);
    bool rtl=css_computed_keyword(p->style,CSS_DIRECTION,"rtl");
    for(size_t i=0;i<count;++i){
        ViewGridItem *item=items+i;ViewNode *n=v->nodes+item->node;
        double width=used(axes,item->axis[0]);
        ViewOverride measure={.width=NAN,.height=NAN,.formatting_context=true,.shrink_width=!stretch_item(p,n,true)};
        st=view_layout_box(v,item->node,width,NAN,&measure,depth+1);
        if(st!=ASTER_OK)goto done;
        double height=view_box_border_height(&n->box)+n->box.margin[VIEW_TOP]+n->box.margin[VIEW_BOTTOM];
        contribution(axes+1,item->axis[1],height,height,height);
    }
    size_axis(axes+1,p->style,CSS_ALIGN_CONTENT);
    int rows=extents[1].end-extents[1].first;
    if(!definite){
        double natural=rows?used(axes+1,(ViewGridRange){extents[1].first,rows}):0;
        if(override && override->measure_height)p->box.content_height=natural;
        else view_box_height(p->style,containing_height,natural,&p->box);
    }
    for(size_t i=0;i<count;++i){
        ViewGridItem *item=items+i;ViewNode *n=v->nodes+item->node;
        double width=used(axes,item->axis[0]),height=used(axes+1,item->axis[1]);
        double ml=side_margin(n,VIEW_LEFT,width),mr=side_margin(n,VIEW_RIGHT,width);
        double mt=side_margin(n,VIEW_TOP,width),mb=side_margin(n,VIEW_BOTTOM,width);
        bool stretch=stretch_item(p,n,false) && css_computed_keyword(n->style,CSS_HEIGHT,"auto") &&
            !css_computed_keyword(n->style,CSS_MARGIN_TOP,"auto") && !css_computed_keyword(n->style,CSS_MARGIN_BOTTOM,"auto");
        double decor=view_box_border_height(&n->box)-view_box_outer_content_height(&n->box);
        double expected=fmax(0,height-mt-mb-decor);
        if(stretch){ViewBox clamped=n->box;memset(clamped.scrollbar,0,sizeof(clamped.scrollbar));view_box_height(n->style,height,expected,&clamped);expected=clamped.content_height;}
        CssComputedKind k=n->style->values[CSS_HEIGHT].kind;
        if((stretch && fabs(view_box_outer_content_height(&n->box)-expected)>1e-8) || k==CSS_COMPUTED_PERCENT || k==CSS_COMPUTED_EXPRESSION || k==CSS_COMPUTED_LENGTH_BLEND){
            ViewOverride final={.width=NAN,.height=stretch?expected:NAN,.formatting_context=true,.height_definite=true,.shrink_width=!stretch_item(p,n,true)};
            st=view_layout_box(v,item->node,width,height,&final,depth+1);if(st!=ASTER_OK)goto done;
        }
        double x=axes[0].tracks[item->axis[0].start-extents[0].first].start;
        if(rtl)x=p->box.content_width-x-width;
        n->x=left+x+ml+align_offset(p,n,true,width-ml-mr-view_box_border_width(&n->box),rtl);
        n->y=top+axes[1].tracks[item->axis[1].start-extents[1].first].start+mt+
            align_offset(p,n,false,height-mt-mb-view_box_border_height(&n->box),false);
        n->positioning_parent=index;
        if(!i){p->first_baseline=n->y+(n->has_baseline?n->first_baseline:view_box_border_height(&n->box));p->has_baseline=true;}
        p->baseline=n->y+(n->has_baseline?n->baseline:view_box_border_height(&n->box));
    }
    st=store_tracks(v,p,axes);
done:
    aster_free(v->owner,axes[0].tracks);aster_free(v->owner,axes[1].tracks);aster_free(v->owner,items);return st;
}
