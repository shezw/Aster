/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/view.h"
#include "aster/script.h"
#include "image.h"
#include "image_resource.h"
#include "document_style_internal.h"
#include "../src/svg/document.h"
#include "../src/svg/image_style.h"
#include "test_memory.h"
typedef struct {TestMemory memory;size_t errors,forbidden,reads,fail_read;AsterPlatform platform;} State;
static AsterStatus open_file(void *opaque,const char *path,void **file,uint64_t *size)
{State *s=opaque;if(strstr(path,"forbidden"))++s->forbidden;return s->platform.file_open(NULL,path,file,size);}
static AsterStatus read_file(void *opaque,void *file,uint64_t offset,void *buffer,size_t capacity,size_t *got)
{State *s=opaque;if(++s->reads==s->fail_read){*got=0;return ASTER_IO;}return s->platform.file_read_at(NULL,file,offset,buffer,capacity,got);}
static void log_message(void *opaque,bool error,const char *text,size_t length)
{State *s=opaque;if(error)++s->errors;printf("%.*s\n",(int)length,text);}
static void eval(AsterScript *js,const char *text)
{OK(aster_script_evaluate(js,text,strlen(text),"svg-image-test.js",false));}
static AsterNode *find(AsterDocument *d,const char *id)
{for(AsterNode *n=d->nodes;n;n=n->all_next){AsterStringView s=aster_node_attribute(n,"id",NULL);if(s.length==strlen(id)&&!memcmp(s.data,id,s.length))return n;}CHECK(false);return NULL;}
static void pixel(uint32_t actual,uint32_t expected)
{for(unsigned shift=0;shift<32;shift+=8)CHECK(abs((int)((actual>>shift)&255)-(int)((expected>>shift)&255))<=2);}
static void pixels_check(const uint32_t *p)
{
    pixel(p[20*240+20],0xff000000);pixel(p[20*240+70],0xff0000ff);
    pixel(p[20*240+115],0xff000000);pixel(p[20*240+140],0xff0000ff);
    pixel(p[70*240+20],0xffff0000);pixel(p[70*240+120],0xff008000);
    pixel(p[120*240+15],0xffffffff);pixel(p[120*240+25],0xffff7f7f);pixel(p[120*240+60],0xffffffff);
}
static void parse_failures(Aster *a,State *state,AsterDocument *parent)
{
    CHECK(svg_document_mime("image/svg+xml") && svg_document_mime(" IMAGE/SVG+XML ; charset=utf-8"));
    CHECK(!svg_document_mime(NULL) && !svg_document_mime("") && !svg_document_mime("image/svg+xmlx") && !svg_document_mime("application/xml"));
    unsigned char *bytes=NULL;size_t length=0;OK(aster_resource_read_all(a,"isolation.svg",256*1024,&bytes,&length));
    size_t base=state->memory.bytes,start=state->memory.calls;AsterDocument *image=NULL;
    OK(svg_document_decode(a,bytes,length,"badge.svg",&image));size_t count=state->memory.calls-start;
    CHECK(a->documents==parent && !parent->next && image->template_document && dom_is_image_document(image->template_document));
    OK(dom_document_destroy(image));CHECK(state->memory.bytes==base);
    for(size_t failure=1;failure<=count;++failure){
        state->memory.fail_at=state->memory.calls+failure;image=NULL;
        AsterStatus status=svg_document_decode(a,bytes,length,"badge.svg",&image);state->memory.fail_at=0;
        CHECK(status==ASTER_NOMEM && !image);CHECK(a->documents==parent && !parent->next && state->memory.bytes==base);
    }
    OK(svg_document_decode(a,bytes,length,"badge.svg",&image));OK(dom_document_destroy(image));
    const char *invalid[]={"<svg/>","<html xmlns='http://www.w3.org/1999/xhtml'/>","<svg xmlns='http://www.w3.org/2000/svg'>","<svg xmlns='http://www.w3.org/2000/svg'/><svg/>"};
    for(size_t i=0;i<sizeof(invalid)/sizeof(*invalid);++i){image=NULL;CHECK(svg_document_decode(a,invalid[i],strlen(invalid[i]),"bad.svg",&image)==ASTER_CORRUPT && !image);CHECK(state->memory.bytes==base);}
    image=NULL;CHECK(svg_document_load(a,"whitespace.svg","whitespace.svg",&image)==ASTER_LIMIT && !image);
    CHECK(state->memory.bytes==base);
    aster_free(a,bytes);printf("PASS: SVG decode %zu allocation failures, private template lifetime, bounded prefix and recovery\n",count);
}
static void intrinsic_and_render_viewports(Aster *a)
{
    const char svg[]="<svg xmlns='http://www.w3.org/2000/svg' width='2em' height='1em'>"
        "<style>svg{font-size:12px}@media(min-width:200px){svg{font-size:20px}}</style></svg>";
    AsterDocument *doc;OK(svg_document_decode(a,svg,sizeof(svg)-1,"sizing.svg",&doc));
    double w,h,r;
    OK(svg_image_intrinsic(doc,&w,&h,&r));CHECK(w==40 && h==20 && r==2);
    CssDocumentStyle *style;OK(svg_image_styles(doc,80,40,&style));
    const CssComputed *root;OK(css_document_style_get(style,svg_document_root(doc),&root));
    CHECK(root->values[CSS_FONT_SIZE].data.number==12);
    uint64_t generation=style->generation;
    for(unsigned i=0;i<8;++i){
        OK(svg_image_intrinsic(doc,&w,&h,&r));CHECK(w==40 && h==20 && r==2);
        OK(svg_image_styles(doc,80,40,&style));
    }
    CHECK(generation==style->generation);
    OK(aster_node_set_attribute(svg_document_root(doc),"width","3em",3));
    OK(svg_image_intrinsic(doc,&w,&h,&r));CHECK(w==60 && h==20 && r==3);
    OK(svg_image_styles(doc,240,120,&style));
    OK(css_document_style_get(style,svg_document_root(doc),&root));
    CHECK(root->values[CSS_FONT_SIZE].data.number==20);
    OK(dom_document_destroy(doc));
}
static void render_failures(AsterView *view,AsterNode *node,State *s,uint32_t *pixels)
{
    const char *style="width:80px;height:40px";OK(aster_node_set_attribute(node,"style",style,strlen(style)));
    size_t before=s->memory.calls;OK(aster_view_render(view,(AsterDrawTarget){pixels,240,160,240}));size_t count=s->memory.calls-before,reached=0;
    for(unsigned i=0;i<16;++i){
        const char *next=i&1?style:"width:80px;height:40px;";OK(aster_node_set_attribute(node,"style",next,strlen(next)));
        s->memory.fail_at=s->memory.calls+1+count*i/16;
        AsterStatus status=aster_view_render(view,(AsterDrawTarget){pixels,240,160,240});s->memory.fail_at=0;
        if(status!=ASTER_OK){CHECK(status==ASTER_NOMEM);++reached;}
        OK(aster_view_render(view,(AsterDrawTarget){pixels,240,160,240}));pixels_check(pixels);
    }
    CHECK(reached>=8);printf("PASS: %zu SVG page render allocation failures and same-view recovery\n",reached);
}
static void resource_complete(DomImageLoad *load,AsterStatus status,void *context)
{(void)load;CHECK(status==ASTER_OK);++*(unsigned *)context;}
int main(int argc,char **argv)
{
    CHECK(argc==4);State state={.platform=aster_posix_platform()};Aster *a=test_instance(&state.memory);
    a->config.platform.context=&state;a->config.platform.file_open=open_file;a->config.platform.file_read_at=read_file;
    OK(aster_mount(a,argv[1]));size_t base=state.memory.bytes;
    uint32_t *pixels=calloc(240*160,4);CHECK(pixels);
    for(unsigned cycle=0;cycle<10;++cycle){
        AsterDocument *d=NULL;OK(aster_document_create(a,&d));AsterScript *js=NULL;
        AsterScriptConfig jc={.context=&state,.log=log_message,.stack_limit=4*1024*1024};OK(aster_script_create(d,&jc,&js));
        AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};AsterViewConfig vc;aster_view_config_init(&vc);
        vc.width=240;vc.height=160;vc.backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"thorvg")?ASTER_THORVG:ASTER_CAIRO));vc.fonts=&font;vc.font_count=1;
        AsterView *view=NULL;OK(aster_view_create(d,&vc,&view));OK(aster_document_load(d,NULL,NULL));OK(aster_pump(a,256,NULL));
        CHECK(a->documents==d && !d->next);AsterNode *large=find(d,"large"),*small=find(d,"small");
        CHECK(dom_image_vector(large) && dom_image_vector(large)==dom_image_vector(small));
        eval(js,"if(imageEvents.length!==5||imageEvents.some(e=>e[0]!=='load'))throw Error('image load events');for(const id of ['large','small']){let i=document.getElementById(id);if(!i.complete||i.naturalWidth!==40||i.naturalHeight!==20)throw Error('SVG natural dimensions')}");
        if(!cycle)printf("MEMORY loaded live=%zu peak=%zu mount=%zu\n",aster_memory_stats(a).live_bytes,aster_memory_stats(a).peak_bytes,base);
        OK(aster_view_render(view,(AsterDrawTarget){pixels,240,160,240}));pixels_check(pixels);
        if(!cycle){
            printf("MEMORY first_render live=%zu peak=%zu external_pixels=%zu\n",aster_memory_stats(a).live_bytes,aster_memory_stats(a).peak_bytes,(size_t)(240*160*4));
            FILE *file=fopen(argv[3],"wb");CHECK(file);CHECK(fwrite(pixels,4,240*160,file)==240*160);CHECK(!fclose(file));
            intrinsic_and_render_viewports(a);
            parse_failures(a,&state,d);
            render_failures(view,large,&state,pixels);
            eval(js,"document.getElementById('large').src='isolation.svg'");OK(aster_pump(a,256,NULL));
            CHECK(dom_image_vector(large) && dom_image_vector(large)->template_document);
            OK(aster_view_render(view,(AsterDrawTarget){pixels,240,160,240}));pixels_check(pixels);
            eval(js,"document.getElementById('large').src='badge.svg'");OK(aster_pump(a,256,NULL));
            eval(js,"imageEvents.length=5");
            eval(js,"document.getElementById('large').src='deep.svg'");OK(aster_pump(a,256,NULL));
            CHECK(aster_view_render(view,(AsterDrawTarget){pixels,240,160,240})==ASTER_LIMIT);
            eval(js,"document.getElementById('large').src='oversize.svg'");CHECK(aster_pump(a,256,NULL)==ASTER_LIMIT);CHECK(!dom_image_has_content(large));
            eval(js,"document.getElementById('large').src='badge.svg'");OK(aster_pump(a,256,NULL));
            OK(aster_view_render(view,(AsterDrawTarget){pixels,240,160,240}));pixels_check(pixels);
            eval(js,"imageEvents.length=5");
            eval(js,"document.getElementById('large').src='broken.svg'");OK(aster_pump(a,256,NULL));CHECK(!dom_image_has_content(large));
            eval(js,"if(!document.getElementById('large').complete||document.getElementById('large').naturalWidth!==0||imageEvents[5][0]!=='error')throw Error('broken image');document.getElementById('large').src='badge.svg'");
            OK(aster_pump(a,256,NULL));CHECK(dom_image_vector(large)==dom_image_vector(small));
            eval(js,"document.getElementById('large').src='wrong-root.svg';document.getElementById('large').src='wrong-ns.svg';document.getElementById('large').src='badge.svg'");
            OK(aster_pump(a,256,NULL));OK(aster_view_render(view,(AsterDrawTarget){pixels,240,160,240}));pixels_check(pixels);
            eval(js,"globalThis.probe=new Image();probe.src='square.svg'");OK(aster_pump(a,256,NULL));
            eval(js,"if(probe.naturalWidth!==150||probe.naturalHeight!==150)throw Error('SVG default object size');probe=null");aster_script_collect(js);
            eval(js,"document.getElementById('large').src='badge.svg?read-failure'");state.fail_read=state.reads+1;
            OK(aster_pump(a,256,NULL));state.fail_read=0;CHECK(!dom_image_has_content(large));
            eval(js,"document.getElementById('large').src='badge.svg'");OK(aster_pump(a,256,NULL));
            eval(js,"globalThis.savedImage=document.getElementById('large');globalThis.inertImageDocument=document.implementation.createHTMLDocument();inertImageDocument.body.appendChild(savedImage);if(savedImage.naturalWidth!==0)throw Error('inert adoption retained image');document.body.appendChild(savedImage);delete globalThis.inertImageDocument;delete globalThis.savedImage");
            OK(aster_pump(a,256,NULL));aster_script_collect(js);CHECK(dom_image_vector(large)==dom_image_vector(small));
            OK(aster_view_render(view,(AsterDrawTarget){pixels,240,160,240}));pixels_check(pixels);
        }
        unsigned completed=0;DomImageLoad *held=NULL;DomImageOptions options={.url={"isolation.svg",13},.block_document_load=true};
        OK(dom_image_load_create(d,&options,resource_complete,&completed,&held));OK(aster_pump(a,256,NULL));CHECK(completed==1);
        DomImageAsset *asset=dom_image_load_asset(held);OK(dom_image_asset_retain(asset));
        eval(js,"document.getElementById('small').src='badge.svg?cancel-on-close'");
        CHECK(!state.errors && !state.forbidden);OK(aster_script_destroy(js));OK(aster_document_destroy(d));
        AsterDocument *retained=dom_image_asset_vector(asset);CHECK(retained&&retained->template_document&&retained->node_count);
        dom_image_asset_release(asset);CHECK(state.memory.bytes==base && !a->documents);
    }
    printf("PASS: SVG img directory/package loading, shared document, independent size/style, static resources, pixels, events/cancel, ten clean lifecycles; peak=%zu\n",aster_memory_stats(a).peak_bytes);
    free(pixels);OK(aster_destroy(a));CHECK(!state.memory.bytes && !state.memory.blocks);return 0;
}
