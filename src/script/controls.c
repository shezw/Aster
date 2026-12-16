/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "../dom/validation.h"
#include "number.h"
#include <math.h>
#include "controls_bytecode.inc"
typedef enum { CHANGE_SELECTION,SELECT_TEXT,ELEMENT_TOGGLE,DIALOG_CLOSE } ControlEventKind;
struct ScriptControlEvent { ScriptControlEvent *next; AsterScript *script; AsterNode *node; JSValue target; uint64_t timer; ControlEventKind kind; bool old_open,new_open; };
static void free_event(ScriptControlEvent *e)
{
    AsterScript *s=e->script;ScriptControlEvent **p=&s->control_events;while(*p&&*p!=e)p=&(*p)->next;if(*p)*p=e->next;
    JS_FreeValue(s->context,e->target);aster_free(s->owner,e);
}
static void fire_control(Aster *owner,void *opaque)
{
    (void)owner;ScriptControlEvent *e=opaque;AsterScript *s=e->script;AsterNode *n=e->node;ControlEventKind kind=e->kind;bool old=e->old_open,opened=e->new_open;
    /* Remove before dispatch so an author callback can enqueue another event. */
    JSValue hold=JS_DupValue(s->context,e->target);free_event(e);
    if(kind==ELEMENT_TOGGLE){
        DomUIEvent event={.kind=DOM_UI_TOGGLE,.old_url=old?(AsterStringView){"open",4}:(AsterStringView){"closed",6},
                          .new_url=opened?"open":"closed"};
        script_ui_event(s,n,"toggle",&event,NULL);
    }else if(kind==DIALOG_CLOSE)script_native_event(s,n,"close",false);
    else script_native_event(s,n,kind==SELECT_TEXT?"select":"selectionchange",n->type!=ASTER_NODE_DOCUMENT);
    JS_FreeValue(s->context,hold);
}
static AsterStatus queue_control(AsterScript *s,AsterNode *n,ControlEventKind kind,bool opening)
{
    bool old_open=!opening;
    ScriptControlEvent *superseded=NULL;
    for(ScriptControlEvent *e=s->control_events;e;e=e->next){
        if(e->node!=n || e->kind!=kind)continue;
        if(kind==CHANGE_SELECTION)return ASTER_OK;
        if(kind==ELEMENT_TOGGLE){
            old_open=e->old_open;
            superseded=e;break;
        }
    }
    /* Selection state is only script-visible after a wrapper exists. Native
     * editing dispatches focus/input before changing selection. */
    ScriptNode *b=n->binding;if(!b && kind!=ELEMENT_TOGGLE)return ASTER_OK;
    ScriptControlEvent *e=aster_allocate(s->owner,sizeof(*e));if(!e)return ASTER_NOMEM;
    JSValue target=b?JS_DupValue(s->context,b->weak):script_wrap(s,n);
    if(JS_IsException(target)){aster_free(s->owner,e);return ASTER_NOMEM;}
    *e=(ScriptControlEvent){.script=s,.node=n,.target=target,.kind=kind,.old_open=old_open,.new_open=opening,.next=s->control_events};s->control_events=e;
    AsterStatus status=aster_timer_start(s->owner,0,0,fire_control,e,&e->timer);
    if(status!=ASTER_OK)free_event(e);
    else if(superseded){aster_timer_cancel(s->owner,superseded->timer);free_event(superseded);}
    return status;
}
AsterStatus script_toggle_or_close_task(AsterNode *n,bool close,bool opening)
{
    AsterScript *s=n->document->script?n->document->script:n->document->binding_owner;
    if(!s || s->closing || s->owner->closed)return ASTER_OK;
    return queue_control(s,n,close?DIALOG_CLOSE:ELEMENT_TOGGLE,opening);
}
void script_control_selection(AsterNode *n,bool select)
{
    AsterScript *s=n->document->binding_owner;if(!s||s->closing||s->owner->closed)return;
    AsterStatus status=queue_control(s,n,CHANGE_SELECTION,false);if(status==ASTER_OK&&select)status=queue_control(s,n,SELECT_TEXT,false);
    if(status!=ASTER_OK)s->control_error=status;
}
void script_controls_destroy(AsterScript *s)
{while(s->control_events){ScriptControlEvent *e=s->control_events;aster_timer_cancel(s->owner,e->timer);free_event(e);}}
static JSValue control_impl(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;AsterScript *s=script_context(ctx);if(argc<3)return JS_ThrowTypeError(ctx,"Control receiver required");
    AsterNode *n=script_node(ctx,argv[0]);if(!n)return JS_EXCEPTION;int32_t kind,op;
    if(JS_ToInt32(ctx,&kind,argv[1])<0||JS_ToInt32(ctx,&op,argv[2])<0)return JS_EXCEPTION;
    static const char *const kinds[]={"input","textarea",NULL,"form","button","label","progress","fieldset","select","object","output"};
    if(kind<0||(size_t)kind>=sizeof(kinds)/sizeof(*kinds)||(kind==2?n->ns!=ASTER_NS_HTML:!dom_is(n,kinds[kind])))return JS_ThrowTypeError(ctx,"Illegal form control receiver");
    if(s->owner->closed)return script_status(ctx,ASTER_CLOSED);
    if (kind == 6 && op != -1) {
        if (op == 3) {
            int64_t index, count;
            if (argc < 4 || JS_ToInt64(ctx, &index, argv[3]) < 0) return JS_EXCEPTION;
            AsterNode *label = dom_label_at(n, index, &count);
            return index < 0 ? JS_NewInt64(ctx, count) : script_wrap(s, label);
        }
        if (op == 1) {
            double maximum;
            AsterStatus status = dom_progress_maximum(n, &maximum);
            return status == ASTER_OK ? JS_NewFloat64(ctx, maximum) : script_status(ctx, status);
        }
        DomProgress progress;
        AsterStatus status = dom_progress_values(n, &progress);
        if (status != ASTER_OK) return script_status(ctx, status);
        return JS_NewFloat64(ctx, op == 0 ? progress.value : progress.position);
    }
    if(op==31 && argc>=4){
        uint32_t mask;
        if(JS_ToUint32(ctx,&mask,argv[3])<0)return JS_EXCEPTION;
        unsigned flags;
        AsterStatus status=dom_control_flags(n,mask,&flags);
        return status==ASTER_OK?JS_NewUint32(ctx,flags):script_status(ctx,status);
    }
    if(op==32)return JS_NewBool(ctx,dom_control_will_validate(n));
    if(op==33){
        AsterStringView text;
        AsterStatus status=dom_validation_message(n,&text);
        return status==ASTER_OK?JS_NewStringLen(ctx,text.data,text.length):script_status(ctx,status);
    }
    if(op==34 && argc>=4){
        size_t length;
        const char *text=JS_ToCStringLen(ctx,&length,argv[3]);
        if(!text)return JS_EXCEPTION;
        AsterStatus status=dom_control_set_error(n,(AsterStringView){text,length});
        JS_FreeCString(ctx,text);
        return script_status(ctx,status);
    }
    if(op==35 && argc>=4){
        bool valid;
        AsterStatus status=dom_check_validity(n,JS_ToBool(ctx,argv[3]),false,&valid);
        return status==ASTER_OK?JS_NewBool(ctx,valid):script_status(ctx,status);
    }
    if(op==10)return JS_NewBool(ctx,n->checked);
    if(op==11){dom_checked_set(n,argc>3&&JS_ToBool(ctx,argv[3]),true);return JS_UNDEFINED;}
    if(op==12)return JS_NewBool(ctx,n->indeterminate);
    if(op==13){n->indeterminate=argc>3&&JS_ToBool(ctx,argv[3]);dom_changed(n->document);return JS_UNDEFINED;}
    if(op==14){AsterNode *c=dom_is(n,"label")?dom_label_control(n):n;return script_wrap(s,c?c->form_owner:NULL);}
    if(op==15)return script_status(ctx,dom_form_reset(n));
    if(op==28 && kind==3 && argc>=6){
        AsterNode *submitter=NULL;
        if(!JS_IsUndefined(argv[3]) && !JS_IsNull(argv[3])){
            submitter=script_node(ctx,argv[3]);if(!submitter)return JS_EXCEPTION;
            if(!dom_submit_button(submitter))return JS_ThrowTypeError(ctx,"Expected a submit button");
            if(submitter->form_owner!=n)return script_dom_error(ctx,"NotFoundError","Submitter is owned by another form");
            if(argc>=7 && !JS_IsUndefined(argv[6]) && dom_is(submitter,"input") &&
               dom_input_type(submitter)==DOM_INPUT_IMAGE && n->document->view_image_position){
                double x,y;
                if(!script_mouse_point(ctx,argv[6],&x,&y))return JS_EXCEPTION;
                AsterStatus st=n->document->view_image_position(n->document->view,submitter,x,y,&x,&y);
                if(st!=ASTER_OK)return script_status(ctx,st);
                if(!submitter->edit){
                    submitter->edit=aster_allocate(n->document->owner,sizeof(*submitter->edit));
                    if(!submitter->edit)return JS_ThrowOutOfMemory(ctx);
                    *submitter->edit=(struct DomEdit){0};
                }
                submitter->edit->image_position[0]=(uint32_t)fmin(UINT32_MAX,fmax(0,x));
                submitter->edit->image_position[1]=(uint32_t)fmin(UINT32_MAX,fmax(0,y));
            }
        }
        return script_status(ctx,dom_form_submit(n,submitter,JS_ToBool(ctx,argv[4]),JS_ToBool(ctx,argv[5])));
    }
    if(op==29 && kind==2 && argc>=4)return script_status(ctx,dom_follow_link(n,JS_ToBool(ctx,argv[3])));
    if(op==30 && kind==2)return script_status(ctx,dom_details_activate(n));
    if(op==16)return JS_NewUint32(ctx,dom_activation_kind(n));
    if(op==17)return script_wrap(s,dom_radio_checked(n));
    if(op==18){AsterNode *other=argc>3&&!JS_IsNull(argv[3])?script_node(ctx,argv[3]):NULL;return JS_NewBool(ctx,dom_radio_group(n,other));}
    if(op==19)return JS_NewBool(ctx,dom_control_disabled(n));
    if(op==20)return JS_UNDEFINED;
    if(op==21)return script_wrap(s,dom_label_control(n));
    if(op==22){return JS_NewBool(ctx,dom_tree_root(n,true)==n->document->root);}
    if(op==40){return script_wrap(s,dom_popover_target_get(n,true));}
    if(op==41){
        AsterNode *target=argc>3 && !JS_IsNull(argv[3]) && !JS_IsUndefined(argv[3]) ? script_node(ctx,argv[3]) : NULL;
        if(argc>3 && !JS_IsNull(argv[3]) && !JS_IsUndefined(argv[3]) && !target)return JS_EXCEPTION;
        if(target && target->type!=ASTER_NODE_ELEMENT)return JS_ThrowTypeError(ctx,"Expected an Element or null");
        return script_status(ctx,dom_popover_target_set(n,target));
    }
    if(op==23)return JS_NewString(ctx,dom_button_type(n));
    if(op==24)return script_status(ctx,n->document->view_focus?n->document->view_focus(n->document->view,n,false,-1):ASTER_OK);
    if(op==39)return script_status(ctx,dom_picker_if_applicable(n,s->document));
    if(op==38){
        AsterStatus status=dom_show_picker(n,s->document);
        if(status==ASTER_INVALID)return script_dom_error(ctx,"InvalidStateError","The control is not mutable");
        if(status==ASTER_DENIED)return script_dom_error(ctx,"NotAllowedError","User activation required");
        if(status==ASTER_UNSUPPORTED)return script_dom_error(ctx,"NotSupportedError","Select is not rendered");
        return script_status(ctx,status);
    }
    if(op==36 || op==37){
        DomInputType type=dom_input_type(n);
        double value;
        if(op==36){
            AsterStatus status=dom_temporal_get(n,type,true,&value);
            if(status==ASTER_UNSUPPORTED || (status==ASTER_OK && isnan(value)))return JS_NULL;
            return status==ASTER_OK?JS_NewDate(ctx,value):script_status(ctx,status);
        }
        if(argc<5)return JS_ThrowTypeError(ctx,"Missing date binding");
        bool clear=JS_IsNull(argv[3]) || JS_IsUndefined(argv[3]);
        /* Web IDL converts object? before the HTML setter runs. The HTML
         * applicability check precedes the internal Date brand check. */
        if(!clear && !JS_IsObject(argv[3]))return JS_ThrowTypeError(ctx,"Date object required");
        if(type<DOM_INPUT_DATE || type>DOM_INPUT_TIME)
            return script_dom_error(ctx,"InvalidStateError","Date does not apply");
        value=NAN;
        if(!clear){
            JSValue stamp=JS_Call(ctx,argv[4],argv[3],0,NULL);
            if(JS_IsException(stamp))return stamp;
            int result=JS_ToFloat64(ctx,&value,stamp);
            JS_FreeValue(ctx,stamp);
            if(result<0)return JS_EXCEPTION;
        }
        return script_status(ctx,dom_temporal_set(n,type,true,value));
    }
    if(op==25){double value;AsterStatus status=dom_number_get(n,&value);return status==ASTER_OK||status==ASTER_UNSUPPORTED?JS_NewFloat64(ctx,value):script_status(ctx,status);}
    if(op==26||op==27){
        AsterStatus status;
        if(op==26){double value;if(argc<4||JS_ToFloat64(ctx,&value,argv[3])<0)return JS_EXCEPTION;if(isinf(value))return JS_ThrowTypeError(ctx,"Infinite valueAsNumber");status=dom_number_set(n,value);}
        else {int32_t count;if(argc<5||JS_ToInt32(ctx,&count,argv[3])<0)return JS_EXCEPTION;status=dom_number_step(n,count,JS_ToBool(ctx,argv[4]));}
        return status==ASTER_UNSUPPORTED?script_dom_error(ctx,"InvalidStateError","Numeric operation does not apply"):script_status(ctx,status);
    }
    if(op==-1)return JS_UNDEFINED;if(op==0)return JS_NewString(ctx,dom_input_type_name(dom_input_type(n)));
    if(op==5&&!dom_edit_selectable(n))return JS_NULL;
    if(op==30){
        if(!dom_edit_text_field(n))return JS_UNDEFINED;
        return script_status(ctx,dom_edit_selection(n,0,UINT32_MAX,0,NULL));
    }
    if(op==6||op==7){
        if(!dom_edit_selectable(n))return script_dom_error(ctx,"InvalidStateError","This input type has no text selection API");
        uint32_t start,end,direction;int base=op==7?4:3;
        if(argc<base+3||JS_ToUint32(ctx,&start,argv[base])<0||JS_ToUint32(ctx,&end,argv[base+1])<0||JS_ToUint32(ctx,&direction,argv[base+2])<0)return JS_EXCEPTION;
        bool changed=false;AsterStatus status;
        if(op==6)status=dom_edit_selection(n,start,end,direction,&changed);
        else {size_t length;const char *text=JS_ToCStringLen(ctx,&length,argv[3]);if(!text)return JS_EXCEPTION;
            status=dom_edit_replace(n,text,length,start,end,direction,&changed);JS_FreeCString(ctx,text);
            if(status==ASTER_INVALID)return script_dom_error(ctx,"IndexSizeError","The start exceeds the end of the replacement range");}
        return status==ASTER_OK?JS_NewBool(ctx,changed):script_status(ctx,status);
    }
    if(op==3){HtmlBuffer b={0};AsterStatus status=dom_edit_default(n,&b);JSValue result=status==ASTER_OK?JS_NewStringLen(ctx,html_string(&b),b.length):script_status(ctx,status);html_buffer_free(s->owner,&b);return result;}
    if(op==2||op==4){
        if(argc<4)return JS_ThrowTypeError(ctx,"Control value required");size_t length;const char *text=JS_ToCStringLen(ctx,&length,argv[3]);if(!text)return JS_EXCEPTION;AsterStatus status;
        if(op==2)status=dom_edit_set(n,text,length);
        else if(!kind)status=dom_attribute(n,ASTER_NS_NONE,NULL,"value",text,length);
        else {AsterNode *child=length?dom_new(n->document,ASTER_NODE_TEXT,ASTER_NS_NONE,NULL,text,length):NULL;status=length&&!child?ASTER_NOMEM:ASTER_OK;
            if(status==ASTER_OK){while(n->first)dom_unlink(n->first);if(child)dom_insert(n,child,NULL);status=script_sync(s);}}
        JS_FreeCString(ctx,text);if(status==ASTER_INVALID&&op==2)return script_dom_error(ctx,"InvalidStateError","A file input value can only be cleared");return script_status(ctx,status);
    }
    AsterStringView v;AsterStatus status=dom_edit_get(n,&v);if(status!=ASTER_OK)return script_status(ctx,status);
    if(op==9){n->edit->dirty=true;return JS_UNDEFINED;}
    if(op==1)return JS_NewStringLen(ctx,v.data,v.length);
    if(op==8)return JS_NewUint32(ctx,dom_string_units(v.data,v.length));
    if(op==5){JSValue result=JS_NewArray(ctx);if(JS_IsException(result))return result;struct DomEdit *e=n->edit;
        if(JS_SetPropertyUint32(ctx,result,0,JS_NewUint32(ctx,e->start))<0||JS_SetPropertyUint32(ctx,result,1,JS_NewUint32(ctx,e->end))<0||JS_SetPropertyUint32(ctx,result,2,JS_NewUint32(ctx,e->direction))<0){JS_FreeValue(ctx,result);return JS_EXCEPTION;}return result;}
    return JS_ThrowTypeError(ctx,"Unknown control operation");
}
static JSValue control(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    JSValue result=control_impl(ctx,self,argc,argv);AsterScript *s=script_context(ctx);
    if(s->control_error!=ASTER_OK&&!JS_IsException(result)){AsterStatus error=s->control_error;s->control_error=ASTER_OK;JS_FreeValue(ctx,result);return script_status(ctx,error);}
    return result;
}
int script_controls_init(AsterScript *s, JSValueConst node_state)
{
    JSContext *ctx=s->context;JSValue init=script_eval_builtin(ctx,controls_bytecode,sizeof(controls_bytecode));
    JSValue args[]={JS_NewCFunction(ctx,control,"control",3),JS_DupValue(ctx,s->helpers),node_state};
    JSValue result=JS_EXCEPTION;if(!JS_IsException(init)&&!JS_IsException(args[0])&&!JS_IsException(args[1]))result=JS_Call(ctx,init,JS_UNDEFINED,3,args);
    int error=JS_IsException(result)?-1:0;JS_FreeValue(ctx,result);JS_FreeValue(ctx,init);JS_FreeValue(ctx,args[0]);JS_FreeValue(ctx,args[1]);return error;
}
