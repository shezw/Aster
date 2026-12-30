/* Aster | A S T E R | 2026-11-20
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#include "test_memory.h"

enum { W=100,H=64 };

static AsterNode *fixture(Aster *a,AsterBackend backend,AsterDocument **document,AsterView **view,bool backdrop)
{
    static const char source[]="<!doctype html><style>body{margin:0}#panel{position:absolute;left:8px;top:8px;"
        "width:40px;height:36px;filter:blur(2px) drop-shadow(18px 0 blue)}#panel div{height:36px;background:red}</style>"
        "<div id=panel><div></div></div>";
    static const char behind[]="<!doctype html><style>body{margin:0}#base{position:absolute;left:8px;top:8px;"
        "width:40px;height:36px;background:red}#card{position:absolute;left:12px;top:12px;width:32px;height:28px;"
        "backdrop-filter:blur(2px) invert(1);border-radius:4px;pointer-events:none}</style><div id=base></div><div id=card></div>";
    const char *page=backdrop?behind:source;
    OK(aster_document_create(a,document));
    AsterHTMLParser *parser=NULL;
    OK(aster_html_parser_create(*document,NULL,NULL,&parser));
    OK(aster_html_parser_feed(parser,page,strlen(page),true));
    OK(aster_html_parser_destroy(parser));
    static const AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};
    AsterViewConfig config;aster_view_config_init(&config);
    config.backend=backend;config.width=W;config.height=H;config.fonts=&font;config.font_count=1;
    OK(aster_view_create(*document,&config,view));
    OK(aster_view_update(*view));
    AsterNode *child=NULL;
    OK(aster_view_hit_test(*view,backdrop?10:20,20,&child));CHECK(child!=NULL);
    return child;
}

int main(int argc,char **argv)
{
    CHECK(argc==3 || (argc==4 && !strcmp(argv[3],"--backdrop")));bool backdrop=argc==4;
    TestMemory mem={0};Aster *a=test_instance(&mem);
    OK(aster_mount(a,argv[1]));
    size_t mounted=mem.bytes;
    AsterBackend backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"cairo")?ASTER_CAIRO:ASTER_THORVG));
    AsterDocument *doc=NULL;AsterView *view=NULL;AsterNode *child=fixture(a,backend,&doc,&view,backdrop);
    uint32_t *pixels=malloc(W*H*4),*reference=malloc(W*H*4);CHECK(pixels && reference);
    AsterDrawTarget target={pixels,W,H,W};
    OK(aster_view_render(view,target));
    CHECK(pixels[22*W+25]==(backdrop?0xff00ffff:0xffff0000) && pixels[22*W+57]==(backdrop?0xffffffff:0xff0000ff));
    const char *green="background:lime";
    OK(aster_node_set_attribute(child,"style",green,strlen(green)));
    OK(aster_view_render(view,target));CHECK(pixels[22*W+25]==(backdrop?0xffff00ff:0xff00ff00));
    memcpy(reference,pixels,W*H*4);
    size_t stable=mem.bytes;
    for (unsigned i=0;i<100;++i) { OK(aster_view_render(view,target));CHECK(mem.bytes==stable); }
    /* Exercise the same retained rebuild that follows a dynamic style change,
     * including failure in either native renderer or the filtered tile. */
    size_t positions=0;
    for (size_t fail=0;fail<=positions;++fail) {
        size_t before=mem.calls;
        view->paint_dirty=true;
        if (fail) mem.fail_at=before+fail;
        AsterStatus status=aster_view_render(view,target);
        bool injected=fail && mem.calls>=mem.fail_at;
        mem.fail_at=0;
        CHECK(status==ASTER_OK || (injected && status==ASTER_NOMEM));
        if (!fail) { positions=mem.calls-before;CHECK(positions>15 && positions<6000); }
        if (status!=ASTER_OK) OK(aster_view_render(view,target));
        CHECK(!memcmp(pixels,reference,W*H*4));
    }
    OK(aster_document_destroy(doc));CHECK(mem.bytes==mounted);
    OK(aster_destroy(a));CHECK(!mem.blocks && !mem.bytes);
    free(pixels);free(reference);
    printf("PASS: filtered subtree mutation, 100 stable renders, %zu allocation failures and cleanup\n",positions);
    return 0;
}
