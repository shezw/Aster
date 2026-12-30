/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#include "../src/svg/scene.h"
#include "../src/svg/reference.h"
#include "aster/script.h"
#include "test_memory.h"
typedef struct {TestMemory memory;Aster *owner;AsterDocument *document;AsterView *view;AsterScript *script;unsigned errors;} State;
static void log_message(void *opaque,bool error,const char *message,size_t length)
{State *s=opaque;if(error)++s->errors;fprintf(error?stderr:stdout,"%.*s\n",(int)length,message);}
static void evaluate(State *s,const char *code)
{OK(aster_script_evaluate(s->script,code,strlen(code),"svg-scene.js",false));CHECK(!s->errors);}
static void create(State *s,AsterBackend backend)
{
    OK(aster_document_create(s->owner,&s->document));
    AsterScriptConfig js={.context=s,.log=log_message,.stack_limit=4*1024*1024,.execution_limit_ns=UINT64_C(30000000000)};OK(aster_script_create(s->document,&js,&s->script));
    const char html[]="<!doctype html><style>html,body{margin:0}svg{display:block}</style><body>";
    AsterHTMLParser *parser;OK(aster_html_parser_create(s->document,NULL,NULL,&parser));
    OK(aster_html_parser_feed(parser,html,sizeof(html)-1,true));OK(aster_html_parser_destroy(parser));
    AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};AsterViewConfig c;aster_view_config_init(&c);
    c.width=240;c.height=180;c.backend=backend;c.fonts=&font;c.font_count=1;OK(aster_view_create(s->document,&c,&s->view));
}
static void destroy(State *s,size_t baseline)
{
    OK(aster_script_destroy(s->script));OK(aster_document_destroy(s->document));
    s->script=NULL;s->document=NULL;s->view=NULL;CHECK(aster_memory_stats(s->owner).live_bytes==baseline);
}
static void behavior(State *s,AsterBackend backend)
{
    size_t baseline=aster_memory_stats(s->owner).live_bytes;create(s,backend);
    evaluate(s,"function check(v,m){if(!v)throw Error(m)}function rect(n,x,y,w,h){const r=n.getBoundingClientRect();check([r.x-x,r.y-y,r.width-w,r.height-h].every(v=>Math.abs(v)<.001),'rect '+n.id+': '+JSON.stringify(r));check(n.getClientRects().length===1,'one rect '+n.id)}"
        "document.body.innerHTML='<svg width=120 height=100 viewBox=\"0 0 60 50\"><g id=g transform=\"translate(5 3)\"><rect id=r x=10 y=10 width=20 height=15 /></g><defs><rect id=definition x=1 y=2 width=5 height=6 /></defs><use id=u href=#definition x=30 y=10 /></svg>';"
        "var r=document.getElementById('r'),g=document.getElementById('g'),u=document.getElementById('u');"
        "rect(r,30,26,40,30);rect(g,30,26,40,30);rect(u,62,24,10,12);"
        "check(document.getElementById('definition').getClientRects().length===0,'definition has no client rect');");
    CHECK(s->view->svg_scene && s->view->svg_scene->count==5);
    AsterPathCommand *path=NULL;for(size_t i=0;i<s->view->svg_scene->count;++i)if(s->view->svg_scene->nodes[i].geometry.count){path=s->view->svg_scene->nodes[i].geometry.commands;break;}
    CHECK(path);uint32_t *pixels=calloc(240*180,4);CHECK(pixels);
    OK(aster_view_render(s->view,(AsterDrawTarget){pixels,240,180,240}));
    bool retained=false;for(size_t i=0;i<s->view->svg_scene->count;++i)if(s->view->svg_scene->nodes[i].geometry.commands==path)retained=true;CHECK(retained);
    CHECK(pixels[30*240+35]==0xff000000);CHECK(pixels[30*240+75]!=0xff000000);
    evaluate(s,"g.setAttribute('transform','translate(10 5)');rect(r,40,30,40,30);r.setAttribute('width','10');rect(r,40,30,20,30);"
        "g.style.display='none';check(r.getClientRects().length===0&&r.getBoundingClientRect().width===0,'hidden by display');"
        "g.style.display='';g.style.visibility='hidden';rect(r,40,30,20,30);g.style.visibility='';"
        "r.remove();check(r.getClientRects().length===0,'detached held JS node');g.append(r);rect(r,40,30,20,30);"
        "const snapshot=r.getClientRects(),box=r.getBoundingClientRect();r.setAttribute('width','20');rect(r,40,30,40,30);"
        "check(snapshot[0].width===20&&box.width===20,'rect results are snapshots');r.setAttribute('width','10');");
    size_t stable=0;
    for(unsigned i=0;i<100;++i){evaluate(s,"r.setAttribute('width','20');rect(r,40,30,40,30);r.setAttribute('width','10');rect(r,40,30,20,30);");
        OK(aster_view_render(s->view,(AsterDrawTarget){pixels,240,180,240}));
        /* JS rect-list proxies may form collectable closure cycles. Compare
         * settled live memory rather than outstanding garbage between jobs. */
        aster_script_collect(s->script);
        if(i==2)stable=aster_memory_stats(s->owner).live_bytes;else if(i>2){
            if(aster_memory_stats(s->owner).live_bytes!=stable)fprintf(stderr,"scene update=%u live=%zu baseline=%zu delta=%lld\n",i,aster_memory_stats(s->owner).live_bytes,stable,(long long)aster_memory_stats(s->owner).live_bytes-(long long)stable);
            CHECK(aster_memory_stats(s->owner).live_bytes==stable);}}
    free(pixels);destroy(s,baseline);puts("PASS SVG scene client rects, retained paths, mutation, hidden/detached nodes and 100 updates with stable post-GC memory");
}
static void geometry_failures(State *s,AsterBackend backend,unsigned operation)
{
    size_t baseline=aster_memory_stats(s->owner).live_bytes,positions=0;
    for(size_t offset=0;offset<=positions;++offset){
        create(s,backend);
        evaluate(s,"document.body.innerHTML='<svg width=120 height=100><defs><path id=path d=\"M10 10 C15 50 45 50 50 10 Z\"/><g id=query transform=\"translate(7 9)\"><use href=#path x=5 y=2 /></g></defs></svg>';");
        OK(aster_view_update(s->view));SvgReferences refs={.document=s->document};AsterNode *node=NULL;
        OK(svg_reference_find(&refs,(AsterStringView){"#query",6},&node));svg_references_destroy(&refs);
        size_t live=aster_memory_stats(s->owner).live_bytes,start=s->memory.calls;
        s->memory.fail_at=offset?start+offset:0;double box[6];AsterStatus status=view_svg_query(s->view,node,operation,box);s->memory.fail_at=0;
        if(!offset)positions=s->memory.calls-start;
        CHECK(status==ASTER_OK || status==ASTER_NOMEM);
        OK(view_svg_query(s->view,node,operation,box));
        if(!operation)CHECK(box[0]==15 && box[1]==12 && box[2]==40 && box[3]==30);
        else CHECK(box[0]==1 && box[1]==0 && box[2]==0 && box[3]==1 && box[4]==7 && box[5]==9);
        CHECK(aster_memory_stats(s->owner).live_bytes==live);destroy(s,baseline);
    }
    CHECK(positions>0);printf("PASS SVG unrendered geometry query=%u allocation positions recovered=%zu\n",operation,positions);
}
static void disabled_viewports(State *s,AsterBackend backend)
{
    size_t baseline=aster_memory_stats(s->owner).live_bytes;create(s,backend);
    evaluate(s,"document.body.style.backgroundColor='white';document.body.innerHTML='<svg width=120 height=100><svg id=zero width=0 height=80><rect width=50 height=50 fill=red /></svg><svg width=80 height=0><rect width=50 height=50 fill=blue /></svg><svg width=80 height=80 viewBox=\"0 0 0 50\"><rect width=50 height=50 fill=green /></svg></svg>';");
    uint32_t *pixels=calloc(240*180,4);CHECK(pixels);
    for(unsigned pass=0;pass<3;++pass){
        OK(aster_view_render(s->view,(AsterDrawTarget){pixels,240,180,240}));CHECK(s->view->svg_scene->count==7);
        if(pass!=1)for(unsigned i=0;i<240*180;++i)CHECK(pixels[i]==0xffffffff);
        else CHECK(pixels[10*240+10]==0xffff0000);
        evaluate(s,pass==0?"document.getElementById('zero').setAttribute('width','60')":"document.getElementById('zero').setAttribute('width','0')");
    }
    free(pixels);destroy(s,baseline);puts("PASS zero SVG viewport geometry retained without painting, including resize recovery");
}
static void point_failures(State *s,AsterBackend backend,unsigned operation)
{
    size_t baseline=aster_memory_stats(s->owner).live_bytes,positions=0;
    for(size_t offset=0;offset<=positions;++offset){
        create(s,backend);
        evaluate(s,"document.body.innerHTML='<svg width=120 height=100><defs><path id=query d=\"M10 10 C10 50 50 50 50 10 Z\" stroke-width=4 /></defs><path id=visible d=\"M10 10 C10 50 50 50 50 10 Z\" stroke-width=4 /></svg>';");
        OK(aster_view_update(s->view));SvgReferences refs={.document=s->document};AsterNode *node=NULL,*visible=NULL;
        OK(svg_reference_find(&refs,(AsterStringView){"#query",6},&node));
        OK(svg_reference_find(&refs,(AsterStringView){"#visible",8},&visible));svg_references_destroy(&refs);
        size_t live=aster_memory_stats(s->owner).live_bytes,start=s->memory.calls;
        s->memory.fail_at=offset?start+offset:0;double result[6]={30,40};
        AsterStatus status=view_svg_query(s->view,node,operation,result);s->memory.fail_at=0;
        if(!offset)positions=s->memory.calls-start;
        CHECK(status==ASTER_OK || status==ASTER_NOMEM);
        result[0]=30;result[1]=40;OK(view_svg_query(s->view,node,operation,result));CHECK(result[0]==1);
        CHECK(aster_memory_stats(s->owner).live_bytes==live);
        start=s->memory.calls;
        for(unsigned repeat=0;repeat<100;++repeat){result[0]=30;result[1]=40;
            OK(view_svg_query(s->view,visible,operation,result));CHECK(result[0]==1);}
        CHECK(s->memory.calls==start);CHECK(aster_memory_stats(s->owner).live_bytes==live);
        destroy(s,baseline);
    }
    CHECK(positions>0);printf("PASS SVG point query=%u allocation positions recovered=%zu; cached queries allocate zero\n",operation,positions);
}
static AsterStatus close_rect(void *context,const AsterRect *rect)
{CHECK(rect->width==20 && rect->height==10);aster_close(context);return ASTER_OK;}
static void zero_rect_queries(State *s,AsterBackend backend)
{
    size_t baseline=aster_memory_stats(s->owner).live_bytes,positions=0;
    for(size_t offset=0;offset<=positions;++offset){
        create(s,backend);
        evaluate(s,"document.body.innerHTML='<svg width=120 height=100><rect id=query x=20 y=20 width=0 height=30 stroke=red stroke-width=8 pointer-events=all /></svg>';");
        OK(aster_view_update(s->view));SvgReferences refs={.document=s->document};AsterNode *node=NULL;
        OK(svg_reference_find(&refs,(AsterStringView){"#query",6},&node));svg_references_destroy(&refs);
        size_t live=aster_memory_stats(s->owner).live_bytes,start=s->memory.calls;double point[6]={22,30};
        s->memory.fail_at=offset?start+offset:0;AsterStatus status=view_svg_query(s->view,node,4,point);s->memory.fail_at=0;
        if(!offset)positions=s->memory.calls-start;CHECK(status==ASTER_OK || status==ASTER_NOMEM);
        for(unsigned repeat=0;repeat<100;++repeat){point[0]=22;point[1]=30;
            OK(view_svg_query(s->view,node,4,point));CHECK(point[0]==1);
            point[0]=20;point[1]=30;OK(view_svg_query(s->view,node,3,point));CHECK(point[0]==0);}
        CHECK(aster_memory_stats(s->owner).live_bytes==live);
        uint32_t *pixels=calloc(240*180,4);CHECK(pixels);
        for(unsigned pass=0;pass<3;++pass){
            OK(aster_view_render(s->view,(AsterDrawTarget){pixels,240,180,240}));
            AsterNode *hit=NULL;OK(aster_view_hit_test(s->view,22,30,&hit));
            if(pass==1){CHECK(hit==node);CHECK(pixels[30*240+22]==0xffff0000);}
            else {CHECK(hit!=node);for(unsigned i=0;i<240*180;++i)CHECK(pixels[i]!=0xffff0000);}
            evaluate(s,pass==0?"document.getElementById('query').setAttribute('width','20')":"document.getElementById('query').setAttribute('width','0')");
        }
        free(pixels);destroy(s,baseline);
    }
    CHECK(positions>0);printf("PASS zero-size rect stroke queries recover %zu allocation positions; no painting/hit, resize restores both\n",positions);
}
static void close_lifecycle(State *s,AsterBackend backend)
{
    create(s,backend);evaluate(s,"document.body.innerHTML='<svg width=60 height=40><rect width=20 height=10 /></svg>';");
    OK(aster_view_update(s->view));CHECK(s->view->svg_scene && s->view->svg_scene->count==2);
    AsterNode *node=s->view->svg_scene->nodes[1].node;
    CHECK(aster_view_node_rects(s->view,node,close_rect,s->owner)==ASTER_CLOSED);
    puts("PASS close from SVG client-rect callback releases retained scene safely");
}
int main(int argc,char **argv)
{
    CHECK(argc==3 || argc==4);State s={0};s.owner=test_instance(&s.memory);OK(aster_mount(s.owner,argv[1]));
    AsterBackend backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"thorvg")?ASTER_THORVG:ASTER_CAIRO));
    if(argc==3){behavior(&s,backend);disabled_viewports(&s,backend);for(unsigned op=0;op<3;++op)geometry_failures(&s,backend,op);
        for(unsigned op=3;op<5;++op)point_failures(&s,backend,op);zero_rect_queries(&s,backend);close_lifecycle(&s,backend);}
    else{size_t baseline=aster_memory_stats(s.owner).live_bytes;create(&s,backend);
        FILE *f=fopen(argv[3],"rb");CHECK(f);CHECK(!fseek(f,0,SEEK_END));long size=ftell(f);CHECK(size>=0 && size<4*1024*1024);rewind(f);
        char *source=calloc((size_t)size+1,1);CHECK(source);CHECK(fread(source,1,(size_t)size,f)==(size_t)size);CHECK(!fclose(f));evaluate(&s,source);free(source);destroy(&s,baseline);}
    OK(aster_destroy(s.owner));CHECK(!s.memory.blocks && !s.memory.bytes);return 0;
}
