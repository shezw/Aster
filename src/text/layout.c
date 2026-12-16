/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "text_internal.h"
#include "visibility.h"
#include "layout_cache.h"
#include "edges.h"
#if !MCU_OPTIMIZE
#include "hb-ot.h"
#endif
#include "bidi.h"
#include "linebreak.h"
#include "graphemebreak.h"
#include <limits.h>
#include <stdlib.h>
#include <math.h>

enum { TEXT_WORK_INLINE = 64 };
typedef struct {
    uint32_t *cp, *bytes, *font, *run, *span, *cell;
#if !MCU_OPTIMIZE
    hb_script_t *script;
#endif
    TextBidiType *types;
    TextBidiLevel *levels;
    TextBidiIndex *map;
    char *line_break, *grapheme;
    uint8_t *hidden;
    float *advances;
    size_t count;
    TextVerticalSpan *vertical;
    uint32_t group_head;
    TextEdges edges;
    TextBidiContext bidi;
    bool inline_buf,all_ascii_printable,ascii_ltr;
    uint32_t inline_cp[TEXT_WORK_INLINE], inline_bytes[TEXT_WORK_INLINE];
    uint32_t inline_font[TEXT_WORK_INLINE], inline_run[TEXT_WORK_INLINE], inline_span[TEXT_WORK_INLINE];
#if !MCU_OPTIMIZE
    hb_script_t inline_script[TEXT_WORK_INLINE];
#endif
    TextBidiType inline_types[TEXT_WORK_INLINE];
    TextBidiLevel inline_levels[TEXT_WORK_INLINE];
    TextBidiIndex inline_map[TEXT_WORK_INLINE];
    char inline_line_break[TEXT_WORK_INLINE], inline_grapheme[TEXT_WORK_INLINE];
    float inline_advances[TEXT_WORK_INLINE];
} TextWork;
typedef struct { size_t start, end; bool visited; } TextRun;
typedef struct {
    const AsterTextStyle *source;
    uint32_t fonts[ASTER_MAX_FONTS];
    int size;
    size_t font_count;
} TextStyle;

static void work_free(Aster *a, TextWork *w)
{
    if (!w->inline_buf) {
        aster_free(a,w->cp); aster_free(a,w->bytes); aster_free(a,w->font); aster_free(a,w->run);
        aster_free(a,w->span);
#if !MCU_OPTIMIZE
        aster_free(a,w->script);
#endif
        aster_free(a,w->types);
        aster_free(a,w->levels); aster_free(a,w->map); aster_free(a,w->line_break);
        aster_free(a,w->grapheme); aster_free(a,w->advances);
    }
    aster_free(a,w->cell);
    aster_free(a,w->hidden);
    text_edges_free(a,&w->edges);
    text_bidi_close(&w->bidi);
}
static bool work_create(Aster *a, TextWork *w, const char *utf8, size_t length)
{
    bool ascii_print=true;
    if (length<=TEXT_WORK_INLINE) {
        w->inline_buf=true;
        w->cp=w->inline_cp; w->bytes=w->inline_bytes; w->font=w->inline_font;
        w->run=w->inline_run; w->span=w->inline_span;
#if !MCU_OPTIMIZE
        w->script=w->inline_script;
#endif
        w->types=w->inline_types; w->levels=w->inline_levels; w->map=w->inline_map;
        w->line_break=w->inline_line_break; w->grapheme=w->inline_grapheme;
        w->advances=w->inline_advances;
        size_t j=0;
        for (size_t i=0;i<length;++j) {
            unsigned char c=(unsigned char)utf8[i];
            w->bytes[j]=(uint32_t)i;
            if (c<0x80) {
                w->cp[j]=c; ++i;
                if (c<0x20 || c>0x7e) ascii_print=false;
            } else {
                ascii_print=false;
                i+=aster_text_decode((const unsigned char *)utf8+i,length-i,&w->cp[j]);
            }
        }
        w->count=j;
        w->all_ascii_printable=ascii_print;
        memset(w->advances,0,(j?j:1)*sizeof(float));
        return true;
    }
    uint32_t cp;
    for (size_t i=0;i<length;) {
        unsigned char c=(unsigned char)utf8[i];
        if (c<0x80) { if (c<0x20 || c>0x7e) ascii_print=false; ++i; }
        else { ascii_print=false; i+=aster_text_decode((const unsigned char *)utf8+i,length-i,&cp); }
        ++w->count;
    }
    w->all_ascii_printable=ascii_print;
    size_t count=w->count ? w->count : 1;
    if (count<=TEXT_WORK_INLINE) {
        w->inline_buf=true;
        w->cp=w->inline_cp; w->bytes=w->inline_bytes; w->font=w->inline_font;
        w->run=w->inline_run; w->span=w->inline_span;
#if !MCU_OPTIMIZE
        w->script=w->inline_script;
#endif
        w->types=w->inline_types; w->levels=w->inline_levels; w->map=w->inline_map;
        w->line_break=w->inline_line_break; w->grapheme=w->inline_grapheme;
        w->advances=w->inline_advances;
    } else {
#define WORK_ALLOC(field) do { w->field=aster_allocate(a,count*sizeof(*w->field)); if (!w->field) return false; } while (0)
        WORK_ALLOC(cp); WORK_ALLOC(bytes); WORK_ALLOC(font); WORK_ALLOC(run); WORK_ALLOC(span);
#if !MCU_OPTIMIZE
        WORK_ALLOC(script);
#endif
        WORK_ALLOC(types); WORK_ALLOC(levels); WORK_ALLOC(map);
        WORK_ALLOC(line_break); WORK_ALLOC(grapheme); WORK_ALLOC(advances);
#undef WORK_ALLOC
    }
    for (size_t i=0,j=0;i<length;++j) {
        w->bytes[j]=(uint32_t)i; i+=aster_text_decode((const unsigned char *)utf8+i,length-i,&w->cp[j]);
    }
    memset(w->advances,0,count*sizeof(float));
    return true;
}
static AsterStatus caret_map(AsterTextLayout *l,TextWork *w,size_t length)
{
    size_t count=0;for(size_t i=0;i<w->count;++i)if(!i||w->grapheme[i-1]!=GRAPHEMEBREAK_NOBREAK)++count;
    if(count>(SIZE_MAX-sizeof(TextCaretMap))/sizeof(TextCaretCell))return ASTER_LIMIT;
    l->carets=aster_allocate(l->text->owner,sizeof(TextCaretMap)+count*sizeof(TextCaretCell));
    if(!l->carets)return ASTER_NOMEM;l->carets->count=count;l->carets->length=(uint32_t)length;
    if(!w->count)return ASTER_OK;
    w->cell=aster_allocate(l->text->owner,w->count*sizeof(*w->cell));if(!w->cell)return ASTER_NOMEM;
    uint32_t cell=0;
    for(size_t i=0;i<w->count;++i){
        if(!i||w->grapheme[i-1]!=GRAPHEMEBREAK_NOBREAK){
            if(i)l->carets->cells[cell++].end=w->bytes[i];
            l->carets->cells[cell]=(TextCaretCell){.begin=w->bytes[i],.end=(uint32_t)length,.line=UINT32_MAX};
        }
        w->cell[i]=cell;
    }
    return ASTER_OK;
}
static void set_caret_cell(AsterTextLayout *l,uint32_t index,float left,float right,bool rtl,uint8_t level)
{
    TextCaretCell *cell=&l->carets->cells[index];
    if(cell->line==(uint32_t)l->metrics.lines) {
        left=fminf(left,fminf(cell->leading,cell->trailing));
        right=fmaxf(right,fmaxf(cell->leading,cell->trailing));
    }
    cell->line=(uint32_t)l->metrics.lines;cell->level=level;
    cell->leading=rtl?right:left;
    cell->trailing=rtl?left:right;
}

/* A selected mandatory separator paints the font's space advance past the
 * edge of the line. It has no layout advance and never rewraps the paragraph. */
static AsterStatus caret_separator(AsterTextLayout *l,TextWork *w,size_t at,const TextStyle *style,bool rtl)
{
    AsterFont *font=aster_font(l->text,style->fonts[0]);
    if(!font || !font->face->units_per_EM || !l->metrics.lines)return ASTER_INVALID;
    FT_Face face=font->face;
    FT_UInt space=FT_Get_Char_Index(face,' ');
    float width=style->source->size*.25f;
    if(space){
        if(FT_Load_Glyph(face,space,FT_LOAD_NO_SCALE|FT_LOAD_NO_BITMAP))return aster_text_error(l->text,ASTER_CORRUPT);
        width=face->glyph->metrics.horiAdvance*style->source->size/face->units_per_EM;
    }
    const AsterTextLine *line=&l->lines[l->metrics.lines-1];
    TextCaretCell *cell=&l->carets->cells[w->cell[at]];
    cell->line=(uint32_t)l->metrics.lines-1;
    cell->leading=rtl?line->x:line->x+line->width;
    cell->trailing=cell->leading+(rtl?-width:width);
    cell->level=rtl?1:0;cell->paragraph_rtl=rtl;
    return ASTER_OK;
}

static void caret_scalar(AsterTextLayout *l,TextWork *w,size_t at,float left,float right,bool rtl)
{
    if(l->carets)set_caret_cell(l,w->cell[at],left,right,rtl,(uint8_t)w->levels[at]);
}

#if !MCU_OPTIMIZE
static void caret_cluster(AsterTextLayout *l,TextWork *w,size_t begin,size_t end,float left,float right,bool rtl,
                          hb_font_t *font,hb_codepoint_t glyph,float glyph_origin,float scale)
{
    if(!l->carets||begin>=end)return;
    uint32_t first=w->cell[begin],last=w->cell[end-1];unsigned count=last-first+1;
    unsigned actual=0,total=font&&count>1?hb_ot_layout_get_ligature_carets(font,HB_DIRECTION_LTR,glyph,0,&actual,NULL):0;
    /* GDEF coordinates are physical x positions. Use them only when the font
     * supplies exactly the required, ordered, in-advance boundaries. */
    bool defined=total==count-1 && count>1;float previous=left;
    if(defined)for(unsigned i=0;i<total;++i){hb_position_t pos=0;actual=1;hb_ot_layout_get_ligature_carets(font,HB_DIRECTION_LTR,glyph,i,&actual,&pos);
        float x=glyph_origin+pos/64.0f*scale;if(actual!=1||!isfinite(x)||x<previous||x>right){defined=false;break;}previous=x;}
    for(uint32_t i=first;i<=last;++i){
        unsigned logical=i-first,physical=rtl?count-1-logical:logical;
        float a=left+(right-left)*physical/count,b=left+(right-left)*(physical+1)/count;
        if(defined){hb_position_t pos=0;if(physical){actual=1;hb_ot_layout_get_ligature_carets(font,HB_DIRECTION_LTR,glyph,physical-1,&actual,&pos);a=glyph_origin+pos/64.0f*scale;}
            if(physical+1<count){actual=1;hb_ot_layout_get_ligature_carets(font,HB_DIRECTION_LTR,glyph,physical,&actual,&pos);b=glyph_origin+pos/64.0f*scale;}}
        set_caret_cell(l,i,a,b,rtl,(uint8_t)w->levels[begin]);
    }
}
static bool neutral_script(hb_script_t script)
{ return script==HB_SCRIPT_COMMON || script==HB_SCRIPT_INHERITED || script==HB_SCRIPT_UNKNOWN; }
static void itemize_scripts(TextWork *w,size_t start,size_t end)
{
    if (w->all_ascii_printable) {
        for (size_t i=start;i<end;++i) w->script[i]=HB_SCRIPT_LATIN;
        return;
    }
    hb_unicode_funcs_t *unicode=hb_unicode_funcs_get_default();
    for (size_t i=start;i<end;++i) w->script[i]=hb_unicode_script(unicode,w->cp[i]);
    hb_script_t previous=HB_SCRIPT_UNKNOWN;
    for (size_t i=start;i<end;++i) {
        if (neutral_script(w->script[i])) w->script[i]=previous;
        else previous=w->script[i];
    }
    previous=HB_SCRIPT_LATIN;
    for (size_t i=end;i>start;) {
        --i;
        if (neutral_script(w->script[i])) w->script[i]=previous;
        else previous=w->script[i];
    }
}
#endif

static void set_linebreaks_fast(const TextWork *w,const char *language)
{
    if(w->ascii_ltr){
        bool simple=true;
        for(size_t i=0;i<w->count;++i){
            uint32_t c=w->cp[i];
            if(!((c>='a' && c<='z') || (c>='A' && c<='Z') || (c>='0' && c<='9') || c==' ' || c=='_')){
                simple=false;break;
            }
        }
        if(simple){
            for(size_t i=0;i+1<w->count;++i)
                w->line_break[i]=(w->cp[i]==' ' && w->cp[i+1]!=' ') ? LINEBREAK_ALLOWBREAK : LINEBREAK_NOBREAK;
            w->line_break[w->count-1]=LINEBREAK_ALLOWBREAK;
            return;
        }
    }
    set_linebreaks_utf32(w->cp,w->count,language,w->line_break);
}
static void itemize(AsterText *t,TextWork *w,size_t start,size_t end,const TextStyle *styles)
{
#if !MCU_OPTIMIZE
    itemize_scripts(w,start,end);
#endif
    if(w->ascii_ltr && start<end){
        uint32_t s0=w->span[start];
        if(!styles[s0].source->object){
            bool same_span=true;
            uint64_t m0=0,m1=0;
            for(size_t i=start;i<end;++i){
                if(w->span[i]!=s0){same_span=false;break;}
                uint32_t c=w->cp[i];
                if(c<64)m0|=UINT64_C(1)<<c;
                else m1|=UINT64_C(1)<<(c-64);
            }
            if(same_span){
                uint32_t f0_id=styles[s0].fonts[0];
                AsterFont *f0=aster_font(t,f0_id);
                if(f0 && !f0->range_count && ((f0->ascii_known[0]&m0)==m0) && ((f0->ascii_covered[0]&m0)==m0) &&
                   ((f0->ascii_known[1]&m1)==m1) && ((f0->ascii_covered[1]&m1)==m1)){
                    for(size_t i=start;i<end;++i)w->font[i]=f0_id;
                    return;
                }
            }
        }
    }
    for (size_t i=start;i<end;) {
        size_t stop=i+1;
        while (stop<end && !styles[w->span[i]].source->object && !styles[w->span[stop]].source->object &&
               w->grapheme[stop-1]==GRAPHEMEBREAK_NOBREAK) ++stop;
        const uint32_t *font_order=styles[w->span[i]].fonts;
        size_t best=font_order[0], score=0;
        for (size_t index=0;index<styles[w->span[i]].font_count;++index) {
            uint32_t font=font_order[index];
            size_t covered=0;
            for (size_t j=i;j<stop;++j)
                if (aster_text_ignorable(w->cp[j]) || aster_font_covers(t,aster_font(t,font),w->cp[j])) ++covered;
            if (covered>score) { best=font; score=covered; }
            if (covered==stop-i) break;
        }
        for (size_t j=i;j<stop;++j) {
            w->font[j]=(uint32_t)best;
            w->span[j]=w->span[i];
#if !MCU_OPTIMIZE
            w->script[j]=w->script[i];
#endif
        }
        i=stop;
    }
}
static AsterStatus append_glyph(AsterTextLayout *l, AsterGlyph glyph)
{
    if (l->metrics.glyphs==l->capacity) {
        size_t next=l->capacity ? l->capacity*2 : 8;
        if (next<l->capacity || next>SIZE_MAX/sizeof(*l->glyphs)) return ASTER_LIMIT;
        AsterGlyph *p=aster_reallocate(l->text->owner,l->glyphs,next*sizeof(*p));
        if (!p) return ASTER_NOMEM;
        l->glyphs=p; l->capacity=next;
    }
    l->glyphs[l->metrics.glyphs++]=glyph;
    return ASTER_OK;
}
static AsterStatus edge_run(AsterTextLayout *,TextWork *,size_t,bool,bool,bool,float *,float,uint8_t);
static AsterStatus edge_gap(AsterTextLayout *l,TextWork *w,size_t gap,bool reverse,float *pen,float baseline,uint8_t level)
{
    AsterStatus status=edge_run(l,w,reverse ? gap : gap-1,!reverse,reverse,true,pen,baseline,level);
    if (status==ASTER_OK) status=edge_run(l,w,reverse ? gap-1 : gap,reverse,reverse,true,pen,baseline,level);
    return status;
}
#if MCU_OPTIMIZE
static AsterStatus nominal_at(AsterText *t,AsterFont *font,uint32_t cp,bool rtl,TextNominalGlyph *glyph)
{
    if(aster_text_ignorable(cp)) {
        *glyph=(TextNominalGlyph){0};
        return ASTER_OK;
    }
    if(rtl)text_bidi_mirror(cp,&cp);
    return text_nominal_glyph(t,font,cp,glyph);
}

/* Both passes use the same advances. Legacy pair kerning belongs to the
 * first visual glyph so its caret edge and the next origin also agree. */
static AsterStatus nominal_run(AsterTextLayout *l,TextWork *w,const TextStyle *style,
                              TextRun run,bool emit,bool measure,float *pen,float baseline)
{
    AsterText *t=l->text;
    AsterFont *font=aster_font(t,w->font[run.start]);
    uint8_t level=w->levels[run.start];
    bool rtl=(level&1)!=0;
    float scale=style->size<64 ? style->size/64.f : 1.f;
    size_t count=run.end-run.start;
    for(size_t visual=0;visual<count;++visual) {
        size_t at=rtl ? run.end-1-visual : run.start+visual;
        TextNominalGlyph glyph;
        AsterStatus status=nominal_at(t,font,w->cp[at],rtl,&glyph);
        if(status!=ASTER_OK)return status;
        float advance=glyph.advance_26_6/64.f*scale;
        if(FT_HAS_KERNING(font->face) && glyph.glyph && visual+1<count) {
            TextNominalGlyph next;
            status=nominal_at(t,font,w->cp[rtl?at-1:at+1],rtl,&next);
            if(status!=ASTER_OK)return status;
            FT_Vector pair={0};
            if(next.glyph && FT_Get_Kerning(font->face,glyph.glyph,next.glyph,FT_KERNING_UNFITTED,&pair))
                return aster_text_error(t,ASTER_CORRUPT);
            advance+=pair.x/64.f*scale;
        }
        if(emit) {
            if(visual) {
                status=edge_gap(l,w,rtl?at+1:at,rtl,pen,baseline,level);
                if(status!=ASTER_OK)return status;
            }
            bool invisible=!glyph.size_key || (w->hidden && w->hidden[at]);
            bool bold=style->source->synthetic_bold && !(font->face->style_flags & FT_STYLE_FLAG_BOLD);
            status=append_glyph(l,(AsterGlyph){font->id,glyph.glyph,w->bytes[at],*pen,baseline,
                advance,w->span[at],(uint32_t)style->size,level,invisible,bold});
            if(status!=ASTER_OK)return status;
            caret_scalar(l,w,at,*pen,*pen+advance,rtl);
        }
        if(!emit || measure) w->advances[at]+=advance;
        *pen+=advance;
    }
    return ASTER_OK;
}
#endif

static AsterStatus shape_text_run(AsterTextLayout *l, TextWork *w, const TextStyle *styles,
                            size_t line_start, size_t line_end, TextRun run,
                            bool emit, bool measure, float *pen, float baseline)
{
    AsterText *t=l->text; uint32_t font=w->font[run.start];
    const TextStyle *style=&styles[w->span[run.start]];
    if (style->source->object) {
        float advance=style->source->object->advance;
        AsterStatus status=ASTER_OK;
        if (emit) caret_scalar(l,w,run.start,*pen,*pen+advance,(w->levels[run.start]&1)!=0);
        if (emit) status=append_glyph(l,(AsterGlyph){UINT32_MAX,0,w->bytes[run.start],*pen,baseline,advance,w->span[run.start],0,w->levels[run.start],false,false});
        if (!emit || measure) w->advances[run.start]+=advance;
        *pen+=advance; return status;
    }
    AsterStatus s=ASTER_OK;
#if MCU_OPTIMIZE
    s=aster_font_size(t,font,style->size);
    if (s!=ASTER_OK) return s;
    (void)line_start;
    (void)line_end;
    return nominal_run(l,w,style,run,emit,measure,pen,baseline);
#else
    AsterFont *af=aster_font(t,font);
    if (!af) return ASTER_INVALID;
    bool bold=emit && style->source->synthetic_bold && !(af->face->style_flags & FT_STYLE_FLAG_BOLD);
    float scale=style->size<64 ? style->size/64.0f : 1.0f;
    size_t run_len=run.end-run.start;
    bool cacheable=!w->edges.count && !l->carets && !(w->levels[run.start]&1) &&
                   run.start==line_start && run.end==line_end &&
                   run_len>0 && run_len<=TEXT_SHAPE_CACHE_MAX_LEN;
    const char *lang_str=style->source->language ? style->source->language : "und";
    size_t lang_len=0;
    uint64_t sc_hash=0;
    uint8_t sc_chars[TEXT_SHAPE_CACHE_MAX_LEN];
    if (cacheable) {
        lang_len=strlen(lang_str);
        if (lang_len>sizeof(t->shape_cache[0].lang)) cacheable=false;
    }
    if (cacheable) {
        uint64_t h=UINT64_C(14695981039346656037);
        h^=(uint64_t)font; h*=UINT64_C(1099511628211);
        h^=(uint64_t)(uint32_t)style->size; h*=UINT64_C(1099511628211);
        h^=(uint64_t)(uint32_t)w->script[run.start]; h*=UINT64_C(1099511628211);
        for (size_t i=0;i<lang_len;++i){h^=(unsigned char)lang_str[i];h*=UINT64_C(1099511628211);}
        for (size_t i=0;i<run_len;++i){
            uint32_t cp=w->cp[run.start+i];
            if (cp>=0x100u){cacheable=false;break;}
            sc_chars[i]=(uint8_t)cp;
            h^=sc_chars[i]; h*=UINT64_C(1099511628211);
        }
        sc_hash=h;
    }
    if (cacheable && !af->shaping_invalid) {
        const TextShapeEntry *ce=&t->shape_cache[sc_hash & (TEXT_SHAPE_CACHE_SLOTS-1)];
        if (ce->valid && ce->hash==sc_hash && ce->font_id==font && ce->size==style->size &&
            ce->script==w->script[run.start] && ce->len==(uint8_t)run_len &&
            ce->lang_len==(uint8_t)lang_len &&
            (!lang_len || !memcmp(ce->lang,lang_str,lang_len)) &&
            !memcmp(ce->chars,sc_chars,run_len)) {
            s=aster_font_size(t,font,style->size);
            if (s!=ASTER_OK) return s;
            for (unsigned i=0;s==ASTER_OK && i<ce->glyph_count;++i) {
                size_t cluster=line_start+ce->clusters[i];
                const TextShapedGlyph *g=&ce->glyphs[i];
                float advance=g->x_advance/64.0f*scale;
                if (emit) {
                    s=append_glyph(l,(AsterGlyph){font,g->codepoint,w->bytes[cluster],
                        *pen+g->x_offset/64.0f*scale,baseline-g->y_offset/64.0f*scale,advance,
                        w->span[cluster],(uint32_t)style->size,w->levels[cluster],
                        w->hidden && w->hidden[cluster],bold});
                }
                if (!emit || measure) w->advances[cluster]+=advance;
                *pen+=advance;
            }
            return aster_text_error(t,s);
        }
    }
    s=aster_font_size(t,font,style->size);
    if (s!=ASTER_OK) return s;
    if (!t->hb_buffer) t->hb_buffer=hb_buffer_create();
    hb_buffer_t *buffer=t->hb_buffer;
    if (!buffer || buffer==hb_buffer_get_empty() || t->scope.failed) {
        if (t->hb_buffer) { hb_buffer_destroy(t->hb_buffer); t->hb_buffer=NULL; }
        return aster_text_error(t,ASTER_NOMEM);
    }
    hb_buffer_clear_contents(buffer);
    hb_buffer_set_direction(buffer,(w->levels[run.start]&1) ? HB_DIRECTION_RTL : HB_DIRECTION_LTR);
    hb_buffer_set_script(buffer,w->script[run.start]);
    hb_buffer_set_language(buffer,hb_language_from_string(lang_str,-1));
    hb_buffer_set_cluster_level(buffer,HB_BUFFER_CLUSTER_LEVEL_MONOTONE_GRAPHEMES);
    hb_buffer_set_flags(buffer,(hb_buffer_flags_t)((run.start==line_start ? HB_BUFFER_FLAG_BOT : 0) |
                                                  (run.end==line_end ? HB_BUFFER_FLAG_EOT : 0)));
    hb_buffer_add_utf32(buffer,w->cp+line_start,(int)(line_end-line_start),
                       (unsigned)(run.start-line_start),(int)(run.end-run.start));
    hb_shape(af->hb,buffer,NULL,0);
    if (!hb_buffer_allocation_successful(buffer) || t->scope.failed) {
        s=ASTER_NOMEM;
        hb_buffer_destroy(t->hb_buffer); t->hb_buffer=NULL;
        return aster_text_error(t,s);
    }
    unsigned count=0;
    hb_glyph_info_t *info=hb_buffer_get_glyph_infos(buffer,&count);
    hb_glyph_position_t *pos=hb_buffer_get_glyph_positions(buffer,NULL);
    bool reverse=(w->levels[run.start]&1)!=0; size_t gap=reverse ? run.end-1 : run.start+1;
    float cluster_pen=*pen;unsigned cluster_first=0;
    bool can_store=cacheable && count<=TEXT_SHAPE_CACHE_MAX_LEN;
    for (unsigned i=0;s==ASTER_OK && i<count;++i) {
        size_t cluster=line_start+info[i].cluster;
        if (cluster>=line_end) { s=ASTER_CORRUPT; break; }
        if (can_store && (pos[i].x_offset<INT16_MIN || pos[i].x_offset>INT16_MAX ||
                          pos[i].y_offset<INT16_MIN || pos[i].y_offset>INT16_MAX))
            can_store=false;
        /* Zero-width boundaries retain shaping context. A boundary within a
         * ligature is placed at that cluster's logical end, without splitting
         * the glyph or introducing a wrapping opportunity. */
        while (emit && w->edges.count && s==ASTER_OK && (reverse ? gap>cluster : gap<=cluster)) {
            s=edge_gap(l,w,gap,reverse,pen,baseline,w->levels[run.start]);
            if (reverse) --gap; else ++gap;
        }
        if (s!=ASTER_OK) break;
        if(!i||info[i-1].cluster!=info[i].cluster){cluster_pen=*pen;cluster_first=i;}
        float advance=pos[i].x_advance/64.0f*scale;
        if (emit) {
            s=append_glyph(l,(AsterGlyph){font,info[i].codepoint,w->bytes[cluster],
                *pen+pos[i].x_offset/64.0f*scale,baseline-pos[i].y_offset/64.0f*scale,advance,w->span[cluster],(uint32_t)style->size,w->levels[cluster],w->hidden && w->hidden[cluster],bold});
        }
        if (!emit || measure) w->advances[cluster]+=advance;
        *pen+=advance;
        if(emit && l->carets && (i+1==count||info[i+1].cluster!=info[i].cluster)){
            size_t logical_end=reverse?(cluster_first?line_start+info[cluster_first-1].cluster:run.end):(i+1<count?line_start+info[i+1].cluster:run.end);
            caret_cluster(l,w,cluster,logical_end,cluster_pen,*pen,reverse,i==cluster_first?af->hb:NULL,
                info[cluster_first].codepoint,cluster_pen+pos[cluster_first].x_offset/64.0f*scale,scale);
        }
    }
    if (s==ASTER_OK && can_store && !af->shaping_invalid && !t->scope.failed && af->io_status==ASTER_OK) {
        TextShapeEntry *ce=&t->shape_cache[sc_hash & (TEXT_SHAPE_CACHE_SLOTS-1)];
        ce->hash=sc_hash;
        ce->font_id=font;
        ce->size=style->size;
        ce->script=w->script[run.start];
        ce->len=(uint8_t)run_len;
        ce->glyph_count=(uint8_t)count;
        ce->lang_len=(uint8_t)lang_len;
        if (lang_len) memcpy(ce->lang,lang_str,lang_len);
        memcpy(ce->chars,sc_chars,run_len);
        for (unsigned i=0;i<count;++i) {
            ce->clusters[i]=(uint8_t)info[i].cluster;
            ce->glyphs[i]=(TextShapedGlyph){info[i].codepoint,pos[i].x_advance,(int16_t)pos[i].x_offset,(int16_t)pos[i].y_offset};
        }
        ce->valid=1;
    }
    while (emit && w->edges.count && s==ASTER_OK && (reverse ? gap>run.start : gap<run.end)) {
        s=edge_gap(l,w,gap,reverse,pen,baseline,w->levels[run.start]);
        if (reverse) --gap; else ++gap;
    }
    return aster_text_error(t,s);
#endif
}
static AsterStatus edge_run(AsterTextLayout *l,TextWork *w,size_t at,bool after,bool reverse,bool emit,float *pen,float baseline,uint8_t level)
{
    if (!w->edges.count) return ASTER_OK;
    for (uint32_t e=text_edge_first(&w->edges,at,after,reverse);e!=UINT32_MAX;e=reverse ? w->edges.items[e].previous : w->edges.items[e].next) {
        uint32_t span=w->edges.items[e].span; const AsterTextSpan *edge=&w->edges.spans[span];
        AsterStatus status=ASTER_OK;
        if (emit) status=append_glyph(l,(AsterGlyph){ASTER_TEXT_EDGE_FONT,0,edge->begin,*pen,baseline,edge->advance,span,0,level,false,false});
        else if (at<w->count) w->advances[at]+=edge->advance;
        if (status!=ASTER_OK) return status;
        *pen+=edge->advance;
    }
    return ASTER_OK;
}
static AsterStatus shape_run(AsterTextLayout *l,TextWork *w,const TextStyle *styles,size_t line_start,size_t line_end,
                            TextRun run,bool emit,bool measure,float *pen,float baseline)
{
    uint8_t level=w->levels[run.start]; bool reverse=(level&1)!=0;
    AsterStatus status=edge_run(l,w,reverse ? run.end-1 : run.start,reverse,reverse,emit,pen,baseline,level);
    if (status==ASTER_OK) status=shape_text_run(l,w,styles,line_start,line_end,run,emit,measure,pen,baseline);
    if (status==ASTER_OK) status=edge_run(l,w,reverse ? run.start : run.end-1,!reverse,reverse,emit,pen,baseline,level);
    return status;
}
static bool same_shape(const TextStyle *a,const TextStyle *b)
{
    if (a->source->object || b->source->object) return false;
    if (a==b) return true;
    const char *al=a->source->language ? a->source->language : "und",*bl=b->source->language ? b->source->language : "und";
    return a->size==b->size && !strcmp(al,bl);
}
static AsterStatus shape_line(AsterTextLayout *l, TextWork *w, const TextStyle *styles,
                             size_t start, size_t end, TextBidiBase base,
                             bool emit, bool measure, float baseline, float *width)
{
    if (start==end) return edge_run(l,w,start,false,TEXT_BIDI_IS_RTL(base),emit,width,baseline,TEXT_BIDI_IS_RTL(base) ? 1 : 0);
    Aster *a=l->text->owner;
    TextRun stack_runs[32];
    TextRun *runs=(end-start<=32) ? stack_runs : aster_allocate(a,(end-start)*sizeof(*runs));
    if (!runs) return ASTER_NOMEM;
    bool reorder=emit && !w->ascii_ltr;
    if (reorder) {
        for (size_t i=start;i<end;++i) w->map[i]=(TextBidiIndex)i;
        if (!text_bidi_reorder(&w->bidi,w->types,end-start,start,base,w->levels,w->map)) { if (runs!=stack_runs) aster_free(a,runs); return ASTER_NOMEM; }
    }
    size_t count=0;
    for (size_t i=start;i<end;) {
        size_t stop=i+1;
        while (stop<end && w->font[i]==w->font[stop] &&
#if !MCU_OPTIMIZE
               w->script[i]==w->script[stop] &&
#endif
               (!w->hidden || w->hidden[i]==w->hidden[stop]) &&
               w->levels[i]==w->levels[stop] && !text_edge_break(&w->edges,stop,false) &&
               !text_edge_break(&w->edges,stop-1,true) && (!w->vertical || w->vertical[w->span[i]].group==w->vertical[w->span[stop]].group) && same_shape(&styles[w->span[i]],&styles[w->span[stop]])) ++stop;
        runs[count]=(TextRun){i,stop,false};
        if (reorder) for (size_t j=i;j<stop;++j) w->run[j]=(uint32_t)count;
        ++count; i=stop;
    }
    AsterStatus s=ASTER_OK;
    if (reorder) {
        for (size_t i=start;s==ASTER_OK && i<end;++i) {
            TextRun *run=&runs[w->run[w->map[i]]];
            if (run->visited) continue;
            run->visited=true;
            s=shape_run(l,w,styles,start,end,*run,true,measure,width,baseline);
        }
    } else for (size_t i=0;s==ASTER_OK && i<count;++i)
        s=shape_run(l,w,styles,start,end,runs[i],emit,measure,width,baseline);
    if (runs!=stack_runs) aster_free(a,runs);
    return s;
}
static bool prepare_style(AsterText *t,const AsterTextStyle *source,TextStyle *out)
{
    if (!source || !isfinite(source->size) || source->size<0 || source->size>4096 ||
        !isfinite(source->line_height) || source->line_height<0 || source->font_count>ASTER_MAX_FONTS ||
        (source->font_count && !source->fonts)) return false;
    if (source->object && (!isfinite(source->object->advance) || !isfinite(source->object->ascent) || !isfinite(source->object->descent))) return false;
    *out=(TextStyle){.source=source,.size=(int)lroundf(source->size*64)};
    uint32_t seen=0; size_t count=0;
    for (size_t i=0;i<source->font_count;++i) {
        uint32_t id=source->fonts[i]; if (!aster_font(t,id)) return false;
        uint32_t bit=UINT32_C(1)<<(id&31u);
        if (!(seen&bit)) { out->fonts[count++]=id; seen|=bit; }
    }
    for(uint32_t slot=0;slot<ASTER_MAX_FONTS;++slot){AsterFont *f=&t->fonts[slot];
        if(f->face && f->fallback && !(seen&(UINT32_C(1)<<slot)))out->fonts[count++]=f->id;
    }
    out->font_count=count;return count!=0;
}
void text_inline_strut(AsterText *t,const AsterTextStyle *style,uint32_t font,float *above,float *below)
{
    const AsterFont *af=aster_font(t,font);
    float upem,f_asc,f_desc,f_ht;
    if (af->astf.header) {
        const AstfHeader *h=af->astf.header;
        upem=(float)h->units_per_em; f_asc=(float)h->ascender; f_desc=(float)h->descender; f_ht=(float)h->height;
    } else {
        FT_Face face=af->face;
        upem=(float)face->units_per_EM; f_asc=(float)face->ascender; f_desc=(float)face->descender; f_ht=(float)face->height;
    }
    float scale=style->size/upem;
    float ascent=f_asc*scale,descent=-f_desc*scale;
    float height=style->line_height_set || style->line_height>0 ? style->line_height : f_ht*scale;
    if (height<0) height=ascent+descent;
    if (style->pixel_metrics) {
        float gap=roundf(f_ht*scale-ascent-descent);
        ascent=roundf(ascent); descent=roundf(descent);
        if (!style->line_height_set && !style->line_height) height=ascent+descent+gap;
        *above=ascent+floorf((height-ascent-descent)*.5f); *below=height-*above; return;
    }
    float leading=(height-ascent-descent)*.5f;
    *above=ascent+leading; *below=descent+leading;
}
static void line_extents(AsterText *t,const TextStyle *style,uint32_t font,float *above,float *below)
{
    if (style->source->object) { *above=style->source->object->ascent; *below=style->source->object->descent; return; }
    /* CSS explicit line-height uses the first available font's layout bounds;
     * fallback glyph metrics may enlarge the line only for normal line-height. */
    if (style->source->pixel_metrics && (style->source->line_height_set || style->source->line_height>0)) font=style->fonts[0];
    text_inline_strut(t,style->source,font,above,below);
}
static AsterStatus trimmed_edges(AsterTextLayout *l,TextWork *w,size_t start,size_t end,TextBidiBase base,float *pen,float baseline)
{
    bool reverse=TEXT_BIDI_IS_RTL(base); uint8_t level=reverse ? 1 : 0;
    for (size_t at=0;at<end-start;++at) {
        size_t i=reverse ? end-1-at : start+at;
        AsterStatus status=edge_run(l,w,i,reverse,reverse,true,pen,baseline,level);
        if (status==ASTER_OK) status=edge_run(l,w,i,!reverse,reverse,true,pen,baseline,level);
        if (status!=ASTER_OK) return status;
        caret_scalar(l,w,i,*pen,*pen,reverse);
    }
    return ASTER_OK;
}
static void include_extents(float a,float b,float *above,float *below)
{
    *above=fmaxf(*above,a);
    *below=fmaxf(*below,b);
}
static void group_extents(TextWork *w,const TextVerticalSpan *group,float a,float b,float *above,float *below)
{
    if(group->edge){
        TextVerticalSpan *edge=&w->vertical[group->edge-1];
        above=&edge->above;
        below=&edge->below;
    }
    include_extents(a-group->shift,b+group->shift,above,below);
}
static void add_line_extents(TextWork *w,uint32_t span,float a,float b,float *above,float *below)
{
    uint32_t id=w->vertical?w->vertical[span].group:0;
    if(!id){
        include_extents(a,b,above,below);
        return;
    }
    /* Activate ancestors first, then project their struts into the closest
     * line-edge group. A nested middle follows its inline parent's baseline. */
    uint32_t previous=w->group_head;
    for(uint32_t root=id;root && !w->vertical[root-1].active;){
        TextVerticalSpan *g=&w->vertical[root-1];
        g->active=true;g->above=g->strut_above;g->below=g->strut_below;
        g->next=w->group_head;w->group_head=root;root=g->outer;
    }
    for(uint32_t root=w->group_head;root!=previous;){
        TextVerticalSpan *g=&w->vertical[root-1];
        if(g->edge!=root)group_extents(w,g,g->strut_above,g->strut_below,above,below);
        root=g->next;
    }
    group_extents(w,&w->vertical[id-1],a,b,above,below);
}
static int compare_vertical(const void *left,const void *right)
{
    const TextVerticalPosition *a=left,*b=right;
    if(a->line!=b->line)return a->line<b->line?-1:1;
    return a->box<b->box?-1:a->box>b->box;
}
float text_vertical_shift(const AsterTextLayout *l,size_t line,uint32_t box)
{
    if(!l || !l->vertical_count)return 0;
    TextVerticalPosition key={.line=(uint32_t)line,.box=box};
    const TextVerticalPosition *found=bsearch(&key,l->vertical,l->vertical_count,sizeof(key),compare_vertical);
    return found?found->shift:0;
}
static float group_shift(const TextWork *w,const TextVerticalSpan *g,const AsterTextLine *line)
{
    if(!g->edge)return g->shift;
    const TextVerticalSpan *edge=&w->vertical[g->edge-1];
    float edge_baseline=line->top+(edge->bottom?line->height-edge->below:edge->above);
    return edge_baseline-line->baseline+g->shift;
}
static AsterStatus position_groups(AsterTextLayout *l,TextWork *w,const AsterTextLine *line)
{
    size_t first=l->vertical_count;
    for(uint32_t id=w->group_head;id;){
        TextVerticalSpan *g=&w->vertical[id-1];id=g->next;
        if(l->vertical_count==l->vertical_capacity){
            size_t next=l->vertical_capacity?2*l->vertical_capacity:4;
            if(next<l->vertical_capacity || next>SIZE_MAX/sizeof(*l->vertical))return ASTER_LIMIT;
            TextVerticalPosition *p=aster_reallocate(l->text->owner,l->vertical,next*sizeof(*p));
            if(!p)return ASTER_NOMEM;
            l->vertical=p;l->vertical_capacity=next;
        }
        l->vertical[l->vertical_count++]=(TextVerticalPosition){(uint32_t)l->metrics.lines,g->box,group_shift(w,g,line)};
    }
    if(l->vertical_count-first>1)qsort(l->vertical+first,l->vertical_count-first,sizeof(*l->vertical),compare_vertical);
    for(size_t i=line->first_glyph;i<line->first_glyph+line->glyph_count;++i){
        AsterGlyph *glyph=&l->glyphs[i];
        uint32_t id=w->vertical[glyph->span].group;
        if(id)glyph->y+=group_shift(w,&w->vertical[id-1],line);
    }
    return ASTER_OK;
}
static void line_metrics(AsterTextLayout *l,TextWork *w,const TextStyle *styles,const TextStyle *strut,size_t start,size_t end,float *ascent,float *descent)
{
    while(w->group_head){
        TextVerticalSpan *g=&w->vertical[w->group_head-1];g->active=false;w->group_head=g->next;
    }
    float above,below; line_extents(l->text,strut,strut->fonts[0],&above,&below);
    for (size_t i=start;i<end;++i) {
        float a,b; line_extents(l->text,&styles[w->span[i]],w->font[i],&a,&b);
        add_line_extents(w,w->span[i],a,b,&above,&below);
    }
    for (size_t i=0;i<w->edges.count;++i) {
        const TextEdge *edge=&w->edges.items[i];
        if (edge->at<start || (edge->at>=end && !(start==end && edge->at==start && !edge->after))) continue;
        const TextStyle *style=&styles[edge->span]; float a,b; line_extents(l->text,style,style->fonts[0],&a,&b);
        add_line_extents(w,edge->span,a,b,&above,&below);
    }
    float top_height=0,bottom_height=0;
    for(uint32_t id=w->group_head;id;){
        const TextVerticalSpan *g=&w->vertical[id-1];
        bool edge=g->edge==id;id=g->next;
        if(!edge)continue;
        float *height=g->bottom?&bottom_height:&top_height;
        *height=fmaxf(*height,g->above+g->below);
    }
    if(top_height>above+below)below=top_height-above;
    if(bottom_height>above+below)above=bottom_height-below;
    *ascent=above;*descent=below;
}
static TextLineBox indent_box(TextLineBox box,float indent,bool rtl,bool bounded)
{
    if (!rtl) box.left+=indent;
    if (bounded) box.width=fmaxf(0,box.width-indent);
    return box;
}
static AsterStatus emit_line(AsterTextLayout *l,TextWork *w,const TextStyle *styles,const TextStyle *strut,
                            size_t start,size_t end,size_t length,TextBidiBase base,TextLineBox box)
{
    if (l->metrics.lines==l->line_capacity) {
        size_t next=l->line_capacity ? l->line_capacity*2 : 1;
        if (next<l->line_capacity || next>SIZE_MAX/sizeof(*l->lines)) return ASTER_LIMIT;
        AsterTextLine *lines=aster_reallocate(l->text->owner,l->lines,next*sizeof(*lines));
        if (!lines) return ASTER_NOMEM;
        l->lines=lines; l->line_capacity=next;
    }
    float above,below;
    line_metrics(l,w,styles,strut,start,end,&above,&below);
    AsterTextLine line={.begin=start<w->count ? w->bytes[start] : (uint32_t)length,
        .end=end<w->count ? w->bytes[end] : (uint32_t)length,.first_glyph=l->metrics.glyphs,
        .top=box.top,.baseline=box.top+above,.height=above+below};
    size_t visible_start=start,visible_end=end;
    while (visible_start<visible_end && w->cp[visible_start]==' ' && styles[w->span[visible_start]].source->trim_spaces) ++visible_start;
    while (visible_end>visible_start && w->cp[visible_end-1]==' ' && styles[w->span[visible_end-1]].source->trim_spaces) --visible_end;
    bool reverse=TEXT_BIDI_IS_RTL(base);
    AsterStatus status=trimmed_edges(l,w,reverse ? visible_end : start,reverse ? end : visible_start,base,&line.width,line.baseline);
    if (status==ASTER_OK && (visible_start!=visible_end || start==end))
        status=shape_line(l,w,styles,visible_start,visible_end,base,true,false,line.baseline,&line.width);
    if (status==ASTER_OK) status=trimmed_edges(l,w,reverse ? start : visible_end,reverse ? visible_start : end,base,&line.width,line.baseline);
    if (status!=ASTER_OK) return status;
    line.glyph_count=l->metrics.glyphs-line.first_glyph;
    if(w->group_head){
        status=position_groups(l,w,&line);
        if(status!=ASTER_OK)return status;
    }
    line.x=box.left;
    if (box.width>0) {
        float remaining=box.width-line.width;
        /* An overflowing line aligns to its logical start (CSS Text 3 §6.1). */
        AsterTextAlign align=remaining<0 ? (reverse?ASTER_TEXT_RIGHT:ASTER_TEXT_LEFT) : strut->source->align;
        if (align==ASTER_TEXT_CENTER) line.x+=remaining*.5f;
        else if (align==ASTER_TEXT_RIGHT) line.x+=remaining;
    }
    if (line.x) for (size_t i=line.first_glyph;i<l->metrics.glyphs;++i) l->glyphs[i].x+=line.x;
    if(l->carets&&start<end){uint32_t first=w->cell[start],last=w->cell[end-1];
        for(uint32_t i=first;i<=last;++i)if(l->carets->cells[i].line==l->metrics.lines){l->carets->cells[i].paragraph_rtl=reverse;l->carets->cells[i].leading+=line.x;l->carets->cells[i].trailing+=line.x;}}
    if (!l->metrics.lines) l->metrics.first_baseline=line.baseline;
    float advance=line.width+(l->metrics.lines==0?strut->source->first_line_indent:0);
    if (advance>l->metrics.width) l->metrics.width=advance;
    if (line.height>l->metrics.line_height) l->metrics.line_height=line.height;
    l->metrics.height=line.top+line.height; l->lines[l->metrics.lines++]=line;
    return ASTER_OK;
}
AsterStatus aster_text_layout(AsterText *t,const char *utf8,size_t length,
                             const AsterTextStyle *style,AsterTextLayout **out)
{ return aster_text_layout_spans(t,utf8,length,style,NULL,0,out); }
AsterStatus aster_text_layout_spans(AsterText *t,const char *utf8,size_t length,
    const AsterTextStyle *paragraph,const AsterTextSpan *spans,size_t span_count,AsterTextLayout **out)
{return aster_text_layout_spans_hidden(t,utf8,length,paragraph,spans,span_count,NULL,0,out);}
AsterStatus aster_text_layout_spans_hidden(AsterText *t,const char *utf8,size_t length,
    const AsterTextStyle *paragraph,const AsterTextSpan *spans,size_t span_count,
    const TextHiddenRange *hidden,size_t hidden_count,AsterTextLayout **out)
{
    return aster_text_layout_spans_flow(t,utf8,length,paragraph,spans,span_count,hidden,hidden_count,NULL,NULL,out);
}
AsterStatus text_layout_aligned(AsterText *t,const char *utf8,size_t length,
    const AsterTextStyle *paragraph,const AsterTextSpan *spans,size_t span_count,
    const TextHiddenRange *hidden,size_t hidden_count,TextLineSpace space,void *space_context,const AsterTextLayout *replay,TextVerticalSpan *vertical,AsterTextLayout **out)
{
    if (out) *out=NULL;
    TextStyle strut;
    if (!t || !utf8 || !paragraph || !out || !t->font_count || !prepare_style(t,paragraph,&strut) ||
        paragraph->object ||
        paragraph->align<ASTER_TEXT_LEFT || paragraph->align>ASTER_TEXT_RIGHT ||
        !isfinite(paragraph->max_width) || paragraph->max_width<0 || !isfinite(paragraph->first_line_indent) ||
        paragraph->direction<ASTER_DIRECTION_AUTO || paragraph->direction>ASTER_DIRECTION_RTL ||
        (span_count && !spans) || (hidden_count && !hidden)) return ASTER_INVALID;
    for(size_t i=0;i<hidden_count;++i)if(hidden[i].begin>=hidden[i].end || hidden[i].end>length ||
        (i && hidden[i].begin<hidden[i-1].end))return ASTER_INVALID;
    if (t->owner->closed) return ASTER_CLOSED;
    if (length>INT_MAX/16 || span_count>UINT32_MAX || span_count>SIZE_MAX/sizeof(TextStyle)) return ASTER_LIMIT;
    if(!space && !replay && !vertical)*out=text_layout_cache_get(t,utf8,length,paragraph,spans,span_count,hidden,hidden_count);
    if(*out)return ASTER_OK;
    AsterTextLayout *l=aster_allocate(t->owner,sizeof(*l));
    if (!l) return ASTER_NOMEM;
    *l=(AsterTextLayout){.text=t,.next=t->layouts,.references=1}; if (l->next) l->next->prev=l; t->layouts=l;
    TextWork w={.vertical=vertical}; AsterStatus s=ASTER_OK;
    TextStyle stack_styles[8],*styles=NULL;
    t->scope.failed=false;
    for (size_t i=0;i<ASTER_MAX_FONTS;++i) t->fonts[i].io_status=ASTER_OK;
    AsterVendorScope *previous=aster_vendor_enter(&t->scope);
    size_t style_count=span_count ? span_count : 1;
    styles=(style_count<=8) ? stack_styles : aster_allocate(t->owner,style_count*sizeof(*styles));
    if (!styles) { s=ASTER_NOMEM; goto done; }
    if (!span_count) styles[0]=strut;
    uint32_t boundary=0;
    for (size_t i=0;i<span_count;++i) {
        const AsterTextSpan *span=&spans[i];
        bool edge=span->kind!=ASTER_TEXT_SPAN;
        if (span->kind<ASTER_TEXT_SPAN || span->kind>ASTER_TEXT_INLINE_END || !isfinite(span->advance) ||
            span->begin!=boundary || (edge ? span->end!=span->begin || span->style.object!=NULL : span->end<=span->begin) ||
            span->end>length || !prepare_style(t,&span->style,&styles[i])) { s=ASTER_INVALID; goto done; }
        boundary=span->end;
    }
    if (span_count && boundary!=length) { s=ASTER_INVALID; goto done; }
#if MCU_OPTIMIZE
    if (!space && !replay && !vertical && !hidden_count && !paragraph->caret_mapping &&
        paragraph->direction==ASTER_DIRECTION_LTR && length>0 &&
        (span_count==0 || (span_count==1 && spans[0].kind==ASTER_TEXT_SPAN && !spans[0].style.object)) &&
        styles[0].size>=64) {
        const TextStyle *st0=&styles[0];
        const AsterFont *af=aster_font(t,st0->fonts[0]);
        const AstfFace *sf=(af && af->astf.header && !af->range_count &&
                            (af->astf.header->flags & ASTF_FLAG_NO_KERNING))
            ? astf_find_face_any_weight(&af->astf,st0->size) : NULL;
        if (sf && !(st0->source->trim_spaces && (utf8[0]==' ' || utf8[length-1]==' '))) {
            float total_w=0.0f;
            bool ok_ascii=true;
            for (size_t i=0;i<length;++i) {
                unsigned char c=(unsigned char)utf8[i];
                if (c<ASTF_ASCII_FIRST || c>ASTF_ASCII_LAST) { ok_ascii=false; break; }
                const AstfGlyph *ag=&sf->glyphs[c-ASTF_ASCII_FIRST];
                if (!ag->glyph_id) { ok_ascii=false; break; }
                total_w+=(float)ag->advance_26_6*(1.0f/64.0f);
            }
            bool single_wrap=paragraph->max_width>0.0f && !st0->source->nowrap;
            float avail_w=paragraph->max_width>0.0f ? fmaxf(0.0f,paragraph->max_width-paragraph->first_line_indent) : 0.0f;
            if (ok_ascii && (!single_wrap || total_w<=avail_w)) {
                float above=0.0f,below=0.0f;
                line_extents(t,&strut,strut.fonts[0],&above,&below);
                if (span_count) {
                    float a=0.0f,b=0.0f;
                    line_extents(t,st0,af->id,&a,&b);
                    if (a>above) above=a;
                    if (b>below) below=b;
                }
                l->lines=aster_allocate(t->owner,sizeof(*l->lines));
                l->glyphs=aster_allocate(t->owner,length*sizeof(*l->glyphs));
                if (!l->lines || !l->glyphs) { s=ASTER_NOMEM; goto done; }
                l->line_capacity=1;
                l->capacity=length;
                float line_x=paragraph->first_line_indent;
                if (avail_w>0.0f) {
                    float rem=avail_w-total_w;
                    AsterTextAlign align=rem<0.0f ? ASTER_TEXT_LEFT : strut.source->align;
                    if (align==ASTER_TEXT_CENTER) line_x+=rem*0.5f;
                    else if (align==ASTER_TEXT_RIGHT) line_x+=rem;
                }
                float pen=line_x;
                float baseline=above;
                bool bold=st0->source->synthetic_bold && !(af->astf.header->flags & ASTF_FLAG_BOLD_FACE);
                uint32_t fid=af->id;
                uint32_t sz=(uint32_t)st0->size;
                for (size_t i=0;i<length;++i) {
                    const AstfGlyph *ag=&sf->glyphs[(unsigned char)utf8[i]-ASTF_ASCII_FIRST];
                    float adv=(float)ag->advance_26_6*(1.0f/64.0f);
                    l->glyphs[i]=(AsterGlyph){fid,ag->glyph_id,(uint32_t)i,pen,baseline,adv,0u,sz,0u,false,bold};
                    pen+=adv;
                }
                l->lines[0]=(AsterTextLine){.begin=0u,.end=(uint32_t)length,.first_glyph=0u,.glyph_count=length,
                    .x=line_x,.top=0.0f,.width=total_w,.baseline=baseline,.height=above+below};
                l->metrics=(AsterTextMetrics){.width=total_w+strut.source->first_line_indent,
                    .height=above+below,.line_height=above+below,.first_baseline=baseline,
                    .lines=1u,.glyphs=length};
                goto done;
            }
        }
    }
#endif
    if (!work_create(t->owner,&w,utf8,length)) { s=ASTER_NOMEM; goto done; }
    s=text_edges_create(t->owner,spans,span_count,w.bytes,w.cp,w.count,length,&w.edges); if (s!=ASTER_OK) goto done;
    size_t selected=0;
    for (size_t i=0;i<w.count;++i) {
        while (span_count && selected<span_count && (spans[selected].kind!=ASTER_TEXT_SPAN || w.bytes[i]>=spans[selected].end)) {
            if (w.bytes[i]!=spans[selected].end) { s=ASTER_INVALID; goto done; } ++selected;
        }
        if (span_count && selected==span_count) { s=ASTER_INVALID; goto done; }
        w.span[i]=(uint32_t)selected;
        if (styles[selected].source->object && (w.cp[i]!=0xfffc || spans[selected].end-spans[selected].begin!=3)) { s=ASTER_INVALID; goto done; }
    }
    if (span_count && w.count) ++selected;
    while (selected<span_count && spans[selected].kind!=ASTER_TEXT_SPAN && spans[selected].end==length) ++selected;
    if (span_count && selected!=span_count) { s=ASTER_INVALID; goto done; }
    bool can_wrap=space!=NULL || (paragraph->max_width>0 && (span_count || !paragraph->nowrap));
    w.ascii_ltr=w.all_ascii_printable && paragraph->direction==ASTER_DIRECTION_LTR;
    if (w.count) {
        if (can_wrap) set_linebreaks_fast(&w,paragraph->language);
        if (w.ascii_ltr) {
            memset(w.grapheme,GRAPHEMEBREAK_BREAK,w.count);
            memset(w.levels,0,w.count);
        } else {
            set_graphemebreaks_utf32(w.cp,w.count,paragraph->language,w.grapheme);
            text_bidi_types(w.cp,(TextBidiIndex)w.count,w.types);
            if(paragraph->single_line)for(size_t i=0;i<w.count;++i)
                if(w.types[i]==TEXT_BIDI_BS || w.types[i]==TEXT_BIDI_SS)w.types[i]=TEXT_BIDI_WS;
        }
    }
    if(hidden_count){
        w.hidden=aster_allocate(t->owner,w.count);if(!w.hidden){s=ASTER_NOMEM;goto done;}
        memset(w.hidden,0,w.count);size_t at=0;
        for(size_t range=0;range<hidden_count;++range){
            while(at<w.count && w.bytes[at]<hidden[range].begin)++at;
            if(at==w.count || w.bytes[at]!=hidden[range].begin || (at && w.grapheme[at-1]==GRAPHEMEBREAK_NOBREAK)){s=ASTER_INVALID;goto done;}
            while(at<w.count && w.bytes[at]<hidden[range].end)w.hidden[at++]=1;
            if((at<w.count?w.bytes[at]:length)!=hidden[range].end || (at<w.count && w.grapheme[at-1]==GRAPHEMEBREAK_NOBREAK)){s=ASTER_INVALID;goto done;}
        }
    }
    if(paragraph->caret_mapping){s=caret_map(l,&w,length);if(s!=ASTER_OK)goto done;}
    for (size_t start=0;start<=w.count;) {
        size_t end=w.ascii_ltr ? w.count : start;
        if (!w.ascii_ltr) while (end<w.count && w.types[end]!=TEXT_BIDI_BS) ++end;
        TextBidiBase base=paragraph->direction==ASTER_DIRECTION_LTR ? TEXT_BIDI_LTR :
            paragraph->direction==ASTER_DIRECTION_RTL ? TEXT_BIDI_RTL : TEXT_BIDI_AUTO;
        if (!w.ascii_ltr && start<end && !text_bidi_resolve(&w.bidi,w.cp,w.types,start,end-start,&base,w.levels)) { s=ASTER_NOMEM; goto done; }
        itemize(t,&w,start,end,styles);
        /* Mandatory line separators end shaping context, but keep the same
         * paragraph embedding levels and base direction (notably U+2028). */
        for (size_t hard_start=start;hard_start<=end;) {
            size_t hard_end=w.ascii_ltr ? end : hard_start;
            if (!w.ascii_ltr) while (hard_end<end && (paragraph->single_line || (w.cp[hard_end]!=0x2028 && w.cp[hard_end]!='\v' && w.cp[hard_end]!='\f'))) ++hard_end;
            if(replay){
                /* Reuse the actual wrapped lines, including their float and alignment
                 * offsets. Caret cells are produced by the same grapheme/bidi shaper. */
                size_t line=hard_start;
                do {
                    if(l->metrics.lines>=replay->metrics.lines){s=ASTER_INVALID;goto done;}
                    const AsterTextLine *old=&replay->lines[l->metrics.lines];
                    uint32_t first=line<w.count?w.bytes[line]:(uint32_t)length;
                    if(first!=old->begin){s=ASTER_INVALID;goto done;}
                    size_t stop=line;
                    while(stop<hard_end && w.bytes[stop]<old->end)++stop;
                    if((stop<w.count?w.bytes[stop]:length)!=old->end || (line==stop && stop<hard_end)){
                        s=ASTER_INVALID;goto done;
                    }
                    s=emit_line(l,&w,styles,&strut,line,stop,length,base,(TextLineBox){old->top,old->x,0});
                    if(s!=ASTER_OK)goto done;
                    line=stop;
                }while(line<hard_end);
                if(hard_end<w.count){
                    s=caret_separator(l,&w,hard_end,&styles[w.span[hard_end]],TEXT_BIDI_IS_RTL(base));
                    if(s!=ASTER_OK)goto done;
                }
                if(hard_end==end)break;
                hard_start=hard_end+1;continue;
            }
            bool emitted_single=false;
            if (can_wrap) {
                bool fast_single=!space && !paragraph->caret_mapping && !w.vertical && !w.edges.count && hard_start<hard_end &&
                    !(w.cp[hard_start]==' ' && styles[w.span[hard_start]].source->trim_spaces) &&
                    !(w.cp[hard_end-1]==' ' && styles[w.span[hard_end-1]].source->trim_spaces);
                if (fast_single) {
                    float above,below;
                    line_metrics(l,&w,styles,&strut,hard_start,hard_end,&above,&below);
                    size_t saved_glyphs=l->metrics.glyphs;
                    float top=l->metrics.height,baseline=top+above,measured=0;
                    s=shape_line(l,&w,styles,hard_start,hard_end,base,true,true,baseline,&measured);
                    if (s!=ASTER_OK) goto done;
                    float indent=l->metrics.lines==0?paragraph->first_line_indent:0;
                    bool rtl=TEXT_BIDI_IS_RTL(base);
                    TextLineBox box=indent_box((TextLineBox){top,0,paragraph->max_width},indent,rtl,true);
                    size_t stop=hard_end,last_break=hard_start;float width=0;
                    for (size_t i=hard_start;i<hard_end;++i) {
                        width+=w.advances[i];
                        if (width>box.width && last_break>hard_start) { stop=last_break; break; }
                        if (!styles[w.span[i]].source->nowrap && (w.line_break[i]==LINEBREAK_ALLOWBREAK || w.line_break[i]==LINEBREAK_MUSTBREAK)) {
                            last_break=i+1;
                            if (width>box.width) { stop=last_break; break; }
                        }
                    }
                    if (stop==hard_end) {
                        if (l->metrics.lines==l->line_capacity) {
                            size_t next=l->line_capacity ? l->line_capacity*2 : 1;
                            if (next<l->line_capacity || next>SIZE_MAX/sizeof(*l->lines)) { s=ASTER_LIMIT; goto done; }
                            AsterTextLine *lines=aster_reallocate(l->text->owner,l->lines,next*sizeof(*lines));
                            if (!lines) { s=ASTER_NOMEM; goto done; }
                            l->lines=lines; l->line_capacity=next;
                        }
                        AsterTextLine ln={.begin=w.bytes[hard_start],
                            .end=hard_end<w.count ? w.bytes[hard_end] : (uint32_t)length,
                            .first_glyph=saved_glyphs,.glyph_count=l->metrics.glyphs-saved_glyphs,
                            .x=box.left,.top=box.top,.width=measured,.baseline=baseline,.height=above+below};
                        if (box.width>0) {
                            float remaining=box.width-ln.width;
                            AsterTextAlign align=remaining<0 ? (rtl?ASTER_TEXT_RIGHT:ASTER_TEXT_LEFT) : strut.source->align;
                            if (align==ASTER_TEXT_CENTER) ln.x+=remaining*.5f;
                            else if (align==ASTER_TEXT_RIGHT) ln.x+=remaining;
                        }
                        if (ln.x) for (size_t i=ln.first_glyph;i<l->metrics.glyphs;++i) l->glyphs[i].x+=ln.x;
                        if (!l->metrics.lines) l->metrics.first_baseline=ln.baseline;
                        float advance=ln.width+(l->metrics.lines==0?strut.source->first_line_indent:0);
                        if (advance>l->metrics.width) l->metrics.width=advance;
                        if (ln.height>l->metrics.line_height) l->metrics.line_height=ln.height;
                        l->metrics.height=ln.top+ln.height; l->lines[l->metrics.lines++]=ln;
                        emitted_single=true;
                    } else {
                        l->metrics.glyphs=saved_glyphs;
                    }
                } else {
                    float measured=0;
                    s=shape_line(l,&w,styles,hard_start,hard_end,base,false,false,0,&measured);
                    if (s!=ASTER_OK) goto done;
                }
            }
            if (!emitted_single) {
                size_t line=hard_start;
                do {
                    float top=l->metrics.height,minimum=0;
                    float indent=l->metrics.lines==0?paragraph->first_line_indent:0;
                    bool bounded=paragraph->max_width>0 || space,rtl=TEXT_BIDI_IS_RTL(base);
                    TextLineBox box={top,0,paragraph->max_width};
                    if (space) {
                        float first=0;bool leading=true;
                        for (size_t i=line;i<hard_end;++i) {
                            bool trim=w.cp[i]==' ' && styles[w.span[i]].source->trim_spaces;
                            if (!leading || !trim) { first+=w.advances[i];leading=false; }
                            if (!trim) minimum=first;
                            if (!leading && !styles[w.span[i]].source->nowrap && (w.line_break[i]==LINEBREAK_ALLOWBREAK || w.line_break[i]==LINEBREAK_MUSTBREAK)) break;
                        }
                        float above,below;line_extents(t,&strut,strut.fonts[0],&above,&below);
                        minimum=fmaxf(0,minimum+indent);
                        space(space_context,top,above+below,minimum,&box);
                    }
                    box=indent_box(box,indent,rtl,bounded);
                    size_t stop;
                    for (;;) {
                        stop=hard_end;size_t last_break=line;float width=0;bool leading=true;
                        if (bounded && can_wrap) for (size_t i=line;i<hard_end;++i) {
                            bool trimmed=leading && w.cp[i]==' ' && styles[w.span[i]].source->trim_spaces;
                            if (!trimmed) { width+=w.advances[i]; leading=false; } else width+=text_edge_width(&w.edges,i);
                            if (width>box.width && last_break>line) { stop=last_break; break; }
                            if (!styles[w.span[i]].source->nowrap && (w.line_break[i]==LINEBREAK_ALLOWBREAK || w.line_break[i]==LINEBREAK_MUSTBREAK)) {
                                last_break=i+1;
                                if (width>box.width) { stop=last_break; break; }
                            }
                        }
                        if (!space) break;
                        float above,below;line_metrics(l,&w,styles,&strut,line,stop,&above,&below);
                        TextLineBox actual;space(space_context,box.top,above+below,minimum,&actual);
                        actual=indent_box(actual,indent,rtl,bounded);
                        /* Refinement only narrows the line or advances its top.
                         * A shorter candidate must not widen it back in a loop. */
                        if (actual.top==box.top && actual.width>=box.width) break;
                        box=actual;
                    }
                    s=emit_line(l,&w,styles,&strut,line,stop,length,base,box);
                    if (s!=ASTER_OK) goto done;
                    line=stop;
                } while (line<hard_end);
            }
            if (hard_end==end) break;
            hard_start=hard_end+1;
        }
        if (end==w.count) break;
        start=end+1;
        if (w.cp[end]=='\r' && start<w.count && w.cp[start]=='\n') ++start;
    }
    if(replay && l->metrics.lines!=replay->metrics.lines)s=ASTER_INVALID;
done:
    s=aster_text_error(t,s);
    if (styles!=stack_styles) aster_free(t->owner,styles);
    work_free(t->owner,&w); aster_vendor_leave(previous);
    if (s!=ASTER_OK) aster_text_layout_destroy(l); else {
        if (span_count > 1u && l->metrics.glyphs > 32u) text_layout_build_span_ranges(l);
        if(!space && !replay && !vertical)text_layout_cache_put(t,utf8,length,paragraph,spans,span_count,hidden,hidden_count,l);*out=l;
    }
    return s;
}

static float measure_trimmed_span(const TextWork *w,const TextStyle *styles,size_t start,size_t end)
{
    size_t vis_start=start,vis_end=end;
    while (vis_start<vis_end && w->cp[vis_start]==' ' && styles[w->span[vis_start]].source->trim_spaces) ++vis_start;
    while (vis_end>vis_start && w->cp[vis_end-1]==' ' && styles[w->span[vis_end-1]].source->trim_spaces) --vis_end;
    float total=0;
    for (size_t i=start;i<vis_start;++i) total+=text_edge_width(&w->edges,i);
    for (size_t i=vis_start;i<vis_end;++i) total+=w->advances[i];
    for (size_t i=vis_end;i<end;++i) total+=text_edge_width(&w->edges,i);
    return total;
}
AsterStatus text_measure_intrinsics(AsterText *t,const char *utf8,size_t length,
    const AsterTextStyle *paragraph,const AsterTextSpan *spans,size_t span_count,
    const TextHiddenRange *hidden,size_t hidden_count,float *min_width,float *max_width)
{
    if (min_width) *min_width=0;
    if (max_width) *max_width=0;
    TextStyle strut;
    if (!t || !utf8 || !paragraph || !min_width || !max_width || !t->font_count || !prepare_style(t,paragraph,&strut) ||
        paragraph->object ||
        paragraph->align<ASTER_TEXT_LEFT || paragraph->align>ASTER_TEXT_RIGHT ||
        !isfinite(paragraph->first_line_indent) ||
        paragraph->direction<ASTER_DIRECTION_AUTO || paragraph->direction>ASTER_DIRECTION_RTL ||
        (span_count && !spans) || (hidden_count && !hidden)) return ASTER_INVALID;
    for(size_t i=0;i<hidden_count;++i)if(hidden[i].begin>=hidden[i].end || hidden[i].end>length ||
        (i && hidden[i].begin<hidden[i-1].end))return ASTER_INVALID;
    if (t->owner->closed) return ASTER_CLOSED;
    if (length>INT_MAX/16 || span_count>UINT32_MAX || span_count>SIZE_MAX/sizeof(TextStyle)) return ASTER_LIMIT;

    AsterTextLayout dummy={.text=t};
    TextWork w={0};
    AsterStatus s=ASTER_OK;
    TextStyle stack_styles[8],*styles=NULL;
    t->scope.failed=false;
    for (size_t i=0;i<ASTER_MAX_FONTS;++i) t->fonts[i].io_status=ASTER_OK;
    AsterVendorScope *previous=aster_vendor_enter(&t->scope);

    size_t style_count=span_count ? span_count : 1;
    styles=(style_count<=8) ? stack_styles : aster_allocate(t->owner,style_count*sizeof(*styles));
    if (!styles) { s=ASTER_NOMEM; goto done; }
    if (!span_count) styles[0]=strut;
    uint32_t boundary=0;
    for (size_t i=0;i<span_count;++i) {
        const AsterTextSpan *span=&spans[i];
        bool edge=span->kind!=ASTER_TEXT_SPAN;
        if (span->kind<ASTER_TEXT_SPAN || span->kind>ASTER_TEXT_INLINE_END || !isfinite(span->advance) ||
            span->begin!=boundary || (edge ? span->end!=span->begin || span->style.object!=NULL : span->end<=span->begin) ||
            span->end>length || !prepare_style(t,&span->style,&styles[i])) { s=ASTER_INVALID; goto done; }
        boundary=span->end;
    }
    if (span_count && boundary!=length) { s=ASTER_INVALID; goto done; }
#if MCU_OPTIMIZE
    if (!hidden_count && paragraph->direction==ASTER_DIRECTION_LTR &&
        (span_count==0 || (span_count==1 && spans[0].kind==ASTER_TEXT_SPAN && !spans[0].style.object)) &&
        styles[0].size>=64) {
        const TextStyle *st0=&styles[0];
        const AsterFont *af=aster_font(t,st0->fonts[0]);
        const AstfFace *sf=(af && af->astf.header && !af->range_count &&
                            (af->astf.header->flags & ASTF_FLAG_NO_KERNING))
            ? astf_find_face_any_weight(&af->astf,st0->size) : NULL;
        if (sf) {
            bool wrap_enabled=!(span_count ? st0->source->nowrap : paragraph->nowrap);
            size_t vs=0,ve=length;
            if (st0->source->trim_spaces) {
                while (vs<ve && utf8[vs]==' ') ++vs;
                while (ve>vs && utf8[ve-1]==' ') --ve;
            }
            if (!wrap_enabled) {
                float total_w=0.0f;
                bool ok_ascii=true;
                for (size_t i=vs;i<ve;++i) {
                    unsigned char c=(unsigned char)utf8[i];
                    if (c<ASTF_ASCII_FIRST || c>ASTF_ASCII_LAST) { ok_ascii=false; break; }
                    const AstfGlyph *ag=&sf->glyphs[c-ASTF_ASCII_FIRST];
                    if (!ag->glyph_id) { ok_ascii=false; break; }
                    total_w+=(float)ag->advance_26_6*(1.0f/64.0f);
                }
                if (ok_ascii) {
                    float w_out=total_w+paragraph->first_line_indent;
                    if (w_out<0.0f) w_out=0.0f;
                    *min_width=w_out;
                    *max_width=w_out;
                    goto done;
                }
            } else if (st0->source->trim_spaces) {
                float total_w=0.0f,best_min=0.0f,cur_w=0.0f;
                bool ok_ascii=true,first_seg=true;
                for (size_t i=vs;i<ve;++i) {
                    unsigned char c=(unsigned char)utf8[i];
                    bool safe_punct=(c==':' && i>vs && i+1<ve && utf8[i-1]>='0' && utf8[i-1]<='9' && utf8[i+1]>='0' && utf8[i+1]<='9') ||
                                    (c=='/' && i>vs && i+1<ve && utf8[i-1]==' ' && utf8[i+1]==' ');
                    if (!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c==' '||c=='_'||safe_punct)) {
                        ok_ascii=false; break;
                    }
                    const AstfGlyph *ag=&sf->glyphs[c-ASTF_ASCII_FIRST];
                    if (!ag->glyph_id) { ok_ascii=false; break; }
                    float adv=(float)ag->advance_26_6*(1.0f/64.0f);
                    total_w+=adv;
                    if (c==' ') {
                        if (cur_w>0.0f) {
                            float seg=cur_w+(first_seg ? paragraph->first_line_indent : 0.0f);
                            first_seg=false;
                            if (seg>best_min) best_min=seg;
                            cur_w=0.0f;
                        }
                    } else {
                        cur_w+=adv;
                    }
                }
                if (ok_ascii) {
                    if (cur_w>0.0f || first_seg) {
                        float seg=cur_w+(first_seg ? paragraph->first_line_indent : 0.0f);
                        if (seg>best_min) best_min=seg;
                    }
                    float best_max=total_w+paragraph->first_line_indent;
                    if (best_min<0.0f) best_min=0.0f;
                    if (best_max<best_min) best_max=best_min;
                    *min_width=best_min;
                    *max_width=best_max;
                    goto done;
                }
            }
        }
    }
#endif

    TextIntrinsicCache *ic_slot=NULL;
    uint64_t ic_hash=0;
    uint8_t ic_flags=0,ic_lang_len=0;
    const char *ic_lang="und";
    if (!hidden_count && length<=sizeof(t->intrinsic_cache[0].text) &&
        (span_count==0 || (span_count==1 && spans[0].kind==ASTER_TEXT_SPAN && !spans[0].style.object)) &&
        styles[0].font_count<=4) {
        const AsterTextStyle *ts=styles[0].source;
        const char *pl=paragraph->language?paragraph->language:"und";
        const char *sl=ts->language?ts->language:"und";
        size_t sl_len=strlen(sl);
        if ((!span_count || !strcmp(pl,sl)) && sl_len<=sizeof(t->intrinsic_cache[0].lang)) {
            ic_lang=sl; ic_lang_len=(uint8_t)sl_len;
            ic_flags=(uint8_t)((span_count?1u:0u) | ((paragraph->nowrap?1u:0u)<<1) | ((paragraph->single_line?1u:0u)<<2) |
                ((ts->nowrap?1u:0u)<<3) | ((ts->trim_spaces?1u:0u)<<4) | ((ts->synthetic_bold?1u:0u)<<5));
            uint64_t h=UINT64_C(14695981039346656037);
            for (size_t i=0;i<length;++i) { h^=(unsigned char)utf8[i]; h*=UINT64_C(1099511628211); }
            uint32_t sz_bits=0,ind_bits=0;
            memcpy(&sz_bits,&ts->size,sizeof(sz_bits));
            memcpy(&ind_bits,&paragraph->first_line_indent,sizeof(ind_bits));
            h^=(uint64_t)sz_bits; h*=UINT64_C(1099511628211);
            h^=(uint64_t)ind_bits; h*=UINT64_C(1099511628211);
            h^=(uint64_t)ic_flags | ((uint64_t)paragraph->direction<<8) | ((uint64_t)styles[0].font_count<<16);
            h*=UINT64_C(1099511628211);
            for (size_t i=0;i<styles[0].font_count;++i) { h^=styles[0].fonts[i]; h*=UINT64_C(1099511628211); }
            for (size_t i=0;i<sl_len;++i) { h^=(unsigned char)sl[i]; h*=UINT64_C(1099511628211); }
            ic_hash=h;
            ic_slot=&t->intrinsic_cache[h&127u];
            if (ic_slot->valid && ic_slot->hash==h && ic_slot->length==length &&
                ic_slot->size==ts->size && ic_slot->first_line_indent==paragraph->first_line_indent &&
                ic_slot->direction==(uint8_t)paragraph->direction && ic_slot->flags==ic_flags &&
                ic_slot->font_count==(uint8_t)styles[0].font_count && ic_slot->lang_len==ic_lang_len &&
                (!styles[0].font_count || !memcmp(ic_slot->fonts,styles[0].fonts,styles[0].font_count*sizeof(uint32_t))) &&
                (!ic_lang_len || !memcmp(ic_slot->lang,ic_lang,ic_lang_len)) &&
                (!length || !memcmp(ic_slot->text,utf8,length))) {
                *min_width=ic_slot->min_width;
                *max_width=ic_slot->max_width;
                goto done;
            }
        }
    }

    if (!work_create(t->owner,&w,utf8,length)) { s=ASTER_NOMEM; goto done; }
    s=text_edges_create(t->owner,spans,span_count,w.bytes,w.cp,w.count,length,&w.edges); if (s!=ASTER_OK) goto done;
    size_t selected=0;
    for (size_t i=0;i<w.count;++i) {
        while (span_count && selected<span_count && (spans[selected].kind!=ASTER_TEXT_SPAN || w.bytes[i]>=spans[selected].end)) {
            if (w.bytes[i]!=spans[selected].end) { s=ASTER_INVALID; goto done; } ++selected;
        }
        if (span_count && selected==span_count) { s=ASTER_INVALID; goto done; }
        w.span[i]=(uint32_t)selected;
        if (styles[selected].source->object && (w.cp[i]!=0xfffc || spans[selected].end-spans[selected].begin!=3)) { s=ASTER_INVALID; goto done; }
    }
    if (span_count && w.count) ++selected;
    while (selected<span_count && spans[selected].kind!=ASTER_TEXT_SPAN && spans[selected].end==length) ++selected;
    if (span_count && selected!=span_count) { s=ASTER_INVALID; goto done; }

    bool can_wrap=span_count || !paragraph->nowrap;
    w.ascii_ltr=w.all_ascii_printable && paragraph->direction==ASTER_DIRECTION_LTR;
    if (w.count) {
        if (can_wrap) set_linebreaks_fast(&w,paragraph->language);
        if (w.ascii_ltr) {
            memset(w.grapheme,GRAPHEMEBREAK_BREAK,w.count);
            memset(w.levels,0,w.count);
        } else {
            if (hidden_count) set_graphemebreaks_utf32(w.cp,w.count,paragraph->language,w.grapheme);
            else memset(w.grapheme,GRAPHEMEBREAK_BREAK,w.count);
            text_bidi_types(w.cp,(TextBidiIndex)w.count,w.types);
            if(paragraph->single_line)for(size_t i=0;i<w.count;++i)
                if(w.types[i]==TEXT_BIDI_BS || w.types[i]==TEXT_BIDI_SS)w.types[i]=TEXT_BIDI_WS;
        }
    }
    if(hidden_count){
        w.hidden=aster_allocate(t->owner,w.count);if(!w.hidden){s=ASTER_NOMEM;goto done;}
        memset(w.hidden,0,w.count);size_t at=0;
        for(size_t range=0;range<hidden_count;++range){
            while(at<w.count && w.bytes[at]<hidden[range].begin)++at;
            if(at==w.count || w.bytes[at]!=hidden[range].begin || (at && w.grapheme[at-1]==GRAPHEMEBREAK_NOBREAK)){s=ASTER_INVALID;goto done;}
            while(at<w.count && w.bytes[at]<hidden[range].end)w.hidden[at++]=1;
            if((at<w.count?w.bytes[at]:length)!=hidden[range].end || (at<w.count && w.grapheme[at-1]==GRAPHEMEBREAK_NOBREAK)){s=ASTER_INVALID;goto done;}
        }
    }

    bool first_max=true,first_min=true;
    float best_min=0,best_max=0;
    for (size_t start=0;start<=w.count;) {
        size_t end=w.ascii_ltr ? w.count : start;
        if (!w.ascii_ltr) while (end<w.count && w.types[end]!=TEXT_BIDI_BS) ++end;
        TextBidiBase base=paragraph->direction==ASTER_DIRECTION_LTR ? TEXT_BIDI_LTR :
            paragraph->direction==ASTER_DIRECTION_RTL ? TEXT_BIDI_RTL : TEXT_BIDI_AUTO;
        if (!w.ascii_ltr && start<end && !text_bidi_resolve(&w.bidi,w.cp,w.types,start,end-start,&base,w.levels)) { s=ASTER_NOMEM; goto done; }
        itemize(t,&w,start,end,styles);
        for (size_t hard_start=start;hard_start<=end;) {
            size_t hard_end=w.ascii_ltr ? end : hard_start;
            if (!w.ascii_ltr) while (hard_end<end && (paragraph->single_line || (w.cp[hard_end]!=0x2028 && w.cp[hard_end]!='\v' && w.cp[hard_end]!='\f'))) ++hard_end;
            float line_total=0;
            s=shape_line(&dummy,&w,styles,hard_start,hard_end,base,false,false,0,&line_total);
            if (s!=ASTER_OK) goto done;

            float max_w=(hard_start==hard_end ? line_total : measure_trimmed_span(&w,styles,hard_start,hard_end))
                        +(first_max ? paragraph->first_line_indent : 0);
            first_max=false;
            if (max_w>best_max) best_max=max_w;

            if (!can_wrap || hard_start==hard_end) {
                float min_w=(hard_start==hard_end ? line_total : measure_trimmed_span(&w,styles,hard_start,hard_end))
                            +(first_min ? paragraph->first_line_indent : 0);
                first_min=false;
                if (min_w>best_min) best_min=min_w;
            } else {
                size_t line=hard_start;
                do {
                    float indent=first_min ? paragraph->first_line_indent : 0;
                    float box_w=fmaxf(0,FLT_MIN-indent);
                    size_t stop=hard_end,last_break=line;
                    float width=0;bool leading=true;
                    for (size_t i=line;i<hard_end;++i) {
                        bool trimmed=leading && w.cp[i]==' ' && styles[w.span[i]].source->trim_spaces;
                        if (!trimmed) { width+=w.advances[i]; leading=false; } else width+=text_edge_width(&w.edges,i);
                        if (width>box_w && last_break>line) { stop=last_break; break; }
                        if (!styles[w.span[i]].source->nowrap && (w.line_break[i]==LINEBREAK_ALLOWBREAK || w.line_break[i]==LINEBREAK_MUSTBREAK)) {
                            last_break=i+1;
                            if (width>box_w) { stop=last_break; break; }
                        }
                    }
                    float seg_w=measure_trimmed_span(&w,styles,line,stop)+indent;
                    first_min=false;
                    if (seg_w>best_min) best_min=seg_w;
                    line=stop;
                } while (line<hard_end);
            }
            if (hard_end==end) break;
            hard_start=hard_end+1;
        }
        if (end==w.count) break;
        start=end+1;
        if (w.cp[end]=='\r' && start<w.count && w.cp[start]=='\n') ++start;
    }
    *min_width=best_min;
    *max_width=fmaxf(best_min,best_max);
    if (ic_slot) {
        ic_slot->hash=ic_hash;
        ic_slot->size=styles[0].source->size;
        ic_slot->first_line_indent=paragraph->first_line_indent;
        ic_slot->min_width=*min_width;
        ic_slot->max_width=*max_width;
        ic_slot->length=(uint16_t)length;
        ic_slot->font_count=(uint8_t)styles[0].font_count;
        ic_slot->direction=(uint8_t)paragraph->direction;
        ic_slot->flags=ic_flags;
        ic_slot->lang_len=ic_lang_len;
        if (styles[0].font_count) memcpy(ic_slot->fonts,styles[0].fonts,styles[0].font_count*sizeof(uint32_t));
        if (ic_lang_len) memcpy(ic_slot->lang,ic_lang,ic_lang_len);
        if (length) memcpy(ic_slot->text,utf8,length);
        ic_slot->valid=1;
    }
done:
    s=aster_text_error(t,s);
    if (styles!=stack_styles) aster_free(t->owner,styles);
    work_free(t->owner,&w); aster_vendor_leave(previous);
    return s;
}

AsterStatus aster_text_layout_spans_flow(AsterText *t,const char *utf8,size_t length,
    const AsterTextStyle *paragraph,const AsterTextSpan *spans,size_t span_count,
    const TextHiddenRange *hidden,size_t hidden_count,TextLineSpace space,void *space_context,AsterTextLayout **out)
{
    return text_layout_aligned(t,utf8,length,paragraph,spans,span_count,hidden,hidden_count,space,space_context,NULL,NULL,out);
}
