/* Aster | A S T E R | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "edit.h"
#include "select.h"
#include "validation.h"
#include <stdio.h>
#include <inttypes.h>

void aster_document_set_navigation_handler(AsterDocument *d,AsterNavigationRequested handler,void *context)
{
    if(d){d->navigation=handler;d->navigation_context=context;}
}

static bool attribute(AsterNode *n,const char *name)
{
    bool present=false;
    dom_control_attr(n,name,&present);
    return present;
}
static bool keyword(AsterStringView value,const char *text)
{
    if(value.length!=strlen(text))return false;
    for(size_t i=0;i<value.length;++i)if(html_lower((unsigned char)value.data[i])!=(unsigned char)text[i])return false;
    return true;
}
bool dom_in_datalist(AsterNode *n)
{
    for(AsterNode *p=n->parent;p;p=p->parent)if(dom_is(p,"datalist"))return true;
    return false;
}
static bool connected(AsterNode *n,AsterDocument *d)
{
    while(n){
        if(n==d->root)return !d->inert_template && !d->script_created;
        n=n->parent?n->parent:dom_shadow_host(n);
    }
    return false;
}

/* Normalize line endings and replace unpaired UTF-16 surrogates while writing
 * x-www-form-urlencoded UTF-8. DOM strings use canonical WTF-8. */
static bool encode(Aster *owner,HtmlBuffer *out,AsterStringView value)
{
    static const char hex[]="0123456789ABCDEF";
    for(size_t i=0;i<value.length;++i){
        unsigned char c=(unsigned char)value.data[i];
        if(c=='\r'||c=='\n'){
            if(c=='\r' && i+1<value.length && value.data[i+1]=='\n')++i;
            if(!html_buffer_append(owner,out,"%0D%0A",6))return false;
        }else if(c==0xed && value.length-i>=3 && ((unsigned char)value.data[i+1]&0xe0)==0xa0){
            if(!html_buffer_append(owner,out,"%EF%BF%BD",9))return false;
            i+=2;
        }else if(c==' ' || html_digit(c)||html_alpha(c)||c=='*'||c=='-'||c=='.'||c=='_'){
            char literal=c==' '?'+':(char)c;
            if(!html_buffer_append(owner,out,&literal,1))return false;
        }else{
            char escaped[]={'%',hex[c>>4],hex[c&15]};
            if(!html_buffer_append(owner,out,escaped,3))return false;
        }
    }
    return true;
}
typedef struct {Aster *owner;HtmlBuffer *fields;} QueryWriter;
static AsterStatus pair(void *ctx,AsterStringView name,AsterStringView value,bool file)
{
    QueryWriter *writer=ctx;Aster *a=writer->owner;HtmlBuffer *out=writer->fields;
    (void)file;
    if(out->length && !html_buffer_append(a,out,"&",1))return ASTER_NOMEM;
    return encode(a,out,name) && html_buffer_append(a,out,"=",1) && encode(a,out,value)?ASTER_OK:ASTER_NOMEM;
}
static AsterStatus append_control(AsterNode *n,AsterNode *submitter,DomFormEntry write,void *ctx)
{
    Aster *a=n->document->owner;
    if(dom_control_disabled(n)||dom_in_datalist(n))return ASTER_OK;
    AsterStringView name=dom_control_attr(n,"name",NULL),value;
    if(dom_is(n,"input") && dom_input_type(n)==DOM_INPUT_IMAGE && n==submitter){
        for(unsigned i=0;i<2;++i){
            HtmlBuffer field={0};const char *axis=i?"y":"x";
            bool ok=(!name.length || (html_buffer_append(a,&field,name.data,name.length) && html_buffer_append(a,&field,".",1))) &&
                html_buffer_append(a,&field,axis,1);
            char number[11];
            int len=snprintf(number,sizeof(number),"%" PRIu32,n->edit?n->edit->image_position[i]:0);
            AsterStatus st=ok?write(ctx,(AsterStringView){html_string(&field),field.length},
                                    (AsterStringView){number,(size_t)len},false):ASTER_NOMEM;
            html_buffer_free(a,&field);if(st!=ASTER_OK)return st;
        }
        return ASTER_OK;
    }
    if(!name.length)return ASTER_OK;
    if(dom_is(n,"select")){
        for(AsterNode *option=dom_select_next(n,NULL);option;option=dom_select_next(n,option)){
            if(!option->selected || dom_control_disabled(option))continue;
            HtmlBuffer text={0};
            AsterStatus status=dom_option_string(option,1,&text);
            if(status==ASTER_OK)status=write(ctx,name,(AsterStringView){html_string(&text),text.length},false);
            html_buffer_free(a,&text);
            if(status!=ASTER_OK)return status;
        }
        return ASTER_OK;
    }
    if(dom_is(n,"button")){
        if(n!=submitter)return ASTER_OK;
        value=dom_control_attr(n,"value",NULL);
    }else if(dom_name_in(n,"input textarea")){
        DomInputType type=dom_input_type(n);
        if(type==DOM_INPUT_RESET||type==DOM_INPUT_BUTTON||type==DOM_INPUT_IMAGE||
           (type==DOM_INPUT_SUBMIT && n!=submitter)||
           ((type==DOM_INPUT_CHECKBOX||type==DOM_INPUT_RADIO)&&!n->checked))return ASTER_OK;
        if(type==DOM_INPUT_FILE)return write(ctx,name,(AsterStringView){"",0},true);
        if(type==DOM_INPUT_HIDDEN && keyword(name,"_charset_"))value=(AsterStringView){"UTF-8",5};
        else{
            AsterStatus status=dom_edit_get(n,&value);
            if(status!=ASTER_OK)return status;
        }
    }else return ASTER_OK;
    AsterStatus status=write(ctx,name,value,false);
    AsterStringView dirname=dom_control_attr(n,"dirname",NULL);
    if(status==ASTER_OK && dirname.length && dom_name_in(n,"input textarea")){
        const char *dir="ltr";
        for(AsterNode *ancestor=n;ancestor;ancestor=ancestor->parent){
            AsterStringView attr=dom_control_attr(ancestor,"dir",NULL);
            if(keyword(attr,"rtl")){dir="rtl";break;}
            if(keyword(attr,"ltr"))break;
        }
        status=write(ctx,dirname,(AsterStringView){dir,3},false);
    }
    return status;
}
AsterStatus dom_form_entries(AsterNode *form,AsterNode *submitter,DomFormEntry write,void *ctx)
{
    for(AsterNode *n=NULL;(n=dom_form_next_control(form,n));){
        AsterStatus status=append_control(n,submitter,write,ctx);
        if(status!=ASTER_OK)return status;
    }
    return ASTER_OK;
}
static AsterStringView effective(AsterNode *form,AsterNode *button,const char *name,const char *override)
{
    if(button){
        bool present;
        AsterStringView value=dom_control_attr(button,override,&present);
        if(present)return value;
    }
    return dom_control_attr(form,name,NULL);
}

static AsterStatus request_get(AsterNode *form,AsterNode *button)
{
    AsterDocument *d=form->document;
    AsterStringView method=effective(form,button,"method","formmethod");
    if(keyword(method,"dialog")){
        for(AsterNode *n=form->parent;n;n=n->parent)if(dom_is(n,"dialog")){
            AsterStringView value=button?dom_control_attr(button,"value",NULL):(AsterStringView){0};
            HtmlBuffer copy={0};
            if(value.length && !html_buffer_append(d->owner,&copy,value.data,value.length))return ASTER_NOMEM;
            AsterStringView result={html_string(&copy),copy.length};
            AsterStatus status=dom_dialog_close(n,button?&result:NULL,false);
            html_buffer_free(d->owner,&copy);return status;
        }
        return ASTER_OK;
    }
    if(!d->navigation && !d->navigation_host.open
#if ENABLE_IFRAME
       && !d->iframes && !d->host_iframe
#endif
    )return ASTER_OK;
    bool specified=false;
    AsterStringView target={0};
    if(button)target=dom_control_attr(button,"formtarget",&specified);
    if(!specified)target=dom_control_attr(form,"target",&specified);
    target=dom_navigation_target(d,specified?target:(AsterStringView){0});
    if(keyword(method,"post"))return ASTER_UNSUPPORTED;
    AsterStringView action=effective(form,button,"action","formaction");
    if(memchr(action.data,0,action.length))return ASTER_INVALID;
    const char *source=dom_resource_path(d),*reference=action.length?action.data:"";
    HtmlBuffer base_buf={0};
    AsterStatus status=ASTER_OK;
    if(d->base_element || d->clone_base){
        status=dom_address_base(d,&base_buf);
        if(status==ASTER_OK)source=html_string(&base_buf);
    }
    char *canonical=NULL;
    bool remote=false;
    if(status==ASTER_OK)status=aster_resource_resolve(d->owner,*source?source:NULL,reference,&canonical,&remote);
    html_buffer_free(d->owner,&base_buf);
    HtmlBuffer fields={0},url={0};
    QueryWriter writer={d->owner,&fields};
    if(status==ASTER_OK)status=dom_form_entries(form,button,pair,&writer);
    if(status==ASTER_OK){
        const char *fragment=strchr(reference,'#');
        size_t base=strcspn(canonical,"?#");
        if(!html_buffer_append(d->owner,&url,canonical,base)||!html_buffer_append(d->owner,&url,"?",1)||
           !html_buffer_append(d->owner,&url,html_string(&fields),fields.length)||
           (fragment&&!html_buffer_append(d->owner,&url,fragment,strlen(fragment))))status=ASTER_NOMEM;
    }
    if(status==ASTER_OK){
        status=dom_request_navigation(d,html_string(&url),remote,target,form);
    }
    aster_free(d->owner,canonical);html_buffer_free(d->owner,&fields);html_buffer_free(d->owner,&url);
    return status;
}

AsterStatus dom_form_submit(AsterNode *form,AsterNode *button,bool direct,bool checkpoints)
{
    AsterDocument *d=form->document;
    if(!connected(form,d)||(!direct&&form->firing_submission))return ASTER_OK;
    if(direct)return request_get(form,NULL);
    AsterStatus status=aster_node_retain(form);
    if(status!=ASTER_OK)return status;
    if(button){
        status=aster_node_retain(button);
        if(status!=ASTER_OK){aster_node_release(form);return status;}
    }
    bool valid=true,cancelled=false,interacted=false;
    for(AsterNode *n=NULL;(n=dom_form_next_control(form,n));){
        if((dom_is(n,"input") || dom_is(n,"textarea") || dom_is(n,"select")) && !n->user_interacted){
            n->user_interacted=true;
            interacted=true;
        }
    }
    if(interacted)dom_changed(d);
    form->firing_submission=true;
    if(!attribute(form,"novalidate")&&!(button&&attribute(button,"formnovalidate")))
        status=dom_check_validity(form,true,checkpoints,&valid);
    if(status==ASTER_OK && valid && d->script_ui_event){
        DomUIEvent event={.kind=DOM_UI_SUBMIT,.related=button,.bubbles=true,.cancelable=true,.script_initiated=!checkpoints};
        status=d->script_ui_event(d->script,form,"submit",&event,&cancelled);
    }
    form->firing_submission=false;
    if(status==ASTER_OK && valid && !cancelled && connected(form,d))status=request_get(form,button);
    aster_node_release(button);aster_node_release(form);
    return status;
}
AsterStatus dom_form_implicit(AsterNode *form)
{
    unsigned blocking=0;
    for(AsterNode *n=NULL;(n=dom_form_next_control(form,n));){
        if(!dom_is(n,"input"))continue;
        DomInputType type=dom_input_type(n);
        if((type<=DOM_INPUT_EMAIL||type==DOM_INPUT_NUMBER||(type>=DOM_INPUT_DATE&&type<=DOM_INPUT_DATETIME))
           && ++blocking>1)return ASTER_OK;
    }
    return dom_form_submit(form,NULL,false,true);
}
