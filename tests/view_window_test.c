/* Aster | Viewport realization and warm text reuse | 2026-11-24
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#include "aster/script.h"
#include "../src/text/layout_cache.h"
#include "test_memory.h"

enum { WIDTH=144, HEIGHT=104, FRAMES=12 };
static void eval(AsterScript *s,const char *code)
{ OK(aster_script_evaluate(s,code,strlen(code),"window-test.js",false)); }
static void log_error(void *unused,bool error,const char *message,size_t length)
{ (void)unused;if(error)fprintf(stderr,"%.*s\n",(int)length,message);CHECK(!error); }

static void run(Aster *a,AsterBackend backend,bool eager,bool transparent,uint32_t *frames)
{
    AsterDocument *doc;OK(aster_document_create(a,&doc));
    AsterScriptConfig js={.log=log_error,.stack_limit=4*1024*1024};
    AsterScript *script;OK(aster_script_create(doc,&js,&script));
    AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};
    AsterViewConfig config;aster_view_config_init(&config);
    config.width=WIDTH;config.height=HEIGHT;config.fonts=&font;config.font_count=1;
    config.backend=backend;config.scroll_overscan_pixels=24;
    AsterView *v;OK(aster_view_create(doc,&config,&v));
    if(eager)css_document_window_policy(v->styles,NULL,NULL);
    const char html[]="<!doctype html><style>body{margin:0;background:white;font:12px Test}"
        "#port{position:absolute;left:0;top:0;width:132px;height:96px;overflow:auto}"
        ".row{display:block;position:relative;width:130px;height:24px;background:#def;content-visibility:auto}"
        ".row:nth-child(2n){background:#cef;color:#731}"
        ".row span{position:absolute;top:1px;left:4px}.row:focus-within{color:blue}"
        ".transparent .row{display:flow-root;content-visibility:visible;overflow:clip;transform:translateX(0)}"
        "</style><div id=port></div>";
    AsterHTMLParser *parser;OK(aster_html_parser_create(doc,NULL,NULL,&parser));
    OK(aster_html_parser_feed(parser,html,sizeof(html)-1,true));OK(aster_html_parser_destroy(parser));
    if(transparent)eval(script,"document.body.className='transparent'");
    eval(script,"const port=document.getElementById('port');"
        "function mount(){let s='';for(let i=0;i<40;i++)s+='<div class=row><span tabindex=0>song '+i+'</span></div>';port.innerHTML=s}"
        "function check(ok,label){if(!ok)throw Error(label)};mount()");
    uint32_t *pixels=calloc(WIDTH*HEIGHT,sizeof(*pixels));CHECK(pixels);
    unsigned f=0;
    AsterDrawTarget dest={pixels,WIDTH,HEIGHT,WIDTH};
    for(;f<FRAMES;f++){
        TextLayoutCacheStats before=text_layout_cache_stats(v->text);
        if(f==1){
            eval(script,"check(port.scrollHeight===960,'extent');port.children[20].firstChild.textContent='changed offscreen';port.scrollTop=480");
        }else if(f==2)eval(script,"port.scrollTop=0");
        else if(f==3){
            eval(script,"mount()");
        }else if(f==4){
            eval(script,"port.children[0].firstChild.textContent='edited'");
        }else if(f==5){
            eval(script,"const last=port.children[39].firstChild;"
                "check(getComputedStyle(last).position==='absolute','offscreen cascade');"
                "check(last.offsetWidth>0 && last.getBoundingClientRect().top===937,'offscreen geometry');"
                "last.focus();check(document.activeElement===last && port.scrollTop>800,'focus reveal')");
        }else if(f==6)eval(script,"port.scrollTop=0");
        else if(f==7)eval(script,"port.children[20].firstChild.textContent='changed offscreen';port.scrollTop=480");
        else if(f==8)eval(script,"port.scrollTop=0;port.style.width='99px';port.children[0].style.height='48px';"
            "check(port.scrollHeight===984,'size invalidation')");
        else if(f==9){
            eval(script,"port.innerHTML=Array.from({length:40},(_,i)=>'<div class=row><input type=radio name=g '+"
                "(i===39?'checked':'')+'></div>').join('')");
            OK(view_focus_move(v,false));
            eval(script,"check(document.activeElement===port.lastElementChild.firstChild,'offscreen checked group member');"
                "{const r=document.activeElement.getBoundingClientRect(),p=port.getBoundingClientRect();"
                "check(r.height>0 && r.top>=p.top && r.bottom<=p.bottom && r.top>=0 && r.bottom<=innerHeight,'focused control visible through both scrollports')}");
        }else if(f==10){
            eval(script,"port.scrollTop=0;port.children[0].style.filter='blur(2px)';port.children[1].style.height='auto'");
        }else if(f==11){
            eval(script,"document.activeElement.blur();port.lastElementChild.firstChild.checked=false");
            OK(view_focus_move(v,true));
            eval(script,"check(document.activeElement===port.lastElementChild.firstChild,'reverse radio tab');document.activeElement.blur()");
            OK(view_focus_move(v,false));
            eval(script,"check(document.activeElement===port.firstElementChild.firstChild,'forward radio tab')");
        }
        OK(aster_view_render(v,dest));aster_view_presented(v);
        TextLayoutCacheStats after=text_layout_cache_stats(v->text);
        if(!eager && !transparent && getenv("ASTER_WINDOW_TEST_STATS"))
            printf("frame %u hits %zu misses %zu\n",f,(size_t)(after.hits-before.hits),(size_t)(after.misses-before.misses));
        if(!eager && (f==2 || f==3 || f==7))CHECK(after.misses==before.misses);
        if(!eager && f==4)CHECK(after.misses-before.misses<=3);
        /* Tabbing to the checked member must not lay out each intervening row. */
        if(!eager && f==9)CHECK(after.hits-before.hits<100);
        if(!eager && f==0){
            size_t roots=0,open=0;
            for(size_t i=1;i<v->count;++i)if(view_node_real(&v->nodes[i])){
                int state=css_document_window_state(v->nodes[i].node);
                if(state>=0){++roots;if(state)++open;}
            }
            CHECK(roots==40 && open==5);
        }
        if(!eager && f==10){
            size_t roots=0;
            for(size_t i=1;i<v->count;i++)if(view_node_real(&v->nodes[i]) && css_document_window_state(v->nodes[i].node)>=0)++roots;
            CHECK(roots==38);
        }
        size_t bytes=WIDTH*HEIGHT*sizeof(*pixels);
        if(eager)memcpy(frames+f*WIDTH*HEIGHT,pixels,bytes);
        else CHECK(!memcmp(frames+f*WIDTH*HEIGHT,pixels,bytes));
    }
    free(pixels);OK(aster_view_destroy(v));OK(aster_script_destroy(script));OK(aster_document_destroy(doc));
}
int main(int argc,char **argv)
{
    CHECK(argc==3);TestMemory memory={0};Aster *a=test_instance(&memory);OK(aster_mount(a,argv[1]));
    AsterBackend backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"thorvg")?ASTER_THORVG:ASTER_CAIRO));
    size_t base=aster_memory_stats(a).live_bytes;
    uint32_t *frames=calloc(FRAMES*WIDTH*HEIGHT,sizeof(*frames));CHECK(frames);
    for(unsigned mode=0;mode<2;++mode){
        run(a,backend,true,mode!=0,frames);run(a,backend,false,mode!=0,frames);
        CHECK(aster_memory_stats(a).live_bytes==base);
    }
    free(frames);OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);
    return 0;
}
