/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "background_paint.h"
#include <math.h>
static bool visible(const ViewFragment *f)
{return f->line && f->rect.width>0 && f->rect.height>0;}
static int compare(const ViewBackgroundSlice *a,const ViewBackgroundSlice *b)
{
    if(a->line!=b->line)return a->line<b->line?-1:1;
    if(a->x!=b->x)return a->x<b->x?-1:1;
    return a->fragment<b->fragment?-1:a->fragment>b->fragment;
}
static void swap(ViewBackgroundSlice *a,ViewBackgroundSlice *b)
{ViewBackgroundSlice value=*a;*a=*b;*b=value;}
static void sift(ViewBackgroundSlice *s,size_t root,size_t count)
{
    while(root<count/2){size_t child=root*2+1;
        if(child+1<count && compare(s+child,s+child+1)<0)++child;
        if(compare(s+root,s+child)>=0)break;swap(s+root,s+child);root=child;}
}
static void sort(ViewBackgroundSlice *s,size_t count)
{
    /* libc qsort may allocate untracked temporary memory. Keep sorting
     * in-place, nonrecursive and O(n log n) on fragmented/bidi paragraphs. */
    for(size_t i=count/2;i;--i)sift(s,i-1,count);
    for(size_t end=count;end>1;--end){swap(s,s+end-1);sift(s,0,end-1);}
}
AsterStatus view_background_slices(AsterView *v,const ViewNode *n,ViewBackgroundSlices *out)
{
    *out=(ViewBackgroundSlices){0};size_t count=0;
    for(uint32_t f=n->fragment_first;f!=UINT32_MAX;f=v->fragments[f].next)if(visible(v->fragments+f))++count;
    if(!count)return ASTER_OK;if(count>SIZE_MAX/sizeof(ViewBackgroundSlice))return ASTER_LIMIT;
    ViewBackgroundSlice *s=aster_allocate(v->owner,count*sizeof(*s));if(!s)return ASTER_NOMEM;
    double width=0;size_t at=0;
    for(uint32_t f=n->fragment_first;f!=UINT32_MAX;f=v->fragments[f].next){const ViewFragment *fragment=v->fragments+f;if(!visible(fragment))continue;
        s[at++]=(ViewBackgroundSlice){.fragment=f,.line=fragment->line,.x=fragment->rect.x,.width=fragment->rect.width};width+=fragment->rect.width;}
    sort(s,count);
    /* Stitch each line in visual order, then stitch lines in the element's
     * inline base direction. Broken border edges separately use the parent. */
    bool rtl=css_computed_keyword(n->style,CSS_DIRECTION,"rtl");double previous=0;
    for(size_t begin=0;begin<count;){size_t end=begin+1;double line=s[begin].width;
        while(end<count && s[end].line==s[begin].line)line+=s[end++].width;
        double offset=rtl?width-previous-line:previous;
        for(size_t i=begin;i<end;++i){s[i].offset=offset;offset+=s[i].width;}
        previous+=line;begin=end;
    }
    *out=(ViewBackgroundSlices){s,count,width};return ASTER_OK;
}
AsterStatus view_background_fragment(AsterView *v,const ViewNode *piece,uint32_t index,AsterDrawNode *parent,double offset,double width)
{
    ViewNode joined=v->nodes[index];joined.x=piece->x-offset;joined.y=piece->y;
    joined.box.content_width=fmax(0,width-joined.box.border[VIEW_LEFT]-joined.box.border[VIEW_RIGHT]-joined.box.padding[VIEW_LEFT]-joined.box.padding[VIEW_RIGHT]);
    joined.box.content_height=piece->box.content_height;
    AsterPath *clip=NULL;AsterDrawNode *group=NULL;AsterStatus status=aster_path_create(v->graphics,&clip);
    if(status==ASTER_OK)status=aster_path_round_rect(clip,piece->x,piece->y,view_box_border_width(&piece->box),view_box_border_height(&piece->box),0);
    if(status==ASTER_OK)status=aster_draw_group(v->graphics,&group);
    if(status==ASTER_OK)status=aster_draw_append(parent,group);
    if(status==ASTER_OK)status=aster_draw_clip(group,clip,ASTER_FILL_NONZERO);
    double radius[4][2];view_corner_radii(&joined,radius);
    return status==ASTER_OK?view_background_paint(v,&joined,index,group,radius,false):status;
}
