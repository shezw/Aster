/* Aster | Row groups, spanning cells and intrinsic CSS table tracks | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "table.h"
#include "paragraph.h"
#include <math.h>

#define NO_NODE UINT32_MAX
typedef struct {
    uint32_t node, group;
    size_t first, end;
    double y, height, baseline;
} Row;
typedef struct {
    uint32_t node, column, columns, rows;
    double min, max;
} Cell;
typedef struct {
    size_t occupied_until;
    double min, max, percent, x, width;
    const CssComputed *col_style;
    uint32_t fixed_cell;
    unsigned fixed_span;
    bool constrained, col_fixed;
} Column;
typedef struct {
    AsterView *view;
    Row *rows; Cell *cells; Column *cols;
    size_t row_count, cell_count, col_count, row_cap, cell_cap, col_cap;
    double dx,dy,min,max;
    bool fixed;
} Table;

static bool role(const ViewNode *n,CssTableDisplay display)
{ return n->style && n->kind!=VIEW_TEXT && n->style->values[CSS_DISPLAY].keyword==display; }
static bool group(const ViewNode *n)
{ return role(n,CSS_DISPLAY_TABLE_ROW_GROUP) || role(n,CSS_DISPLAY_TABLE_HEADER_GROUP) || role(n,CSS_DISPLAY_TABLE_FOOTER_GROUP); }
static bool irrelevant(const ViewNode *n)
{ return n->kind==VIEW_TEXT || view_out_of_flow(n); }
static unsigned span(const AsterNode *n,const char *attribute,unsigned limit,bool allow_zero)
{
    AsterStringView v=dom_control_attr(n,attribute,NULL);
    size_t i=0;
    while(i<v.length && html_space((unsigned char)v.data[i]))++i;
    if(i<v.length && v.data[i]=='+')++i;
    size_t begin=i;unsigned value=0;
    while(i<v.length && v.data[i]>='0' && v.data[i]<='9'){
        value=value*10+(unsigned)(v.data[i++]-'0');
        if(value>=limit)return limit;
    }
    return i==begin || (!allow_zero && !value)?1:value;
}
static void *reserve(Aster *a,void *storage,size_t *cap,size_t count,size_t unit)
{
    if(count<=*cap)return storage;
    if(count>SIZE_MAX/unit)return NULL;
    size_t next=*cap<=SIZE_MAX/unit/2 ? *cap*2 : count;
    if(next<4)next=4;
    if(next<count)next=count;
    void *p=aster_reallocate(a,storage,next*unit);
    if(p){memset((char *)p+*cap*unit,0,(next-*cap)*unit);*cap=next;}
    return p;
}
static AsterStatus columns(Table *t,size_t count)
{
    if(count>UINT32_MAX)return ASTER_LIMIT;
    if(count<=t->col_count)return ASTER_OK;
    Column *p=reserve(t->view->owner,t->cols,&t->col_cap,count,sizeof(*p));
    if(!p)return ASTER_NOMEM;
    t->cols=p;t->col_count=count;return ASTER_OK;
}
static AsterStatus row(Table *t,uint32_t node,uint32_t parent)
{
    Row *p=reserve(t->view->owner,t->rows,&t->row_cap,t->row_count+1,sizeof(*p));
    if(!p)return ASTER_NOMEM;
    t->rows=p;p[t->row_count++]=(Row){.node=node,.group=parent,.first=t->cell_count,.end=t->cell_count};
    return ASTER_OK;
}
static AsterStatus cell(Table *t,uint32_t index)
{
    Cell *p=reserve(t->view->owner,t->cells,&t->cell_cap,t->cell_count+1,sizeof(*p));
    if(!p)return ASTER_NOMEM;
    const AsterNode *n=t->view->nodes[index].node;
    bool html=view_node_real(&t->view->nodes[index]) && dom_name_in(n,"td th");
    t->cells=p;p[t->cell_count++]=(Cell){.node=index,.columns=html?span(n,"colspan",1000,false):1,
        .rows=html?span(n,"rowspan",65534,true):1};
    t->rows[t->row_count-1].end=t->cell_count;
    return ASTER_OK;
}
/* Direct cells share an anonymous row. A real row group determines the lower
 * boundary of rowspan=0, even when more groups follow it in the same table. */
static AsterStatus collect_item(Table *t,uint32_t i,uint32_t parent,bool *anonymous)
{
    ViewNode *nodes=t->view->nodes;
    if(irrelevant(&nodes[i]))return ASTER_OK;
    if(!role(&nodes[i],CSS_DISPLAY_TABLE_ROW)){
        if(!*anonymous){AsterStatus st=row(t,NO_NODE,parent);if(st!=ASTER_OK)return st;*anonymous=true;}
        return cell(t,i);
    }
    *anonymous=false;
    AsterStatus st=row(t,i,parent);
    for(uint32_t c=nodes[i].first;st==ASTER_OK && c!=NO_NODE;c=nodes[c].next)
        if(!irrelevant(&nodes[c]))st=cell(t,c);
    return st;
}
static AsterStatus collect_group(Table *t,uint32_t i)
{
    bool anonymous=false;
    for(uint32_t c=t->view->nodes[i].first;c!=NO_NODE;c=t->view->nodes[c].next){
        AsterStatus st=collect_item(t,c,i,&anonymous);if(st!=ASTER_OK)return st;
    }
    return ASTER_OK;
}
static double decoration(const ViewNode *n,bool horizontal,double basis)
{
    const CssProperty pad=horizontal?CSS_PADDING_LEFT:CSS_PADDING_TOP,border=horizontal?CSS_BORDER_LEFT_WIDTH:CSS_BORDER_TOP_WIDTH;
    const CssProperty pad2=horizontal?CSS_PADDING_RIGHT:CSS_PADDING_BOTTOM,border2=horizontal?CSS_BORDER_RIGHT_WIDTH:CSS_BORDER_BOTTOM_WIDTH;
    return css_computed_length(n->style,pad,basis,0)+css_computed_length(n->style,pad2,basis,0)+
        css_computed_length(n->style,border,basis,0)+css_computed_length(n->style,border2,basis,0);
}
static bool has_definite_width(const CssComputed *s)
{
    if(!s)return false;
    CssComputedKind k=s->values[CSS_WIDTH].kind;
    return k==CSS_COMPUTED_NUMBER || k==CSS_COMPUTED_PERCENT || k==CSS_COMPUTED_EXPRESSION;
}
static AsterStatus col_hints(Table *t,uint32_t i,const ViewNode *parent)
{
    ViewNode *n=&t->view->nodes[i];
    if(role(n,CSS_DISPLAY_TABLE_COLUMN_GROUP) && n->first!=NO_NODE){
        bool any=false;
        for(uint32_t c=n->first;c!=NO_NODE;c=t->view->nodes[c].next)if(role(t->view->nodes+c,CSS_DISPLAY_TABLE_COLUMN)){
            any=true;AsterStatus st=col_hints(t,c,n);if(st!=ASTER_OK)return st;
        }
        if(any)return ASTER_OK;
    }
    size_t begin=t->col_count;
    unsigned count=dom_name_in(n->node,"col colgroup")?span(n->node,"span",1000,false):1;
    AsterStatus st=columns(t,begin+count);if(st!=ASTER_OK)return st;
    const CssComputed *s=n->style;
    if(parent && css_computed_keyword(s,CSS_WIDTH,"auto"))s=parent->style;
    const CssComputedValue *w=s->values+CSS_WIDTH;
    for(size_t c=begin;c<t->col_count;++c){
        Column *col=&t->cols[c];
        if(w->kind==CSS_COMPUTED_NUMBER){col->min=col->max=w->data.number;col->constrained=true;}
        else if(w->kind==CSS_COMPUTED_PERCENT)col->percent=w->data.number;
        else if(w->kind==CSS_COMPUTED_EXPRESSION){
            double px=0,pct=0;bool linear=false;
            if(css_numeric_affine(w->data.expression,&px,&pct,&linear)==ASTER_OK && linear){
                if(pct>0)col->percent=fmax(col->percent,pct);
                if(px>0){col->min=fmax(col->min,px);col->max=fmax(col->max,px);if(pct==0)col->constrained=true;}
            }
        }
        if(has_definite_width(s)){col->col_style=s;col->col_fixed=true;}
    }
    return ASTER_OK;
}
static AsterStatus collect(Table *t,uint32_t index)
{
    ViewNode *nodes=t->view->nodes;
    uint32_t head=NO_NODE,foot=NO_NODE;
    for(uint32_t i=nodes[index].first;i!=NO_NODE;i=nodes[i].next){
        if(head==NO_NODE && role(nodes+i,CSS_DISPLAY_TABLE_HEADER_GROUP))head=i;
        else if(foot==NO_NODE && role(nodes+i,CSS_DISPLAY_TABLE_FOOTER_GROUP))foot=i;
    }
    AsterStatus st=head==NO_NODE?ASTER_OK:collect_group(t,head);
    bool anonymous=false;
    for(uint32_t i=nodes[index].first;st==ASTER_OK && i!=NO_NODE;i=nodes[i].next){
        if(i==head || i==foot || role(nodes+i,CSS_DISPLAY_TABLE_CAPTION)){anonymous=false;continue;}
        if(group(nodes+i)){anonymous=false;st=collect_group(t,i);}
        else if(role(nodes+i,CSS_DISPLAY_TABLE_COLUMN) || role(nodes+i,CSS_DISPLAY_TABLE_COLUMN_GROUP)){
            anonymous=false;st=col_hints(t,i,NULL);
        }
        else st=collect_item(t,i,NO_NODE,&anonymous);
    }
    return st==ASTER_OK && foot!=NO_NODE?collect_group(t,foot):st;
}
static void spread_span(Table *t,const Cell *cell,bool maximum)
{
    Column *start=t->cols+cell->column;
    double sum=t->dx*(cell->columns-1);
    unsigned flexible=0;
    for(unsigned c=0;c<cell->columns;++c){
        sum+=maximum?start[c].max:start[c].min;
        if(!start[c].constrained)++flexible;
    }
    double extra=((maximum?cell->max:cell->min)-sum)/(flexible?flexible:cell->columns);
    if(extra<=0)return;
    for(unsigned c=0;c<cell->columns;++c)if(!flexible || !start[c].constrained){
        if(maximum)start[c].max+=extra;
        else{start[c].min+=extra;start[c].max=fmax(start[c].min,start[c].max);}
    }
}
static AsterStatus measure(Table *t,uint32_t index,unsigned depth,bool allow_fixed)
{
    AsterView *v=t->view;
    const ViewNode *tn=&v->nodes[index];
    t->dx=css_computed_length(tn->style,CSS_BORDER_SPACING,0,0);
    t->dy=css_computed_length(tn->style,CSS_BORDER_SPACING,0,1);
    t->fixed=allow_fixed && css_computed_keyword(tn->style,CSS_TABLE_LAYOUT,"fixed") && has_definite_width(tn->style);
    AsterStatus st=collect(t,index);if(st!=ASTER_OK)return st;
    for(size_t c=0;c<t->col_count;++c)t->cols[c].fixed_cell=NO_NODE;
    size_t group_end=0;
    for(size_t r=0;r<t->row_count;++r){
        Row *rr=&t->rows[r];size_t c=0;
        if(r==group_end){for(++group_end;group_end<t->row_count && t->rows[group_end].group==rr->group;++group_end){}}
        for(size_t j=rr->first;j<rr->end;++j){
            Cell *item=t->cells+j;ViewNode *n=v->nodes+item->node;
            while(c<t->col_count && t->cols[c].occupied_until>r)++c;
            size_t prev_cols=t->col_count;
            st=columns(t,c+item->columns);if(st!=ASTER_OK)return st;
            for(size_t nc=prev_cols;nc<t->col_count;++nc)t->cols[nc].fixed_cell=NO_NODE;
            item->column=(uint32_t)c;
            if(!item->rows || item->rows>group_end-r)item->rows=(uint32_t)(group_end-r);
            for(unsigned k=0;k<item->columns;++k)t->cols[c+k].occupied_until=r+item->rows;
            if(t->fixed){
                if(r==0 && has_definite_width(n->style)){
                    for(unsigned k=0;k<item->columns;++k){
                        Column *col=t->cols+c+k;
                        if(!col->col_fixed && col->fixed_cell==NO_NODE){
                            col->fixed_cell=item->node;col->fixed_span=item->columns;
                        }
                    }
                }
                c+=item->columns;
                continue;
            }
            st=view_intrinsics(v,item->node,depth+1);if(st!=ASTER_OK)return st;
            double edge=decoration(n,true,0);
            item->min=fmax(n->min_content+edge,view_intrinsic_outer_width(n,VIEW_MIN_CONTENT_WIDTH));
            item->max=fmax(item->min,view_intrinsic_outer_width(n,VIEW_MAX_CONTENT_WIDTH));
            if(item->columns==1){
                Column *col=t->cols+c;col->min=fmax(col->min,item->min);col->max=fmax(col->max,item->max);
                const CssComputedValue *cw=n->style->values+CSS_WIDTH;
                if(cw->kind==CSS_COMPUTED_NUMBER)col->constrained=true;
                else if(cw->kind==CSS_COMPUTED_PERCENT)col->percent=fmax(col->percent,cw->data.number);
                else if(cw->kind==CSS_COMPUTED_EXPRESSION){
                    double px=0,pct=0;bool linear=false;
                    if(css_numeric_affine(cw->data.expression,&px,&pct,&linear)==ASTER_OK && linear && pct>0)
                        col->percent=fmax(col->percent,pct);
                }
            }
            c+=item->columns;
        }
    }
    if(t->fixed){t->min=t->max=t->col_count?(t->col_count+1)*t->dx:0;return ASTER_OK;}
    for(size_t j=0;j<t->cell_count;++j)if(t->cells[j].columns>1){
        spread_span(t,t->cells+j,false);spread_span(t,t->cells+j,true);
    }
    double gap=t->col_count?(t->col_count+1)*t->dx:0;
    t->min=t->max=gap;
    for(size_t c=0;c<t->col_count;++c){t->min+=t->cols[c].min;t->max+=t->cols[c].max;}
    for(uint32_t i=v->nodes[index].first;i!=NO_NODE;i=v->nodes[i].next)if(role(v->nodes+i,CSS_DISPLAY_TABLE_CAPTION)){
        st=view_intrinsics(v,i,depth+1);if(st!=ASTER_OK)return st;
        t->min=fmax(t->min,view_intrinsic_outer_width(v->nodes+i,VIEW_MIN_CONTENT_WIDTH));
    }
    t->max=fmax(t->max,t->min);return ASTER_OK;
}
static void release(Table *t)
{
    aster_free(t->view->owner,t->rows);aster_free(t->view->owner,t->cells);aster_free(t->view->owner,t->cols);
}
AsterStatus view_table_intrinsics(AsterView *v,uint32_t index,unsigned depth)
{
    Table t={.view=v};AsterStatus st=measure(&t,index,depth,false);
    if(st==ASTER_OK){ViewNode *n=v->nodes+index;n->min_content=t.min;n->max_content=t.max;n->intrinsics_valid=true;}
    release(&t);return st;
}

static void size_columns_fixed(Table *t,double *table_width)
{
    if(!t->col_count)return;
    double spacing=(t->col_count+1)*t->dx;
    double inner=fmax(0,*table_width-spacing);
    double fixed_sum=0,pct_sum=0;
    size_t auto_count=0;
    for(size_t c=0;c<t->col_count;++c){
        Column *col=&t->cols[c];
        const CssComputed *s=NULL;
        const ViewNode *cn=NULL;
        unsigned sp=1;
        if(col->col_fixed){s=col->col_style;}
        else if(col->fixed_cell!=NO_NODE){cn=&t->view->nodes[col->fixed_cell];s=cn->style;sp=col->fixed_span?col->fixed_span:1;}
        if(!s){col->width=-1;++auto_count;continue;}
        double w=css_computed_length(s,CSS_WIDTH,inner,0);
        if(!isfinite(w)){col->width=-1;++auto_count;continue;}
        if(cn && !css_computed_keyword(s,CSS_BOX_SIZING,"border-box"))w+=decoration(cn,true,inner);
        w=fmax(0,(w-(sp-1)*t->dx)/(double)sp);
        col->width=w;
        if(s->values[CSS_WIDTH].kind==CSS_COMPUTED_PERCENT || s->values[CSS_WIDTH].kind==CSS_COMPUTED_EXPRESSION){
            col->percent=1.0;pct_sum+=w;
        }else{
            col->percent=0.0;fixed_sum+=w;
        }
    }
    if(fixed_sum>inner){
        *table_width=fixed_sum+spacing;
        for(size_t c=0;c<t->col_count;++c)if(t->cols[c].width<0 || t->cols[c].percent>0)t->cols[c].width=0;
    }else if(fixed_sum+pct_sum>inner && pct_sum>0){
        double scale=fmax(0,inner-fixed_sum)/pct_sum;
        for(size_t c=0;c<t->col_count;++c){
            if(t->cols[c].width<0)t->cols[c].width=0;
            else if(t->cols[c].percent>0)t->cols[c].width*=scale;
        }
    }else{
        double free=fmax(0,inner-fixed_sum-pct_sum);
        if(auto_count){
            double share=free/(double)auto_count;
            for(size_t c=0;c<t->col_count;++c)if(t->cols[c].width<0)t->cols[c].width=share;
        }else if(free>0){
            double total=fixed_sum+pct_sum;
            for(size_t c=0;c<t->col_count;++c)
                t->cols[c].width+=total>0 ? free*(t->cols[c].width/total) : free/(double)t->col_count;
        }
    }
    double x=0;
    for(size_t c=0;c<t->col_count;++c){
        t->cols[c].x=x;x+=t->cols[c].width+t->dx;
    }
}

/* Allocate space in intrinsic order: minima, percentage requests, preferred
 * sizes, then surplus. A too-narrow containing block can overflow the table. */
static void size_columns(Table *t,double width)
{
    double room=width-(t->col_count+1)*t->dx;
    for(size_t c=0;c<t->col_count;++c){
        Column *col=&t->cols[c];col->width=col->min;room-=col->width;
    }
    for(unsigned pass=0;pass<2 && room>0;++pass){
        double need=0;
        for(size_t c=0;c<t->col_count;++c){
            Column *col=&t->cols[c];double target=pass?col->max:col->percent*width;
            need+=fmax(0,target-col->width);
        }
        if(!need)continue;
        double ratio=fmin(1,room/need);
        for(size_t c=0;c<t->col_count;++c){
            Column *col=&t->cols[c];double target=pass?col->max:col->percent*width;
            col->width+=fmax(0,target-col->width)*ratio;
        }
        room-=need*ratio;
    }
    double weight=0;size_t flexible=0;
    for(size_t c=0;c<t->col_count;++c)if(!t->cols[c].constrained && !t->cols[c].percent){
        weight+=t->cols[c].max;++flexible;
    }
    double x=0;
    for(size_t c=0;c<t->col_count;++c){
        Column *col=&t->cols[c];
        if(room>0 && (!flexible || (!col->constrained && !col->percent)))
            col->width+=room*(weight?col->max/weight:1.0/(flexible?flexible:t->col_count));
        col->x=x;x+=col->width+t->dx;
    }
}
static double cell_width(const Table *t,const Cell *c)
{
    const Column *first=t->cols+c->column,*last=first+c->columns-1;
    return last->x+last->width-first->x;
}
static double cell_min_height(const ViewNode *n,double basis)
{
    double actual=view_box_border_height(&n->box);
    double requested=css_computed_length(n->style,CSS_HEIGHT,basis,0);
    if(!css_computed_keyword(n->style,CSS_BOX_SIZING,"border-box"))requested+=actual-n->box.content_height;
    return fmax(actual,requested);
}
static AsterStatus size_rows(Table *t,double width,double height,unsigned depth)
{
    AsterView *v=t->view;
    for(size_t r=0;r<t->row_count;++r){
        Row *rr=&t->rows[r];double below=0;
        if(rr->node!=NO_NODE)rr->height=fmax(0,css_computed_length(v->nodes[rr->node].style,CSS_HEIGHT,height,0));
        for(size_t j=rr->first;j<rr->end;++j){
            Cell *c=t->cells+j;ViewNode *n=v->nodes+c->node;
            ViewOverride ov={.width=fmax(0,cell_width(t,c)-decoration(n,true,width)),.height=NAN,.measure_height=true,.formatting_context=true};
            AsterStatus st=view_layout_box(v,c->node,width,height,&ov,depth+1);if(st!=ASTER_OK)return st;
            memset(n->box.margin,0,sizeof(n->box.margin));
            if(c->rows!=1)continue;
            double natural=cell_min_height(n,height);
            rr->height=fmax(rr->height,natural);
            if(css_computed_keyword(n->style,CSS_VERTICAL_ALIGN,"baseline")){
                double baseline=n->has_baseline?n->first_baseline:view_box_border_height(&n->box)-n->box.border[VIEW_BOTTOM]-n->box.padding[VIEW_BOTTOM];
                rr->baseline=fmax(rr->baseline,baseline);below=fmax(below,natural-baseline);
            }
        }
        rr->height=fmax(rr->height,rr->baseline+below);
    }
    for(size_t r=0;r<t->row_count;++r)for(size_t j=t->rows[r].first;j<t->rows[r].end;++j){
        Cell *c=t->cells+j;if(c->rows==1)continue;
        double used=(c->rows-1)*t->dy;
        for(size_t k=r;k<r+c->rows;++k)used+=t->rows[k].height;
        double extra=(cell_min_height(v->nodes+c->node,height)-used)/c->rows;
        if(extra>0)for(size_t k=r;k<r+c->rows;++k)t->rows[k].height+=extra;
    }
    return ASTER_OK;
}
static void structural_box(AsterView *v,uint32_t idx,uint32_t parent,double x,double y,double w,double h)
{
    ViewNode *n=&v->nodes[idx];n->laid_out=true;n->positioning_parent=parent;n->x=x;n->y=y;
    n->box=(ViewBox){.content_width=w,.content_height=h,.height_definite=true};
    n->lc_valid=false;
}
static void align_cell(AsterView *v,uint32_t i,double height,double baseline)
{
    ViewNode *n=v->nodes+i;
    double extra=fmax(0,height-view_box_border_height(&n->box)),shift=0;
    if(css_computed_keyword(n->style,CSS_VERTICAL_ALIGN,"middle"))shift=extra*.5;
    else if(css_computed_keyword(n->style,CSS_VERTICAL_ALIGN,"bottom"))shift=extra;
    else if(css_computed_keyword(n->style,CSS_VERTICAL_ALIGN,"baseline") && n->has_baseline)
        shift=fmax(0,baseline-n->first_baseline);
    n->box.content_height+=extra;
    n->lc_valid=false;
    if(shift){
        for(ViewParagraph *p=n->paragraphs;p;p=p->next)p->y+=shift;
        for(uint32_t d=i+1;d<n->subtree_end;++d)if(v->nodes[d].positioning_parent==i)v->nodes[d].y+=shift;
        if(n->has_baseline){n->baseline+=shift;n->first_baseline+=shift;}
    }
}
static AsterStatus layout(Table *t,uint32_t index,double containing_width,unsigned depth)
{
    AsterView *v=t->view;ViewNode *table=v->nodes+index;
    double width=t->fixed ? table->box.content_width : fmax(table->box.content_width,t->min);
    if(t->fixed)size_columns_fixed(t,&width);
    table->box.content_width=width;
    if(table->kind==VIEW_BLOCK && !view_floats(v,index) && !view_out_of_flow(table)){
        bool ml=css_computed_keyword(table->style,CSS_MARGIN_LEFT,"auto"),mr=css_computed_keyword(table->style,CSS_MARGIN_RIGHT,"auto");
        double free=fmax(0,containing_width-view_box_border_width(&table->box)-table->box.margin[VIEW_LEFT]-table->box.margin[VIEW_RIGHT]);
        if(ml)table->box.margin[VIEW_LEFT]=free/(mr?2:1);
        if(mr)table->box.margin[VIEW_RIGHT]=free/(ml?2:1);
    }
    double x=table->box.border[VIEW_LEFT]+(double)table->box.scrollbar[VIEW_LEFT]+table->box.padding[VIEW_LEFT];
    double y=table->box.border[VIEW_TOP]+(double)table->box.scrollbar[VIEW_TOP]+table->box.padding[VIEW_TOP],top=y;
    double specified=table->box.height_definite?table->box.content_height:NAN;
    for(uint32_t i=table->first;i!=NO_NODE;i=v->nodes[i].next)if(role(v->nodes+i,CSS_DISPLAY_TABLE_CAPTION)){
        AsterStatus st=view_layout_box(v,i,width,NAN,NULL,depth+1);if(st!=ASTER_OK)return st;
        v->nodes[i].positioning_parent=index;v->nodes[i].x=x;v->nodes[i].y=y;
        y+=view_box_border_height(&v->nodes[i].box);
    }
    if(!t->fixed)size_columns(t,width);
    AsterStatus st=size_rows(t,width,specified,depth);
    if(st!=ASTER_OK)return st;
    double used=t->row_count?(t->row_count+1)*t->dy:0;
    for(size_t r=0;r<t->row_count;++r)used+=t->rows[r].height;
    double grow=t->row_count?fmax(0,specified-used)/t->row_count:0;
    if(t->row_count)y+=t->dy;
    for(size_t r=0;r<t->row_count;++r){
        Row *rr=t->rows+r;rr->y=y;rr->height+=grow;y+=rr->height+t->dy;
    }
    double grid_width=fmax(0,width-2*t->dx);
    bool rtl=css_computed_keyword(table->style,CSS_DIRECTION,"rtl");
    for(size_t r=0;r<t->row_count;++r){
        Row *rr=t->rows+r;
        if(rr->group!=NO_NODE && (!r || t->rows[r-1].group!=rr->group)){
            size_t last=r;
            while(last+1<t->row_count && t->rows[last+1].group==rr->group)++last;
            structural_box(v,rr->group,index,x+t->dx,rr->y,grid_width,t->rows[last].y+t->rows[last].height-rr->y);
        }
        uint32_t parent=rr->group==NO_NODE?index:rr->group;
        double row_x=parent==index?x+t->dx:0,row_y=parent==index?rr->y:rr->y-v->nodes[parent].y;
        if(rr->node!=NO_NODE){structural_box(v,rr->node,parent,row_x,row_y,grid_width,rr->height);parent=rr->node;row_x=row_y=0;}
        for(size_t j=rr->first;j<rr->end;++j){
            Cell *c=t->cells+j;ViewNode *n=v->nodes+c->node;const Row *last=rr+c->rows-1;
            double left=t->cols[c->column].x;
            n->positioning_parent=parent;n->x=row_x+(rtl?grid_width-left-cell_width(t,c):left);n->y=row_y;
            align_cell(v,c->node,last->y+last->height-rr->y,rr->baseline);
        }
    }
    table->box.content_height=fmax(y-top,table->box.content_height);
    if(t->row_count){
        Row *first=t->rows;double baseline=first->baseline;
        if(!baseline)for(size_t j=first->first;j<first->end;++j){
            ViewNode *n=v->nodes+t->cells[j].node;
            baseline=fmax(baseline,n->has_baseline?n->first_baseline:view_box_border_height(&n->box)-n->box.padding[VIEW_BOTTOM]-n->box.border[VIEW_BOTTOM]);
        }
        table->first_baseline=table->baseline=first->y+baseline;table->has_baseline=true;
    }else table->baseline=view_box_border_height(&table->box);
    return ASTER_OK;
}
AsterStatus view_table_layout(AsterView *v,uint32_t index,double containing_width,unsigned depth)
{
    Table t={.view=v};AsterStatus st=measure(&t,index,depth,true);
    if(st==ASTER_OK)st=layout(&t,index,containing_width,depth);
    release(&t);return st;
}
