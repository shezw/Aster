/* Aster | HTML responsive image selection, intrinsic dimensions and pixels | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/script.h"
#include "aster/view.h"
#include "test_memory.h"

static void evaluate(AsterScript *s,const char *code)
{
    AsterStatus st=aster_script_evaluate(s,code,strlen(code),"responsive-images.js",false);
    if(st!=ASTER_OK)fprintf(stderr,"%s\n",code);
    OK(st);
}
static void display(Aster *a,AsterView *v,unsigned w,unsigned scale)
{
    OK(aster_view_set_display(v,w,160,scale));
    OK(aster_pump(a,256,NULL));OK(aster_view_update(v));OK(aster_pump(a,256,NULL));
}

static AsterNode *find_id(AsterNode *n,const char *id)
{
    if(!strcmp(aster_node_attribute(n,"id",NULL).data,id))return n;
    for(AsterNode *c=aster_node_first_child(n);c;c=aster_node_next_sibling(c)){
        AsterNode *found=find_id(c,id);if(found)return found;
    }
    return NULL;
}
static void sibling_failures(Aster *a,AsterDocument *d,AsterScript *s,TestMemory *memory)
{
    evaluate(s,"var pair=document.createElement('picture');pair.innerHTML='<source id=both srcset=wide.png><img><img>';"
               "document.body.appendChild(pair);var pairImages=pair.querySelectorAll('img')");
    OK(aster_pump(a,256,NULL));
    AsterNode *source=find_id(aster_document_node(d),"both");CHECK(source);
    for(size_t offset=1;offset<128;++offset){
        memory->fail_at=memory->calls+offset;
        AsterStatus st=aster_node_set_attribute(source,"srcset","pixels.png",10);
        bool injected=memory->calls>=memory->fail_at;memory->fail_at=0;
        OK(aster_pump(a,256,NULL));
        if(!injected){
            OK(st);evaluate(s,"for(const el of pairImages)selected(el,'pixels.png',2)");return;
        }
        CHECK(st==ASTER_NOMEM);
        evaluate(s,"ck(pair.firstElementChild.srcset==='wide.png','rollback attribute');"
                   "for(const el of pairImages)selected(el,'wide.png',80)");
    }
    CHECK(false);
}

int main(int argc,char **argv)
{
    CHECK(argc==3);
    TestMemory memory={0};Aster *a=test_instance(&memory);OK(aster_mount(a,argv[1]));
    AsterDocument *d=NULL;OK(aster_document_create(a,&d));
    AsterScriptConfig sc={.stack_limit=2*1024*1024};AsterScript *s=NULL;OK(aster_script_create(d,&sc,&s));
    AsterViewConfig cfg;aster_view_config_init(&cfg);
    cfg.width=120;cfg.height=160;cfg.backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"cairo")?ASTER_CAIRO:ASTER_THORVG));
    AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};cfg.fonts=&font;cfg.font_count=1;
    AsterView *v=NULL;OK(aster_view_create(d,&cfg,&v));
    const char page[]="<!doctype html><style>body{margin:0;background:white}img{display:block}</style>"
        "<picture id=p><source type='image/unsupported' srcset='invalid.png'>"
        "<source id=compact media='(max-width:150px)' width=40 height=20 srcset='wide.png, alpha.png 2x'>"
        "<source id=large srcset='pixels.png'><img id=i alt='fallback'>"
        "<source srcset='invalid.png'></picture><img id=w sizes='(max-width:150px) 20px, calc(40px + 40px)' "
        "src='invalid.png' srcset='wide.png 40w, alpha.png 80w'><canvas id=c width=90 height=50></canvas>";
    AsterHTMLParser *parser=NULL;OK(aster_html_parser_create(d,NULL,NULL,&parser));
    OK(aster_html_parser_feed(parser,page,sizeof(page)-1,true));OK(aster_html_parser_destroy(parser));
    display(a,v,120,1);
    evaluate(s,"var p=document.querySelector('#p'),i=document.querySelector('#i'),w=document.querySelector('#w'),"
               "k=document.querySelector('#compact'),l=document.querySelector('#large'),c=document.querySelector('#c');"
               "function ck(x,msg){if(!x)throw Error(msg)}"
               "function selected(el,path,natural){ck(el.complete && el.currentSrc.endsWith(path) && "
               "el.naturalWidth===natural,el.currentSrc+' width='+el.naturalWidth+' expected '+path+' '+natural)}"
               "ck(p instanceof HTMLPictureElement && k instanceof HTMLSourceElement && k.width===40,'source IDL');"
               "selected(i,'wide.png',80);selected(w,'wide.png',40);ck(i.width===40 && i.height===20,'source hint');"
               "var warm=new Image();warm.srcset='wide.png 2x';selected(warm,'wide.png',40);"
               "var events=0;i.onload=()=>events++;");
    evaluate(s,"var originalSizes=w.sizes,widthLoads=0;w.onload=()=>widthLoads++;w.sizes='40px';"
               "selected(w,'wide.png',80);w.sizes=originalSizes;selected(w,'wide.png',40);");
    display(a,v,121,1);evaluate(s,"ck(events===0 && widthLoads===0,'redundant load');");
    display(a,v,120,2);
    evaluate(s,"selected(i,'alpha.png',40);selected(w,'wide.png',40);ck(i.width===40 && i.height===20,'2x hint');");
    uint32_t *pixels=calloc(240*320,sizeof(*pixels));CHECK(pixels);
    OK(aster_view_render(v,(AsterDrawTarget){pixels,240,320,240}));
    CHECK(pixels[8*240+8]==0xffff7f7f && pixels[8*240+82]==0xffffffff);free(pixels);
    display(a,v,250,1);
    evaluate(s,"selected(i,'pixels.png',2);selected(w,'alpha.png',80);ck(i.width===2,'old source width');"
               "k.media='all';k.srcset='wide.png 2x';k.width=35;");
    display(a,v,250,1);
    evaluate(s,"selected(i,'wide.png',40);ck(i.width===35 && i.naturalHeight===20,'mutated source hint');"
               "var g=c.getContext('2d');g.drawImage(i,0,0);"
               "ck(g.getImageData(39,0,1,1).data[3]===255 && g.getImageData(40,0,1,1).data[3]===0,'drawImage size');"
               "g.clearRect(0,0,90,50);g.drawImage(i,48,0,6,2,0,0,80,2);"
               "ck(g.getImageData(79,0,1,1).data[3]===255,'drawImage source coordinates');"
               "g.clearRect(0,0,90,50);g.fillStyle=g.createPattern(i,'no-repeat');g.fillRect(0,0,90,50);"
               "ck(g.getImageData(79,0,1,1).data[3]===255,'pattern source dimensions');k.remove();");
    display(a,v,250,1);
    evaluate(s,"selected(i,'pixels.png',2);p.insertBefore(k,i);l.srcset='';");
    display(a,v,250,1);
    evaluate(s,"selected(i,'wide.png',40);k.type='image/not-real';i.srcset='pixels.png';");
    display(a,v,250,1);
    evaluate(s,"selected(i,'pixels.png',2);ck(i.srcset==='pixels.png','img reflection');");
    evaluate(s,"var zero=new Image();zero.srcset='wide.png 0x'");
    OK(aster_pump(a,256,NULL));
    evaluate(s,"selected(zero,'wide.png',33554431)");
    evaluate(s,"var inert=document.implementation.createHTMLDocument();"
               "var pic=inert.createElement('picture');pic.innerHTML='<source width=35 srcset=wide.png><img src=pixels.png>';"
               "var moved=pic.querySelector('img');document.body.appendChild(document.adoptNode(pic));");
    display(a,v,250,1);evaluate(s,"selected(moved,'wide.png',80);ck(moved.width===35,'adopted picture');"
                                  "inert.adoptNode(pic);document.body.appendChild(document.adoptNode(moved));");
    display(a,v,250,1);evaluate(s,"selected(moved,'pixels.png',2);ck(moved.width===2,'detached source hint');");
    sibling_failures(a,d,s,&memory);
    OK(aster_view_destroy(v));OK(aster_script_destroy(s));OK(aster_document_destroy(d));OK(aster_destroy(a));
    CHECK(!memory.blocks && !memory.bytes);
    return 0;
}
