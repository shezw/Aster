/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#include "test_memory.h"
#if SVG_ENABLE
#error This test requires SVG_ENABLE=OFF
#endif
static const char source[]="<!doctype html><style>html,body{margin:0;background-color:white}"
    "svg{display:block;width:40px;height:30px;background-color:red}"
    "#normal{display:block;width:20px;height:20px;background-color:blue}"
    "svg::before{content:'hidden';display:block;height:30px}"
    "</style><svg id=root><text id=label>Hidden SVG text</text>"
    "<foreignObject width=30 height=30><div id=foreign>Hidden HTML</div></foreignObject>"
    "<rect id=shape width=30 height=30 fill=red /></svg><div id=normal></div>";
static AsterNode *find(AsterDocument *d,const char *id)
{
    for(AsterNode *n=d->nodes;n;n=n->all_next){AsterStringView value=aster_node_attribute(n,"id",NULL);
        if(value.length==strlen(id) && !memcmp(value.data,id,value.length))return n;}
    return NULL;
}
int main(int argc,char **argv)
{
    CHECK(argc==3);TestMemory memory={0};Aster *a=test_instance(&memory);OK(aster_mount(a,argv[1]));
    size_t baseline=aster_memory_stats(a).live_bytes;AsterDocument *d=NULL;
    OK(aster_document_create(a,&d));AsterHTMLParser *parser=NULL;
    OK(aster_html_parser_create(d,NULL,NULL,&parser));OK(aster_html_parser_feed(parser,source,sizeof(source)-1,true));OK(aster_html_parser_destroy(parser));
    AsterNode *svg=find(d,"root"),*shape=find(d,"shape"),*foreign=find(d,"foreign"),*label=find(d,"label"),*normal=find(d,"normal");
    CHECK(svg && shape && foreign && label && normal);
    CHECK(svg->ns==ASTER_NS_SVG && shape->ns==ASTER_NS_SVG && label->ns==ASTER_NS_SVG && foreign->ns==ASTER_NS_HTML);
    AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};AsterViewConfig c;aster_view_config_init(&c);
    c.width=64;c.height=48;c.backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"thorvg")?ASTER_THORVG:ASTER_CAIRO));c.fonts=&font;c.font_count=1;
    AsterView *view=NULL;OK(aster_view_create(d,&c,&view));uint32_t *pixels=calloc(64*48,4);CHECK(pixels);
    size_t stable=0;
    for(unsigned i=0;i<100;++i){
        const char *style=i&1?"display:block;height:10px":"display:block;height:40px";
        OK(aster_node_set_attribute(svg,"style",style,strlen(style)));
        OK(aster_view_render(view,(AsterDrawTarget){pixels,64,48,64}));
        for(size_t n=0;n<view->count;++n){CHECK(view->nodes[n].node->ns!=ASTER_NS_SVG);CHECK(view->nodes[n].node!=foreign);}
        for(unsigned y=0;y<48;++y)for(unsigned x=0;x<64;++x)
            CHECK(pixels[y*64+x]==(x<20 && y<20?0xff0000ff:0xffffffff));
        AsterNode *hit=NULL;OK(aster_view_hit_test(view,10,10,&hit));CHECK(hit==normal);
        if(i==1)stable=aster_memory_stats(a).live_bytes;
        else if(i>1)CHECK(aster_memory_stats(a).live_bytes==stable);
    }
    free(pixels);OK(aster_document_destroy(d));CHECK(aster_memory_stats(a).live_bytes==baseline);
    printf("SVG disabled: foreign DOM retained, no SVG/foreignObject/pseudo layout or painting, normal CSS/hit intact, 100 stable updates\n");
    OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);return 0;
}
