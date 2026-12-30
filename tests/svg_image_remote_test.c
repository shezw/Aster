/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#define _POSIX_C_SOURCE 200809L
#include "aster/view.h"
#include "image.h"
#include "net.h"
#include "test_memory.h"
#include <time.h>
static void wait_images(Aster *a,AsterDocument *d)
{
    uint64_t end=aster_now_ns(a)+UINT64_C(5000000000);
    while(d->pending_images && aster_now_ns(a)<end){
        OK(aster_pump(a,100,NULL));
        if(d->pending_images)nanosleep(&(struct timespec){.tv_nsec=1000000},NULL);
    }
    CHECK(!d->pending_images && !aster_network_stats(a).requests);
}
static AsterNode *find_image(AsterDocument *d)
{for(AsterNode *n=d->nodes;n;n=n->all_next)if(n->type==ASTER_NODE_ELEMENT && !strcmp(html_string(&n->name),"img"))return n;CHECK(false);return NULL;}
int main(int argc,char **argv)
{
    CHECK(argc==4);TestMemory m={0};Aster *a=test_instance(&m);OK(aster_mount(a,argv[1]));
    OK(aster_posix_network_install(a,NULL,NULL));size_t base=m.bytes;
    char html[2048];int count=snprintf(html,sizeof(html),"<!doctype html><style>html,body{margin:0;background:white}img{display:block;width:80px;height:40px}</style><img src='%sredirect.svg#chosen'>",argv[2]);
    CHECK(count>0 && count<(int)sizeof(html));uint32_t pixels[100*60];
    for(unsigned i=0;i<10;++i){
        AsterDocument *d=NULL;OK(aster_document_create(a,&d));AsterHTMLParser *parser=NULL;
        OK(aster_html_parser_create(d,NULL,NULL,&parser));OK(aster_html_parser_feed(parser,html,(size_t)count,true));OK(aster_html_parser_destroy(parser));
        wait_images(a,d);AsterNode *n=find_image(d);AsterDocument *image=dom_image_vector(n);CHECK(image);
        CHECK(strstr(html_string(&image->source_path),"/assets/icon.svg") && !strcmp(html_string(&image->fragment),"chosen"));
        CHECK(a->documents==d && !d->next);
        AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};AsterViewConfig vc;aster_view_config_init(&vc);
        vc.width=100;vc.height=60;vc.backend=(!strcmp(argv[3],"roman")?ASTER_ROMAN:(!strcmp(argv[3],"thorvg")?ASTER_THORVG:ASTER_CAIRO));vc.fonts=&font;vc.font_count=1;
        AsterView *view=NULL;OK(aster_view_create(d,&vc,&view));OK(aster_view_render(view,(AsterDrawTarget){pixels,100,60,100}));
        /* Left half uses icon.svg#half, which only resolves after the redirect
         * base is changed to /assets/icon.svg. Right half is an ordinary rect. */
        CHECK(pixels[10*100+10]==0xff000000 && pixels[10*100+60]==0xff0000ff && pixels[50*100+90]==0xffffffff);
        char slow[512];int len=snprintf(slow,sizeof(slow),"%sslow.svg?close",argv[2]);CHECK(len>0 && len<(int)sizeof(slow));
        OK(aster_node_set_attribute(n,"src",slow,(size_t)len));OK(aster_pump(a,100,NULL));CHECK(d->pending_images);
        OK(aster_document_destroy(d));CHECK(m.bytes==base && !a->resource_loads && !a->documents);
    }
    printf("PASS remote SVG %s: final redirect base, fragment, same-document URL use, vector pixels, 10 cancel/close lifecycles; peak=%zu\n",argv[3],aster_memory_stats(a).peak_bytes);
    OK(aster_destroy(a));CHECK(!m.bytes && !m.blocks);return 0;
}
