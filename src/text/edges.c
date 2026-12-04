/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "edges.h"
#include <string.h>
static bool separator(uint32_t cp)
{ return cp=='\n' || cp=='\r' || cp=='\v' || cp=='\f' || cp==0x2028 || cp==0x2029; }
void text_edges_free(Aster *a,TextEdges *edges)
{ aster_free(a,edges->items); aster_free(a,edges->slots); *edges=(TextEdges){0}; }
uint32_t text_edge_first(const TextEdges *edges,size_t at,bool after,bool reverse)
{ return edges->slots ? (reverse ? edges->slots[at].last[after] : edges->slots[at].first[after]) : UINT32_MAX; }
bool text_edge_break(const TextEdges *edges,size_t at,bool after)
{
    for (uint32_t e=text_edge_first(edges,at,after,false);e!=UINT32_MAX;e=edges->items[e].next) {
        const AsterTextSpan *span=&edges->spans[edges->items[e].span];
        if (span->advance || span->break_shaping) return true;
    }
    return false;
}
float text_edge_width(const TextEdges *edges,size_t at)
{
    float width=0;
    for (unsigned side=0;side<2;++side) for (uint32_t e=text_edge_first(edges,at,side,false);e!=UINT32_MAX;e=edges->items[e].next)
        width+=edges->spans[edges->items[e].span].advance;
    return width;
}
AsterStatus text_edges_create(Aster *a,const AsterTextSpan *spans,size_t span_count,const uint32_t *bytes,const uint32_t *cp,
                             size_t characters,size_t length,TextEdges *out)
{
    *out=(TextEdges){.spans=spans,.characters=characters};
    for (size_t i=0;i<span_count;++i) if (spans[i].kind!=ASTER_TEXT_SPAN) ++out->count;
    if (!out->count) return ASTER_OK;
    if (out->count>UINT32_MAX || out->count>SIZE_MAX/sizeof(*out->items) || characters>=SIZE_MAX/sizeof(*out->slots)) return ASTER_LIMIT;
    out->items=aster_allocate(a,out->count*sizeof(*out->items)); out->slots=aster_allocate(a,(characters+1)*sizeof(*out->slots));
    if (!out->items || !out->slots) { text_edges_free(a,out); return ASTER_NOMEM; }
    memset(out->slots,255,(characters+1)*sizeof(*out->slots));
    uint32_t stack[256]; size_t depth=0,index=0;
    for (size_t i=0;i<span_count;++i) if (spans[i].kind!=ASTER_TEXT_SPAN) {
        size_t low=0,high=characters;
        while (low<high) { size_t mid=low+(high-low)/2; if (bytes[mid]<spans[i].begin) low=mid+1; else high=mid; }
        if ((low<characters ? bytes[low] : length)!=spans[i].begin) { text_edges_free(a,out); return ASTER_INVALID; }
        TextEdge *edge=&out->items[index]; *edge=(TextEdge){.span=(uint32_t)i,.next=UINT32_MAX,.previous=UINT32_MAX,.at=low};
        bool closing=spans[i].kind==ASTER_TEXT_INLINE_END;
        if (closing && low && !separator(cp[low-1])) { edge->at=low-1; edge->after=true; }
        else if (low<characters && !separator(cp[low])) { /* Before the next character. */ }
        else if (low && !separator(cp[low-1])) { edge->at=low-1; edge->after=true; }
        if (!closing) {
            if (depth==256) { text_edges_free(a,out); return ASTER_LIMIT; }
            stack[depth++]=(uint32_t)index;
        } else if (depth) {
            const TextEdge *open=&out->items[stack[--depth]];
            /* An empty inline's two edges stay together, on the opening side
             * of a potential line break; their source order is preserved. */
            if (spans[open->span].begin==spans[i].begin) { edge->at=open->at; edge->after=open->after; }
        }
        ++index;
    }
    for (uint32_t i=0;i<out->count;++i) {
        TextEdge *edge=&out->items[i]; TextEdgeSlot *slot=&out->slots[edge->at]; uint32_t last=slot->last[edge->after];
        edge->previous=last;
        if (last==UINT32_MAX) slot->first[edge->after]=i; else out->items[last].next=i;
        slot->last[edge->after]=i;
    }
    return ASTER_OK;
}
