/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#include "../graphics/gfx_internal.h"
#include "aster/script.h"
#include "../dom/canvas.h"
#include "test_memory.h"
typedef struct {size_t errors;FILE *result;bool completed;} Output;
static void log_message(void *context,bool error,const char *message,size_t length)
{
    Output *o=context;if(error){++o->errors;fprintf(stderr,"%.*s\n",(int)length,message);}
    if(length>13 && !memcmp(message,"ASTER_CANVAS=",13)){
        if(!strstr(message,"\"errors\":[]")){const char *cases=strstr(message,"\"cases\":");
            fprintf(stderr,"%.*s\n",(int)(cases?(size_t)(cases-message):length),message);}
        CHECK(strstr(message,"\"errors\":[]"));if(o->result)fwrite(message+13,1,length-13,o->result);o->completed=true;
    }
}
static void eval(AsterScript *s,const char *text){OK(aster_script_evaluate(s,text,strlen(text),"canvas-test.js",false));}
static size_t vendor_bytes(Aster *a)
{
    AsterGraphicsDomain *domain=a->graphics;
    if(!domain)return 0;
    size_t bytes=0;
    for(AsterAllocation *p=a->allocations;p;p=p->data.next)
        if(p->data.tag==domain || p->data.tag==&domain->pixel_dispatch)bytes+=sizeof(*p)+p->data.size;
    return bytes;
}
static char *read_source(const char *path)
{
    FILE *f=fopen(path,"rb");CHECK(f);CHECK(!fseek(f,0,SEEK_END));long size=ftell(f);CHECK(size>=0);rewind(f);
    char *s=malloc((size_t)size+1);CHECK(s);CHECK(fread(s,1,(size_t)size,f)==(size_t)size);s[size]=0;CHECK(!fclose(f));return s;
}
int main(int argc,char **argv)
{
    CHECK(argc==5 || (argc==6 && !strcmp(argv[5],"--text")));AsterBackend backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"cairo")?ASTER_CAIRO:ASTER_THORVG));
    TestMemory memory={0};Aster *a=test_instance(&memory);OK(aster_mount(a,argv[1]));size_t base=aster_memory_stats(a).live_bytes;
    AsterDocument *doc;OK(aster_document_create(a,&doc));Output output={.result=fopen(argv[4],"wb")};CHECK(output.result);
    /* One evaluation serializes every scene's entire RGBA raster as hex.
     * Give this test-only corpus a bounded 10 s; application turns keep 1 s. */
    AsterScriptConfig sc={.log=log_message,.context=&output,.stack_limit=4*1024*1024,.execution_limit_ns=UINT64_C(10000000000)};
    AsterScript *script;OK(aster_script_create(doc,&sc,&script));
    AsterViewConfig vc;aster_view_config_init(&vc);vc.width=128;vc.height=96;vc.backend=backend;
    AsterViewFont fonts[]={
        {.path="NotoSans-Regular.ttf",.family="Test"},
        {.path="NotoNaskhArabic-Regular.ttf",.family="Arabic"},
        {.path="NotoSansDevanagari-Regular.ttf",.family="Deva"},
        {.path="NotoSansCJKsc-Regular.otf",.family="CJK"},
        {.path="AsterIcons.ttf",.family="IconsTTF"},
        {.path="AsterIcons.otf",.family="IconsOTF"}};
    vc.fonts=fonts;vc.font_count=argc==6?sizeof(fonts)/sizeof(*fonts):1;
    AsterView *view;OK(aster_view_create(doc,&vc,&view));
    const char html[]="<!doctype html><style>body{margin:0;background:white}canvas{display:block}</style><canvas id=draw width=16 height=12 style='width:32px;height:24px'></canvas>";
    AsterHTMLParser *parser;OK(aster_html_parser_create(doc,NULL,NULL,&parser));OK(aster_html_parser_feed(parser,html,sizeof(html)-1,true));OK(aster_html_parser_destroy(parser));
#if MCU_OPTIMIZE
    if(argc==6)eval(script,"globalThis.__asterNominalText=true");
#endif
    eval(script,
#if SVG_ENABLE && XML_ENABLE
        "globalThis.__canvasSVG=true"
#else
        "globalThis.__canvasSVG=false"
#endif
    );
    char *source=read_source(argv[3]);eval(script,source);free(source);
    for(unsigned turn=0;!output.completed && !output.errors && turn<10000;++turn)OK(aster_pump(a,256,NULL));
    CHECK(output.completed && !output.errors);CHECK(!fclose(output.result));output.result=NULL;
    eval(script,"var c=document.getElementById('draw'),ctx=c.getContext('2d');ctx.fillStyle='red';ctx.fillRect(0,0,16,12);if(c.getBoundingClientRect().width!==32)throw Error('canvas CSS size');");
    uint32_t target[128*96];OK(aster_view_render(view,(AsterDrawTarget){target,128,96,128}));CHECK(target[10*128+10]==0xffff0000 && target[30*128+10]==0xffffffff);
    uint64_t revision=doc->revision;ViewNode *nodes=view->nodes;size_t count=view->count;
    eval(script,"ctx.fillStyle='blue';ctx.fillRect(0,0,16,12);");CHECK(doc->revision==revision && !view->dirty && (view->paint_dirty || view->canvas_dirty));
    OK(aster_view_render(view,(AsterDrawTarget){target,128,96,128}));CHECK(target[10*128+10]==0xff0000ff && view->nodes==nodes && view->count==count);
    /* Reset from C must affect the existing JS context too. */
    AsterNode *canvas=doc->nodes;
    while(canvas){AsterStringView id=aster_node_attribute(canvas,"id",NULL);if(dom_is(canvas,"canvas") && id.length==4 && !memcmp(id.data,"draw",4))break;canvas=canvas->all_next;}
    CHECK(canvas);OK(aster_node_set_attribute(canvas,"width","16",2));
    eval(script,"if(ctx!==c.getContext('2d')||ctx.fillStyle!=='#000000'||ctx.getImageData(0,0,1,1).data[3]!==0)throw Error('native attr reset');");
    /* Native resize releases JS style references without any JS style getter.
     * Otherwise a retained context keeps up to 256 obsolete saved gradients. */
    aster_script_collect(script);size_t reset_base=aster_memory_stats(a).live_bytes;
    for(unsigned i=0;i<10;++i){
        eval(script,"(()=>{const p=ctx.createLinearGradient(0,0,64,0);for(let i=0;i<1024;i++)p.addColorStop(i/1023,'red');ctx.fillStyle=p;ctx.save();ctx.strokeStyle=p;})()");
        OK(aster_node_set_attribute(canvas,"width","16",2));aster_script_collect(script);
        CHECK(aster_memory_stats(a).live_bytes==reset_base);
    }
    size_t pattern_vendor=vendor_bytes(a);
    for(unsigned i=0;i<10;++i){
        eval(script,"(()=>{const source=document.createElement('canvas');source.width=source.height=64;const g=source.getContext('2d');g.fillStyle='blue';g.fillRect(0,0,64,64);const p=ctx.createPattern(source,'repeat');ctx.fillStyle=p;ctx.save();ctx.strokeStyle=p;})()");
        OK(aster_node_set_attribute(canvas,"width","16",2));aster_script_collect(script);
        if(!i){size_t current=aster_memory_stats(a).live_bytes,tagged=vendor_bytes(a);
            CHECK(current+pattern_vendor==reset_base+tagged);
            printf("pattern source first-use vendor cache delta=%lld B; application delta=0\n",(long long)tagged-(long long)pattern_vendor);reset_base=current;}
        if(aster_memory_stats(a).live_bytes!=reset_base)fprintf(stderr,"pattern native reset iteration=%u live=%zu baseline=%zu vendor=%zu nodes=%zu\n",i,aster_memory_stats(a).live_bytes,reset_base,vendor_bytes(a),aster_document_node_count(doc));
        CHECK(aster_memory_stats(a).live_bytes==reset_base);
    }
    /* QuickJS instantiates native methods on first property access. Materialize
     * the Path2D helpers and drawImage before the strict GC baseline. The
     * first drawImage lookup can otherwise retain a QuickJS function arena. */
    eval(script,"void [Array.prototype.every,Array.prototype.some,Array.prototype.flatMap,Math.min,CanvasRenderingContext2D.prototype.drawImage];");
    /* The retained global shape hash can double on the first burst of live JS
     * shapes. Warm that table independently of the Canvas objects under test. */
    eval(script,"(()=>{const live=[];for(let i=0;i<64;i++)live.push(Object.create({}));})()");
    aster_script_collect(script);size_t node_count=aster_document_node_count(doc),stable=aster_memory_stats(a).live_bytes,vendor=vendor_bytes(a);
    for(unsigned i=0;i<100;++i){eval(script,"(()=>{const n=document.createElement('canvas');n.width=8;n.height=8;const g=n.getContext('2d'),gradient=g.createLinearGradient(0,0,8,0);gradient.addColorStop(0,'red');gradient.addColorStop(1,'blue');gradient.loop=g;g.fillStyle=gradient;g.save();g.fillRect(0,0,8,8);const p=new Path2D('M0 0H8V8H0Z'),q=new Path2D(p);q.addPath(q,{e:2});q.roundRect(0,0,8,8,2);if(!g.isPointInPath(q,4,4))throw Error('query');const data=g.getImageData(0,0,1,1);data.data.loop=data;data.loop=g;g.loop=n;n.loop=g;g.path=q;q.loop=g;p.loop=q;const other=document.createElement('canvas');other.width=other.height=8;const og=other.getContext('2d');og.drawImage(n,0,0);g.drawImage(other,0,0);g.source=other;og.source=n;const pattern=g.createPattern(other,'repeat');pattern.loop=g;pattern.source=other;g.fillStyle=pattern;g.save();g.fillRect(0,0,8,8);})()");aster_script_collect(script);
        if(!i){size_t current=aster_memory_stats(a).live_bytes,tagged=vendor_bytes(a);
            CHECK(current+vendor==stable+tagged);printf("first-use vendor cache delta=%lld B; application delta=0\n",(long long)tagged-(long long)vendor);stable=current;}
        if(aster_document_node_count(doc)!=node_count || aster_memory_stats(a).live_bytes!=stable)fprintf(stderr,"GC cycle=%u nodes=%zu baseline=%zu live=%zu stable=%zu\n",i,aster_document_node_count(doc),node_count,aster_memory_stats(a).live_bytes,stable);
        CHECK(aster_document_node_count(doc)==node_count);CHECK(aster_memory_stats(a).live_bytes==stable);}
    eval(script,"ctx.fillStyle='red';ctx.fillRect(0,0,16,12);globalThis.retainedContext=ctx;c.remove();c=null;ctx=null;");aster_script_collect(script);
    eval(script,"if(retainedContext.getImageData(0,0,1,1).data[0]!==255)throw Error('detached retained context');document.body.appendChild(retainedContext.canvas);");
    OK(aster_view_destroy(view));OK(aster_view_create(doc,&vc,&view));OK(aster_view_render(view,(AsterDrawTarget){target,128,96,128}));CHECK(target[10*128+10]==0xffff0000);
    CHECK(!output.errors);OK(aster_script_destroy(script));OK(aster_document_destroy(doc));CHECK(aster_memory_stats(a).live_bytes==base);
    OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);
    puts("PASS Canvas JS corpus, displayed scaled pixels, paint-only invalidation, C reset, 100 GC cycles and retained context");return 0;
}
