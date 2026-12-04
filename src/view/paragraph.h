/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_VIEW_PARAGRAPH_H
#define ASTER_VIEW_PARAGRAPH_H
#include "view_internal.h"
#include "../text/visibility.h"
typedef struct {
    uint32_t node,begin,end;
    AsterTextObject object;
    AsterTextSpanKind kind;
    bool atomic,after_space,break_shaping;
} ViewSourceRun;
typedef struct {
    HtmlBuffer text;
    ViewSourceRun *runs;
    size_t count,capacity;
    ViewAnchor *anchors;
    size_t anchor_count,anchor_capacity;
    TextLineSpace line_space;void *space_context;
    bool pending_space,had_break,vertical,skip_indent;
    struct ViewSelectionMap *capture;
    ViewParagraph *replay;
    uint32_t space_first,space_last;
    uint32_t space_node,last_cp;
} ViewParagraphWork;
bool view_line_aligned(const ViewNode *);
uint32_t view_line_group(const AsterView *,uint32_t node,uint32_t parent);
AsterStatus view_paragraph_text_style(AsterView *,uint32_t,uint32_t *,AsterTextStyle *);
void view_paragraph_clear(AsterView *,ViewParagraphWork *);
AsterStatus view_paragraph_text(AsterView *,ViewParagraphWork *,uint32_t node);
AsterStatus view_paragraph_break(AsterView *,ViewParagraphWork *,uint32_t node);
AsterStatus view_paragraph_object(AsterView *,ViewParagraphWork *,uint32_t node,AsterTextObject);
AsterStatus view_paragraph_anchor(AsterView *,ViewParagraphWork *,uint32_t node,bool closing);
AsterStatus view_paragraph_edge(AsterView *,ViewParagraphWork *,uint32_t node,bool opening,double containing_width);
AsterStatus view_inline_extents(AsterView *,uint32_t node,float *ascent,float *descent);
/* Does not consume the builder; caller clears it after use. NULL layout means
 * only collapsed whitespace was present. A retained result owns run metadata. */
AsterStatus view_paragraph_shape(AsterView *,ViewParagraphWork *,uint32_t parent,double width,bool retain,ViewParagraph **);
AsterStatus view_paragraph_intrinsics(AsterView *,ViewParagraphWork *,uint32_t parent,double *min_width,double *max_width,bool *had_content);
AsterStatus view_shape_inline_content(AsterView *,uint32_t,ViewParagraph **);
void view_paragraph_free(AsterView *,ViewParagraph *);
AsterStatus view_intrinsics(AsterView *,uint32_t node,unsigned depth);
/* VIEW_MINIMUM_WIDTH uses the item's minimum size when its preferred width
 * depends on the containing block (CSS Grid, minimum contribution). */
typedef enum { VIEW_MIN_CONTENT_WIDTH,VIEW_MAX_CONTENT_WIDTH,VIEW_MINIMUM_WIDTH } ViewIntrinsicWidth;
double view_intrinsic_outer_width(const ViewNode *,ViewIntrinsicWidth);
#endif
