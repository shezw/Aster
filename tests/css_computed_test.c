/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "computed.h"
#include "test_memory.h"
#include <math.h>
static CssComputed *compute(Aster *a,const char *text,CssComputed *parent,CssComputed *initial,CssComputeEnvironment *env)
{
    CssSheet *sheet; OK(css_sheet_parse(a,text,strlen(text),&sheet)); CHECK(sheet->rule_count==1);
    CssCascade *cascade; OK(css_cascade_create(a,&cascade));
    OK(css_cascade_apply(cascade,CSS_ORIGIN_AUTHOR,&sheet->syntax,sheet->declarations,sheet->declaration_count,0,false));
    CssCascadeResult *result; OK(css_cascade_resolve(cascade,parent ? parent->variables : NULL,&result));
    CssComputed *style; OK(css_computed_create(a,result,parent,initial,env,&style));
    css_cascade_result_destroy(result); css_cascade_destroy(cascade); css_sheet_destroy(sheet); return style;
}
static void color(const CssComputed *s,CssProperty p,double r,double g,double b)
{
    const CssComputedValue *v=&s->values[p]; CHECK(v->kind==CSS_COMPUTED_COLOR);
    CHECK(fabs(v->data.color[0]-r)<1e-6 && fabs(v->data.color[1]-g)<1e-6 && fabs(v->data.color[2]-b)<1e-6);
}
static AsterStatus metrics(void *context,const CssComputed *s,CssFontMetrics *out)
{
    if (context) return ASTER_NOMEM;
    double size=s->values[CSS_FONT_SIZE].data.number;
    *out=(CssFontMetrics){size*.47,size*.53,size*.72,size,size*1.3}; return ASTER_OK;
}
static void serialized(const CssComputed *style,const char *name,const char *expected)
{
    HtmlBuffer text={0}; OK(css_computed_serialize(style,(AsterStringView){name,strlen(name)},NULL,NULL,&text));
    if (strcmp(html_string(&text),expected)) fprintf(stderr,"%s: expected %s, got %s\n",name,expected,html_string(&text));
    CHECK(!strcmp(html_string(&text),expected)); html_buffer_free(style->owner,&text);
}
static void serialization(Aster *a,TestMemory *memory)
{
    CssComputeEnvironment env={.width=800,.height=480,.initial_font_size=16,.font_metrics=metrics};
    CssComputed *initial; OK(css_computed_create(a,NULL,NULL,NULL,&env,&initial));
    CssComputed *s=compute(a,"*{width:calc(50% + 2em);height:clamp(1em,75%,100px);border:2px solid red;"
        "border-radius:10px 20% / 30px 40%;font-size:20px;line-height:1.5;--Case:RED;--empty: ;--bad:var(--missing)}",NULL,initial,&env);
    serialized(s,"width","calc(50% + 40px)"); serialized(s,"height","clamp(20px, 75%, 100px)");
    serialized(s,"border","2px solid rgb(255, 0, 0)"); serialized(s,"border-radius","10px 20% / 30px 40%");
    serialized(s,"line-height","30px"); serialized(s,"--Case","RED"); serialized(s,"--bad","");
    CHECK(css_variables_count(s->variables)==2);
    size_t baseline=memory->bytes,positions=0;
    const char *names[]={"width","height","border","border-radius","--Case","--empty","unknown"};
    for (size_t p=0;p<sizeof(names)/sizeof(*names);++p) {
        size_t required=0;
        for (size_t failure=0;;++failure) {
            HtmlBuffer out={0}; size_t start=memory->calls; if (failure) memory->fail_at=start+failure;
            AsterStatus status=css_computed_serialize(s,(AsterStringView){names[p],strlen(names[p])},NULL,NULL,&out); memory->fail_at=0;
            if (!failure) { CHECK(status==ASTER_OK); required=memory->calls-start; positions+=required; }
            else CHECK(status==ASTER_NOMEM);
            html_buffer_free(a,&out); CHECK(memory->bytes==baseline); if (failure==required) break;
        }
    }
    css_computed_destroy(s); css_computed_destroy(initial);
    const char *expressions[]={"calc(100% - 2em)","calc((50% + 3px) * 2)","min(30px,75%)","clamp(50px,10%,20px)",
        "calc(min(50%,20px) * (25% + 2px) / 10px)","calc(50% + 4px * 2px / 1px)","calc((50% + 1px) / (10% + 2px) * 5px)"};
    CssNumericContext context={.font_size=16,.percent_basis=NAN};
    for (size_t i=0;i<sizeof(expressions)/sizeof(*expressions);++i) {
        CssSyntax source={0},output={0}; HtmlBuffer text={0}; CssNumericExpression *first=NULL,*second=NULL;
        OK(css_tokenize(a,expressions[i],strlen(expressions[i]),false,&source));
        OK(css_numeric_compile(a,&source,(CssRange){0,(uint32_t)source.count-1},CSS_LENGTH_VALUE,true,&context,&first));
        OK(css_numeric_serialize(first,&text)); OK(css_tokenize(a,html_string(&text),text.length,false,&output));
        OK(css_numeric_compile(a,&output,(CssRange){0,(uint32_t)output.count-1},CSS_LENGTH_VALUE,true,&context,&second));
        for (unsigned basis=0;basis<500;basis+=37) CHECK(fabs(css_numeric_evaluate(first,basis)-css_numeric_evaluate(second,basis))<1e-7);
        css_numeric_release(first); css_numeric_release(second); css_syntax_destroy(&source); css_syntax_destroy(&output); html_buffer_free(a,&text);
    }
    /* A flat list must remain flat when serialized: nesting every binary sum
     * would turn accepted input into output exceeding the parser depth cap. */
    HtmlBuffer source_text={0},text={0}; CHECK(html_buffer_append(a,&source_text,"calc(",5));
    for (unsigned i=0;i<1000;++i) {
        if (i) CHECK(html_buffer_append(a,&source_text," + ",3));
        CHECK(html_buffer_append(a,&source_text,"min(1%, 1px)",12));
    }
    CHECK(html_buffer_append(a,&source_text,")",1));
    CssSyntax source={0},output={0}; CssNumericExpression *first=NULL,*second=NULL;
    OK(css_tokenize(a,html_string(&source_text),source_text.length,false,&source));
    OK(css_numeric_compile(a,&source,(CssRange){0,(uint32_t)source.count-1},CSS_LENGTH_VALUE,true,&context,&first));
    OK(css_numeric_serialize(first,&text)); OK(css_tokenize(a,html_string(&text),text.length,false,&output));
    OK(css_numeric_compile(a,&output,(CssRange){0,(uint32_t)output.count-1},CSS_LENGTH_VALUE,true,&context,&second));
    CHECK(css_numeric_evaluate(second,50)==500 && css_numeric_evaluate(second,200)==1000);
    css_numeric_release(first); css_numeric_release(second); css_syntax_destroy(&source); css_syntax_destroy(&output);
    html_buffer_free(a,&source_text); html_buffer_free(a,&text);
    printf("Computed serialization OOM positions cleaned: %zu; typed arithmetic round trips: %zu\n",positions,sizeof(expressions)/sizeof(*expressions));
}
static void behavior(Aster *a)
{
    CssComputeEnvironment env={.width=800,.height=480,.initial_font_size=16,.font_metrics=metrics}; CssComputed *initial;
    OK(css_computed_create(a,NULL,NULL,NULL,&env,&initial));
    CHECK(initial->values[CSS_BORDER_TOP_WIDTH].data.number==3 && initial->values[CSS_BORDER_TOP_COLOR].kind==CSS_COMPUTED_CURRENT_COLOR);
    CssComputed *root=compute(a,"*{font-size:20px;line-height:1.5;color:blue;letter-spacing:.2em;display:flex;"
        "border-top-style:solid;margin-top:1rem;width:calc(100% - 2em);border-radius:10px 20%;opacity:120%;--theme:rebeccapurple}",NULL,initial,&env);
    CHECK(root->values[CSS_FONT_SIZE].data.number==20 && root->used_line_height==30);
    CHECK(css_computed_length(root,CSS_LETTER_SPACING,0,0)==4 && css_computed_length(root,CSS_MARGIN_TOP,0,0)==20);
    CHECK(css_computed_length(root,CSS_WIDTH,300,0)==260 && css_computed_length(root,CSS_BORDER_TOP_WIDTH,0,0)==3);
    color(root,CSS_BORDER_TOP_COLOR,0,0,1); CHECK(root->values[CSS_OPACITY].data.number==1);
    CHECK(css_computed_length(root,CSS_BORDER_TOP_RIGHT_RADIUS,200,0)==40);
    env.root_font_size=20; env.root_line_height=30;
    CssComputed *child=compute(a,"*{font-size:200%;width:clamp(1em,50%,10rem);margin-top:2lh;height:2rem;"
        "border-top:8px hidden green;border-right:solid;border-right-color:inherit;color:red;border-radius:10px / 20%;"
        "overflow-x:visible;overflow-y:scroll;display:inline-flex;letter-spacing:inherit;font-family:'Aster Test',serif;}",root,initial,&env);
    CHECK(child->values[CSS_FONT_SIZE].data.number==40 && child->used_line_height==60 && fabs(child->metrics.ch-21.2)<1e-9);
    CHECK(css_computed_length(child,CSS_WIDTH,100,0)==50 && css_computed_length(child,CSS_WIDTH,1000,0)==200);
    CHECK(css_computed_length(child,CSS_MARGIN_TOP,0,0)==120 && css_computed_length(child,CSS_HEIGHT,0,0)==40);
    CHECK(css_computed_length(child,CSS_LETTER_SPACING,0,0)==4 && css_computed_length(child,CSS_BORDER_TOP_WIDTH,0,0)==0);
    CHECK(css_computed_length(child,CSS_BORDER_RIGHT_WIDTH,0,0)==3); color(child,CSS_BORDER_RIGHT_COLOR,1,0,0); /* Inherits currentColor, resolved on the child. */
    color(child,CSS_BORDER_LEFT_COLOR,1,0,0); CHECK(css_computed_keyword(child,CSS_DISPLAY,"flex") && css_computed_keyword(child,CSS_OVERFLOW_X,"auto"));
    CHECK(css_computed_length(child,CSS_BORDER_TOP_LEFT_RADIUS,100,0)==10 && css_computed_length(child,CSS_BORDER_TOP_LEFT_RADIUS,200,1)==40);
    AsterStringView family=css_computed_text(child,CSS_FONT_FAMILY); CHECK(family.length==19 && !memcmp(family.data,"\"Aster Test\", serif",19));
    CssComputed *fixed=compute(a,"*{font-size:2em;line-height:120%;width:inherit;height:2ex;font-weight:bolder;background-color:var(--theme)}",child,initial,&env);
    CHECK(fixed->values[CSS_FONT_SIZE].data.number==80 && fixed->used_line_height==96);
    CHECK(fabs(css_computed_length(fixed,CSS_HEIGHT,0,0)-75.2)<1e-9 && fixed->values[CSS_FONT_WEIGHT].data.number==700);
    color(fixed,CSS_BACKGROUND_COLOR,0.4,0.2,0.6);
    CssComputed *grandchild=compute(a,"*{font-size:20px;line-height:inherit;letter-spacing:1ch;}",fixed,initial,&env);
    CHECK(grandchild->used_line_height==96 && fabs(css_computed_length(grandchild,CSS_LETTER_SPACING,0,0)-10.6)<1e-9);
    css_computed_destroy(child); css_computed_destroy(root); css_computed_destroy(initial);
    CHECK(css_computed_length(fixed,CSS_WIDTH,100,0)==50 && css_computed_length(fixed,CSS_WIDTH,1000,0)==200);
    CHECK(css_computed_text(grandchild,CSS_FONT_FAMILY).length==19);
    css_computed_destroy(fixed); css_computed_destroy(grandchild);
}
static void failures(Aster *a,TestMemory *memory)
{
    const char *text="*{font-family:'Failure Test';width:calc(50% + 2em);border-radius:1em / 25%;line-height:1.3;color:blue}";
    CssSheet *sheet; OK(css_sheet_parse(a,text,strlen(text),&sheet)); CssCascade *c; OK(css_cascade_create(a,&c));
    OK(css_cascade_apply(c,CSS_ORIGIN_AUTHOR,&sheet->syntax,sheet->declarations,sheet->declaration_count,0,false));
    CssCascadeResult *result; OK(css_cascade_resolve(c,NULL,&result)); CssComputeEnvironment env={.width=800,.height=480,.font_metrics=metrics};
    CssComputed *initial; OK(css_computed_create(a,NULL,NULL,NULL,&env,&initial));
    size_t baseline=memory->bytes,required=0;
    for (size_t failure=0;;++failure) {
        size_t start=memory->calls; if (failure) memory->fail_at=start+failure;
        CssComputed *s=NULL; AsterStatus status=css_computed_create(a,result,NULL,initial,&env,&s); memory->fail_at=0;
        if (!failure) { CHECK(status==ASTER_OK); required=memory->calls-start; }
        if (status==ASTER_OK) css_computed_destroy(s); else CHECK(status==ASTER_NOMEM && !s);
        CHECK(memory->bytes==baseline); if (failure==required) break;
    }
    env.context=&env; CssComputed *s=NULL;
    CHECK(css_computed_create(a,result,NULL,initial,&env,&s)==ASTER_NOMEM && !s && memory->bytes==baseline);
    printf("Computed-style OOM positions cleaned: %zu; style structure: %zu bytes\n",required,sizeof(CssComputed));
    css_computed_destroy(initial); css_cascade_result_destroy(result); css_cascade_destroy(c); css_sheet_destroy(sheet);
}
static void check_kw(CssProperty p,uint16_t ordinal,const char *expected)
{
    const CssPropertyInfo *info=css_property_info(p);
    CHECK(info && info->keywords);
    const char *s=info->keywords;
    uint16_t idx=0;
    while (*s) {
        while (*s==' ') ++s;
        if (!*s) break;
        const char *start=s;
        while (*s && *s!=' ') ++s;
        if (idx==ordinal) {
            size_t len=(size_t)(s-start);
            CHECK(strlen(expected)==len && !memcmp(start,expected,len));
            return;
        }
        ++idx;
    }
    CHECK(false);
}
static void keyword_ordinals(void)
{
    check_kw(CSS_DISPLAY,CSS_DISPLAY_NONE,"none");
    check_kw(CSS_DISPLAY,CSS_DISPLAY_INLINE,"inline");
    check_kw(CSS_DISPLAY,CSS_DISPLAY_BLOCK,"block");
    check_kw(CSS_DISPLAY,CSS_DISPLAY_INLINE_BLOCK,"inline-block");
    check_kw(CSS_DISPLAY,CSS_DISPLAY_FLEX,"flex");
    check_kw(CSS_DISPLAY,CSS_DISPLAY_INLINE_FLEX,"inline-flex");
    check_kw(CSS_DISPLAY,CSS_DISPLAY_FLOW_ROOT,"flow-root");
    check_kw(CSS_DISPLAY,CSS_DISPLAY_GRID,"grid");
    check_kw(CSS_DISPLAY,CSS_DISPLAY_INLINE_GRID,"inline-grid");
    check_kw(CSS_DISPLAY,CSS_DISPLAY_CONTENTS,"contents");
    check_kw(CSS_DISPLAY,CSS_DISPLAY_TABLE,"table");
    check_kw(CSS_DISPLAY,CSS_DISPLAY_INLINE_TABLE,"inline-table");
    check_kw(CSS_DISPLAY,CSS_DISPLAY_LIST_ITEM,"list-item");
    check_kw(CSS_POSITION,CSS_POSITION_STATIC,"static");
    check_kw(CSS_POSITION,CSS_POSITION_RELATIVE,"relative");
    check_kw(CSS_POSITION,CSS_POSITION_ABSOLUTE,"absolute");
    check_kw(CSS_POSITION,CSS_POSITION_FIXED,"fixed");
    check_kw(CSS_POSITION,CSS_POSITION_STICKY,"sticky");
    check_kw(CSS_BOX_SIZING,CSS_BOX_SIZING_CONTENT_BOX,"content-box");
    check_kw(CSS_BOX_SIZING,CSS_BOX_SIZING_BORDER_BOX,"border-box");
    check_kw(CSS_OVERFLOW_X,CSS_OVERFLOW_VISIBLE,"visible");
    check_kw(CSS_OVERFLOW_X,CSS_OVERFLOW_HIDDEN,"hidden");
    check_kw(CSS_OVERFLOW_X,CSS_OVERFLOW_CLIP,"clip");
    check_kw(CSS_OVERFLOW_X,CSS_OVERFLOW_SCROLL,"scroll");
    check_kw(CSS_OVERFLOW_X,CSS_OVERFLOW_AUTO,"auto");
    check_kw(CSS_OVERFLOW_Y,CSS_OVERFLOW_VISIBLE,"visible");
    check_kw(CSS_OVERFLOW_Y,CSS_OVERFLOW_CLIP,"clip");
    check_kw(CSS_DIRECTION,CSS_DIRECTION_LTR,"ltr");
    check_kw(CSS_DIRECTION,CSS_DIRECTION_RTL,"rtl");
    check_kw(CSS_FLEX_DIRECTION,CSS_FLEX_DIRECTION_ROW,"row");
    check_kw(CSS_FLEX_DIRECTION,CSS_FLEX_DIRECTION_ROW_REVERSE,"row-reverse");
    check_kw(CSS_FLEX_DIRECTION,CSS_FLEX_DIRECTION_COLUMN,"column");
    check_kw(CSS_FLEX_DIRECTION,CSS_FLEX_DIRECTION_COLUMN_REVERSE,"column-reverse");
    check_kw(CSS_FLEX_WRAP,CSS_FLEX_WRAP_NOWRAP,"nowrap");
    check_kw(CSS_FLEX_WRAP,CSS_FLEX_WRAP_WRAP,"wrap");
    check_kw(CSS_FLEX_WRAP,CSS_FLEX_WRAP_WRAP_REVERSE,"wrap-reverse");
    check_kw(CSS_ALIGN_ITEMS,CSS_ALIGN_ITEMS_NORMAL,"normal");
    check_kw(CSS_ALIGN_ITEMS,CSS_ALIGN_ITEMS_STRETCH,"stretch");
    check_kw(CSS_ALIGN_ITEMS,CSS_ALIGN_ITEMS_BASELINE,"baseline");
    check_kw(CSS_ALIGN_SELF,CSS_ALIGN_SELF_AUTO,"auto");
    check_kw(CSS_ALIGN_SELF,CSS_ALIGN_ITEMS_STRETCH+1,"stretch");
    check_kw(CSS_ALIGN_SELF,CSS_ALIGN_ITEMS_BASELINE+1,"baseline");
    check_kw(CSS_ALIGN_CONTENT,CSS_ALIGN_CONTENT_NORMAL,"normal");
    check_kw(CSS_ALIGN_CONTENT,CSS_ALIGN_CONTENT_SPACE_BETWEEN,"space-between");
    check_kw(CSS_ALIGN_CONTENT,CSS_ALIGN_CONTENT_STRETCH,"stretch");
    check_kw(CSS_JUSTIFY_CONTENT,CSS_JUSTIFY_CONTENT_SPACE_BETWEEN,"space-between");
    check_kw(CSS_TEXT_OVERFLOW,CSS_TEXT_OVERFLOW_CLIP,"clip");
    check_kw(CSS_TEXT_OVERFLOW,CSS_TEXT_OVERFLOW_ELLIPSIS,"ellipsis");
    check_kw(CSS_TEXT_TRANSFORM,CSS_TEXT_TRANSFORM_NONE,"none");
    check_kw(CSS_WHITE_SPACE,CSS_WHITE_SPACE_NORMAL,"normal");
    check_kw(CSS_WHITE_SPACE,CSS_WHITE_SPACE_PRE,"pre");
    check_kw(CSS_WHITE_SPACE,CSS_WHITE_SPACE_NOWRAP,"nowrap");
    check_kw(CSS_WHITE_SPACE,CSS_WHITE_SPACE_PRE_WRAP,"pre-wrap");
    check_kw(CSS_WHITE_SPACE,CSS_WHITE_SPACE_PRE_LINE,"pre-line");
    check_kw(CSS_WHITE_SPACE,CSS_WHITE_SPACE_BREAK_SPACES,"break-spaces");
    check_kw(CSS_TEXT_ALIGN,CSS_TEXT_ALIGN_START,"start");
    check_kw(CSS_TEXT_ALIGN,CSS_TEXT_ALIGN_END,"end");
    check_kw(CSS_TEXT_ALIGN,CSS_TEXT_ALIGN_LEFT,"left");
    check_kw(CSS_TEXT_ALIGN,CSS_TEXT_ALIGN_RIGHT,"right");
    check_kw(CSS_TEXT_ALIGN,CSS_TEXT_ALIGN_CENTER,"center");
    check_kw(CSS_TEXT_ALIGN,CSS_TEXT_ALIGN_JUSTIFY,"justify");
    check_kw(CSS_TEXT_ALIGN,CSS_TEXT_ALIGN_MATCH_PARENT,"match-parent");
    check_kw(CSS_VERTICAL_ALIGN,CSS_VERTICAL_ALIGN_BASELINE,"baseline");
    check_kw(CSS_VERTICAL_ALIGN,CSS_VERTICAL_ALIGN_TOP,"top");
    check_kw(CSS_VERTICAL_ALIGN,CSS_VERTICAL_ALIGN_MIDDLE,"middle");
    check_kw(CSS_VERTICAL_ALIGN,CSS_VERTICAL_ALIGN_BOTTOM,"bottom");
    check_kw(CSS_WIDTH,CSS_SIZE_KW_AUTO,"auto");
    check_kw(CSS_WIDTH,CSS_SIZE_KW_MIN_CONTENT,"min-content");
    check_kw(CSS_WIDTH,CSS_SIZE_KW_MAX_CONTENT,"max-content");
    check_kw(CSS_WIDTH,CSS_SIZE_KW_FIT_CONTENT,"fit-content");
    check_kw(CSS_FLEX_BASIS,0,"auto");
    check_kw(CSS_FLEX_BASIS,1,"content");
    check_kw(CSS_FLEX_BASIS,2,"min-content");
    check_kw(CSS_Z_INDEX,0,"auto");
    check_kw(CSS_LINE_HEIGHT,0,"normal");
}
static void color_math(Aster *a)
{
    CssComputeEnvironment env={.width=800,.height=480,.initial_font_size=16,.font_metrics=metrics};
    CssComputed *initial; OK(css_computed_create(a,NULL,NULL,NULL,&env,&initial));
    /* Primer-style dark label contrast: --lightness-switch clamps to 1 -> white text, zero-alpha border. */
    CssComputed *dark=compute(a,"*{"
        "--label-r:182;--label-g:2;--label-b:5;--label-h:359;--label-s:97;--label-l:36;"
        "--perceived-lightness:calc(((var(--label-r) * 0.2126) + (var(--label-g) * 0.7152) + (var(--label-b) * 0.0722)) / 255);"
        "--lightness-switch:max(0,min(calc((var(--perceived-lightness) - 0.453)*-1000),1));"
        "background-color:rgb(var(--label-r),var(--label-g),var(--label-b));"
        "color:hsl(0deg,0%,calc(var(--lightness-switch)*100%));"
        "border-top-color:hsla(var(--label-h),calc(var(--label-s)*1%),calc((var(--label-l) - 25)*1%),calc(0.5 - 0.5));}",NULL,initial,&env);
    color(dark,CSS_COLOR,1.0,1.0,1.0);
    CHECK(fabs(dark->values[CSS_BACKGROUND_COLOR].data.color[0]-182.0/255.0)<1e-6);
    CHECK(dark->values[CSS_BORDER_TOP_COLOR].kind==CSS_COMPUTED_COLOR && fabs(dark->values[CSS_BORDER_TOP_COLOR].data.color[3]-0.0)<1e-6);
    serialized(dark,"color","rgb(255, 255, 255)");
    css_computed_destroy(dark);
    /* Light label contrast: --lightness-switch clamps to 0 -> black text; modern space-separated rgb/hwb/oklch calc. */
    CssComputed *light=compute(a,"*{"
        "--switch:clamp(0,calc(0.453 - 0.85),1);"
        "color:hsl(0 0% calc(var(--switch) * 100%));"
        "background-color:rgb(calc(100 + 27.5) calc(50% * 1) min(255, 300) / calc(25% + 25%));"
        "border-top-color:hwb(calc(120deg) calc(0% + 0%) clamp(0%, 0%, 100%) / max(0.25, 0.75));"
        "border-right-color:oklch(calc(50% + 50%) calc(0 * 1) calc(0deg + 0deg));"
        "border-bottom-color:rgb(1, 2, 3);border-bottom-color:rgb(calc(10px + 20px), 0, 0);}",NULL,initial,&env);
    color(light,CSS_COLOR,0.0,0.0,0.0);
    CHECK(fabs(light->values[CSS_BACKGROUND_COLOR].data.color[0]-127.5/255.0)<1e-6 &&
          fabs(light->values[CSS_BACKGROUND_COLOR].data.color[1]-0.5)<1e-6 &&
          fabs(light->values[CSS_BACKGROUND_COLOR].data.color[2]-1.0)<1e-6 &&
          fabs(light->values[CSS_BACKGROUND_COLOR].data.color[3]-0.5)<1e-6);
    CHECK(fabs(light->values[CSS_BORDER_TOP_COLOR].data.color[1]-1.0)<1e-6 &&
          fabs(light->values[CSS_BORDER_TOP_COLOR].data.color[3]-0.75)<1e-6);
    CHECK(light->values[CSS_BORDER_RIGHT_COLOR].kind==CSS_COMPUTED_COLOR &&
          light->values[CSS_BORDER_RIGHT_COLOR].keyword==CSS_OKLCH &&
          fabs(light->values[CSS_BORDER_RIGHT_COLOR].data.color[0]-1.0)<1e-6 &&
          fabs(light->values[CSS_BORDER_RIGHT_COLOR].data.color[1])<1e-6 &&
          fabs(light->values[CSS_BORDER_RIGHT_COLOR].data.color[2])<1e-6);
    serialized(light,"border-right-color","oklch(1 0 0)");
    /* Invalid length expression inside rgb() must be rejected (preserves earlier valid color). */
    color(light,CSS_BORDER_BOTTOM_COLOR,1.0/255.0,2.0/255.0,3.0/255.0);
    css_computed_destroy(light);
    css_computed_destroy(initial);
}
int main(void)
{
    TestMemory memory={0}; Aster *a=test_instance(&memory); size_t baseline=memory.bytes;
    keyword_ordinals();
    behavior(a); CHECK(memory.bytes==baseline); color_math(a); CHECK(memory.bytes==baseline); serialization(a,&memory); CHECK(memory.bytes==baseline); failures(a,&memory); CHECK(memory.bytes==baseline);
    OK(aster_destroy(a)); CHECK(!memory.bytes && !memory.blocks); return 0;
}
