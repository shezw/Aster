/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/view.h"
#include "aster/script.h"
#include "test_memory.h"
#include "../src/core/internal.h"
static void log_message(void *context,bool error,const char *message,size_t length)
{ if (error) { ++*(size_t *)context; fprintf(stderr,"%.*s\n",(int)length,message); } }
static void evaluate(AsterScript *script,const char *source)
{ OK(aster_script_evaluate(script,source,strlen(source),"view-script-test.js",false)); }
int main(int argc,char **argv)
{
    CHECK(argc==3); TestMemory memory={0}; Aster *a=test_instance(&memory); OK(aster_mount(a,argv[1]));
    AsterBackend backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"thorvg")?ASTER_THORVG:ASTER_CAIRO));
    size_t baseline=aster_memory_stats(a).live_bytes,errors=0;
    for (unsigned cycle=0;cycle<20;++cycle) {
        AsterDocument *document; OK(aster_document_create(a,&document)); AsterScript *script;
        AsterScriptConfig config={.log=log_message,.context=&errors,.stack_limit=4*1024*1024};
        OK(aster_script_create(document,&config,&script));
        evaluate(script,"if(innerWidth!==0 || innerHeight!==0 || devicePixelRatio!==1)throw Error('viewport without view')");
        AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};
        AsterViewConfig vc; aster_view_config_init(&vc); vc.fonts=&font; vc.font_count=1; vc.backend=backend;
        AsterView *view; OK(aster_view_create(document,&vc,&view));
        OK(aster_view_resize(view,390,844));
        evaluate(script,"if(innerWidth!==390 || innerHeight!==844 || devicePixelRatio!==1)throw Error('initial viewport');"
            "const dims=Object.getOwnPropertyDescriptor(window,'innerWidth');"
            "for(const fn of [dims.get,dims.set]){let threw=false;try{fn.call({})}catch(e){threw=e instanceof TypeError}"
            "if(!threw)throw Error('viewport receiver')}"
            "innerWidth='app override';if(innerWidth!=='app override')throw Error('replaceable width');"
            "Object.defineProperty(window,'innerWidth',dims)");
        OK(aster_view_resize(view,800,480));
        evaluate(script,"if(innerWidth!==800 || innerHeight!==480)throw Error('live viewport');"
            "for(const [proto,prop] of [[Node.prototype,'appendChild'],[Element.prototype,'setAttribute'],[Element.prototype,'setAttributeNS'],[Document.prototype,'createElement'],[Document.prototype,'createElementNS'],[CharacterData.prototype,'data']]){"
            "  const d=Object.getOwnPropertyDescriptor(proto,prop);"
            "  if(!d||!d.enumerable)throw Error('WebIDL prototype property not enumerable: '+prop);"
            "  if(!Object.keys(proto).includes(prop))throw Error('Object.keys missing: '+prop);"
            "}");
        const char html[]="<!doctype html><style>body{margin:0}#box{display:flex;width:200px;height:40px}#a,#b{flex:1}</style>"
            "<div id=box><div id=a></div><div id=b></div></div>"
            "<script>if(document.getElementById('b').getBoundingClientRect().x!==100)throw Error('parser-time layout');</script>";
        AsterHTMLParser *parser; OK(aster_html_parser_create(document,NULL,NULL,&parser));
        OK(aster_html_parser_feed(parser,html,sizeof(html)-1,true)); OK(aster_html_parser_destroy(parser)); CHECK(!errors);
        evaluate(script,"var box=document.getElementById('box'),a=document.getElementById('a'),b=document.getElementById('b');"
            "function check(v){if(!v)throw Error('geometry');}"
            "var computed=getComputedStyle(b);check(computed.width==='100px');"
            "b.style.color='red';check(computed.color==='rgb(255, 0, 0)');"
            "check(document.documentElement.clientWidth===800&&document.documentElement.clientHeight===480);"
            "check(b.offsetParent===document.body&&b.offsetLeft===100&&b.offsetWidth===100&&b.clientWidth===100);"
            "var snapshot=b.getBoundingClientRect();check(snapshot.x===100&&snapshot.width===100&&snapshot.height===40);"
            "var rects=b.getClientRects();check(rects.length===1&&rects[0].x===100&&rects.item(0)===rects[0]);"
            "check(Object.keys(rects).join(',')==='0');check(!Reflect.set(rects,'0',null)&&!Reflect.deleteProperty(rects,'0'));"
            "check(Array.from(rects)[0]===rects[0]);rects[0].width=1;check(b.getClientRects()[0].width===100);"
            "box.style.width='300px';check(b.getBoundingClientRect().x===150&&b.offsetLeft===150&&b.clientWidth===150);check(snapshot.x===100);"
            "a.style.order='1';check(a.getBoundingClientRect().x===150&&b.getBoundingClientRect().x===0);"
            "b.style.display='none';check(a.getBoundingClientRect().width===300&&b.getBoundingClientRect().width===0&&b.getClientRects().length===0&&b.offsetParent===null&&b.offsetWidth===0);"
            "b.style.display='block';b.remove();check(b.getBoundingClientRect().height===0&&b.getClientRects().length===0);box.appendChild(b);"
            "function update(){for(var i=0;i<10;i++){box.style.width=(200+i*2)+'px';check(computed.color==='rgb(255, 0, 0)');check(computed.width===(100+i)+'px');check(a.getBoundingClientRect().x===100+i&&a.offsetLeft===100+i&&a.offsetParent===document.body);}}update();");
        aster_script_collect(script); size_t stable=aster_memory_stats(a).live_bytes;
        for (unsigned i=0;i<10;++i) { evaluate(script,"update()"); aster_script_collect(script); CHECK(aster_memory_stats(a).live_bytes==stable); }
        evaluate(script,"var paragraph=document.createElement('div');paragraph.style.cssText='width:100px;font-family:Test;font-size:20px;line-height:30px';"
            "paragraph.innerHTML='<span id=wrapped>Hello world hello world</span>';document.body.appendChild(paragraph);"
            "var wrapped=document.getElementById('wrapped'),lines=wrapped.getClientRects();"
            "check(lines.length===4&&lines[1].y-lines[0].y===30&&lines[3].y-lines[0].y===90);"
            "check(wrapped.getBoundingClientRect().height===117);paragraph.style.width='500px';"
            "check(wrapped.getClientRects().length===1&&lines.length===4);"
            "paragraph.remove();check(wrapped.getClientRects().length===0&&lines.length===4);");
        aster_script_collect(script); size_t nodes=aster_document_node_count(document);
        for(unsigned i=0;i<20;++i){
            evaluate(script,"(()=>{const n=document.createElement('div');n.style.height='20px';document.body.appendChild(n);"
                "const list=n.getClientRects();check(list.length===1);list[0].owner=list;list[0].element=n;n.remove();b.getBoundingClientRect();})()");
            aster_script_collect(script); CHECK(aster_document_node_count(document)==nodes);
        }
        OK(aster_view_destroy(view)); evaluate(script,"check(innerWidth===0&&innerHeight===0&&a.getBoundingClientRect().width===0&&a.clientWidth===0&&a.offsetParent===null)");
        OK(aster_view_create(document,&vc,&view)); evaluate(script,"check(a.getBoundingClientRect().width===109)");
        if (!cycle) {
            evaluate(script,"(()=>{const f=document.createDocumentFragment(), e=document.createElement('b');"
                "f.appendChild(e);e.insertAdjacentHTML('BeforeBegin','<i></i><u></u>');"
                "check(f.childNodes.length===3 && e.previousSibling.localName==='u');"
                "const t=document.createElement('template');t.insertAdjacentHTML('afterbegin','<strong>inside</strong>');"
                "check(t.firstChild.localName==='strong' && !t.content.firstChild);"
                "const table=document.createElement('table');table.insertAdjacentHTML('beforeend','<tr><td>A</td></tr>');"
                "check(table.firstChild.localName==='tbody');"
                "const clone=e.cloneNode();let coerced=false;try{clone.insertAdjacentHTML('bad',{toString(){coerced=true;throw 99}})}"
                "catch(error){check(error===99)}check(coerced);"
                "try{e.insertAdjacentHTML('afterend',{toString(){e.remove();return 'A'}});throw Error('stale parent')}"
                "catch(error){check(error.name==='NoModificationAllowedError')}"
                "})();");
            evaluate(script,"var meter=document.createElement('div'),others=document.createElement('div');"
                "document.body.appendChild(meter);document.body.appendChild(others);meter.textContent='21.0'");
            uint64_t expected=0;
            const unsigned rows[]={10,25,50};
            for (size_t i=0;i<3;++i) {
                char add[160];
                snprintf(add,sizeof(add),"while(others.childNodes.length<%u)others.appendChild(document.createElement('div'))",rows[i]);
                evaluate(script,add);
                uint64_t before=a->binding_visits;
                evaluate(script,"var old=meter.firstChild;old.marker=57;meter.textContent='22.0';"
                    "check(old.parentNode===null && old.marker===57 && meter.firstChild!==old)");
                uint64_t visited=a->binding_visits-before;
                if (!i) expected=visited;
                CHECK(visited==expected && visited>0 && visited<=4);
            }
        }
        OK(aster_script_destroy(script)); OK(aster_document_destroy(document)); CHECK(aster_memory_stats(a).live_bytes==baseline && !errors);
    }
    OK(aster_destroy(a)); CHECK(!memory.bytes && !memory.blocks); puts("PASS: synchronous JS geometry, parser script, mutations, snapshots, detach, view recreation and cleanup"); return 0;
}
