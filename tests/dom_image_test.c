/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "image.h"
#include "aster/script.h"
#include "test_memory.h"
static void source(AsterNode *n,const char *path){OK(aster_node_set_attribute(n,"src",path,strlen(path)));}
static void pump(Aster *a){uint64_t delay;OK(aster_pump(a,64,&delay));}
static AsterNode *node(AsterDocument *d){AsterNode *n;OK(aster_node_create(d,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"img",NULL,0,&n));return n;}
static void native(const char *app)
{
    TestMemory memory={0};Aster *a=test_instance(&memory);OK(aster_mount(a,app));size_t baseline=aster_memory_stats(a).live_bytes;
    for(unsigned i=0;i<100;++i){
        AsterDocument *d;OK(aster_document_create(a,&d));AsterNode *n=node(d),*other=node(d);
        CHECK(dom_image_complete(n));source(n,"pixels.png");CHECK(!dom_image_complete(n));CHECK(d->pending_images==1);
        source(n,"missing.png");source(n,"wide.png");CHECK(d->pending_images==1);pump(a);
        CHECK(dom_image_complete(n));CHECK(aster_bitmap_size(dom_image_bitmap(n)).width==80);
        source(other,"wide.png");CHECK(dom_image_complete(other));CHECK(dom_image_bitmap(n)==dom_image_bitmap(other));pump(a);
        source(n,"invalid.png");CHECK(!dom_image_complete(n));CHECK(aster_bitmap_size(dom_image_bitmap(n)).width==80);pump(a);
        CHECK(dom_image_complete(n) && !dom_image_bitmap(n));CHECK(!strcmp(dom_image_source(n).data,"invalid.png"));
        source(n,"pixels.png");pump(a);CHECK(aster_bitmap_size(dom_image_bitmap(n)).width==2);
        OK(aster_node_remove_attribute(n,"src"));CHECK(dom_image_complete(n));pump(a);CHECK(!dom_image_bitmap(n) && !dom_image_source(n).length);
        AsterDocument *inert;OK(aster_document_create(a,&inert));inert->script_created=true;
        OK(dom_adopt(inert,other));CHECK(!dom_image_bitmap(other) && dom_image_complete(other));pump(a);CHECK(!dom_image_bitmap(other));
        OK(dom_adopt(d,other));pump(a);CHECK(aster_bitmap_size(dom_image_bitmap(other)).width==80);
        /* Both destroying an application and dropping unreachable nodes reclaim pixels. */
        aster_node_release(n);aster_node_release(other);aster_document_collect(d);CHECK(!d->images && !d->pending_images);
        source(n=node(d),"image-0.png");aster_node_release(n);
        OK(aster_document_destroy(d));/* pending task must be cancelled */
        CHECK(aster_memory_stats(a).live_bytes==baseline);
    }
    OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);puts("PASS:100 native image lifecycles,sharing,changes,removal,inert/adoption,queued destruction");
}
static void failures(const char *app)
{
    size_t total=0;
    for(unsigned op=0;op<3;++op)for(size_t at=1;at<100;++at){
        TestMemory m={0};Aster *a=test_instance(&m);OK(aster_mount(a,app));AsterDocument *d,*target;OK(aster_document_create(a,&d));OK(aster_document_create(a,&target));
        AsterNode *n=node(d);source(n,"pixels.png");pump(a);AsterBitmap *original=dom_image_bitmap(n);
        if(op==1)source(n,"image-0.png");
        m.fail_at=m.calls+at;uint64_t delay;
        AsterStatus status=op==0?aster_node_set_attribute(n,"src","image-0.png",11):op==1?aster_pump(a,64,&delay):dom_adopt(target,n);
        bool injected=m.calls>=m.fail_at;m.fail_at=0;
        CHECK(status==(injected?ASTER_NOMEM:ASTER_OK));
        if(injected && op!=1){CHECK(n->document==d);CHECK(dom_image_bitmap(n)==original);CHECK(!strcmp(aster_node_attribute(n,"src",NULL).data,"pixels.png"));}
        source(n,"image-0.png");pump(a);CHECK(aster_bitmap_size(dom_image_bitmap(n)).width==256);
        OK(aster_destroy(a));CHECK(!m.bytes && !m.blocks);
        if(!injected){total+=at-1;break;}CHECK(at<99);
    }
    printf("PASS: %zu source,decode,adoption allocation failures recover\n",total);
}
static void evaluate(AsterScript *s,const char *code){OK(aster_script_evaluate(s,code,strlen(code),"image-test.js",false));}
static void scripts(const char *app)
{
    for(unsigned i=0;i<100;++i){
        TestMemory m={0};Aster *a=test_instance(&m);OK(aster_mount(a,app));AsterDocument *d;OK(aster_document_create(a,&d));
        AsterScript *s;AsterScriptConfig config={.stack_limit=ASTER_TEST_STACK_LIMIT};OK(aster_script_create(d,&config,&s));
        evaluate(s,"var events=[];function check(v){if(!v)throw Error('image check')}var image=new Image(32,16);check(image instanceof HTMLImageElement && image instanceof HTMLElement && Image.prototype===HTMLImageElement.prototype);check(image.width===32 && image.height===16 && image.complete && image.naturalWidth===0);image.onload=e=>{check(e.isTrusted && !e.bubbles && !e.cancelable && !e.composed);events.push(image.naturalWidth);};image.onerror=e=>events.push('error');image.src='pixels.png';image.src='missing.png';image.src='wide.png';check(!image.complete && image.src==='wide.png' && events.length===0);var inert=document.implementation.createHTMLDocument();var inertImage=inert.createElement('img');inertImage.src='pixels.png';check(inertImage.complete);");
        pump(a);evaluate(s,"check(JSON.stringify(events)==='[80]' && image.complete && image.naturalHeight===40 && image.currentSrc==='wide.png');check(inertImage.complete && !inertImage.naturalWidth);image.src='invalid.png';");
        pump(a);evaluate(s,"check(JSON.stringify(events)==='[80,\"error\"]' && image.complete && image.naturalWidth===0);image.src='pixels.png';image.onload=e=>{events.push(2);image.onload=null;image.src='wide.png';};");
        pump(a);evaluate(s,"check(image.complete && image.naturalWidth===80 && JSON.stringify(events)==='[80,\"error\",2]');document.adoptNode(inertImage);inertImage.onload=e=>events.push('adopted');(()=>{var detached=new Image();detached.onload=e=>events.push('detached');detached.src='pixels.png';})();");
        aster_script_collect(s);pump(a);evaluate(s,"check(events.includes('adopted') && events.includes('detached'));image.src='image-0.png';image.onload=e=>{inert.adoptNode(image);};");
        pump(a);evaluate(s,"check(image.ownerDocument===inert && image.naturalWidth===0);document.adoptNode(image);image.src='image-1.png';");
        /* Teardown keeps no JS request roots or native pending resources. */
        OK(aster_destroy(a));CHECK(!m.bytes && !m.blocks);
    }
    puts("PASS:100 JS image lifecycles,events,reentrant src/adoption,GC roots,pending teardown");
}
static void video_poster(const char *app)
{
    TestMemory m={0};Aster *a=test_instance(&m);OK(aster_mount(a,app));
    AsterDocument *d;OK(aster_document_create(a,&d));
    AsterScript *s;AsterScriptConfig config={.stack_limit=ASTER_TEST_STACK_LIMIT};OK(aster_script_create(d,&config,&s));
    AsterNode *video=NULL,*img=node(d);
    OK(aster_node_create(d,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"video",NULL,0,&video));
    OK(aster_node_set_attribute(video,"poster","wide.png",8));
    source(img,"wide.png");
    evaluate(s,"var vEvents=[];var v=document.createElement('video');v.onload=()=>vEvents.push('load');v.onerror=()=>vEvents.push('error');v.setAttribute('poster','wide.png');v.setAttribute('poster','missing.png');v.setAttribute('poster','wide.png');");
    pump(a);
    AsterBitmap *vb=dom_image_bitmap(video),*ib=dom_image_bitmap(img);
    CHECK(vb && ib && vb==ib);
    CHECK(aster_bitmap_size(vb).width==80 && aster_bitmap_size(vb).height==40);
    evaluate(s,"if(vEvents.length!==0)throw Error('video poster must not fire load/error on video');");
    OK(aster_node_remove_attribute(video,"poster"));
    pump(a);
    CHECK(!dom_image_bitmap(video));
    CHECK(dom_image_bitmap(img)==ib);
    aster_node_release(video);aster_node_release(img);
    OK(aster_destroy(a));CHECK(!m.bytes && !m.blocks);
    puts("PASS: HTML5 <video poster> loads, shares bitmap, stays silent on load/error, clears cleanly");
}
int main(int argc,char **argv){CHECK(argc==2);native(argv[1]);failures(argv[1]);scripts(argv[1]);video_poster(argv[1]);return 0;}
