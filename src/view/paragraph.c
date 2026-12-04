/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "paragraph.h"
#include "document_selection.h"
#include "edit.h"
#include <float.h>
#include <math.h>
void view_paragraph_clear(AsterView *v,ViewParagraphWork *p)
{ html_buffer_free(v->owner,&p->text); aster_free(v->owner,p->runs); aster_free(v->owner,p->anchors); *p=(ViewParagraphWork){0}; }
AsterStatus view_paragraph_anchor(AsterView *v,ViewParagraphWork *p,uint32_t node,bool closing)
{
    if (p->text.length>UINT32_MAX) return ASTER_LIMIT;
    if (p->anchor_count==p->anchor_capacity) {
        size_t next=p->anchor_capacity ? p->anchor_capacity*2 : 8;
        if (next<p->anchor_capacity || next>SIZE_MAX/sizeof(*p->anchors)) return ASTER_LIMIT;
        ViewAnchor *anchors=aster_reallocate(v->owner,p->anchors,next*sizeof(*anchors)); if (!anchors) return ASTER_NOMEM;
        p->anchors=anchors; p->anchor_capacity=next;
    }
    p->anchors[p->anchor_count++]=(ViewAnchor){.node=node,.offset=(uint32_t)p->text.length,.after_space=p->pending_space,.closing=closing}; return ASTER_OK;
}
static AsterStatus reserve_run(AsterView *v,ViewParagraphWork *p)
{
    if (p->count==p->capacity) {
        size_t next=p->capacity ? p->capacity*2 : 8;
        if (next<p->capacity || next>SIZE_MAX/sizeof(*p->runs)) return ASTER_LIMIT;
        ViewSourceRun *runs=aster_reallocate(v->owner,p->runs,next*sizeof(*runs)); if (!runs) return ASTER_NOMEM;
        p->runs=runs; p->capacity=next;
    }
    return ASTER_OK;
}
bool view_line_aligned(const ViewNode *node)
{
    if (node->kind!=VIEW_INLINE && node->kind!=VIEW_ATOMIC) return false;
    const CssComputedValue *v=&node->style->values[CSS_VERTICAL_ALIGN];
    return v->kind==CSS_COMPUTED_KEYWORD && (v->keyword==3 || v->keyword==5 || v->keyword==6);
}
uint32_t view_line_group(const AsterView *v,uint32_t node,uint32_t parent)
{
    for(;node!=parent && node!=UINT32_MAX;node=v->nodes[node].parent)
        if(view_line_aligned(&v->nodes[node]))return node;
    return UINT32_MAX;
}
AsterStatus view_paragraph_edge(AsterView *v,ViewParagraphWork *p,uint32_t index,bool opening,double width)
{
    ViewNode *node=&v->nodes[index]; bool active=false;
    for (unsigned side=0;side<4;++side) {
        double margin=css_computed_length(node->style,(CssProperty)(CSS_MARGIN_TOP+side),width,0);
        node->box.margin[side]=isnan(margin) ? 0 : margin;
        node->box.padding[side]=css_computed_length(node->style,(CssProperty)(CSS_PADDING_TOP+side),width,0);
        node->box.border[side]=css_computed_length(node->style,(CssProperty)(CSS_BORDER_TOP_WIDTH+side),width,0);
        if ((side==VIEW_LEFT || side==VIEW_RIGHT) && (node->box.margin[side] || node->box.padding[side] || node->box.border[side])) active=true;
    }
    node->inline_box=active; if (!active && !view_line_aligned(node)) return ASTER_OK;
    if (p->text.length>UINT32_MAX) return ASTER_LIMIT;
    bool rtl=node->style->values[CSS_DIRECTION].keyword==1; unsigned side=opening!=rtl ? VIEW_LEFT : VIEW_RIGHT;
    AsterStatus status=reserve_run(v,p); if (status!=ASTER_OK) return status;
    p->runs[p->count++]=(ViewSourceRun){.node=index,.begin=(uint32_t)p->text.length,.end=(uint32_t)p->text.length,
        .kind=opening ? ASTER_TEXT_INLINE_START : ASTER_TEXT_INLINE_END,.after_space=p->pending_space,
        .break_shaping=node->box.margin[side] || node->box.padding[side] || node->box.border[side],
        .object={.advance=(float)(node->box.margin[side]+node->box.padding[side]+node->box.border[side])}};
    return ASTER_OK;
}
static AsterStatus append(AsterView *v,ViewParagraphWork *p,uint32_t node,uint32_t cp,const AsterTextObject *object)
{
    if (p->text.length>UINT32_MAX-4) return ASTER_LIMIT;
    bool new_run=!p->count || object || p->runs[p->count-1].atomic || p->runs[p->count-1].kind || p->runs[p->count-1].node!=node;
    if (new_run) { AsterStatus status=reserve_run(v,p); if (status!=ASTER_OK) return status; }
    uint32_t begin=(uint32_t)p->text.length;
    if (!html_buffer_cp(v->owner,&p->text,cp)) return ASTER_NOMEM;
    if (new_run) p->runs[p->count++]=(ViewSourceRun){.node=node,.begin=begin,.atomic=object!=NULL,.object=object ? *object : (AsterTextObject){0}};
    p->runs[p->count-1].end=(uint32_t)p->text.length; p->last_cp=cp;
    return ASTER_OK;
}
static AsterStatus pending(AsterView *v,ViewParagraphWork *p)
{
    bool emit=p->pending_space && p->text.length && p->last_cp!='\n'; p->pending_space=false;
    if (!emit) return ASTER_OK;
    if (p->text.length==UINT32_MAX) return ASTER_LIMIT;
    uint32_t offset=(uint32_t)p->text.length; size_t first=p->count;
    while (first && p->runs[first-1].kind && p->runs[first-1].after_space && p->runs[first-1].begin==offset) --first;
    bool merge=first && !p->runs[first-1].kind && !p->runs[first-1].atomic && p->runs[first-1].node==p->space_node;
    if (!merge) { AsterStatus status=reserve_run(v,p); if (status!=ASTER_OK) return status; }
    if (!html_buffer_cp(v->owner,&p->text,' ')) return ASTER_NOMEM;
    for (size_t i=first;i<p->count;++i) { ++p->runs[i].begin; ++p->runs[i].end; p->runs[i].after_space=false; }
    if (merge) ++p->runs[first-1].end;
    else {
        memmove(p->runs+first+1,p->runs+first,(p->count-first)*sizeof(*p->runs)); ++p->count;
        p->runs[first]=(ViewSourceRun){.node=p->space_node,.begin=offset,.end=offset+1};
    }
    for (size_t i=0;i<p->anchor_count;++i) if (p->anchors[i].after_space && p->anchors[i].offset==offset) {
        ++p->anchors[i].offset; p->anchors[i].after_space=false;
    }
    p->last_cp=' ';
    return p->capture?view_selection_record(v,p->capture,p->space_node,offset,offset+1,p->space_first,p->space_last):ASTER_OK;
}
AsterStatus view_paragraph_break(AsterView *v,ViewParagraphWork *p,uint32_t node)
{ p->pending_space=false; p->had_break=true; return append(v,p,node,'\n',NULL); }
AsterStatus view_paragraph_object(AsterView *v,ViewParagraphWork *p,uint32_t node,AsterTextObject object)
{
    AsterStatus status=pending(v,p); if (status!=ASTER_OK) return status;
    return append(v,p,node,0xfffc,&object);
}
/* DOM strings can contain WTF-8 surrogates. Replace each scalar-sized surrogate
 * once, rather than turning its three bytes into three replacement glyphs. */
static uint32_t next(const char *text,size_t length,size_t *at)
{
    unsigned c=(unsigned char)text[(*at)++],need=0; uint32_t cp=c,minimum=0;
    if (c<128) return c;
    if (c>=0xc2 && c<=0xdf) { need=1; cp=c&31; minimum=0x80; }
    else if (c>=0xe0 && c<=0xef) { need=2; cp=c&15; minimum=0x800; }
    else if (c>=0xf0 && c<=0xf4) { need=3; cp=c&7; minimum=0x10000; }
    else return 0xfffd;
    for (unsigned i=0;i<need;++i) {
        if (*at>=length || ((unsigned char)text[*at]&0xc0)!=0x80) return 0xfffd;
        cp=(cp<<6)|((unsigned char)text[(*at)++]&63);
    }
    return cp<minimum || cp>0x10ffff || (cp>=0xd800 && cp<=0xdfff) ? 0xfffd : cp;
}
AsterStatus view_paragraph_text(AsterView *v,ViewParagraphWork *p,uint32_t index)
{
    ViewNode *node=&v->nodes[index]; AsterStringView source=aster_node_data(node->node); const CssComputed *s=node->style;
    if(node->disclosure_marker){
        bool open;aster_node_attribute(dom_summary_owner(node->node),"open",&open);
        const char *glyph=open?"▾ ":"▸ ";
        source=(AsterStringView){glyph,strlen(glyph)};
    }else if(node->node->type==ASTER_NODE_ELEMENT && dom_file_input(node->node)){
        bool multiple=false;dom_control_attr(node->node,"multiple",&multiple);
        const char *label=node->pseudo==CSS_PSEUDO_FILE_BUTTON?(multiple?"Choose Files":"Choose File"):
                                                           (multiple?"No files chosen":"No file chosen");
        source=(AsterStringView){label,strlen(label)};
    }else if(node->pseudo){uint32_t box=node->parent;while(box!=UINT32_MAX && v->nodes[box].owned_style)box=v->nodes[box].parent;
        source=box!=UINT32_MAX?css_computed_text(v->nodes[box].style,CSS_CONTENT):(AsterStringView){"",0};}
    uint16_t ws=s->values[CSS_WHITE_SPACE].keyword;
    bool collapse=(ws==0 || ws==2 || ws==4);
    bool newlines=(ws!=0 && ws!=2);
    if (s->values[CSS_TEXT_TRANSFORM].keyword!=0) return ASTER_UNSUPPORTED;
    uint32_t units=0;
    for (size_t at=0;at<source.length;) {
        uint32_t cp=next(source.data,source.length,&at),from=units;
        if(p->capture)units+=cp>0xffff?2:1;
        if (cp=='\r') { if (at<source.length && source.data[at]=='\n') { ++at;if(p->capture)++units; } cp='\n'; }
        if (newlines && cp=='\n') {
            uint32_t byte=(uint32_t)p->text.length;
            AsterStatus status=view_paragraph_break(v,p,index);
            if(status==ASTER_OK && p->capture)status=view_selection_record(v,p->capture,index,byte,byte+1,from,units);
            if(status!=ASTER_OK)return status;
            continue;
        }
        if (collapse && (cp==' ' || cp=='\t' || cp=='\n' || cp=='\f')) {
            if(!p->pending_space){p->space_node=index;p->space_first=from;}
            if(p->capture && p->space_node==index)p->space_last=units;
            p->pending_space=true;continue;
        }
        AsterStatus status=pending(v,p); if (status!=ASTER_OK) return status;
        uint32_t byte=(uint32_t)p->text.length;
        status=append(v,p,index,cp,NULL);
        if(status==ASTER_OK && p->capture)status=view_selection_record(v,p->capture,index,byte,(uint32_t)p->text.length,from,units);
        if(status!=ASTER_OK)return status;
    }
    return ASTER_OK;
}
static const char *language(AsterNode *node)
{
    for (;node;node=node->parent) {
        AsterStringView value=aster_node_attribute(node,"lang",NULL); if (value.length) return value.data;
    }
    return "und";
}
AsterStatus view_paragraph_text_style(AsterView *v,uint32_t index,uint32_t *fonts,AsterTextStyle *style)
{
    const CssComputed *s=v->nodes[index].style;
    AsterStatus status=view_fonts_style(v->fonts,s,language(v->nodes[index].node),fonts,32,style); if (status!=ASTER_OK) return status;
    style->pixel_metrics=true;
    if (view_kw_is(s,CSS_LINE_HEIGHT,0)) { style->line_height=0; style->line_height_set=false; }
    uint16_t ws=s->values[CSS_WHITE_SPACE].keyword;
    style->trim_spaces=(ws==0 || ws==2 || ws==4);
    style->nowrap=(ws==2 || ws==1);
    bool rtl=style->direction==ASTER_DIRECTION_RTL;
    uint16_t ta=s->values[CSS_TEXT_ALIGN].keyword;
    if (ta==4) style->align=ASTER_TEXT_CENTER;
    else if (ta==3 || (ta==0 && rtl) || (ta==1 && !rtl)) style->align=ASTER_TEXT_RIGHT;
    return ASTER_OK;
}
void view_paragraph_free(AsterView *v,ViewParagraph *p)
{ if (p) { if(v->selection_hit==p)v->selection_hit=NULL;view_selection_map_free(v,p->selection);view_ellipsis_free(v,p);aster_text_layout_destroy(p->layout); aster_free(v->owner,p->runs); aster_free(v->owner,p->anchors); aster_free(v->owner,p); } }
AsterStatus view_inline_extents(AsterView *v,uint32_t index,float *ascent,float *descent)
{
    uint32_t fonts[32]; AsterTextStyle style; AsterStatus status=view_fonts_require_metrics(v->fonts,v->nodes[index].style);
    if(status==ASTER_OK)status=view_paragraph_text_style(v,index,fonts,&style);
    AsterFontMetrics metrics={0};
    if (status==ASTER_OK) status=aster_text_font_metrics(v->text,fonts[0],style.size,&metrics);
    if (status==ASTER_OK) { *ascent=roundf(metrics.ascent); *descent=roundf(metrics.descent); }
    return status;
}
typedef struct {AsterView *view;ViewParagraphWork *work;ViewFontVisibility *hidden;size_t run;uint32_t node,begin,end;} FontDemand;
static AsterStatus font_demand_flush(FontDemand *d)
{
    if(d->node==UINT32_MAX)return ASTER_OK;
    return view_fonts_text_visibility(d->view->fonts,d->view->nodes[d->node].style,
        html_string(&d->work->text)+d->begin,d->end-d->begin,d->hidden,d->begin);
}
static AsterStatus font_demand_cluster(void *context,uint32_t begin,uint32_t end)
{
    FontDemand *d=context;ViewParagraphWork *w=d->work;
    while(d->run<w->count && (w->runs[d->run].kind || w->runs[d->run].end<=begin))++d->run;
    uint32_t node=d->run<w->count && !w->runs[d->run].atomic?w->runs[d->run].node:UINT32_MAX;
    /* The native shaper applies the first codepoint's style to a grapheme,
     * even when combining marks cross a DOM/style boundary. */
    if(node!=d->node || begin!=d->end){AsterStatus status=font_demand_flush(d);if(status!=ASTER_OK)return status;d->begin=begin;d->node=node;}
    d->end=end;return ASTER_OK;
}
static AsterStatus font_demand(AsterView *v,ViewParagraphWork *work,size_t length,ViewFontVisibility *hidden)
{
    if(!view_fonts_has_resources(v->fonts) || !length)return ASTER_OK;
    bool any=false;
    for(size_t i=0;i<work->count;++i){
        const ViewSourceRun *run=&work->runs[i];
        if(run->kind || run->atomic)continue;
        if(view_fonts_needs_demand(v->fonts,v->nodes[run->node].style)){any=true;break;}
    }
    if(!any)return ASTER_OK;
    FontDemand d={.view=v,.work=work,.hidden=hidden,.node=UINT32_MAX};
    AsterStatus status=aster_text_graphemes(v->text,html_string(&work->text),length,font_demand_cluster,&d);
    return status==ASTER_OK?font_demand_flush(&d):status;
}
/* Source runs follow the view tree. Keep the currently open aligned roots
 * linked so a nested aligned inline can end and rejoin the outer group. */
static AsterStatus align_run(AsterView *v,uint32_t node,uint32_t parent,const AsterTextStyle *style,
    TextVerticalSpan *spans,size_t i,uint32_t *open)
{
    uint32_t box=view_line_group(v,node,parent);
    while(*open){
        TextVerticalSpan *current=&spans[*open-1];
        if(box>=current->box && box<v->nodes[current->box].subtree_end)break;
        *open=current->outer;
    }
    if(box==UINT32_MAX)return ASTER_OK;
    if(!*open || spans[*open-1].box!=box){
        spans[i].box=box;spans[i].bottom=css_computed_keyword(v->nodes[box].style,CSS_VERTICAL_ALIGN,"bottom");
        TextVerticalSpan *root=&spans[i];
        if(node==box && style->object){
            root->strut_above=style->object->ascent;root->strut_below=style->object->descent;
        }else{
            /* A block inside an inline can split its paragraph before the
             * continuation has emitted an opening edge of its own. */
            uint32_t fonts[32];AsterTextStyle continuation;
            if(node!=box){
                AsterStatus status=view_paragraph_text_style(v,box,fonts,&continuation);
                if(status!=ASTER_OK)return status;
                style=&continuation;
            }
            text_inline_strut(v->text,style,style->fonts[0],&root->strut_above,&root->strut_below);
        }
        root->outer=*open;
        uint32_t id=(uint32_t)i+1;
        if(css_computed_keyword(v->nodes[box].style,CSS_VERTICAL_ALIGN,"middle")){
            const CssComputed *parent_style=v->nodes[v->nodes[box].parent].style;
            /* The margin box (or inline line-height box) is centered on the
             * parent's baseline minus half its x-height. Positive is down. */
            root->shift=(root->strut_above-root->strut_below-(float)parent_style->metrics.ex)*.5f;
            if(*open){
                const TextVerticalSpan *outer=&spans[*open-1];
                root->shift+=outer->shift;
                root->edge=outer->edge;
            }
        }else root->edge=id;
        *open=id;
    }
    spans[i].group=*open;
    return ASTER_OK;
}
AsterStatus view_paragraph_shape(AsterView *v,ViewParagraphWork *work,uint32_t parent,double width,bool retain,ViewParagraph **out)
{
    *out=NULL; if (!work->text.length && !work->had_break && !work->anchor_count && !work->count) return ASTER_OK;
    size_t length=work->text.length,count=work->count;
    if (length && work->last_cp=='\n' && (!count || !work->runs[count-1].kind)) --length;
    if(work->replay){
        if(work->text.length<work->replay->source_length)return ASTER_INVALID;
        length=work->replay->source_length;
    }
    while (count && (work->runs[count-1].kind ? work->runs[count-1].begin>length : work->runs[count-1].begin>=length)) --count;
    ViewParagraph *p=aster_allocate(v->owner,sizeof(*p)); if (!p) return ASTER_NOMEM;
    *p=(ViewParagraph){.source_length=(uint32_t)length,.parent=parent,.count=count,.float_aware=work->line_space!=NULL,.empty=!work->text.length && !work->had_break && !count};
    TextVerticalSpan *vertical=NULL;uint32_t open_group=0;
    AsterTextSpan stack_spans[8],*spans=NULL;
    uint32_t stack_fonts[8*32],*font_ids=NULL,paragraph_fonts[32];
    AsterTextStyle paragraph;
    ViewFontVisibility hidden={0};AsterStatus status=font_demand(v,work,length,&hidden);
    if(status==ASTER_OK)status=view_fonts_require_metrics(v->fonts,v->nodes[parent].style);
    if(status==ASTER_OK)status=view_paragraph_text_style(v,parent,paragraph_fonts,&paragraph); if (status!=ASTER_OK) goto done;
    AsterTextStyle parent_run_style=paragraph;
    if(!work->skip_indent)
        paragraph.first_line_indent=(float)css_computed_length(v->nodes[parent].style,CSS_TEXT_INDENT,isfinite(width)?width:0,0);
    paragraph.max_width=isnan(width) ? 0 : (float)fmax(FLT_MIN,width);
    if (retain && work->anchor_count) {
        p->anchors=aster_allocate(v->owner,work->anchor_count*sizeof(*p->anchors)); if (!p->anchors) { status=ASTER_NOMEM; goto done; }
        memcpy(p->anchors,work->anchors,work->anchor_count*sizeof(*p->anchors)); p->anchor_count=work->anchor_count;
    }
    if (count) {
        if (count>SIZE_MAX/(32*sizeof(*font_ids)) || count>SIZE_MAX/sizeof(*spans)) { status=ASTER_LIMIT; goto done; }
        spans=(count<=8) ? stack_spans : aster_allocate(v->owner,count*sizeof(*spans));
        font_ids=(count<=8) ? stack_fonts : aster_allocate(v->owner,count*32*sizeof(*font_ids));
        if (retain) p->runs=aster_allocate(v->owner,count*sizeof(*p->runs));
        if (!spans || !font_ids || (retain && !p->runs)) { status=ASTER_NOMEM; goto done; }
        if(work->vertical){
            vertical=aster_allocate(v->owner,count*sizeof(*vertical));
            if(!vertical){status=ASTER_NOMEM;goto done;}
            memset(vertical,0,count*sizeof(*vertical));p->vertical=true;
        }
        bool have_parent_metrics=false; AsterFontMetrics parent_metrics={0};
        const CssComputed *parent_style=v->nodes[parent].style;
        for (size_t i=0;i<count;++i) {
            ViewSourceRun *run=&work->runs[i]; spans[i]=(AsterTextSpan){.begin=run->begin,.end=run->end>length ? (uint32_t)length : run->end};
            spans[i].kind=run->kind; if (run->kind) { spans[i].advance=run->object.advance; spans[i].break_shaping=run->break_shaping; }
            const ViewNode *rn=&v->nodes[run->node];
            if (rn->style==parent_style && rn->kind==VIEW_TEXT && rn->parent==parent) {
                spans[i].style=parent_run_style;
            } else {
                status=view_paragraph_text_style(v,run->node,font_ids+i*32,&spans[i].style); if (status!=ASTER_OK) goto done;
            }
            if (run->atomic) spans[i].style.object=&run->object;
            if(vertical){
                status=align_run(v,run->node,parent,&spans[i].style,vertical,i,&open_group);
                if(status!=ASTER_OK)goto done;
            }
            if (retain) {
                AsterFontMetrics metrics={0};
                if (!run->atomic) {
                    uint32_t fid=spans[i].style.fonts[0];
                    if (fid==paragraph_fonts[0] && spans[i].style.size==parent_run_style.size) {
                        if (!have_parent_metrics) {
                            status=aster_text_font_metrics(v->text,fid,spans[i].style.size,&parent_metrics);
                            if (status!=ASTER_OK) goto done;
                            parent_metrics.ascent=roundf(parent_metrics.ascent); parent_metrics.descent=roundf(parent_metrics.descent);
                            have_parent_metrics=true;
                        }
                        metrics=parent_metrics;
                    } else {
                        status=aster_text_font_metrics(v->text,fid,spans[i].style.size,&metrics);
                        if (status!=ASTER_OK) goto done;
                        metrics.ascent=roundf(metrics.ascent); metrics.descent=roundf(metrics.descent);
                    }
                }
                p->runs[i]=(ViewRunInfo){run->node,run->atomic ? run->object.ascent : metrics.ascent,run->atomic ? run->object.descent : metrics.descent,run->begin,run->end,run->kind};
            }
        }
    }
    paragraph.caret_mapping=work->replay!=NULL;
    status=text_layout_aligned(v->text,html_string(&work->text),length,&paragraph,spans,count,hidden.ranges,hidden.count,
        work->line_space,work->space_context,work->replay?work->replay->layout:NULL,vertical,&p->layout);
 done:
    aster_free(v->owner,vertical);view_fonts_visibility_clear(v->fonts,&hidden);
    if (spans!=stack_spans) aster_free(v->owner,spans);
    if (font_ids!=stack_fonts) aster_free(v->owner,font_ids);
    if (status!=ASTER_OK) view_paragraph_free(v,p); else *out=p;
    return status;
}
AsterStatus view_paragraph_intrinsics(AsterView *v,ViewParagraphWork *work,uint32_t parent,double *min_width,double *max_width,bool *had_content)
{
    if (min_width) *min_width=0;
    if (max_width) *max_width=0;
    if (had_content) *had_content=false;
    if (!work->text.length && !work->had_break && !work->anchor_count && !work->count) return ASTER_OK;
    size_t length=work->text.length,count=work->count;
    if (length && work->last_cp=='\n' && (!count || !work->runs[count-1].kind)) --length;
    while (count && (work->runs[count-1].kind ? work->runs[count-1].begin>length : work->runs[count-1].begin>=length)) --count;
    bool empty=!work->text.length && !work->had_break && !count;
    if (had_content) *had_content=!empty;
    AsterTextSpan stack_spans[8],*spans=NULL;
    uint32_t stack_fonts[8*32],*font_ids=NULL,paragraph_fonts[32];
    AsterTextStyle paragraph;
    ViewFontVisibility hidden={0};
    AsterStatus status=font_demand(v,work,length,&hidden);
    if(status==ASTER_OK)status=view_fonts_require_metrics(v->fonts,v->nodes[parent].style);
    if(status==ASTER_OK)status=view_paragraph_text_style(v,parent,paragraph_fonts,&paragraph);
    if (status!=ASTER_OK) goto done;
    AsterTextStyle parent_run_style=paragraph;
    if(!work->skip_indent)
        paragraph.first_line_indent=(float)css_computed_length(v->nodes[parent].style,CSS_TEXT_INDENT,0,0);
    if (count) {
        if (count>SIZE_MAX/(32*sizeof(*font_ids)) || count>SIZE_MAX/sizeof(*spans)) { status=ASTER_LIMIT; goto done; }
        spans=(count<=8) ? stack_spans : aster_allocate(v->owner,count*sizeof(*spans));
        font_ids=(count<=8) ? stack_fonts : aster_allocate(v->owner,count*32*sizeof(*font_ids));
        if (!spans || !font_ids) { status=ASTER_NOMEM; goto done; }
        const CssComputed *parent_style=v->nodes[parent].style;
        for (size_t i=0;i<count;++i) {
            ViewSourceRun *run=&work->runs[i];
            spans[i]=(AsterTextSpan){.begin=run->begin,.end=run->end>length ? (uint32_t)length : run->end};
            spans[i].kind=run->kind;
            if (run->kind) { spans[i].advance=run->object.advance; spans[i].break_shaping=run->break_shaping; }
            const ViewNode *rn=&v->nodes[run->node];
            if (rn->style==parent_style && rn->kind==VIEW_TEXT && rn->parent==parent) {
                spans[i].style=parent_run_style;
            } else {
                status=view_paragraph_text_style(v,run->node,font_ids+i*32,&spans[i].style);
                if (status!=ASTER_OK) goto done;
            }
            if (run->atomic) spans[i].style.object=&run->object;
        }
    }
    float mn=0,mx=0;
    status=text_measure_intrinsics(v->text,html_string(&work->text),length,&paragraph,spans,count,hidden.ranges,hidden.count,&mn,&mx);
    if (status==ASTER_OK) {
        if (min_width) *min_width=mn;
        if (max_width) *max_width=mx;
    }
done:
    view_fonts_visibility_clear(v->fonts,&hidden);
    if (spans!=stack_spans) aster_free(v->owner,spans);
    if (font_ids!=stack_fonts) aster_free(v->owner,font_ids);
    return status;
}
