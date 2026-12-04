/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "paragraph.h"
#include <math.h>
static AsterStatus fragment(AsterView *v,uint32_t index,uint32_t line,uint32_t source,uint32_t group,unsigned edges,AsterRect rect)
{
    ViewNode *node=&v->nodes[index];
    uint32_t previous=UINT32_MAX,following=node->fragment_first;
    if (node->fragment_last!=UINT32_MAX) {
        ViewFragment *last=&v->fragments[node->fragment_last];
        if (source>last->source || (source==last->source && (line>last->line ||
            (line==last->line && (node->inline_box || rect.x>last->rect.x || (rect.x==last->rect.x && rect.width>=last->rect.width)))))) following=node->fragment_last;
    }
    for (;following!=UINT32_MAX;following=v->fragments[following].next) {
        ViewFragment *existing=&v->fragments[following];
        /* Adjacent block descendants belong to one anonymous continuation.
         * A source-ordered inline fragment between them ends that run. */
        if (!line && !existing->line && node->kind==VIEW_INLINE && existing->source<=source &&
            (existing->next==UINT32_MAX || v->fragments[existing->next].source>source)) {
            double right=fmax(existing->rect.x+existing->rect.width,rect.x+rect.width),bottom=fmax(existing->rect.y+existing->rect.height,rect.y+rect.height);
            existing->rect.x=fmin(existing->rect.x,rect.x); existing->rect.y=fmin(existing->rect.y,rect.y);
            existing->rect.width=right-existing->rect.x; existing->rect.height=bottom-existing->rect.y; return ASTER_OK;
        }
        if (line && existing->line==line && existing->group==group && fabs(existing->rect.y-rect.y)<.001 && fabs(existing->rect.height-rect.height)<.001 &&
            (node->inline_box || (rect.x>=existing->rect.x-.001 && rect.x<=existing->rect.x+existing->rect.width+.001))) {
            double left=existing->rect.x,right=left+existing->rect.width;
            /* An inline's own edges bound its border box. Descendants with
             * negative margins may paint outside it without enlarging it. */
            if (edges&VIEW_EDGE_LEFT) left=rect.x;
            else if (!node->inline_box && !(existing->edges&VIEW_EDGE_LEFT)) left=fmin(left,rect.x);
            if (edges&VIEW_EDGE_RIGHT) right=rect.x+rect.width;
            else if (!(existing->edges&VIEW_EDGE_RIGHT)) right=node->inline_box ? rect.x+rect.width : fmax(right,rect.x+rect.width);
            existing->rect.x=left; existing->rect.width=right-left; existing->edges|=edges; return ASTER_OK;
        }
        if (existing->source>source || (existing->source==source && (existing->line>line ||
            (existing->line==line && (existing->rect.x>rect.x || (existing->rect.x==rect.x && existing->rect.width>rect.width)))))) break;
        previous=following;
    }
    if (v->fragment_count==v->fragment_capacity) {
        size_t next=v->fragment_capacity ? v->fragment_capacity*2 : 64;
        if (next<v->fragment_capacity || next>UINT32_MAX || next>SIZE_MAX/sizeof(*v->fragments)) return ASTER_LIMIT;
        ViewFragment *items=aster_reallocate(v->owner,v->fragments,next*sizeof(*items)); if (!items) return ASTER_NOMEM;
        v->fragments=items; v->fragment_capacity=next;
    }
    uint32_t at=(uint32_t)v->fragment_count++;
    v->fragments[at]=(ViewFragment){rect,following,line,source,group,edges};
    if (previous==UINT32_MAX) node->fragment_first=at; else v->fragments[previous].next=at;
    if (following==UINT32_MAX) node->fragment_last=at; return ASTER_OK;
}
static AsterStatus extents(AsterView *v,uint32_t index)
{
    ViewNode *node=&v->nodes[index]; if (node->inline_metrics) return ASTER_OK;
    AsterStatus status=view_inline_extents(v,index,&node->inline_ascent,&node->inline_descent);
    if (status==ASTER_OK) node->inline_metrics=true; return status;
}
static double fragment_baseline(AsterView *v,ViewParagraph *p,size_t line,uint32_t node,double baseline)
{
    if(!p->vertical)return baseline;
    uint32_t box=view_line_group(v,node,p->parent);
    return box==UINT32_MAX?baseline:baseline+text_vertical_shift(p->layout,line,box);
}
static AsterStatus inline_fragment(AsterView *v,uint32_t index,uint32_t line,uint32_t source,uint32_t group,unsigned edges,double x,double baseline,double width)
{
    AsterStatus status=extents(v,index); if (status!=ASTER_OK) return status;
    ViewNode *node=&v->nodes[index];
    double top=node->box.padding[VIEW_TOP]+node->box.border[VIEW_TOP],bottom=node->box.padding[VIEW_BOTTOM]+node->box.border[VIEW_BOTTOM];
    return fragment(v,index,line,source,node->inline_box ? 0 : group,edges,(AsterRect){x,baseline-node->inline_ascent-top,width,node->inline_ascent+node->inline_descent+top+bottom});
}
static uint32_t group_at(const ViewParagraph *p,uint32_t offset)
{
    size_t low=0,high=p->anchor_count;
    while (low<high) { size_t mid=low+(high-low)/2; if (p->anchors[mid].offset<=offset) low=mid+1; else high=mid; }
    return low ? p->anchors[low-1].group : 0;
}
static uint64_t run_source(const AsterView *v,const ViewRunInfo *run)
{ return run->kind==ASTER_TEXT_INLINE_END ? (uint64_t)v->nodes[run->node].subtree_end*2-1 : (uint64_t)run->node*2; }
static uint64_t anchor_source(const AsterView *v,const ViewAnchor *anchor)
{ return anchor->closing ? (uint64_t)v->nodes[anchor->node].subtree_end*2-1 : (uint64_t)anchor->node*2; }
static double caret(const AsterView *v,const ViewParagraph *p,const AsterTextLine *line,const AsterGlyph *glyphs,const ViewAnchor *anchor)
{
    double pen=line->x,start=pen,end=pen; uint32_t next=UINT32_MAX,last=0; bool found=false;
    uint64_t next_source=UINT64_MAX;
    for (size_t i=line->first_glyph;i<line->first_glyph+line->glyph_count;++i) {
        const AsterGlyph *g=&glyphs[i]; const ViewRunInfo *run=&p->runs[g->span]; uint64_t source=run_source(v,run);
        bool before=run->kind && g->cluster==anchor->offset && source<anchor_source(v,anchor);
        if (!before && g->cluster>=anchor->offset && (g->cluster<next || (g->cluster==next && source<next_source))) {
            next=g->cluster; next_source=source; start=pen+((g->bidi_level&1) ? g->advance : 0);
        }
        if (!found || g->cluster>=last) { last=g->cluster; end=pen+((g->bidi_level&1) ? 0 : g->advance); found=true; }
        pen+=g->advance;
    }
    return next!=UINT32_MAX ? start : end;
}
static AsterStatus paragraph(AsterView *v,ViewParagraph *p,uint32_t *serial)
{
    /* Image alternative labels have no DOM text fragments. Their image box
     * supplies hit geometry, and clips the label to its content area. */
    if(!p->count && !p->anchor_count)return ASTER_OK;
    AsterTextMetrics metrics=aster_text_metrics(p->layout); const AsterTextLine *lines=aster_text_lines(p->layout);
    const AsterGlyph *glyphs=aster_text_glyphs(p->layout);
    if (metrics.lines>UINT32_MAX-*serial) return ASTER_LIMIT;
    uint32_t first=*serial,source=UINT32_MAX;
    p->first_line=first+1;
    for (size_t i=0;i<p->count;++i) {
        ViewNode *run_node=&v->nodes[p->runs[i].node];
        if(run_node->kind==VIEW_TEXT)run_node->text_paragraph=p;
        uint32_t at=(uint32_t)(run_source(v,&p->runs[i])/2); if (at<source) source=at;
    }
    for (size_t i=0;i<p->anchor_count;++i) {
        uint32_t at=(uint32_t)(anchor_source(v,&p->anchors[i])/2); if (at<source) source=at;
    }
    /* Empty inline boxes divide fragments even when their advance is zero.
     * Preserve these boundaries independently of HarfBuzz glyph ownership. */
    for (size_t i=0;i<metrics.glyphs;++i) for (uint32_t node=p->runs[glyphs[i].span].node;
        node!=UINT32_MAX && node!=p->parent;node=v->nodes[node].parent) v->nodes[node].geometry_content=first+1;
    for (size_t i=0;i<p->anchor_count;++i) if (!v->nodes[p->anchors[i].node].pseudo && dom_is(v->nodes[p->anchors[i].node].node,"br"))
        for (uint32_t node=v->nodes[p->anchors[i].node].parent;node!=UINT32_MAX && node!=p->parent;node=v->nodes[node].parent)
            v->nodes[node].geometry_content=first+1;
    uint32_t group=0;
    for (size_t i=0;i<p->anchor_count;++i) {
        if (v->nodes[p->anchors[i].node].geometry_content!=first+1) {
            if (group>UINT32_MAX-256) return ASTER_LIMIT; group+=256;
        }
        p->anchors[i].group=group;
    }
    for (size_t l=0;l<metrics.lines;++l) {
        const AsterTextLine *line=&lines[l]; uint32_t id=++*serial; double pen=p->x+line->x,baseline=p->y+line->baseline;
        for (size_t i=line->first_glyph;i<line->first_glyph+line->glyph_count;++i) {
            const AsterGlyph *glyph=&glyphs[i]; ViewRunInfo *run=&p->runs[glyph->span]; uint32_t index=run->node;
            uint32_t group=group_at(p,glyph->cluster)+glyph->bidi_level;
            if (glyph->font==UINT32_MAX) index=v->nodes[index].parent;
            for (;index!=UINT32_MAX && index!=p->parent;index=v->nodes[index].parent) {
                ViewNode *node=&v->nodes[index];
                if (node->kind==VIEW_BLOCK || node->kind==VIEW_ATOMIC) break;
                double x=pen,width=glyph->advance; unsigned edges=0;
                if (run->kind && index==run->node) {
                    bool rtl=css_computed_keyword(node->style,CSS_DIRECTION,"rtl");
                    unsigned side=(run->kind==ASTER_TEXT_INLINE_START)!=rtl ? VIEW_LEFT : VIEW_RIGHT;
                    double margin=node->box.margin[side]; width-=margin; if (side==VIEW_LEFT) x+=margin;
                    edges=side==VIEW_LEFT ? VIEW_EDGE_LEFT : VIEW_EDGE_RIGHT;
                }
                double aligned=fragment_baseline(v,p,l,index,baseline);
                AsterStatus status=node->kind==VIEW_TEXT ? fragment(v,index,id,source,group,0,(AsterRect){pen,aligned-run->ascent,glyph->advance,run->ascent+run->descent}) :
                    inline_fragment(v,index,id,source,group,edges,x,aligned,width);
                if (status!=ASTER_OK) return status;
            }
            pen+=glyph->advance;
        }
    }
    for (size_t i=0;i<p->anchor_count;++i) {
        ViewAnchor *anchor=&p->anchors[i]; ViewNode *node=&v->nodes[anchor->node];
        if(view_out_of_flow(node)) {
            size_t l=0;while(l+1<metrics.lines && anchor->offset>lines[l].end)++l;
            bool in_line=node->style->inline_before_blockification;
            node->x=p->x-v->nodes[p->parent].x;
            node->y=p->y-v->nodes[p->parent].y;
            if(metrics.lines && !p->empty) {
                if(in_line)node->x+=caret(v,p,&lines[l],glyphs,anchor);
                else if(css_computed_keyword(v->nodes[p->parent].style,CSS_DIRECTION,"rtl"))node->x+=v->nodes[p->parent].box.content_width;
                node->y+=lines[l].top+(in_line || anchor->offset<=lines[l].begin ? 0 : lines[l].height);
            }
            continue;
        }
        if (node->geometry_content==first+1) continue;
        if (p->empty || anchor->offset>lines[metrics.lines-1].end) {
            AsterStatus status=fragment(v,anchor->node,first+(uint32_t)metrics.lines,source,anchor->group,0,
                (AsterRect){p->x,p->y+(p->empty ? 0 : metrics.height),0,0});
            if (status!=ASTER_OK) return status; continue;
        }
        size_t l=0; while (l+1<metrics.lines && anchor->offset>lines[l].end) ++l;
        const AsterTextLine *line=&lines[l]; double x=caret(v,p,line,glyphs,anchor);
        AsterStatus status=inline_fragment(v,anchor->node,first+(uint32_t)l+1,source,anchor->group-128,0,p->x+x,fragment_baseline(v,p,l,anchor->node,p->y+line->baseline),0);
        if (status!=ASTER_OK) return status;
        for (uint32_t parent=node->parent;parent!=p->parent && parent!=UINT32_MAX;parent=v->nodes[parent].parent) {
            if (v->nodes[parent].kind!=VIEW_INLINE) break;
            if (v->nodes[parent].geometry_content!=first+1) continue;
            if (v->nodes[parent].inline_box) continue; /* Edges and advances already delimit this box. */
            status=inline_fragment(v,parent,first+(uint32_t)l+1,source,anchor->group-128,0,p->x+x,fragment_baseline(v,p,l,parent,p->y+line->baseline),0); if (status!=ASTER_OK) return status;
        }
    }
    return ASTER_OK;
}
AsterStatus view_geometry_range(AsterView *v,uint32_t first,uint32_t end)
{
    uint32_t line=(uint32_t)v->fragment_count;
    for (uint32_t i=first;i<end;++i) {
        ViewNode *node=&v->nodes[i];
        if(!node->laid_out)continue;
        if (node->kind==VIEW_BLOCK || node->kind==VIEW_ATOMIC) {
            AsterRect rect={node->x,node->y,view_box_border_width(&node->box),view_box_border_height(&node->box)};
            AsterStatus status=fragment(v,i,0,i,0,0,rect);
            if (status!=ASTER_OK) return status;
            if (node->kind==VIEW_BLOCK && !view_out_of_flow(node)) for (uint32_t parent=node->parent;parent!=UINT32_MAX && v->nodes[parent].kind==VIEW_INLINE;parent=v->nodes[parent].parent) {
                const ViewNode *containing=&v->nodes[node->positioning_parent];
                AsterRect continuation={containing->x+containing->box.border[VIEW_LEFT]+containing->box.padding[VIEW_LEFT],rect.y,containing->box.content_width,rect.height};
                status=fragment(v,parent,0,i,0,0,continuation); if (status!=ASTER_OK) return status;
            }
        }
        for (ViewParagraph *p=node->paragraphs;p;p=p->next) { AsterStatus status=paragraph(v,p,&line); if (status!=ASTER_OK) return status; }
    }
    for (size_t i=first;i<end;++i) {
        ViewNode *node=&v->nodes[i]; if(!node->laid_out)continue;
        if(node->kind==VIEW_INLINE || node->kind==VIEW_TEXT) {
            double x,y;view_inline_shift(v,(uint32_t)i,node->positioning_parent,&x,&y);
            for(uint32_t f=node->fragment_first;f!=UINT32_MAX;f=v->fragments[f].next){v->fragments[f].rect.x+=x;v->fragments[f].rect.y+=y;}
        }
        bool has_area=false;
        for (uint32_t f=node->fragment_first;f!=UINT32_MAX;f=v->fragments[f].next) {
            AsterRect rect=v->fragments[f].rect; if (rect.width && rect.height) { has_area=true; break; }
        }
        for (uint32_t f=node->fragment_first;f!=UINT32_MAX;f=v->fragments[f].next) {
            AsterRect rect=v->fragments[f].rect; if (has_area && (rect.width || rect.height)) view_bounds_add(node,rect);
        }
        if (!node->has_bounds && node->fragment_first!=UINT32_MAX) view_bounds_add(node,v->fragments[node->fragment_first].rect);
    }
    return ASTER_OK;
}

AsterStatus view_geometry(AsterView *v)
{ return view_geometry_range(v,1,(uint32_t)v->count); }
