/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "control.h"
#include "aster/script.h"
#include "gfx_internal.h"
#include "test_memory.h"
#include <math.h>
typedef struct { TestMemory memory;Aster *owner;AsterDocument *document;AsterView *view;AsterScript *script;size_t errors;bool expected_error; } State;
static void log_message(void *opaque,bool error,const char *message,size_t length)
{State *s=opaque;if(error){++s->errors;if(!s->expected_error)fprintf(stderr,"%.*s\n",(int)length,message);}if(length==5&&!memcmp(message,"close",5))aster_close(s->owner);}
static void eval(State *s,const char *source){OK(aster_script_evaluate(s->script,source,strlen(source),"control-test.js",false));CHECK(!s->errors);}
static ViewNode *find(State *s,const char *id)
{
    for(size_t i=1;i<s->view->count;++i){AsterStringView name=aster_node_attribute(s->view->nodes[i].node,"id",NULL);if(name.length==strlen(id)&&!memcmp(name.data,id,name.length))return &s->view->nodes[i];}
    return NULL;
}
static void create(State *s,AsterBackend backend)
{
    OK(aster_document_create(s->owner,&s->document));AsterScriptConfig js={.context=s,.log=log_message};
#ifdef ASTER_TEST_SANITIZED
    js.stack_limit=4*1024*1024;
#endif
    OK(aster_script_create(s->document,&js,&s->script));
    static const AsterViewFont fonts[]={{.path="NotoSans-Regular.ttf",.family="Test"},{.path="NotoNaskhArabic-Regular.ttf",.family="Arabic"}};
    AsterViewConfig c;aster_view_config_init(&c);c.width=320;c.height=240;c.backend=backend;c.fonts=fonts;c.font_count=2;
    OK(aster_view_create(s->document,&c,&s->view));
    const char html[]="<!doctype html><style>body{margin:0;background-color:#fff}input,textarea{display:block;box-sizing:border-box;width:180px;height:32px;border:2px solid #333;border-radius:0;padding:3px;margin:0;font-size:16px;line-height:20px;font-family:Test;color:#000}textarea{height:70px}</style>"
        "<input id=a value='Alpha'><textarea id=t>default</textarea><input id=p type=password value='a&#x301;&#x1f600;X'><input id=h placeholder=Hint>";
    AsterHTMLParser *parser;OK(aster_html_parser_create(s->document,NULL,NULL,&parser));OK(aster_html_parser_feed(parser,html,sizeof(html)-1,true));OK(aster_html_parser_destroy(parser));
    eval(s,"var a=document.getElementById('a'),t=document.getElementById('t'),p=document.getElementById('p'),h=document.getElementById('h'),rows=[];"
        "function check(x,m){if(!x)throw Error(m+' '+JSON.stringify(rows))}"
        "for(var event of ['beforeinput','input'])document.addEventListener(event,e=>rows.push({type:e.type,data:e.data,inputType:e.inputType,cancelable:e.cancelable,composed:e.composed,trusted:e.isTrusted,cls:e.constructor.name,value:e.target.value}));");
    OK(aster_view_update(s->view));
}
static void destroy(State *s)
{OK(aster_view_destroy(s->view));s->view=NULL;OK(aster_script_destroy(s->script));s->script=NULL;OK(aster_document_destroy(s->document));s->document=NULL;}
static AsterStatus post(State *s,AsterInput event)
{
    unsigned char record[512];size_t size,used;AsterInput replay;OK(aster_input_encode(&event,record,sizeof(record),&size));OK(aster_input_decode(record,size,&replay,&used));CHECK(size==used);
    AsterStatus result=aster_input_post(s->owner,&replay);return result==ASTER_OK?aster_pump(s->owner,512,NULL):result;
}
static void text(State *s,const char *value)
{OK(post(s,(AsterInput){.type=ASTER_TEXT_INPUT,.text=value,.text_length=strlen(value)}));CHECK(!s->errors);}
static void key(State *s,const char *name,uint32_t modifiers)
{AsterInput e={.type=ASTER_KEY_DOWN,.modifiers=modifiers};snprintf(e.key,sizeof(e.key),"%s",name);OK(post(s,e));CHECK(!s->errors);}
static void render(State *s,uint32_t *pixels)
{OK(aster_view_render(s->view,(AsterDrawTarget){pixels,320,240,320}));}
static void behavior(State *s,AsterBackend backend,uint32_t *pixels)
{
    create(s,backend);ViewNode *a=find(s,"a"),*t=find(s,"t"),*p=find(s,"p");CHECK(a&&t&&p);
    CHECK(a->style->values[CSS_FONT_SIZE].data.number==16&&a->style->used_line_height==20);
    CHECK(a->bounds.width==180&&a->bounds.height==32&&t->bounds.y==32&&t->bounds.height==70);
    CHECK(t->first==UINT32_MAX&&p->control->mask_count==3);CHECK(p->control->mask_units[1]==2&&p->control->mask_units[2]==4&&p->control->mask_units[3]==5);
    render(s,pixels);CHECK(pixels[35*320+200]==0xffffffff);size_t ink=0;for(unsigned y=5;y<27;++y)for(unsigned x=5;x<120;++x)ink+=pixels[y*320+x]!=0xffffffff;CHECK(ink>20);
    eval(s,"a.focus();a.setSelectionRange(1,4);");render(s,pixels);a=find(s,"a");AsterTextLayout *layout=a->control->layout;uint64_t revision=s->document->revision;
    eval(s,"a.setSelectionRange(2,2);");render(s,pixels);CHECK(find(s,"a")->control->layout==layout&&s->document->revision==revision);
    eval(s,"a.onkeydown=e=>e.preventDefault();");key(s,"q",0);text(s,"q");eval(s,"check(a.value==='Alpha','cancel key default text');a.onkeydown=null;");
    text(s,"中");eval(s,"check(a.value==='Al中pha'&&a.selectionStart===3,'replace selection');check(rows.length===2&&rows[0].value==='Alpha'&&rows[1].value==='Al中pha','event order');check(rows.every(e=>e.trusted&&e.composed&&e.cls==='InputEvent')&&rows[0].cancelable&&!rows[1].cancelable,'event flags');check(rows[0].data==='中'&&rows[0].inputType==='insertText','insert data');rows=[];");
    key(s,"Backspace",0);eval(s,"check(a.value==='Alpha'&&a.selectionStart===2&&rows[0].data===null&&rows[1].inputType==='deleteContentBackward','delete');rows=[];a.onbeforeinput=e=>e.preventDefault();");
    text(s,"Q");eval(s,"check(a.value==='Alpha'&&rows.length===1,'cancel edit');a.onbeforeinput=null;a.readOnly=true;rows=[];");text(s,"Q");key(s,"Delete",0);eval(s,"check(a.value==='Alpha'&&rows.length===0,'readonly');a.readOnly=false;a.value='a\\u0301😀Z';a.setSelectionRange(4,4);rows=[];");
    key(s,"Backspace",0);eval(s,"check(a.value==='a\\u0301Z'&&a.selectionStart===2,'emoji deletion');");key(s,"Backspace",0);eval(s,"check(a.value==='Z'&&a.selectionStart===0,'combining deletion');");
    eval(s,"a.value='a\\u0301😀Z';a.setSelectionRange(2,2);rows=[];");key(s,"a",ASTER_MOD_CONTROL);
    eval(s,"check(a.selectionStart===0&&a.selectionEnd===5&&rows.length===0,'Control+A selects UTF16 range without input');a.setSelectionRange(2,2);");
    key(s,"A",ASTER_MOD_META|ASTER_MOD_SHIFT);eval(s,"check(a.selectionStart===0&&a.selectionEnd===5,'Meta+A select all');a.setSelectionRange(2,2);a.onkeydown=e=>e.preventDefault();");
    key(s,"a",ASTER_MOD_CONTROL);eval(s,"check(a.selectionStart===2&&a.selectionEnd===2,'cancel select all');a.onkeydown=null;");
    key(s,"a",ASTER_MOD_CONTROL|ASTER_MOD_ALT);eval(s,"check(a.selectionStart===2&&a.selectionEnd===2,'AltGr not select all');a.readOnly=true;");
    key(s,"a",ASTER_MOD_CONTROL);text(s,"Q");eval(s,"check(a.value==='a\\u0301😀Z'&&a.selectionStart===0&&a.selectionEnd===5,'readonly supports selection');a.readOnly=false;");
    eval(s,"a.value='\\ud800X';a.setSelectionRange(1,1);");render(s,pixels);key(s,"Backspace",0);eval(s,"check(a.value==='X','unpaired surrogate');a.value='\\u0000X';a.setSelectionRange(1,1);");render(s,pixels);key(s,"Backspace",0);eval(s,"check(a.value==='X','embedded NUL mapping');");
    eval(s,"t.focus();t.value='line';t.setSelectionRange(4,4);rows=[];");key(s,"Enter",0);text(s,"next");eval(s,"check(t.value==='line\\nnext'&&t.defaultValue==='default'&&t.selectionStart===9,'textarea edit without DOM text mutation');check(rows[0].inputType==='insertLineBreak'&&rows[0].data===null,'linebreak input event');");
    key(s,"Home",0);eval(s,"check(t.selectionStart===5,'visual line Home');");key(s,"End",0);eval(s,"check(t.selectionStart===9,'visual line End');");key(s,"Home",ASTER_MOD_CONTROL);eval(s,"check(t.selectionStart===0,'document Home');");
    eval(s,"a.focus();a.value='abcdef';a.setSelectionRange(6,6);");key(s,"ArrowLeft",ASTER_MOD_SHIFT);eval(s,"check(a.selectionStart===5&&a.selectionEnd===6&&a.selectionDirection==='backward','shift selection');");text(s,"Z");eval(s,"check(a.value==='abcdeZ','replace selected');");
    OK(post(s,(AsterInput){.type=ASTER_POINTER_DOWN,.pointer_type=ASTER_POINTER_MOUSE,.x=5,.y=12,.buttons=1}));
    OK(post(s,(AsterInput){.type=ASTER_POINTER_MOVE,.pointer_type=ASTER_POINTER_MOUSE,.x=170,.y=12,.buttons=1,.button=-1}));
    OK(post(s,(AsterInput){.type=ASTER_POINTER_UP,.pointer_type=ASTER_POINTER_MOUSE,.x=170,.y=12}));eval(s,"check(a.selectionStart===0&&a.selectionEnd===6,'pointer drag');");
    eval(s,"p.focus();p.setSelectionRange(4,4);");key(s,"Backspace",0);eval(s,"check(p.value==='a\\u0301X'&&p.selectionStart===2,'masked source offset');");
    eval(s,"a.focus();a.value='';a.onbeforeinput=()=>{a.remove()};");text(s,"Q");eval(s,"check(a.value==='','detached during beforeinput');a.onbeforeinput=null;document.body.appendChild(a);a.focus();a.onbeforeinput=()=>{t.focus()};");text(s,"Q");eval(s,"check(a.value==='','focus changed during beforeinput');a.onbeforeinput=null;");
    destroy(s);
}

static void composition(State *s,AsterInputType kind,const char *text,uint32_t start,uint32_t length)
{OK(post(s,(AsterInput){.type=kind,.text=text,.text_length=strlen(text),.selection_start=start,.selection_length=length}));CHECK(!s->errors);}
static void ime(State *s,AsterBackend backend,uint32_t *pixels)
{
    create(s,backend);eval(s,"a.focus();a.value='Alpha';a.setSelectionRange(1,4);var trace=[];"
        "for(const type of ['compositionstart','compositionupdate','compositionend','beforeinput','input','change','blur','focusout','keydown'])a.addEventListener(type,e=>trace.push({type:e.type,data:e.data,inputType:e.inputType,composing:e.isComposing,cancelable:e.cancelable,composed:e.composed,trusted:e.isTrusted,value:a.value,start:a.selectionStart,end:a.selectionEnd}));");
    composition(s,ASTER_COMPOSITION_START,"",0,0);composition(s,ASTER_COMPOSITION_END,"",0,0);
    eval(s,"check(a.value==='Alpha'&&trace[trace.length-1].data==='','cancel before first preedit preserves selection');trace=[];");
    composition(s,ASTER_COMPOSITION_START,"",0,0);composition(s,ASTER_COMPOSITION_UPDATE,"中",0,3);
    eval(s,"check(a.value==='A中a'&&a.selectionStart===1&&a.selectionEnd===2,'preedit replaces selected value');"
        "check(trace[0].data==='lph'&&trace[0].cancelable&&trace[1].type==='compositionupdate'&&!trace[1].cancelable&&trace[2].type==='beforeinput'&&!trace[2].cancelable&&trace[2].composing&&trace[3].type==='input'&&trace[3].value==='A中a','IME event order');");
    render(s,pixels);uint32_t begin,end;CHECK(view_composition_range(s->view,find(s,"a")->node,&begin,&end)&&begin==1&&end==2);
    AsterRect caret;OK(aster_view_caret_rect(s->view,&caret));CHECK(caret.x>=5&&caret.x<=175&&caret.y>=5&&caret.height>0);
    composition(s,ASTER_COMPOSITION_UPDATE,"中文",3,3);eval(s,"check(a.value==='A中文a'&&a.selectionStart===2&&a.selectionEnd===3,'preedit update UTF8 selection');");
    key(s,"Backspace",0);eval(s,"check(a.value==='A中文a'&&trace[trace.length-1].composing,'IME owns key editing');");
    composition(s,ASTER_COMPOSITION_END,"",0,0);eval(s,"check(a.value==='Aa'&&a.selectionStart===1,'cancel removes active preedit');check(trace[trace.length-1].type==='compositionend'&&trace[trace.length-1].data===''&&!trace[trace.length-1].cancelable,'composition end');t.focus();check(trace.slice(-3).map(e=>e.type).join(',')==='change,blur,focusout','commit before blur');check(!trace[trace.length-3].composed&&trace[trace.length-3].trusted,'change event flags');a.focus();a.value='Alpha';a.setSelectionRange(1,4);trace=[];");
    composition(s,ASTER_COMPOSITION_START,"",0,0);composition(s,ASTER_COMPOSITION_UPDATE,"中",3,0);composition(s,ASTER_COMPOSITION_END,"中文",0,0);
    eval(s,"check(a.value==='A中文a'&&a.selectionStart===3,'IME commit once');check(trace.slice(-4).map(e=>e.type).join(',')==='compositionupdate,beforeinput,input,compositionend','commit event order');trace=[];t.focus();check(trace[0].type==='change','committed change');a.focus();a.value='x';a.setSelectionRange(1,1);trace=[];");
    composition(s,ASTER_COMPOSITION_START,"",0,0);composition(s,ASTER_COMPOSITION_UPDATE,"中",3,0);text(s,"文");eval(s,"check(a.value==='x文'&&trace[trace.length-1].type==='compositionend','TEXT_INPUT finishes active composition');");
    eval(s,"t.focus();a.focus();a.value='initial';a.setSelectionRange(7,7);a.oncompositionstart=e=>e.preventDefault();trace=[];");
    composition(s,ASTER_COMPOSITION_START,"",0,0);composition(s,ASTER_COMPOSITION_UPDATE,"中",3,0);composition(s,ASTER_COMPOSITION_END,"文",0,0);
    eval(s,"check(a.value==='initial'&&trace.length===1,'cancel compositionstart');a.oncompositionstart=null;a.onbeforeinput=e=>e.preventDefault();a.oncompositionupdate=e=>e.preventDefault();");
    composition(s,ASTER_COMPOSITION_START,"",0,0);composition(s,ASTER_COMPOSITION_UPDATE,"中",3,0);eval(s,"check(a.value==='initial中','composition updates noncancelable');a.onbeforeinput=null;a.oncompositionupdate=null;trace=[];t.focus();check(trace.slice(0,4).map(e=>e.type).join(',')==='compositionend,change,blur,focusout','blur commits active composition');a.focus();a.value='x';a.setSelectionRange(1,1);");
    composition(s,ASTER_COMPOSITION_START,"",0,0);eval(s,"a.onbeforeinput=()=>{a.value='script'};");composition(s,ASTER_COMPOSITION_UPDATE,"中",3,0);
    eval(s,"check(a.value==='script','script value not overwritten by stale preedit');a.onbeforeinput=null;a.setSelectionRange(0,0);");CHECK(!view_composition_active(s->view));
    composition(s,ASTER_COMPOSITION_START,"",0,0);eval(s,"a.oncompositionupdate=()=>a.remove();");composition(s,ASTER_COMPOSITION_UPDATE,"中",3,0);CHECK(!view_composition_active(s->view));
    eval(s,"check(a.value==='script','detach during composition');a.oncompositionupdate=null;document.body.appendChild(a);a.focus();a.value='same';a.setSelectionRange(0,4);rows=[];");text(s,"same");eval(s,"check(rows.length===1&&rows[0].type==='beforeinput','no input for unchanged value');t.focus();a.focus();a.value='back';a.setSelectionRange(4,4);trace=[];");text(s,"!");key(s,"Backspace",0);eval(s,"t.focus();check(!trace.some(e=>e.type==='change'),'no change after returning to initial value');a.focus();a.value='commit';a.setSelectionRange(6,6);trace=[];");text(s,"!");key(s,"Enter",0);eval(s,"check(trace.filter(e=>e.type==='change').length===1,'Enter commits single line');t.focus();check(trace.filter(e=>e.type==='change').length===1,'no duplicate change on blur');");
    eval(s,"var form=document.createElement('form');document.body.appendChild(form);form.appendChild(a);a.focus();a.value=a.defaultValue;a.setSelectionRange(0,0);");
    composition(s,ASTER_COMPOSITION_START,"",0,0);CHECK(view_composition_active(s->view));
    eval(s,"form.reset();");CHECK(!view_composition_active(s->view));
    composition(s,ASTER_COMPOSITION_UPDATE,"stale",0,0);eval(s,"check(a.value===a.defaultValue,'reset invalidates same-value composition');");
    destroy(s);
}
static void raster(State *s,AsterBackend backend,uint32_t *pixels,const char *dump)
{
    create(s,backend);eval(s,"a.value='0123456789'.repeat(100);t.value='مرحبا á 😀\\n'.repeat(40);");render(s,pixels);
    for(AsterImage *image=s->view->graphics->images;image;image=image->next)CHECK(image->width<=170&&image->height<=60);
    ViewNode *a=find(s,"a");AsterImage *full,*cropped;float fx,fy,cx,cy;
    OK(aster_text_image(a->control->layout,s->view->graphics,(AsterColor){0,0,0,255},&full,&fx,&fy));
    AsterRect clip={31,0,82,22};OK(aster_text_image_clipped(a->control->layout,s->view->graphics,(AsterColor){0,0,0,255},clip,&cropped,&cx,&cy));
    CHECK(cropped->width<=82&&cropped->height<=22&&cx>=31);
    for(uint32_t y=0;y<cropped->height;++y)for(uint32_t x=0;x<cropped->width;++x){int xx=(int)(cx-fx)+x,yy=(int)(cy-fy)+y;CHECK(xx>=0&&yy>=0&&xx<(int)full->width&&yy<(int)full->height);CHECK(cropped->pixels[y*cropped->width+x]==full->pixels[(size_t)yy*full->width+xx]);}
    aster_image_destroy(full);aster_image_destroy(cropped);
    eval(s,"a.scrollLeft=2000;t.scrollTop=200;");render(s,pixels);
    size_t visible=0;for(unsigned y=5;y<27;++y)for(unsigned x=5;x<175;++x)visible+=pixels[y*320+x]!=0xffffffff;CHECK(visible>20);
    eval(s,"a.focus();a.setSelectionRange(a.value.length,a.value.length);");key(s,"End",0);render(s,pixels);eval(s,"check(a.scrollLeft>1000,'caret reveal');");
    for(unsigned y=0;y<102;++y)for(unsigned x=180;x<320;++x){
        uint32_t expected=x<182 && y<34 ? 0xff1469df : 0xffffffff;
        CHECK(pixels[y*320+x]==expected);
    }
    eval(s,"a.value='Hello Aster';t.value='مرحبا á 😀\\nAster textarea';p.value='á😀X';a.setSelectionRange(0,5);");render(s,pixels);
    size_t stable=aster_memory_stats(s->owner).live_bytes;for(unsigned i=0;i<100;++i){eval(s,i&1?"a.setSelectionRange(0,5)":"a.setSelectionRange(6,6)");OK(aster_pump(s->owner,512,NULL));render(s,pixels);size_t live=aster_memory_stats(s->owner).live_bytes;if(i==1||live<stable)stable=live;if(i>1&&(i&1))CHECK(live==stable);}
    if(dump){FILE *f=fopen(dump,"wb");CHECK(f);CHECK(fwrite(pixels,4,320*240,f)==320*240);CHECK(!fclose(f));}
    printf("PASS: visible controls, bounded images, crop equivalence, peak=%zu live=%zu\n",aster_memory_stats(s->owner).peak_bytes,aster_memory_stats(s->owner).live_bytes);destroy(s);
}
static void failures(State *s,AsterBackend backend,uint32_t *pixels)
{
    for(unsigned painting=0;painting<3;++painting){
    size_t positions=0,baseline=aster_memory_stats(s->owner).live_bytes;
    for(size_t fail=0;fail<=positions;++fail){
        create(s,backend);eval(s,"a.focus();a.value='á😀';a.setSelectionRange(2,4);");render(s,pixels);
        if(painting==1)eval(s,"a.setSelectionRange(0,2);");
        if(painting==2)composition(s,ASTER_COMPOSITION_START,"",0,0);
        size_t before=s->memory.calls;s->memory.fail_at=fail?before+fail:0;s->expected_error=true;
        AsterStatus status=painting==1?aster_view_render(s->view,(AsterDrawTarget){pixels,320,240,320}):post(s,(AsterInput){.type=painting==2?ASTER_COMPOSITION_UPDATE:ASTER_TEXT_INPUT,.text="界",.text_length=3,.selection_start=3});
        CHECK(status==ASTER_OK||status==ASTER_NOMEM||status==ASTER_INVALID);if(!fail){positions=s->memory.calls-before;CHECK(positions>0&&positions<3000);}
        s->memory.fail_at=0;s->expected_error=false;s->errors=0;
        if(painting==2)composition(s,ASTER_COMPOSITION_END,"",0,0);
        eval(s,"a.onbeforeinput=null;a.value='recover';a.setSelectionRange(7,7);");text(s,"!");render(s,pixels);eval(s,"check(a.value==='recover!','OOM recovery');");destroy(s);CHECK(aster_memory_stats(s->owner).live_bytes==baseline);
    }
    printf("PASS: %s failure recovery at %zu backing allocation positions\n",painting==2?"composition":painting?"paint":"edit",positions);
    }
}
int main(int argc,char **argv)
{
    CHECK(argc==3||argc==4);State s={0};s.owner=test_instance(&s.memory);OK(aster_mount(s.owner,argv[1]));
    uint32_t *pixels=calloc(320*240,4);CHECK(pixels);AsterBackend backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"thorvg")?ASTER_THORVG:ASTER_CAIRO));
    size_t baseline=aster_memory_stats(s.owner).live_bytes;
    for(unsigned i=0;i<100;++i){behavior(&s,backend,pixels);ime(&s,backend,pixels);CHECK(aster_memory_stats(s.owner).live_bytes==baseline);}
    raster(&s,backend,pixels,argc==4?argv[3]:NULL);failures(&s,backend,pixels);
    create(&s,backend);eval(&s,"a.focus();a.oncompositionupdate=()=>console.log('close');");composition(&s,ASTER_COMPOSITION_START,"",0,0);CHECK(post(&s,(AsterInput){.type=ASTER_COMPOSITION_UPDATE,.text="Q",.text_length=1})==ASTER_CLOSED);
    OK(aster_destroy(s.owner));CHECK(!s.memory.bytes&&!s.memory.blocks);free(pixels);puts("PASS: text input, Unicode selection, trusted cancellable events, teardown,100 cycles");return 0;
}
