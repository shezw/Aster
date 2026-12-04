/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_TEXT_EDGES_H
#define ASTER_TEXT_EDGES_H
#include "aster/text.h"
typedef struct { uint32_t span,next,previous; size_t at; bool after; } TextEdge;
typedef struct { uint32_t first[2],last[2]; } TextEdgeSlot;
typedef struct {
    const AsterTextSpan *spans;
    TextEdge *items;
    TextEdgeSlot *slots;
    size_t count,characters;
} TextEdges;
AsterStatus text_edges_create(Aster *,const AsterTextSpan *,size_t,const uint32_t *bytes,const uint32_t *cp,size_t,size_t,TextEdges *);
void text_edges_free(Aster *,TextEdges *);
uint32_t text_edge_first(const TextEdges *,size_t at,bool after,bool reverse);
float text_edge_width(const TextEdges *,size_t at);
bool text_edge_break(const TextEdges *,size_t at,bool after);
#endif
