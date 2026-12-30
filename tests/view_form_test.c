/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/view.h"
#include "aster/script.h"
#include "test_memory.h"
#include "dom_internal.h"
typedef struct { TestMemory memory;Aster *owner;AsterDocument *document;AsterScript *script;AsterView *view;size_t errors;bool expected; } State;
static void log_message(void *opaque,bool error,const char *message,size_t length)
{State *s=opaque;if(error){++s->errors;if(!s->expected)fprintf(stderr,"%.*s\n",(int)length,message);}if(length==5&&!memcmp(message,"close",5))aster_close(s->owner);}
static void evaluate(State *s,const char *code)
{OK(aster_script_evaluate(s->script,code,strlen(code),"form-test.js",false));CHECK(!s->errors);}
static void create(State *s,AsterBackend backend)
{
    OK(aster_document_create(s->owner,&s->document));AsterScriptConfig js={.context=s,.log=log_message};
#ifdef ASTER_TEST_SANITIZED
    js.stack_limit=4*1024*1024;
#endif
    OK(aster_script_create(s->document,&js,&s->script));
    const AsterViewFont fonts[]={{.path="NotoSans-Regular.ttf",.family="Test"}};AsterViewConfig c;aster_view_config_init(&c);c.width=240;c.height=80;c.backend=backend;c.fonts=fonts;c.font_count=1;
    OK(aster_view_create(s->document,&c,&s->view));
    const char html[]="<!doctype html><style>body{margin:0}form{display:flex;gap:12px;align-items:flex-start}button{border:0;padding:0;width:70px;height:20px;font-family:Test;font-size:12px}</style><form id=f><input id=c type=checkbox><input id=r1 type=radio name=group checked><input id=r2 type=radio name=group><button id=b type=reset>Reset</button></form><label id=l for=c style=\"display:block;width:80px;height:20px\">Choice</label>";
    AsterHTMLParser *p;OK(aster_html_parser_create(s->document,NULL,NULL,&p));OK(aster_html_parser_feed(p,html,sizeof(html)-1,true));OK(aster_html_parser_destroy(p));
    evaluate(s,"var f=document.getElementById('f'),c=document.getElementById('c'),r1=document.getElementById('r1'),r2=document.getElementById('r2'),b=document.getElementById('b'),events=[];function check(x,m){if(!x)throw Error(m)};for(const type of ['click','input','change','reset'])document.addEventListener(type,e=>events.push([e.type,e.target.id,e.isTrusted,c.checked,r1.checked,r2.checked]));");
}
static void destroy(State *s)
{OK(aster_view_destroy(s->view));if(s->script)OK(aster_script_destroy(s->script));OK(aster_document_destroy(s->document));s->view=NULL;s->script=NULL;s->document=NULL;}
static AsterStatus post(State *s,AsterInput input)
{AsterStatus status=aster_input_post(s->owner,&input);return status==ASTER_OK?aster_pump(s->owner,512,NULL):status;}
static void key(State *s,const char *name,bool up)
{AsterInput e={.type=up?ASTER_KEY_UP:ASTER_KEY_DOWN};snprintf(e.key,sizeof(e.key),"%s",name);OK(post(s,e));CHECK(!s->errors);}
static void click_at(State *s,float x,float y)
{OK(post(s,(AsterInput){.type=ASTER_POINTER_DOWN,.pointer_id=1,.x=x,.y=y,.buttons=1}));OK(post(s,(AsterInput){.type=ASTER_POINTER_UP,.pointer_id=1,.x=x,.y=y}));CHECK(!s->errors);}
static void click(State *s,float x){click_at(s,x,9);}
static AsterStatus render(State *s,uint32_t *pixels)
{return aster_view_render(s->view,(AsterDrawTarget){pixels,240,80,240});}
static void behavior(State *s,AsterBackend backend,uint32_t *pixels)
{
    create(s,backend);OK(render(s,pixels));uint32_t before=pixels[5*240+5];click(s,9);OK(render(s,pixels));CHECK(pixels[5*240+5]!=before);
    evaluate(s,"check(c.checked,'mouse checkbox');check(events.slice(-3).map(x=>x[0]).join(',')==='click,input,change','activation order');check(events.every(x=>x[2]),'native trusted');events=[];");
    AsterRect caret;CHECK(aster_view_caret_rect(s->view,&caret)==ASTER_NOT_FOUND);
    key(s,"End",false);key(s,"Backspace",false);
    OK(post(s,(AsterInput){.type=ASTER_TEXT_INPUT,.text="text",.text_length=4}));
    OK(post(s,(AsterInput){.type=ASTER_COMPOSITION_START}));
    OK(post(s,(AsterInput){.type=ASTER_COMPOSITION_UPDATE,.text="中",.text_length=3}));
    OK(post(s,(AsterInput){.type=ASTER_COMPOSITION_END,.text="中",.text_length=3}));
    CHECK(aster_view_caret_rect(s->view,&caret)==ASTER_NOT_FOUND);
    evaluate(s,"check(c.value==='on'&&c.checked,'choice ignores text editing');");
    key(s," ",false);evaluate(s,"check(c.checked,'Space activates on release');");key(s," ",true);evaluate(s,"check(!c.checked,'Space toggles');c.onkeydown=e=>e.preventDefault();");key(s," ",false);key(s," ",true);evaluate(s,"check(!c.checked,'cancel key default');c.onkeydown=null;");
    click(s,69);evaluate(s,"check(r2.checked&&!r1.checked,'mouse radio');");key(s,"ArrowLeft",false);evaluate(s,"check(r1.checked&&!r2.checked&&document.activeElement===r1,'radio left');");key(s,"Tab",false);evaluate(s,"check(document.activeElement===b,'one tab stop per radio group');c.checked=true;r2.checked=true;");key(s,"Enter",false);evaluate(s,"check(!c.checked&&r1.checked&&!r2.checked,'keyboard reset');check(events.some(x=>x[0]==='reset'),'reset event');");
    evaluate(s,"c.onclick=e=>e.preventDefault();c.indeterminate=true;");click(s,9);evaluate(s,"check(!c.checked&&c.indeterminate,'cancel restores mixed');c.onclick=null;");OK(render(s,pixels));
    evaluate(s,"events=[];c.checked=false;");click_at(s,10,29);
    evaluate(s,"check(c.checked&&document.activeElement===c,'label activates and focuses');check(events.filter(x=>x[1]==='c').every(x=>x[2]),'native label forwards trusted events');");
    destroy(s);
}
static void failures(State *s,AsterBackend backend,uint32_t *pixels)
{
    size_t baseline=aster_memory_stats(s->owner).live_bytes;
    for(unsigned operation=0;operation<2;++operation){size_t positions=0;
        for(size_t fail=0;fail<=positions;++fail){create(s,backend);OK(render(s,pixels));evaluate(s,"c.checked=true;r2.checked=true;var edit=document.createElement('input');edit.defaultValue='default';edit.value='changed';f.appendChild(edit);");
            size_t start=s->memory.calls;s->memory.fail_at=fail?start+fail:0;s->expected=true;
            const char *code=operation?"f.reset()":"c.click()";AsterStatus result=aster_script_evaluate(s->script,code,strlen(code),"fault.js",false);
            CHECK(result==ASTER_OK||result==ASTER_NOMEM||result==ASTER_INVALID);if(!fail){positions=s->memory.calls-start;CHECK(positions>0&&positions<3000);}
            s->memory.fail_at=0;s->expected=false;s->errors=0;
            evaluate(s,"c.onclick=null;c.checked=false;c.click();check(c.checked,'activation after allocation failure');f.reset();check(!c.checked&&r1.checked&&!r2.checked,'reset after allocation failure '+JSON.stringify([c.checked,r1.checked,r2.checked,events]));check(edit.value==='default','text reset after allocation failure');");OK(render(s,pixels));destroy(s);CHECK(aster_memory_stats(s->owner).live_bytes==baseline);
        }printf("PASS: %s recovery at %zu allocation positions\n",operation?"reset":"activation",positions);
    }
}
static void progress_bar(State *s, AsterBackend backend, uint32_t *pixels)
{
    create(s, backend);
    evaluate(s, "document.body.innerHTML='<progress>Fallback text</progress>';"
        "var bar=document.body.firstChild, box=bar.getBoundingClientRect();"
        "check(box.width===160 && box.height===16,'default progress geometry '+box.width+'x'+box.height);"
        "bar.style.cssText='position:absolute;top:0;left:0';bar.max=10;bar.value=3;");
    OK(render(s,pixels));
    const uint32_t *row=pixels+8*240;
    uint32_t filled=row[20], track=row[130];
    CHECK(filled!=track && row[45]==filled && row[48]==track);
    evaluate(s,"bar.value=7");
    OK(render(s,pixels)); CHECK(row[109]==filled && row[112]==track);
    evaluate(s,"bar.setAttribute('dir','rtl')");
    OK(render(s,pixels)); CHECK(row[47]==track && row[50]==filled);
    evaluate(s,"bar.removeAttribute('value')");
    OK(render(s,pixels)); CHECK(row[20]==track && row[130]==filled);
    evaluate(s,"bar.style.width='80px';bar.style.height='24px';bar.style.color='red';bar.value=10");
    OK(render(s,pixels));
    const uint32_t *mid=pixels+12*240;
    CHECK(mid[8]!=filled && mid[8]!=track && mid[77]==mid[8] && mid[80]!=mid[8]);
    destroy(s);
}

static unsigned label_ink(const uint32_t *pixels)
{
    unsigned count=0;
    for (unsigned y=0;y<24;++y)
        for (unsigned x=0;x<120;++x)
            if ((pixels[y*240+x]&0xffffff)<0x808080) ++count;
    return count;
}
static void input_buttons(State *s,AsterBackend backend,uint32_t *pixels)
{
    create(s,backend);
    evaluate(s,"document.body.innerHTML='<form><input id=action type=SuBmIt value=Search></form>';"
        "var action=document.getElementById('action'),clicks=0;"
        "action.style.cssText='position:absolute;left:0;top:0;border:0;border-radius:0;padding:0;height:24px;"
        "background:white;color:black;font:14px Test';"
        "action.addEventListener('click',e=>{check(e.isTrusted,'trusted activation');clicks++;e.preventDefault()});"
        "function width(){return action.getBoundingClientRect().width}"
        "var initial=width();check(initial>10&&initial<100,'natural label width '+initial);");
    OK(render(s,pixels));CHECK(label_ink(pixels)>0);
    click_at(s,5,10);
    evaluate(s,"check(document.activeElement===action&&clicks===1,'pointer activation');");
    key(s,"Enter",false);key(s,"Enter",true);
    key(s," ",false);evaluate(s,"check(clicks===2,'Enter and Space press');");
    key(s," ",true);evaluate(s,"check(clicks===3,'Space release');action.value='Search the whole index';"
        "check(width()>initial,'updated value affects intrinsic width '+width());");
    AsterRect caret;CHECK(aster_view_caret_rect(s->view,&caret)==ASTER_NOT_FOUND);
    OK(post(s,(AsterInput){.type=ASTER_TEXT_INPUT,.text="Z",.text_length=1}));
    evaluate(s,"check(action.value==='Search the whole index','non-editable');"
        "action.style.width='120px';action.setAttribute('placeholder','Hint');action.value='';");
    OK(render(s,pixels));CHECK(label_ink(pixels)==0);
    evaluate(s,"action.removeAttribute('value');");OK(render(s,pixels));CHECK(label_ink(pixels)>0);
    evaluate(s,"action.type='button';");OK(render(s,pixels));CHECK(label_ink(pixels)==0);
    evaluate(s,"action.type='reset';");OK(render(s,pixels));CHECK(label_ink(pixels)>0);
    evaluate(s,"action.disabled=true;");click_at(s,5,10);
    evaluate(s,"check(clicks===3,'disabled input button');");
    evaluate(s,"document.body.innerHTML='<button type=button form=owner>Ignore</button>"
        "<button commandfor=slot form=owner>Command</button><button id=first form=owner>Go</button>"
        "<form id=owner><input id=query><input id=second type=submit></form>';"
        "var first=document.getElementById('first'),query=document.getElementById('query'),"
        "second=document.getElementById('second'),order=[];"
        "first.onclick=second.onclick=e=>{order.push(e.target.id);e.preventDefault()};query.focus();");
    key(s,"Enter",false);key(s,"Enter",true);
    evaluate(s,"check(order.join()==='first','first associated submitter in tree order');first.disabled=true;");
    key(s,"Enter",false);key(s,"Enter",true);
    evaluate(s,"check(order.length===1,'disabled default blocks implicit activation');"
        "first.remove();query.onkeydown=e=>e.preventDefault();");
    key(s,"Enter",false);key(s,"Enter",true);
    evaluate(s,"check(order.length===1,'cancelled Enter');query.onkeydown=null;");
    key(s,"Enter",false);key(s,"Enter",true);
    evaluate(s,"check(order.join()==='first,second','new default after removal');");
    destroy(s);
}

typedef struct { char url[2048];unsigned count;bool remote; } SubmissionTrace;
static AsterStatus submitted(void *opaque,const AsterResourceLoadOptions *request)
{
    SubmissionTrace *trace=opaque;
    CHECK(strlen(request->url)<sizeof(trace->url));strcpy(trace->url,request->url);
    trace->remote=request->remote_initiator;++trace->count;return ASTER_OK;
}
static void submissions(State *s,AsterBackend backend)
{
    create(s,backend);SubmissionTrace trace={0};
    aster_document_set_navigation_handler(s->document,submitted,&trace);
    evaluate(s,"document.body.innerHTML='<input form=f1 name=before value=first><form id=f1 action=\"/results?old=lost#part\">"
        "<input id=query required name=q><textarea id=lines name=lines></textarea>"
        "<input type=checkbox name=c checked><input type=checkbox name=omit>"
        "<fieldset disabled><legend><input name=legend value=yes></legend><input name=disabled></fieldset>"
        "<select multiple name=pick><option selected value=A>A</option><option selected disabled value=B>B</option>"
        "<option selected value=C>C</option></select><input type=submit id=go name=go value=Run>"
        "<button id=alt name=alt value=OK formaction=\"/other\">Other</button></form><form id=f2></form>';"
        "var by=id=>document.getElementById(id),form=by('f1'),q=by('query'),go=by('go'),seen=0,invalid=0;"
        "q.oninvalid=e=>{check(!e.bubbles&&e.cancelable&&e.isTrusted,'invalid flags');++invalid;e.preventDefault()};"
        "form.onsubmit=e=>{++seen;e.preventDefault()};form.requestSubmit(go);"
        "check(invalid===1&&seen===0,'required blocks and invalid cancellation does not submit');"
        "q.value='中文 &+';by('lines').value='a\\nb';"
        "form.onsubmit=e=>{check(e instanceof SubmitEvent&&e.submitter===go&&e.bubbles&&e.cancelable&&!e.composed&&e.isTrusted,'submit flags');"
        "++seen;form.requestSubmit(go);e.preventDefault()};go.click();check(seen===1,'cancel and reentrancy');");
    CHECK(trace.count==0);
    evaluate(s,"form.onsubmit=e=>{++seen;q.value+='!'};form.requestSubmit(go);");
    CHECK(trace.count==1&&!trace.remote);
    CHECK(!strcmp(trace.url,"file:///results?before=first&q=%E4%B8%AD%E6%96%87+%26%2B%21&lines=a%0D%0Ab&c=on&legend=yes&pick=A&pick=C&go=Run#part"));
    evaluate(s,"form.onsubmit=e=>e.preventDefault();form.requestSubmit();"
        "check(new SubmitEvent('submit').submitter===null,'empty constructor');"
        "check(new SubmitEvent('submit',{submitter:q}).submitter===q,'constructor accepts HTMLElement');"
        "function rejects(run,name){try{run()}catch(e){if(e.name===name)return;throw e}throw Error('expected '+name)}"
        "rejects(()=>new SubmitEvent('submit',{submitter:document}),'TypeError');"
        "rejects(()=>form.requestSubmit(q),'TypeError');rejects(()=>by('f2').requestSubmit(go),'NotFoundError');"
        "form.onsubmit=null;form.requestSubmit(by('alt'));");
    CHECK(trace.count==2&&strstr(trace.url,"file:///other?")==trace.url&&strstr(trace.url,"&alt=OK"));
    evaluate(s,"q.value='';form.onsubmit=()=>{throw Error('direct submit dispatched')};form.submit();");
    CHECK(trace.count==3&&!strstr(trace.url,"&go=")&&!strstr(trace.url,"&alt="));
    evaluate(s,"form.onsubmit=e=>{++seen;form.remove()};go.setAttribute('formnovalidate','');go.click();");
    CHECK(trace.count==3);
    evaluate(s,"document.body.innerHTML='<form><input id=solo name=term value=test></form>';var solo=by('solo');solo.focus();");
    key(s,"Enter",false);key(s,"Enter",true);CHECK(trace.count==4);
    evaluate(s,"solo.parentNode.appendChild(document.createElement('input'));");key(s,"Enter",false);key(s,"Enter",true);CHECK(trace.count==4);
    destroy(s);
}
typedef struct {
    AsterDocument *document;
    SubmissionTrace request;
    char name[64];
    bool noopener,noreferrer,activated;
} TargetTrace;
static AsterStatus capture_target(void *context,const AsterTargetNavigation *request)
{
    TargetTrace *trace=context;
    CHECK(request->target.length<sizeof(trace->name));
    memcpy(trace->name,request->target.data,request->target.length);
    trace->name[request->target.length]=0;
    trace->noopener=request->noopener;
    trace->noreferrer=request->noreferrer;
    trace->activated=aster_document_consume_user_activation(trace->document);
    return submitted(&trace->request,&request->source);
}
static void related_links(State *s,AsterBackend backend)
{
    create(s,backend);
    TargetTrace trace={.document=s->document};
    SubmissionTrace self={0};
    AsterNavigationHost host={.context=&trace,.open=capture_target};
    aster_document_set_navigation_host(s->document,&host);
    aster_document_set_navigation_handler(s->document,submitted,&self);
    evaluate(s,"var base=document.createElement('base');base.setAttribute('target','_bLaNk');document.head.appendChild(base);"
               "document.body.innerHTML='<a id=link href=#here>link</a><form action=/find><button formtarget=pane>Go</button></form>';"
               "var a=document.querySelector('a');a.click();check(history.length===1,'isolated fragment history');");
    CHECK(trace.request.count==1 && trace.noopener && !trace.noreferrer && !trace.activated);
    CHECK(!strcmp(trace.name,"_bLaNk") && !strcmp(trace.request.url,"file:///index.html#here"));
    evaluate(s,"a.setAttribute('rel','external OpEnEr');a.click()");
    CHECK(trace.request.count==2 && !trace.noopener && !trace.noreferrer);
    evaluate(s,"a.setAttribute('rel','OpEnEr NoReFeRrEr');a.setAttribute('target','NamedContext');a.click()");
    CHECK(trace.request.count==3 && trace.noopener && trace.noreferrer && !strcmp(trace.name,"NamedContext"));
    evaluate(s,"a.setAttribute('href','next.html');a.setAttribute('target','');a.click()");
    CHECK(trace.request.count==3 && self.count==1 && !strcmp(self.url,"file:///next.html"));
    evaluate(s,"var form=document.querySelector('form');form.setAttribute('rel','noopener');"
               "form.requestSubmit(document.querySelector('button'))");
    CHECK(trace.request.count==4 && !strcmp(trace.name,"pane") && trace.noopener && !trace.noreferrer);
    evaluate(s,"a.removeAttribute('target');a.focus()");
    key(s,"Enter",false);key(s,"Enter",true);
    CHECK(trace.request.count==5 && trace.activated && !aster_document_consume_user_activation(s->document));
    evaluate(s,"a.click()");
    CHECK(trace.request.count==6 && !trace.activated);
    destroy(s);
}
static void history_position(State *s,AsterBackend backend,bool read_before_push)
{
    create(s,backend);
    evaluate(s,"document.body.innerHTML='<div id=inner style=height:20px;overflow:auto><div style=height:200px></div></div>';"
        "document.body.style.height='1000px';"
        "document.getElementById('inner').scrollTop=30;check(scrollY===0,'viewport at origin');");
    struct AsterUpdateProbe work={0};
    s->owner->update_probe=&work;
    evaluate(s,"document.body.className='pending';history.pushState({page:1},'');");
    CHECK(work.style_nodes==0);
    evaluate(s,"check(document.getElementById('inner').scrollTop===30,'inner scroll retained');"
        "scrollTo(0,400);check(scrollY===400,'viewport moved');"
        "document.body.style.height='180px';");
    if(read_before_push)evaluate(s,"check(scrollY===100,'layout read before push');");
    work=(struct AsterUpdateProbe){0};
    evaluate(s,"history.pushState({page:2},'');");
    CHECK(work.style_nodes==0);
    evaluate(s,"check(scrollY===100,'viewport clamped');"
        "document.body.style.height='1000px';scrollTo(0,300);history.back();");
    OK(aster_pump(s->owner,512,NULL));
    evaluate(s,read_before_push ? "check(history.state.page===1&&scrollY===100,'saved after layout');"
                                : "check(history.state.page===1&&scrollY===400,'saved before layout');");
    evaluate(s,"history.back();");
    OK(aster_pump(s->owner,512,NULL));
    evaluate(s,"check(history.state===null&&scrollY===0,'restored origin');");
    s->owner->update_probe=NULL;
    destroy(s);
}
static void links(State *s,AsterBackend backend)
{
    create(s,backend);SubmissionTrace trace={0};
    aster_document_set_navigation_handler(s->document,submitted,&trace);
    evaluate(s,"document.body.innerHTML='<a id=link href=#%E7%AB%A0><span id=child>open</span></a>"
        "<div style=\"height:180px\"></div><h2 id=章 style=\"scroll-margin:9px 0\">chapter</h2>"
        "<div style=\"height:180px\"></div><a name=legacy></a><h2 id=legacy>id wins</h2><p id=legacy>duplicate</p>';"
        "var link=document.getElementById('link'),child=document.getElementById('child'),log=[];"
        "var active=()=>document.querySelector(':target')?.id??null;"
        "onpopstate=e=>{check(e instanceof PopStateEvent&&e.state===null&&e.isTrusted,'pop event');log.push('pop')};"
        "onhashchange=e=>{check(e instanceof HashChangeEvent&&e.isTrusted,'hash event');log.push([e.oldURL,e.newURL])};"
        "var obj={};check(new PopStateEvent('p',{state:obj}).state===obj,'constructor state');"
        "check(new HashChangeEvent('h',{oldURL:'a',newURL:'b'}).newURL==='b','constructor urls');"
        "link.addEventListener('click',e=>e.preventDefault(),{once:true});child.click();"
        "check(history.length===1&&active()===null&&log.length===0,'cancelled descendant activation');"
        "child.click();check(history.length===2&&active()==='章'&&log.join()==='pop','synchronous state');"
        "check(getComputedStyle(document.getElementById('章')).scrollMarginTop==='9px','scroll margin CSSOM');");
    OK(aster_pump(s->owner,512,NULL));
    evaluate(s,"check(log[1][0]==='file:///index.html'&&log[1][1]==='file:///index.html#%E7%AB%A0'&&location.href===log[1][1],'queued old/new urls');"
        "link.setAttribute('href','#legacy');link.click();check(document.querySelector(':target')===document.querySelector('h2#legacy')"
        "&&document.querySelectorAll(':target').length===1&&history.length===3,'first ID before name');"
        "var oldY=scrollY;history.back();check(active()==='legacy','traversal deferred');");
    OK(aster_pump(s->owner,512,NULL));
    evaluate(s,"check(active()==='章'&&history.length===3,'back');history.forward();");
    OK(aster_pump(s->owner,512,NULL));
    evaluate(s,"check(active()==='legacy'&&scrollY===oldY,'forward scroll restoration');"
        "history.go(-2);");
    OK(aster_pump(s->owner,512,NULL));
    evaluate(s,"check(active()===null&&scrollY===0,'multi-step traversal');"
        "link.setAttribute('href','#missing');link.click();check(history.length===2&&active()===null,'truncates forward chain');"
        "history.forward();"
        "var base=document.createElement('base');base.setAttribute('href','/docs/');document.head.appendChild(base);"
        "link.setAttribute('href','guide.html#章');child.click();");
    CHECK(trace.count==1&&!strcmp(trace.url,"file:///docs/guide.html#%E7%AB%A0"));
    /* Close with an outstanding traversal and hash notification. */
    evaluate(s,"history.back()");destroy(s);
}
int main(int argc,char **argv)
{
    CHECK(argc==3||argc==4);State s={0};s.owner=test_instance(&s.memory);OK(aster_mount(s.owner,argv[1]));AsterBackend backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"thorvg")?ASTER_THORVG:ASTER_CAIRO));uint32_t *pixels=calloc(240*80,4);CHECK(pixels);
    size_t baseline=aster_memory_stats(s.owner).live_bytes;
    if(argc==4 && (!strcmp(argv[3],"--submissions")||!strcmp(argv[3],"--links"))){
        if(!strcmp(argv[3],"--links")){links(&s,backend);related_links(&s,backend);history_position(&s,backend,false);history_position(&s,backend,true);}else submissions(&s,backend);
        CHECK(aster_memory_stats(s.owner).live_bytes==baseline);
        OK(aster_destroy(s.owner));CHECK(!s.memory.bytes&&!s.memory.blocks);free(pixels);return 0;
    }
    if(argc==4 && !strcmp(argv[3],"--buttons")){
        input_buttons(&s,backend,pixels);
        CHECK(aster_memory_stats(s.owner).live_bytes==baseline);
        OK(aster_destroy(s.owner));CHECK(!s.memory.bytes&&!s.memory.blocks);free(pixels);return 0;
    }
    if(argc==4 && !strcmp(argv[3],"--progress")){
        progress_bar(&s,backend,pixels);
        CHECK(aster_memory_stats(s.owner).live_bytes==baseline);
        OK(aster_destroy(s.owner));CHECK(!s.memory.bytes&&!s.memory.blocks);free(pixels);return 0;
    }
    for(unsigned i=0;i<100;++i){behavior(&s,backend,pixels);CHECK(aster_memory_stats(s.owner).live_bytes==baseline);}
    create(&s,backend);OK(aster_script_destroy(s.script));s.script=NULL;AsterNode *choice=NULL;
    for(AsterNode *n=s.document->nodes;n;n=n->all_next){AsterStringView id=aster_node_attribute(n,"id",NULL);if(id.length==1&&id.data[0]=='c')choice=n;}
    CHECK(choice&&!choice->checked);click_at(&s,10,29);CHECK(choice->checked);OK(render(&s,pixels));destroy(&s);CHECK(aster_memory_stats(s.owner).live_bytes==baseline);
    failures(&s,backend,pixels);create(&s,backend);evaluate(&s,"c.checked=true;c.indeterminate=true;r2.checked=true;");OK(render(&s,pixels));
    if(argc==4){FILE *f=fopen(argv[3],"wb");CHECK(f);CHECK(fwrite(pixels,4,240*80,f)==240*80);CHECK(!fclose(f));}
    evaluate(&s,"c.onclick=()=>console.log('close');");CHECK(aster_script_evaluate(s.script,"c.click()",9,"close.js",false)==ASTER_CLOSED);
    OK(aster_destroy(s.owner));CHECK(!s.memory.bytes&&!s.memory.blocks);free(pixels);puts("PASS: choice controls, native input, reset, 100 realm/view lifecycles and teardown");return 0;
}
