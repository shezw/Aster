/* Aster | Document selection and clipboard default actions | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "editor_commands.h"
#include "edit.h"
#include "live_range.h"

DomEditCommand dom_edit_command_name(const char *name,size_t length)
{
    static const char *const names[]={"","copy","cut","selectall","paste"};
    for(unsigned i=1;i<sizeof(names)/sizeof(*names);++i){
        if(strlen(names[i])!=length)continue;
        size_t j=0;
        while(j<length && html_lower((unsigned char)name[j])==(unsigned char)names[i][j])++j;
        if(j==length)return (DomEditCommand)i;
    }
    return DOM_COMMAND_UNKNOWN;
}

bool dom_edit_command_supported(AsterDocument *d,DomEditCommand command)
{
    if(command==DOM_COMMAND_SELECT_ALL)return d->view || d->script;
    if(!d->view)return false;
    if(command==DOM_COMMAND_PASTE)return d->owner->config.platform.clipboard_read_text!=NULL;
    return (command==DOM_COMMAND_COPY || command==DOM_COMMAND_CUT) && d->owner->config.platform.clipboard_write_text;
}

bool dom_edit_command_enabled(AsterDocument *d,DomEditCommand command)
{
    if(!dom_edit_command_supported(d,command))return false;
    if(command==DOM_COMMAND_SELECT_ALL)return true;
    if(command==DOM_COMMAND_PASTE)return d->clipboard_shortcut==(unsigned)DOM_COMMAND_PASTE;
    return d->clipboard_shortcut==(unsigned)command ||
        dom_transient_activation(d);
}

static AsterNode *body(AsterDocument *d)
{
    for(AsterNode *html=d->root->first;html;html=html->next)
        if(dom_is(html,"html"))for(AsterNode *n=html->first;n;n=n->next)
            if(dom_is(n,"body") || dom_is(n,"frameset"))return n;
    return d->root;
}

static AsterNode *control(AsterDocument *d)
{
    AsterNode *n=d->view_active?d->view_active(d->view):NULL;
    return n && dom_edit_text_field(n) && !dom_control_disabled(n)?n:NULL;
}

static bool can_cut(AsterNode *n)
{
    if(!n || dom_input_type(n)==DOM_INPUT_PASSWORD)return false;
    bool readonly=false;
    (void)aster_node_attribute(n,"readonly",&readonly);
    return !readonly;
}

static AsterStatus dispatch(AsterDocument *d,AsterNode *n,const char *type,DomUIEvent *e,bool *cancelled)
{
    return d->script_ui_event?d->script_ui_event(d->script,n,type,e,cancelled):ASTER_OK;
}

static AsterStatus clipboard(AsterDocument *d,bool cut,bool shortcut)
{
    AsterNode *field=control(d),*target=field;
    if(!target && d->selection){
        target=d->selection->start.node;
        if(target && target->type!=ASTER_NODE_ELEMENT)target=target->parent;
    }
    if(!target)target=body(d);
    AsterStatus st=aster_node_retain(target);
    if(st!=ASTER_OK)return st;
    DomClipboardWrite data={0};
    DomUIEvent event={.kind=DOM_UI_CLIPBOARD,.clipboard=&data,.bubbles=true,.composed=true,
                      .cancelable=true,.script_initiated=!shortcut};
    bool cancelled=false;
    st=dispatch(d,target,cut?"cut":"copy",&event,&cancelled);
    if(st!=ASTER_OK || d->owner->closed)goto done;
    /* Event handlers may replace a field, move focus or change its selection. */
    field=control(d);
    if(!cancelled && field && (!cut || can_cut(field)) && dom_input_type(field)!=DOM_INPUT_PASSWORD){
        AsterStringView value;
        st=dom_edit_get(field,&value);
        if(st==ASTER_OK && field->edit->start!=field->edit->end){
            st=dom_edit_slice(field,field->edit->start,field->edit->end,&data.plain);
            data.supplied=st==ASTER_OK;
        }
    }else if(!cancelled && !cut && !field && d->selection){
        st=dom_range_text(d->selection,&data.plain);
        data.supplied=data.plain.length!=0;
    }
    if(st!=ASTER_OK || !data.supplied)goto done;
    /* DOM ranges can isolate one UTF-16 surrogate. Its WTF-8 encoding and
     * the UTF-8 replacement character both occupy three bytes. */
    for(size_t i=0;i+2<data.plain.length;++i){
        unsigned char *p=(unsigned char *)data.plain.data+i;
        if(p[0]==0xed && (p[1]&0xe0)==0xa0){memcpy(p,"\xef\xbf\xbd",3);i+=2;}
    }
    AsterPlatform *platform=&d->owner->config.platform;
    st=platform->clipboard_write_text(platform->context,html_string(&data.plain),data.plain.length);
    if(st!=ASTER_OK || cancelled || !cut || field!=control(d) || !can_cut(field))goto done;
    st=aster_node_retain(field);
    if(st!=ASTER_OK)goto done;
    DomUIEvent input={.kind=DOM_UI_INPUT,.input_type="deleteByCut",.data_null=true,.bubbles=true,
                      .cancelable=true,.composed=true,.script_initiated=!shortcut};
    st=dispatch(d,field,"beforeinput",&input,&cancelled);
    if(st==ASTER_OK && !d->owner->closed && !cancelled && control(d)==field && can_cut(field)){
        bool changed=false;
        st=dom_edit_user_replace(field,"",0,field->edit->start,field->edit->end,&changed);
        input.cancelable=false;
        if(st==ASTER_OK && changed)st=dispatch(d,field,"input",&input,NULL);
    }
    aster_node_release(field);
done:
    html_buffer_free(d->owner,&data.plain);aster_node_release(target);
    return d->owner->closed?ASTER_CLOSED:st;
}

static bool can_paste(AsterNode *n)
{
    if(!n)return false;
    bool readonly=false;
    (void)aster_node_attribute(n,"readonly",&readonly);
    return !readonly;
}

/* Sanitize host-supplied clipboard bytes into valid NUL-free UTF-8.
 * Invalid byte sequences become U+FFFD; embedded NUL bytes are stripped. */
static AsterStatus sanitize_utf8(Aster *owner,const char *src,size_t length,HtmlBuffer *out)
{
    size_t i=0;
    while(i<length){
        unsigned char c=(unsigned char)src[i];
        if(c==0){++i;continue;}
        if(c<0x80){
            if(!html_buffer_append(owner,out,src+i,1))return ASTER_NOMEM;
            ++i;continue;
        }
        size_t seq=0;unsigned low=0x80,high=0xbf;
        if(c>=0xc2 && c<=0xdf)seq=2;
        else if(c>=0xe0 && c<=0xef){seq=3;if(c==0xe0)low=0xa0;if(c==0xed)high=0x9f;}
        else if(c>=0xf0 && c<=0xf4){seq=4;if(c==0xf0)low=0x90;if(c==0xf4)high=0x8f;}
        bool ok=seq!=0 && i+seq<=length;
        if(ok){
            unsigned d=(unsigned char)src[i+1];
            if(d<low || d>high)ok=false;
            for(size_t k=2;ok && k<seq;++k){
                unsigned x=(unsigned char)src[i+k];
                if(x<0x80 || x>0xbf)ok=false;
            }
        }
        if(ok){
            if(!html_buffer_append(owner,out,src+i,seq))return ASTER_NOMEM;
            i+=seq;
        }else{
            if(!html_buffer_append(owner,out,"\xef\xbf\xbd",3))return ASTER_NOMEM;
            ++i;
        }
    }
    return ASTER_OK;
}

enum { ASTER_CLIPBOARD_MAX_BYTES = 65536 };

static AsterStatus read_host_clipboard(AsterDocument *d,HtmlBuffer *out)
{
    AsterPlatform *platform=&d->owner->config.platform;
    if(!platform->clipboard_read_text)return ASTER_UNSUPPORTED;
    char stack_buf[1024];
    size_t length=0;
    AsterStatus st=platform->clipboard_read_text(platform->context,stack_buf,sizeof(stack_buf),&length);
    if(st==ASTER_OK){
        if(length>sizeof(stack_buf))length=sizeof(stack_buf);
        return sanitize_utf8(d->owner,stack_buf,length,out);
    }
    if(st!=ASTER_LIMIT || !length)return st;
    if(length>ASTER_CLIPBOARD_MAX_BYTES)length=ASTER_CLIPBOARD_MAX_BYTES;
    char *heap_buf=aster_allocate(d->owner,length);
    if(!heap_buf)return ASTER_NOMEM;
    size_t actual=0;
    st=platform->clipboard_read_text(platform->context,heap_buf,length,&actual);
    if(st==ASTER_OK || st==ASTER_LIMIT){
        size_t take=actual<length?actual:length;
        st=sanitize_utf8(d->owner,heap_buf,take,out);
    }
    aster_free(d->owner,heap_buf);
    return st;
}

static AsterStatus paste(AsterDocument *d,bool shortcut)
{
    AsterNode *field=control(d),*target=field;
    if(!target && d->selection){
        target=d->selection->start.node;
        if(target && target->type!=ASTER_NODE_ELEMENT)target=target->parent;
    }
    if(!target)target=body(d);
    AsterStatus st=aster_node_retain(target);
    if(st!=ASTER_OK)return st;
    DomClipboardWrite data={.read_only=true};
    st=read_host_clipboard(d,&data.plain);
    if(st!=ASTER_OK)goto done;
    data.supplied=true;
    DomUIEvent event={.kind=DOM_UI_CLIPBOARD,.clipboard=&data,.bubbles=true,.composed=true,
                      .cancelable=true,.script_initiated=!shortcut};
    bool cancelled=false;
    st=dispatch(d,target,"paste",&event,&cancelled);
    if(st!=ASTER_OK || d->owner->closed || cancelled)goto done;
    field=control(d);
    if(!field || !can_paste(field) || !data.plain.length)goto done;
    st=aster_node_retain(field);
    if(st!=ASTER_OK)goto done;
    AsterStringView text={html_string(&data.plain),data.plain.length};
    DomUIEvent input={.kind=DOM_UI_INPUT,.input_type="insertFromPaste",.data=text,.bubbles=true,
                      .cancelable=true,.composed=true,.script_initiated=!shortcut};
    st=dispatch(d,field,"beforeinput",&input,&cancelled);
    if(st==ASTER_OK && !d->owner->closed && !cancelled && control(d)==field && can_paste(field)){
        AsterStringView existing;
        st=dom_edit_get(field,&existing);
        bool changed=false;
        if(st==ASTER_OK)st=dom_edit_user_replace(field,text.data,text.length,field->edit->start,field->edit->end,&changed);
        input.cancelable=false;
        if(st==ASTER_OK && changed)st=dispatch(d,field,"input",&input,NULL);
    }
    aster_node_release(field);
done:
    html_buffer_free(d->owner,&data.plain);aster_node_release(target);
    return d->owner->closed?ASTER_CLOSED:st;
}

AsterStatus dom_edit_command_run(AsterDocument *d,DomEditCommand command,bool shortcut,bool *performed)
{
    *performed=false;
    if(d->editing_command || !dom_edit_command_supported(d,command))return ASTER_OK;
    if(!shortcut && !dom_edit_command_enabled(d,command))return ASTER_OK;
    d->editing_command=true;
    AsterStatus st;
    if(command==DOM_COMMAND_SELECT_ALL){
        AsterNode *field=control(d);
        if(field)st=dom_edit_user_selection(field,0,UINT32_MAX,1);
        else {
            AsterNode *root=body(d);
            st=dom_selection_points(d,(DomPoint){root,0},(DomPoint){root,dom_point_length(root)});
        }
    }else if(command==DOM_COMMAND_PASTE)st=paste(d,shortcut);
    else st=clipboard(d,command==DOM_COMMAND_CUT,shortcut);
    d->editing_command=false;
    *performed=st==ASTER_OK;
    return st==ASTER_DENIED || st==ASTER_UNSUPPORTED || st==ASTER_IO || st==ASTER_LIMIT?ASTER_OK:st;
}
