/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "../src/svg/query.h"
#include "../src/svg/reference.h"
#include "aster/script.h"
#include "test_memory.h"
static void parse(AsterDocument *d,const char *html)
{AsterHTMLParser *p;OK(aster_html_parser_create(d,NULL,NULL,&p));OK(aster_html_parser_feed(p,html,strlen(html),true));OK(aster_html_parser_destroy(p));}
static void log_message(void *opaque,bool error,const char *message,size_t length)
{if(error)++*(unsigned *)opaque;fprintf(error?stderr:stdout,"%.*s\n",(int)length,message);}
static void script_without_view(Aster *a,const char *path)
{
    size_t baseline=aster_memory_stats(a).live_bytes;AsterDocument *d;OK(aster_document_create(a,&d));
    parse(d,"<!doctype html><html><head></head><body></body></html>");
    unsigned errors=0;AsterScriptConfig config={.context=&errors,.log=log_message,.stack_limit=4*1024*1024,.execution_limit_ns=UINT64_C(30000000000)};
    AsterScript *script;OK(aster_script_create(d,&config,&script));
    FILE *f=fopen(path,"rb");CHECK(f);CHECK(!fseek(f,0,SEEK_END));long size=ftell(f);CHECK(size>0 && size<1024*1024);rewind(f);
    char *text=malloc((size_t)size);CHECK(text);CHECK(fread(text,1,(size_t)size,f)==(size_t)size);CHECK(!fclose(f));
    OK(aster_script_evaluate(script,text,(size_t)size,"svg-detached.js",false));free(text);CHECK(!errors);CHECK(!d->view && !d->view_svg_query);
#if XML_ENABLE
    const char xml[]="(()=>{const d=new DOMParser().parseFromString('<svg xmlns=\"http://www.w3.org/2000/svg\"><rect x=\"3\" y=\"4\" width=\"20\" height=\"10\"/></svg>','image/svg+xml');"
        "const r=d.documentElement.firstElementChild,b=r.getBBox();if(b.x!==3||b.y!==4||b.width!==20||b.height!==10||!r.isPointInFill({x:5,y:6}))throw Error('viewless XML SVG geometry');})()";
    OK(aster_script_evaluate(script,xml,sizeof(xml)-1,"svg-xml-query.js",false));CHECK(!errors);
#endif
    OK(aster_script_destroy(script));OK(aster_document_destroy(d));CHECK(aster_memory_stats(a).live_bytes==baseline);
    puts("PASS detached JS geometry without any view or drawing target");
}
static void failures(Aster *a,TestMemory *memory,unsigned operation)
{
    size_t baseline=aster_memory_stats(a).live_bytes;AsterDocument *d;OK(aster_document_create(a,&d));
    parse(d,"<!doctype html><style>.shape{height:var(--h);stroke-width:4px}</style><body><svg id=root width=100 height=50 viewBox='0 0 100 50'><g style='font-size:10px;--h:2em'><rect id=query class=shape x=10 y=10 width=40 /></g></svg>");
    SvgReferences refs={.document=d};AsterNode *node=NULL,*root=NULL;
    OK(svg_reference_find(&refs,(AsterStringView){"#root",5},&root));OK(svg_reference_find(&refs,(AsterStringView){"#query",6},&node));
    svg_references_destroy(&refs);OK(aster_node_retain(root));OK(aster_node_remove(root));
    double values[6]={10,20};OK(svg_document_query(node,operation,values));
    size_t live=aster_memory_stats(a).live_bytes,start=memory->calls;values[0]=10;values[1]=20;
    OK(svg_document_query(node,operation,values));size_t positions=memory->calls-start;CHECK(positions>0);
    for(size_t offset=1;offset<=positions;++offset){
        values[0]=10;values[1]=20;memory->fail_at=memory->calls+offset;
        AsterStatus status=svg_document_query(node,operation,values);memory->fail_at=0;
        CHECK(status==ASTER_NOMEM || status==ASTER_OK);
        values[0]=10;values[1]=20;OK(svg_document_query(node,operation,values));
        if(!operation)CHECK(values[0]==10 && values[1]==10 && values[2]==40 && values[3]==20);else CHECK(values[0]==1);
        CHECK(aster_memory_stats(a).live_bytes==live);
    }
    for(unsigned repeat=0;repeat<100;++repeat){values[0]=10;values[1]=20;OK(svg_document_query(node,operation,values));CHECK(aster_memory_stats(a).live_bytes==live);}
    CHECK(!d->view && !d->view_svg_query);aster_node_release(root);OK(aster_document_destroy(d));CHECK(aster_memory_stats(a).live_bytes==baseline);
    printf("PASS document-only query=%u allocation positions=%zu and100 repetitions recover without live growth\n",operation,positions);
}
static void depth_limit(Aster *a)
{
    size_t baseline=aster_memory_stats(a).live_bytes;AsterDocument *d;OK(aster_document_create(a,&d));
    AsterNode *root,*parent,*shape;OK(aster_node_create(d,ASTER_NODE_ELEMENT,ASTER_NS_SVG,"g",NULL,0,&root));parent=root;
    for(unsigned i=0;i<128;++i){AsterNode *child;OK(aster_node_create(d,ASTER_NODE_ELEMENT,ASTER_NS_SVG,"g",NULL,0,&child));
        OK(aster_node_insert(parent,child,NULL));parent=child;aster_node_release(child);}
    OK(aster_node_create(d,ASTER_NODE_ELEMENT,ASTER_NS_SVG,"rect",NULL,0,&shape));OK(aster_node_insert(parent,shape,NULL));
    OK(aster_node_set_attribute(shape,"width","40",2));OK(aster_node_set_attribute(shape,"height","20",2));
    double values[6];CHECK(svg_document_query(shape,0,values)==ASTER_LIMIT);
    OK(aster_node_remove(shape));OK(svg_document_query(shape,0,values));CHECK(values[2]==40 && values[3]==20);
    aster_node_release(shape);aster_node_release(root);OK(aster_document_destroy(d));CHECK(aster_memory_stats(a).live_bytes==baseline);
    puts("PASS bounded detached ancestry reports LIMIT and recovers after removal");
}
int main(int argc,char **argv)
{
    CHECK(argc==2);TestMemory memory={0};Aster *a=test_instance(&memory);
    script_without_view(a,argv[1]);failures(a,&memory,0);failures(a,&memory,3);failures(a,&memory,4);depth_limit(a);
    OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);return 0;
}
