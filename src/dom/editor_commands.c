/* Aster | Document selection and clipboard default actions | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "editor_commands.h"
#include "edit.h"
#include "live_range.h"

DomEditCommand dom_edit_command_name(const char *name,size_t length)
{
    static const char *const names[]={"","copy","cut","selectall"};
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
    return (command==DOM_COMMAND_COPY || command==DOM_COMMAND_CUT) && d->owner->config.platform.clipboard_write_text;
}

bool dom_edit_command_enabled(AsterDocument *d,DomEditCommand command)
{
    if(!dom_edit_command_supported(d,command))return false;
    if(command==DOM_COMMAND_SELECT_ALL)return true;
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
    }else st=clipboard(d,command==DOM_COMMAND_CUT,shortcut);
    d->editing_command=false;
    *performed=st==ASTER_OK;
    return st==ASTER_DENIED || st==ASTER_UNSUPPORTED || st==ASTER_IO?ASTER_OK:st;
}
