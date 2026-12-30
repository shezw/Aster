/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/view.h"
#include "test_memory.h"
static AsterStatus print_rect(void *opaque,const AsterRect *rect)
{
    bool *first=opaque; printf("%s[%.9g,%.9g,%.9g,%.9g]",*first ? "" : ",",rect->x,rect->y,rect->width,rect->height); *first=false;
    return ASTER_OK;
}
static void fragments(AsterView *view,AsterNode *node,bool *first)
{
    AsterStringView id=aster_node_attribute(node,"id",NULL);
    if (id.length) {
        printf("%s\"%.*s\":[",*first ? "" : ",",(int)id.length,id.data); *first=false; bool item=true;
        OK(aster_view_node_rects(view,node,print_rect,&item)); putchar(']');
    }
    for (AsterNode *child=aster_node_first_child(node);child;child=aster_node_next_sibling(child)) fragments(view,child,first);
}
static void rectangles(AsterView *view,AsterNode *node,bool *first)
{
    AsterStringView id=aster_node_attribute(node,"id",NULL);
    if (id.length) {
        AsterRect rect; AsterStatus status=aster_view_node_rect(view,node,&rect);
        CHECK(status==ASTER_OK || status==ASTER_NOT_FOUND);
        printf("%s\"%.*s\":",*first ? "" : ",",(int)id.length,id.data); *first=false;
        if (status==ASTER_OK) printf("[%.9g,%.9g,%.9g,%.9g]",rect.x,rect.y,rect.width,rect.height); else printf("null");
    }
    for (AsterNode *child=aster_node_first_child(node);child;child=aster_node_next_sibling(child)) rectangles(view,child,first);
}
int main(int argc,char **argv)
{
    CHECK(argc==4 || argc==5 || argc==6); TestMemory memory={0}; Aster *a=test_instance(&memory); OK(aster_mount(a,argv[1]));
    AsterDocument *document; OK(aster_document_create(a,&document)); AsterHTMLParser *parser;
    OK(aster_html_parser_create(document,NULL,NULL,&parser)); FILE *file=fopen(argv[2],"rb"); CHECK(file);
    char bytes[4096]; size_t length;
    while ((length=fread(bytes,1,sizeof(bytes),file))) OK(aster_html_parser_feed(parser,bytes,length,false));
    CHECK(!ferror(file)); CHECK(!fclose(file)); OK(aster_html_parser_feed(parser,NULL,0,true)); OK(aster_html_parser_destroy(parser));
    const AsterViewFont fonts[]={{.path="NotoSans-Regular.ttf",.family="Test"},
        {.path="NotoNaskhArabic-Regular.ttf",.family="Arabic"},{.path="NotoSansCJKsc-Regular.otf",.family="CJK"}};
    AsterViewConfig config; aster_view_config_init(&config); config.fonts=fonts; config.font_count=3;
    config.backend=(!strcmp(argv[3],"roman")?ASTER_ROMAN:(!strcmp(argv[3],"thorvg")?ASTER_THORVG:ASTER_CAIRO));
    AsterView *view; OK(aster_view_create(document,&config,&view)); OK(aster_view_update(view));
    size_t stable_calls=memory.calls; for (unsigned i=0;i<100;++i) OK(aster_view_update(view)); CHECK(stable_calls==memory.calls);
    printf("{\"rectangles\":{"); bool first=true; rectangles(view,aster_document_node(document),&first);
    printf("},\"fragments\":{"); first=true; fragments(view,aster_document_node(document),&first);
    if (argc>=5) {
        uint32_t *pixels=calloc((size_t)config.width*config.height,sizeof(*pixels)); CHECK(pixels);
        OK(aster_view_render(view,(AsterDrawTarget){pixels,config.width,config.height,config.width}));
        file=fopen(argv[4],"wb"); CHECK(file); CHECK(fwrite(pixels,4,(size_t)config.width*config.height,file)==(size_t)config.width*config.height); CHECK(!fclose(file)); free(pixels);
    }
    if(argc==6){
        file=fopen(argv[5],"r");CHECK(file);printf("},\"hits\":{");first=true;int x,y;
        while(fscanf(file,"%d %d",&x,&y)==2){AsterNode *node=NULL;OK(aster_view_hit_test(view,x,y,&node));
            AsterStringView id=aster_node_attribute(node,"id",NULL);
            printf("%s\"%d,%d\":\"%.*s\"",first ? "" : ",",x,y,(int)id.length,id.data?id.data:"");first=false;
        }
        CHECK(!ferror(file));CHECK(!fclose(file));
    }
    AsterMemoryStats stats=aster_memory_stats(a); printf("},\"live_bytes\":%zu,\"peak_bytes\":%zu}\n",stats.live_bytes,stats.peak_bytes);
    OK(aster_destroy(a)); CHECK(!memory.bytes && !memory.blocks); return 0;
}
