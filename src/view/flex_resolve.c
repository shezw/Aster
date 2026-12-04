/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "flex.h"
#include <math.h>
static double outer(const ViewFlexItem *item,double content,unsigned start,unsigned end)
{ return content+item->decoration[0]+item->margin[start]+item->margin[end]; }
static double free_space(const ViewFlexItem *items,size_t count,double available,unsigned start,unsigned end)
{
    for (size_t i=0;i<count;++i) available-=outer(&items[i],items[i].frozen ? items[i].target : items[i].base,start,end);
    return available;
}
void view_flex_resolve(ViewFlexItem *items,size_t count,double main,double gap,unsigned start,unsigned end)
{
    double available=main-(count ? (count-1)*gap : 0),hypothetical=0;
    for (size_t i=0;i<count;++i) hypothetical+=outer(&items[i],items[i].hypothetical,start,end);
    bool grow=hypothetical<available;
    for (size_t i=0;i<count;++i) {
        ViewFlexItem *item=&items[i];
        item->frozen=(grow ? item->grow : item->shrink)==0 || (grow ? item->base>item->hypothetical : item->base<item->hypothetical);
        item->target=item->frozen ? item->hypothetical : item->base;
    }
    double initial=free_space(items,count,available,start,end);
    for (size_t iteration=0;iteration<=count;++iteration) {
        double factor=0,scaled=0; size_t remaining=0;
        for (size_t i=0;i<count;++i) if (!items[i].frozen) {
            ++remaining; factor+=grow ? items[i].grow : items[i].shrink;
            scaled+=items[i].shrink*items[i].base;
        }
        if (!remaining) break;
        double space=free_space(items,count,available,start,end),violation=0;
        if (factor<1 && fabs(initial*factor)<fabs(space)) space=initial*factor;
        for (size_t i=0;i<count;++i) if (!items[i].frozen) {
            ViewFlexItem *item=&items[i]; double target=item->base;
            if (grow && factor>0) target+=space*item->grow/factor;
            else if (!grow && scaled>0) target-=fabs(space)*item->shrink*item->base/scaled;
            item->target=fmax(0,fmax(item->minimum,fmin(item->maximum,target)));
            item->violation=item->target-target; violation+=item->violation;
        }
        for (size_t i=0;i<count;++i) if (!items[i].frozen &&
            (fabs(violation)<1e-9 || (violation>0 ? items[i].violation>0 : items[i].violation<0))) items[i].frozen=true;
    }
}
