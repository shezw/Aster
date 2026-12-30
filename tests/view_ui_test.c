/* Aster | A S T E R | 2026-11-21
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "ui.h"
#include "control.h"
#include "aster/script.h"
#include "test_memory.h"

enum {WIDTH=320,HEIGHT=200};
typedef struct { Aster *owner;AsterDrawTarget target;AsterScript *script; } WaitHost;

static AsterStatus wait_local(void *context,AsterView *view)
{
    WaitHost *host=context;bool pending=false;
    CHECK(aster_view_destroy(view)==ASTER_BUSY);
    if (host->script) {
        CHECK(aster_pump(host->owner,8,NULL)==ASTER_BUSY);
        CHECK(aster_script_evaluate(host->script,"0",1,"reentry.js",false)==ASTER_BUSY);
        CHECK(aster_script_checkpoint(host->script)==ASTER_BUSY);
        CHECK(aster_script_dispatch_event(host->script,NULL,"focus",false,false,NULL)==ASTER_BUSY);
    }
    OK(aster_view_modal_frame(view,host->target,&pending));CHECK(pending);
    AsterRect candidate;OK(aster_view_caret_rect(view,&candidate));
    CHECK(candidate.width==1 && candidate.height>0 && candidate.x>=0 && candidate.x<WIDTH);
    AsterInput text={.type=ASTER_TEXT_INPUT,.text="new",.text_length=3};
    AsterInput accept={.type=ASTER_KEY_DOWN,.key="Enter"};
    OK(aster_input_post(host->owner,&text));OK(aster_input_post(host->owner,&accept));
    OK(aster_view_modal_frame(view,host->target,&pending));CHECK(!pending);
    return ASTER_OK;
}
static void evaluate(AsterScript *js,const char *source)
{
    OK(aster_script_evaluate(js,source,strlen(source),"field-test.js",false));
}

static void field_lifecycle(AsterView *v,AsterScript *js,TestMemory *memory)
{
    evaluate(js,"var field=document.createElement('input');field.type='date';field.value='2028-02-29';"
                "document.body.appendChild(field);field.focus();");
    AsterNode *node=view_active(v);
    CHECK(node && dom_input_type(node)==DOM_INPUT_DATE);
    AsterInput open={.type=ASTER_KEY_DOWN,.key="Enter"};
    AsterInput text={.type=ASTER_TEXT_INPUT,.text="2030-06-12",.text_length=10};
    bool used;
    evaluate(js,"field.readOnly=true");
    OK(view_field_open(v,node,&open));CHECK(!v->ui);
    evaluate(js,"field.readOnly=false");
    size_t baseline=memory->bytes,nalloc=0;
    for(size_t fault=0;fault<=nalloc;++fault){
        size_t start=memory->calls;
        memory->fail_at=fault?start+fault:0;
        AsterStatus status=view_field_open(v,node,&open);
        memory->fail_at=0;
        if(!fault){nalloc=memory->calls-start;CHECK(nalloc>0);}
        if(status==ASTER_OK){
            CHECK(v->ui && v->ui->field_picker);
            OK(view_ui_request(v,UI_REMOVE,v->ui->field_picker));
        }else CHECK(status==ASTER_NOMEM);
        CHECK(!v->ui && memory->bytes==baseline);
    }
    OK(view_field_open(v,node,&open));OK(view_ui_input(v,&text,&used));CHECK(used);
    evaluate(js,"field.value='2032-03-04'");
    view_ui_tick(v);CHECK(!v->ui);
    evaluate(js,"if(field.value!=='2032-03-04') throw Error('stale draft')");
    OK(view_field_open(v,node,&open));evaluate(js,"field.disabled=true");
    view_ui_tick(v);CHECK(!v->ui);
    evaluate(js,"field.disabled=false");OK(view_field_open(v,node,&open));
    evaluate(js,"field.type='text'");view_ui_tick(v);CHECK(!v->ui);
    evaluate(js,"field.type='time';field.value='10:30';field.step='0.001'");
    AsterStringView raw;
    HtmlBuffer label={0};
    OK(dom_edit_get(node,&raw));OK(view_field_text(node,raw,false,&label));
    CHECK(!strcmp(html_string(&label),"10:30:00.000"));
    html_buffer_clear(&label);
    evaluate(js,"field.step='60';field.min='00:00:30'");
    OK(dom_edit_get(node,&raw));OK(view_field_text(node,raw,false,&label));
    CHECK(!strcmp(html_string(&label),"10:30:00"));
    html_buffer_clear(&label);
    evaluate(js,"field.type='datetime-local';field.min='';field.value='2028-02-29T11:22:00.6'");
    OK(dom_edit_get(node,&raw));OK(view_field_text(node,raw,false,&label));
    CHECK(!strcmp(html_string(&label),"2028-02-29 11:22:00.600"));
    html_buffer_free(v->owner,&label);
    evaluate(js,"field.type='color';field.readOnly=true;field.value='#223344'");
    OK(view_field_open(v,node,&open));CHECK(v->ui && v->ui->field_picker);
    AsterInput invalid={.type=ASTER_TEXT_INPUT,.text="#bad",.text_length=4};
    OK(view_ui_input(v,&invalid,&used));OK(view_ui_input(v,&open,&used));
    CHECK(v->ui && v->ui->field_picker);
    AsterInput blur={.type=ASTER_FOCUS_OUT};OK(view_ui_input(v,&blur,&used));CHECK(!used && !v->ui);
    evaluate(js,"if(field.value!=='#223344') throw Error('invalid color accepted')");
    OK(view_field_open(v,node,&open));evaluate(js,"field.remove()");
    view_ui_tick(v);CHECK(!v->ui);
    evaluate(js,"document.body.appendChild(field);field.focus();field.oninput=()=>field.remove()");
    OK(view_field_open(v,node,&open));
    AsterInput hex={.type=ASTER_TEXT_INPUT,.text="#884422",.text_length=7};
    OK(view_ui_input(v,&hex,&used));OK(view_ui_input(v,&open,&used));CHECK(!v->ui);
    evaluate(js,"if(field.isConnected || field.value!=='#884422')throw Error('input removal')");
}
int main(int argc,char **argv)
{
    CHECK(argc==3);
    TestMemory memory={0};Aster *owner=test_instance(&memory);
    OK(aster_mount(owner,argv[1]));size_t mounted=memory.bytes;
    AsterDocument *document=NULL;OK(aster_document_create(owner,&document));
    AsterHTMLParser *parser=NULL;OK(aster_html_parser_create(document,NULL,NULL,&parser));
    const char page[]="<!doctype html><p>Panel</p>";
    OK(aster_html_parser_feed(parser,page,sizeof(page)-1,true));OK(aster_html_parser_destroy(parser));
    uint32_t *pixels=calloc(WIDTH*HEIGHT,4),*reference=malloc(WIDTH*HEIGHT*4);CHECK(pixels && reference);
    WaitHost host={.owner=owner,.target={pixels,WIDTH,HEIGHT,WIDTH}};
    AsterViewConfig config;aster_view_config_init(&config);
    AsterViewFont font={.path="NotoSans-Regular.ttf",.family="Test"};
    config.fonts=&font;config.font_count=1;config.width=WIDTH;config.height=HEIGHT;
    config.wait_dialog=wait_local;config.dialog_context=&host;
    config.backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"cairo")?ASTER_CAIRO:ASTER_THORVG));
    AsterView *view=NULL;OK(aster_view_create(document,&config,&view));
    OK(aster_view_render(view,host.target));
    DomWidget dialog={.kind=UI_PROMPT,.synchronous=true};DomWidget notification={.kind=UI_TOAST};
    OK(view_ui_request(view,UI_OPEN,&notification));
    OK(view_ui_request(view,UI_OPEN,&dialog));
    CHECK(dialog.done && dialog.accepted && !strcmp(html_string(&dialog.value),"new") && !notification.done);
    html_buffer_free(owner,&dialog.value);
    notification.expires=aster_now_ns(owner);view_ui_tick(view);CHECK(notification.done && !view->ui);
    AsterScriptConfig js={.stack_limit=4*1024*1024};
    OK(aster_script_create(document,&js,&host.script));
    const char check[]="if(prompt('Value','old')!=='new') throw Error('prompt result')";
    OK(aster_script_evaluate(host.script,check,sizeof(check)-1,"prompt.js",false));
    field_lifecycle(view,host.script,&memory);
    OK(aster_script_destroy(host.script));host.script=NULL;
    DomWidget message={.kind=UI_ALERT};
    for(unsigned i=0;i<12;++i)CHECK(html_buffer_append(owner,&message.message,"Line one\n",9));
    OK(view_ui_request(view,UI_OPEN,&message));OK(aster_view_render(view,host.target));
    CHECK(view->ui->message_limit>0);
    AsterInput finger={.type=ASTER_POINTER_DOWN,.pointer_type=ASTER_POINTER_TOUCH,.pointer_id=9,.x=60,.y=65};
    bool used=false;OK(view_ui_input(view,&finger,&used));CHECK(used);
    finger.type=ASTER_POINTER_MOVE;finger.y=15;OK(view_ui_input(view,&finger,&used));CHECK(used && message.message_scroll>0);
    OK(view_ui_request(view,UI_REMOVE,&message));html_buffer_free(owner,&message.message);
    DomWidget progress={.kind=UI_PROGRESS,.fraction=.5,.cancellable=true};
    CHECK(html_buffer_append(owner,&progress.message,"Transfer",8));
    memory.fail_at=memory.calls+1;CHECK(view_ui_request(view,UI_OPEN,&progress)==ASTER_NOMEM);memory.fail_at=0;
    CHECK(!view->ui);OK(view_ui_request(view,UI_OPEN,&progress));OK(aster_view_render(view,host.target));
    memcpy(reference,pixels,WIDTH*HEIGHT*4);
    size_t stable=memory.bytes;
    for(unsigned i=0;i<100;++i){OK(aster_view_render(view,host.target));CHECK(memory.bytes==stable);}
    size_t positions=0;
    for(size_t failure=0;failure<=positions;++failure){
        size_t before=memory.calls;
        OK(view_ui_request(view,UI_UPDATE,&progress));
        memory.fail_at=failure?before+failure:0;
        AsterStatus s=aster_view_render(view,host.target);
        bool injected=failure && memory.calls>=memory.fail_at;memory.fail_at=0;
        CHECK(s==ASTER_OK || (injected && s==ASTER_NOMEM));
        if (!failure) {positions=memory.calls-before;CHECK(positions>5 && positions<6000);}
        if(s!=ASTER_OK)OK(aster_view_render(view,host.target));
        CHECK(!memcmp(pixels,reference,WIDTH*HEIGHT*4));
    }
    OK(aster_view_destroy(view));CHECK(progress.done && !progress.accepted);
    html_buffer_free(owner,&progress.message);OK(aster_document_destroy(document));
    CHECK(memory.bytes==mounted);OK(aster_destroy(owner));CHECK(!memory.blocks && !memory.bytes);
    free(pixels);free(reference);
    printf("PASS modal, IME caret, expiry, 100 retained paints and %zu allocation sites\n",positions);
    return 0;
}
