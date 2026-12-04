/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/text.h"
#include "test_memory.h"
#include "../src/text/visibility.h"
#include <math.h>
typedef struct { AsterTextSelectionRect rects[32];size_t count; } Selection;
static bool selected(void *opaque,const AsterTextSelectionRect *rect)
{Selection *s=opaque;CHECK(s->count<32);s->rects[s->count++]=*rect;return true;}
static AsterText *fonts(Aster *a)
{
    AsterText *t;OK(aster_text_create(a,4096,&t));
    OK(aster_text_add_font(t,"NotoSans-Regular.ttf",NULL));OK(aster_text_add_font(t,"NotoNaskhArabic-Regular.ttf",NULL));
    OK(aster_text_add_font(t,"NotoSansDevanagari-Regular.ttf",NULL));return t;
}
static AsterTextLayout *layout(AsterText *t,const char *text,AsterTextStyle style)
{AsterTextLayout *l;OK(aster_text_layout(t,text,strlen(text),&style,&l));return l;}
static AsterTextCaret caret(AsterTextLayout *l,uint32_t offset,AsterTextAffinity affinity)
{AsterTextCaret c;OK(aster_text_caret(l,(AsterTextPosition){offset,affinity},&c));CHECK(isfinite(c.x)&&isfinite(c.y)&&isfinite(c.height));return c;}
static void narrow_first_lines(void *context,float top,float height,float minimum,TextLineBox *out)
{
    (void)height;(void)minimum;
    float left=top<39?*(const float *)context:0;
    *out=(TextLineBox){top,left,140-left};
}
static void wrapped_carets(AsterText *text)
{
    const char string[]="one two three four five six seven eight nine ten eleven twelve";
    AsterTextStyle style={.size=16,.line_height=20,.line_height_set=true,.max_width=140,.caret_mapping=true};
    for(unsigned pass=0;pass<2;++pass) {
        float inset=pass?32:62;AsterTextLayout *l=NULL;
        OK(aster_text_layout_spans_flow(text,string,sizeof(string)-1,&style,NULL,0,NULL,0,narrow_first_lines,&inset,&l));
        AsterTextMetrics m=aster_text_metrics(l);CHECK(m.lines>=4);
        const AsterTextLine *lines=aster_text_lines(l);
        for(size_t i=0;i<m.lines;++i) {
            float x=lines[i].top<39?inset:0;CHECK(lines[i].x==x);
            AsterTextCaret c=caret(l,lines[i].begin,ASTER_TEXT_DOWNSTREAM);
            AsterTextPosition hit;OK(aster_text_hit_test(l,x,c.y+1,&hit));
            CHECK(c.x==x && hit.offset==lines[i].begin && c.line==i);
            Selection selection={0};OK(aster_text_selection(l,lines[i].begin,lines[i].begin+1,selected,&selection));
            CHECK(selection.count==1 && selection.rects[0].x==x && selection.rects[0].line==i);
        }
        aster_text_layout_destroy(l);
    }
}
static void unchanged(AsterTextLayout *one,AsterTextLayout *two)
{
    AsterTextMetrics a=aster_text_metrics(one),b=aster_text_metrics(two);CHECK(a.glyphs==b.glyphs&&a.lines==b.lines&&a.width==b.width&&a.height==b.height);
    for(size_t i=0;i<a.glyphs;++i){const AsterGlyph *x=&aster_text_glyphs(one)[i],*y=&aster_text_glyphs(two)[i];CHECK(x->font==y->font&&x->glyph==y->glyph&&x->cluster==y->cluster&&x->x==y->x&&x->y==y->y&&x->advance==y->advance);}
}
static void correctness(AsterText *t)
{
    AsterTextStyle style={.size=24,.line_height=32,.caret_mapping=true};AsterTextPosition hit;uint32_t boundary;
    const char *cases[]={"","abc","e\xcc\x81","ffi","مرحبا","abc مرحبا xyz","क्ष","👩‍👩‍👧‍👦","🇨🇳","ab\r\n\ncd","one two three four"};
    for(size_t k=0;k<sizeof(cases)/sizeof(*cases);++k){
        const char *text=cases[k];size_t length=strlen(text);AsterTextStyle plain=style;plain.caret_mapping=false;
        AsterTextLayout *a=layout(t,text,plain),*b=layout(t,text,style);unchanged(a,b);AsterTextCaret c;
        CHECK(aster_text_caret(a,(AsterTextPosition){0,ASTER_TEXT_DOWNSTREAM},&c)==ASTER_UNSUPPORTED);
        uint32_t offset=0;do{
            c=caret(b,offset,ASTER_TEXT_DOWNSTREAM);OK(aster_text_hit_test(b,c.x,c.y+c.height/2,&hit));
            /* At bidi joins two logical positions can share one visual edge.
             * Hit testing must still round-trip to that same drawn position. */
            AsterTextCaret round=caret(b,hit.offset,hit.affinity);CHECK(fabsf(round.x-c.x)<.002f&&round.line==c.line);
            OK(aster_text_grapheme_boundary(b,offset,true,&boundary));if(boundary==offset)break;CHECK(boundary>offset&&boundary<=length);offset=boundary;
        }while(true);
        CHECK(offset==length);OK(aster_text_grapheme_boundary(b,0,false,&boundary));CHECK(!boundary);
        CHECK(aster_text_hit_test(b,NAN,0,&hit)==ASTER_INVALID);CHECK(aster_text_caret(b,(AsterTextPosition){(uint32_t)length+1,ASTER_TEXT_UPSTREAM},&c)==ASTER_INVALID);
        Selection selection={0};OK(aster_text_selection(b,0,0,selected,&selection));CHECK(!selection.count);
        aster_text_layout_destroy(a);aster_text_layout_destroy(b);
    }
    AsterTextLayout *l=layout(t,"e\xcc\x81",style);
    OK(aster_text_grapheme_boundary(l,0,true,&boundary));CHECK(boundary==3);
    AsterTextCaret first=caret(l,0,ASTER_TEXT_DOWNSTREAM),last=caret(l,3,ASTER_TEXT_UPSTREAM);
    CHECK(caret(l,1,ASTER_TEXT_UPSTREAM).x==first.x&&caret(l,1,ASTER_TEXT_DOWNSTREAM).x==last.x);
    Selection selection={0};OK(aster_text_selection(l,1,2,selected,&selection));CHECK(selection.count==1&&fabsf(selection.rects[0].width-(last.x-first.x))<.001f);aster_text_layout_destroy(l);
    l=layout(t,"ffi",style);CHECK(aster_text_metrics(l).glyphs==(MCU_OPTIMIZE?3u:1u));float x=-INFINITY;
    for(unsigned i=0;i<=3;++i){float next=caret(l,i,ASTER_TEXT_DOWNSTREAM).x;CHECK(next>x);x=next;}aster_text_layout_destroy(l);
    l=layout(t,"مرحبا",style);first=caret(l,0,ASTER_TEXT_DOWNSTREAM);last=caret(l,10,ASTER_TEXT_UPSTREAM);CHECK(first.x>last.x);
    OK(aster_text_hit_test(l,first.x-1,16,&hit));CHECK(hit.offset==0);aster_text_layout_destroy(l);
    l=layout(t,"abc مرحبا xyz",style);CHECK(fabsf(caret(l,4,ASTER_TEXT_UPSTREAM).x-caret(l,4,ASTER_TEXT_DOWNSTREAM).x)>10);aster_text_layout_destroy(l);
    l=layout(t,"a\r\n\nb",style);CHECK(aster_text_metrics(l).lines==3);
    CHECK(caret(l,1,ASTER_TEXT_UPSTREAM).line==0);CHECK(caret(l,2,ASTER_TEXT_UPSTREAM).line==0);CHECK(caret(l,2,ASTER_TEXT_DOWNSTREAM).line==1);
    CHECK(caret(l,3,ASTER_TEXT_DOWNSTREAM).line==1);CHECK(caret(l,4,ASTER_TEXT_DOWNSTREAM).line==2);
    OK(aster_text_hit_test(l,0,32,&hit));CHECK(caret(l,hit.offset,hit.affinity).line==1);aster_text_layout_destroy(l);
    style.max_width=70;l=layout(t,"one two three four",style);CHECK(aster_text_metrics(l).lines>1);
    const AsterTextLine *lines=aster_text_lines(l);uint32_t wrap=lines[0].end;
    CHECK(caret(l,wrap,ASTER_TEXT_UPSTREAM).line==0&&caret(l,wrap,ASTER_TEXT_DOWNSTREAM).line==1);aster_text_layout_destroy(l);
    style.max_width=200;style.align=ASTER_TEXT_CENTER;l=layout(t,"abc",style);CHECK(caret(l,0,ASTER_TEXT_DOWNSTREAM).x==aster_text_lines(l)[0].x);aster_text_layout_destroy(l);
    style.trim_spaces=true;l=layout(t,"  abc  ",style);CHECK(caret(l,0,ASTER_TEXT_DOWNSTREAM).x==caret(l,2,ASTER_TEXT_DOWNSTREAM).x);
    CHECK(caret(l,5,ASTER_TEXT_UPSTREAM).x==caret(l,7,ASTER_TEXT_UPSTREAM).x);aster_text_layout_destroy(l);
}
static void failures(const char *path)
{
    size_t positions=0;
    for(size_t fail=1;fail<2500;++fail){
        TestMemory memory={0};Aster *a=test_instance(&memory);OK(aster_mount(a,path));size_t base=aster_memory_stats(a).live_bytes;AsterText *t=fonts(a);
        AsterTextStyle style={.size=24,.max_width=100,.caret_mapping=true};const char text[]="ffi e\xcc\x81 مرحبا\nक्ष abc";AsterTextLayout *l=NULL;
        memory.fail_at=memory.calls+fail;AsterStatus status=aster_text_layout(t,text,sizeof(text)-1,&style,&l);bool injected=memory.calls>=memory.fail_at;memory.fail_at=0;
        CHECK(status==(injected?ASTER_NOMEM:ASTER_OK));aster_text_layout_destroy(l);
        l=layout(t,text,style);CHECK(caret(l,0,ASTER_TEXT_DOWNSTREAM).line==0);aster_text_layout_destroy(l);aster_text_destroy(t);
        CHECK(aster_memory_stats(a).live_bytes==base);OK(aster_destroy(a));CHECK(!memory.bytes&&!memory.blocks);
        if(!injected){positions=fail-1;break;}
    }
    CHECK(positions);printf("PASS: editable caret map recovery at %zu backing allocation positions\n",positions);
}
int main(int argc,char **argv)
{
    CHECK(argc==2);TestMemory memory={0};Aster *a=test_instance(&memory);OK(aster_mount(a,argv[1]));size_t base=aster_memory_stats(a).live_bytes;AsterText *t=fonts(a);
    wrapped_carets(t);for(unsigned i=0;i<100;++i)correctness(t);aster_text_destroy(t);CHECK(aster_memory_stats(a).live_bytes==base);OK(aster_destroy(a));CHECK(!memory.bytes&&!memory.blocks);
    failures(argv[1]);puts("PASS: unchanged shaping, Unicode caret/hit/selection, ligatures, bidi affinities, line breaks and 100 layout batches");return 0;
}
