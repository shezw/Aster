/* Aster | CSS Grid level 1, section 8.5 | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "computed_value.h"
#include "grid.h"
#include <stdlib.h>
#include <string.h>
typedef struct { uint64_t first,*extra;size_t words;int cursor; } Row;
typedef struct { Aster *owner;Row *rows;size_t count;int first_row,first_column; } Occupied;
static int numbered(int n,int explicit_count)
{ return n>0?n-1:explicit_count+1+n; }
/* Implicit foo-start/foo-end lines participate in numbered occurrences
 * alongside explicit names. A bare foo first selects the appropriate edge. */
static bool matches_line(const ViewGridExtent *e,int line,AsterStringView name,const char *suffix)
{
    size_t extra=strlen(suffix);
    if(e->list)for(size_t i=0;i<e->list->line_count;++i){
        const CssGridName *n=e->list->lines+i;
        const char *word=html_string(&e->list->names)+n->offset;
        if(n->line==line && n->length==name.length+extra && !memcmp(word,name.data,name.length) &&
            !memcmp(word+name.length,suffix,extra))return true;
    }
    const CssGridArea *area=NULL;
    bool end=false;
    if(extra){area=css_grid_area(e->areas,name);end=!strcmp(suffix,"-end");}
    else if(name.length>4 && !memcmp(name.data+name.length-4,"-end",4)){
        area=css_grid_area(e->areas,(AsterStringView){name.data,name.length-4});end=true;
    }else if(name.length>6 && !memcmp(name.data+name.length-6,"-start",6)){
        area=css_grid_area(e->areas,(AsterStringView){name.data,name.length-6});
    }
    return area && (end?area->end[e->axis]:area->start[e->axis])==line;
}
static int name_search(const ViewGridExtent *e,AsterStringView name,int line,int step,int count)
{
    for(;;line+=step){
        if((step<0 && line<0) || (step>0 && line>e->explicit_count))return line+step*(count-1);
        if(matches_line(e,line,name,"") && !--count)return line;
    }
}
static int resolve_line(const CssComputedValue *v,const ViewGridExtent *e,bool end)
{
    if(v->kind==CSS_COMPUTED_KEYWORD || v->modifier)return VIEW_GRID_AUTO;
    if(v->kind==CSS_COMPUTED_NUMBER)return numbered((int)v->data.number,e->explicit_count);
    AsterStringView name={v->data.text->data,v->data.text->length};
    int n=(int)v->keyword-1000;
    if(!n){
        for(int i=0;i<=e->explicit_count;++i)if(matches_line(e,i,name,end?"-end":"-start"))return i;
        n=1;
    }
    return name_search(e,name,n>0?0:e->explicit_count,n>0?1:-1,abs(n));
}
static int span_from(const CssComputedValue *v,int anchor,int step,const ViewGridExtent *e)
{
    if(v->kind==CSS_COMPUTED_TEXT && v->modifier){
        int count=(int)v->keyword-1000;
        return name_search(e,(AsterStringView){v->data.text->data,v->data.text->length},anchor+step,step,count?count:1);
    }
    return anchor+step*(v->kind==CSS_COMPUTED_NUMBER && v->modifier?(int)v->data.number:1);
}
ViewGridRange view_grid_range(const CssComputed *s,CssProperty start,const ViewGridExtent *e)
{
    const CssComputedValue *a=css_computed_value(s,start),*b=css_computed_value(s,(CssProperty)(start+1));
    int first=resolve_line(a,e,false),last=resolve_line(b,e,true);
    if(first==VIEW_GRID_AUTO && last==VIEW_GRID_AUTO){
        const CssComputedValue *v=a->modifier?a:b;
        return (ViewGridRange){VIEW_GRID_AUTO,v->kind==CSS_COMPUTED_NUMBER && v->modifier?(int)v->data.number:1};
    }
    if(first==VIEW_GRID_AUTO)first=span_from(a,last,-1,e);
    else if(last==VIEW_GRID_AUTO)last=span_from(b,first,1,e);
    if(last<first){int swap=first;first=last;last=swap;}
    return (ViewGridRange){first,last>first?last-first:1};
}
static bool later(const ViewGridItem *a,const ViewGridItem *b)
{ return a->order!=b->order?a->order>b->order:a->node>b->node; }
static void sift(ViewGridItem *items,size_t root,size_t count)
{
    while(root<count/2){
        size_t child=root*2+1;
        if(child+1<count && later(items+child+1,items+child))++child;
        if(!later(items+child,items+root))break;
        ViewGridItem tmp=items[root];items[root]=items[child];items[child]=tmp;root=child;
    }
}
static void order_items(ViewGridItem *items,size_t count)
{
    size_t i=1;
    while(i<count && !later(items+i-1,items+i))++i;
    if(i>=count)return;
    for(i=count/2;i>0;--i)sift(items,i-1,count);
    for(i=count;i>1;--i){
        ViewGridItem tmp=items[i-1];items[i-1]=items[0];items[0]=tmp;
        sift(items,0,i-1);
    }
}
static AsterStatus ensure_rows(Occupied *g,size_t end)
{
    if(end<=g->count)return ASTER_OK;
    size_t count=end+end/2;
    if(count<end || count>SIZE_MAX/sizeof(Row))return ASTER_LIMIT;
    Row *rows=aster_reallocate(g->owner,g->rows,count*sizeof(*rows));
    if(!rows)return ASTER_NOMEM;
    memset(rows+g->count,0,(count-g->count)*sizeof(*rows));
    g->rows=rows;g->count=count;return ASTER_OK;
}
/* Return the first free candidate after a collision. Row bitmaps grow
 * independently, so an ordinary small grid stores one word per occupied row. */
static int collision(Occupied *g,int y,int h,int x,int w)
{
    int left=x-g->first_column,right=left+w;
    for(int r=y-g->first_row;r<y-g->first_row+h && (size_t)r<g->count;++r){
        Row *row=g->rows+r;
        for(int word=left/64;word<=(right-1)/64 && (size_t)word<=row->words;++word){
            uint64_t bits=word?row->extra[word-1]:row->first;
            int lo=word==left/64?left%64:0,hi=word==(right-1)/64?(right-1)%64:63;
            bits&=(UINT64_MAX<<lo)&(UINT64_MAX>>(63-hi));
            if(bits){
                int occupied=hi;
                while(!(bits&(UINT64_C(1)<<occupied)))--occupied;
                return g->first_column+word*64+occupied+1;
            }
        }
    }
    return x;
}
static AsterStatus occupy(Occupied *g,int y,int h,int x,int w)
{
    int left=x-g->first_column,right=left+w;
    AsterStatus st=ensure_rows(g,(size_t)(y-g->first_row+h));
    if(st!=ASTER_OK)return st;
    size_t last=(size_t)(right-1)/64;
    for(int r=y-g->first_row;r<y-g->first_row+h;++r){
        Row *row=g->rows+r;
        if(last>row->words){
            uint64_t *extra=aster_reallocate(g->owner,row->extra,last*sizeof(*extra));
            if(!extra)return ASTER_NOMEM;
            memset(extra+row->words,0,(last-row->words)*sizeof(*extra));
            row->words=last;row->extra=extra;
        }
        for(int word=left/64;word<=(right-1)/64;++word){
            int lo=word==left/64?left%64:0,hi=word==(right-1)/64?(right-1)%64:63;
            uint64_t *bits=word?row->extra+word-1:&row->first;
            *bits|=(UINT64_MAX<<lo)&(UINT64_MAX>>(63-hi));
        }
    }
    return ASTER_OK;
}
AsterStatus view_grid_place(Aster *a,ViewGridItem *items,size_t count,ViewGridExtent axes[2],bool column_flow,bool dense)
{
    unsigned across=column_flow?GRID_ROWS:GRID_COLUMNS,down=1-across;
    ViewGridExtent *col=axes+across,*row=axes+down;
    /* A layout with more occupied tracks than representable coordinates
     * cannot be presented by the host. Bound arithmetic before placing. */
    if(count>(INT_MAX-4000u)/1000u)return ASTER_LIMIT;
    order_items(items,count);
    for(unsigned axis=0;axis<2;++axis){
        ViewGridExtent *extent=axes+axis;
        extent->first=0;extent->end=extent->explicit_count;
        for(size_t i=0;i<count;++i){
            ViewGridRange range=items[i].axis[axis];
            if(range.start==VIEW_GRID_AUTO)continue;
            if(range.start<extent->first)extent->first=range.start;
            if(range.start+range.span>extent->end)extent->end=range.start+range.span;
        }
    }
    Occupied g={.owner=a,.first_row=row->first,.first_column=col->first};
    AsterStatus st=ASTER_OK;
    for(int phase=0;phase<2 && st==ASTER_OK;++phase)for(size_t i=0;i<count && st==ASTER_OK;++i){
        ViewGridRange *x=items[i].axis+across,*y=items[i].axis+down;
        if(y->start==VIEW_GRID_AUTO || (x->start==VIEW_GRID_AUTO)!=(phase==1))continue;
        if(phase==1){
            int index=y->start-row->first;
            int pos=col->first;
            if(!dense && (size_t)index<g.count)pos+=g.rows[index].cursor;
            for(;;){
                int next=collision(&g,y->start,y->span,pos,x->span);
                if(next==pos)break;
                pos=next;
            }
            x->start=pos;
            if(pos+x->span>col->end)col->end=pos+x->span;
        }
        st=occupy(&g,y->start,y->span,x->start,x->span);
        if(phase==1 && st==ASTER_OK)g.rows[y->start-row->first].cursor=x->start+x->span-col->first;
    }
    for(size_t i=0;i<count;++i){
        ViewGridRange x=items[i].axis[across];
        if(x.start==VIEW_GRID_AUTO && col->end-col->first<x.span)col->end=col->first+x.span;
    }
    int cx=col->first,cy=row->first;
    for(size_t i=0;i<count && st==ASTER_OK;++i){
        ViewGridRange *x=items[i].axis+across,*y=items[i].axis+down;
        if(y->start!=VIEW_GRID_AUTO)continue;
        if(dense){cx=col->first;cy=row->first;}
        if(x->start!=VIEW_GRID_AUTO){
            if(x->start<cx)++cy;
            cx=x->start;
            while(collision(&g,cy,y->span,cx,x->span)!=cx)++cy;
        }else{
            for(;;){
                if(cx+x->span>col->end){cx=col->first;++cy;}
                int next=collision(&g,cy,y->span,cx,x->span);
                if(next==cx)break;
                cx=next;
            }
            x->start=cx;
        }
        y->start=cy;
        if(cy+y->span>row->end)row->end=cy+y->span;
        st=occupy(&g,cy,y->span,cx,x->span);
    }
    for(size_t i=0;i<g.count;++i)aster_free(a,g.rows[i].extra);
    aster_free(a,g.rows);return st;
}
