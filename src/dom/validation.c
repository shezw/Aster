/* Aster | Constraint state, messages and invalid-event delivery | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "validation.h"
#include <math.h>
#include "named.h"
#include "number.h"
#include "select.h"
#include "../resource/web_url.h"

static bool has(AsterNode *n,const char *name)
{
    bool present;
    dom_control_attr(n,name,&present);
    return present;
}
/* One form owner and tree are fixed by dom_form_next_control. Store borrowed
 * nonempty names until invalid-event dispatch, before any script can mutate them. */
typedef struct {
    AsterStringView name;
    uint32_t hash;
    bool selected;
} RadioGroup;
typedef struct {
    RadioGroup *slots;
    size_t capacity,count;
    bool collected;
} RadioGroups;

static RadioGroup *radio_slot(RadioGroups *groups,AsterStringView name,uint32_t hash)
{
    size_t i=hash&(groups->capacity-1);
    for(;;){
        RadioGroup *slot=&groups->slots[i];
        if(!slot->name.length || (slot->hash==hash && slot->name.length==name.length &&
           !memcmp(slot->name.data,name.data,name.length)))return slot;
        i=(i+1)&(groups->capacity-1);
    }
}

static AsterStatus collect_radio_groups(AsterNode *form,RadioGroups *groups)
{
    Aster *owner=form->document->owner;
    for(AsterNode *n=NULL;(n=dom_form_next_control(form,n));){
        if((!n->checked && !has(n,"required")) || !dom_is(n,"input") ||
           dom_input_type(n)!=DOM_INPUT_RADIO)continue;
        AsterStringView name=dom_control_attr(n,"name",NULL);
        if(!name.length)continue;
        uint32_t hash=dom_name_hash(name);
        RadioGroup *slot=groups->capacity?radio_slot(groups,name,hash):NULL;
        if(slot && slot->name.length){slot->selected|=n->checked;continue;}
        if(groups->count>=groups->capacity/2){
            size_t cap=groups->capacity?groups->capacity*2:8;
            if(cap<groups->capacity || cap>SIZE_MAX/sizeof(*slot))return ASTER_LIMIT;
            RadioGroup *slots=aster_allocate(owner,cap*sizeof(*slots));
            if(!slots)return ASTER_NOMEM;
            memset(slots,0,cap*sizeof(*slots));
            RadioGroups old=*groups;
            groups->slots=slots;groups->capacity=cap;
            for(size_t i=0;i<old.capacity;++i){
                RadioGroup entry=old.slots[i];
                if(entry.name.length)*radio_slot(groups,entry.name,entry.hash)=entry;
            }
            aster_free(owner,old.slots);
            slot=radio_slot(groups,name,hash);
        }
        /* A name is recorded only if required or selected. For a recorded
         * group, no selection therefore implies at least one required member. */
        *slot=(RadioGroup){name,hash,n->checked};++groups->count;
    }
    groups->collected=true;
    return ASTER_OK;
}

bool dom_control_will_validate(AsterNode *n)
{
    if(dom_control_disabled(n) || dom_in_datalist(n))return false;
    if(dom_is(n,"input")){
        DomInputType type=dom_input_type(n);
        return type!=DOM_INPUT_HIDDEN && type!=DOM_INPUT_RESET && type!=DOM_INPUT_BUTTON && !has(n,"readonly");
    }
    if(dom_is(n,"button"))return dom_submit_button(n);
    return dom_is(n,"select") || (dom_is(n,"textarea") && !has(n,"readonly"));
}
static AsterStatus value_missing(AsterNode *n,RadioGroups *groups,bool *missing)
{
    *missing=false;
    bool required=has(n,"required");
    bool input=dom_is(n,"input");
    DomInputType type=input?dom_input_type(n):DOM_INPUT_TEXTAREA;
    bool radio=type==DOM_INPUT_RADIO;
    if(!required && !radio)return ASTER_OK;
    if(radio){
        AsterStringView name=dom_control_attr(n,"name",NULL);
        if(n->checked || !name.length)return ASTER_OK;
        if(!groups){*missing=dom_radio_value_missing(n);return ASTER_OK;}
        if(!groups->collected){
            AsterStatus status=collect_radio_groups(n->form_owner,groups);
            if(status!=ASTER_OK)return status;
        }
        if(groups->count){
            RadioGroup *slot=radio_slot(groups,name,dom_name_hash(name));
            *missing=slot->name.length && !slot->selected;
        }
        return ASTER_OK;
    }
    if(dom_is(n,"select")){
        AsterNode *option=dom_select_item(n,0);
        int32_t index=dom_select_index(n);
        if(index<0){*missing=true;return ASTER_OK;}
        if(index==0&&option&&option->parent==n&&!dom_select_multiple(n)&&dom_select_size(n,true)==1){
            HtmlBuffer value={0};AsterStatus status=dom_option_string(option,1,&value);
            *missing=!value.length;html_buffer_free(n->document->owner,&value);return status;
        }
        return ASTER_OK;
    }
    if(!input && !dom_is(n,"textarea"))return ASTER_OK;
    if(type==DOM_INPUT_CHECKBOX){*missing=!n->checked;return ASTER_OK;}
    if(type==DOM_INPUT_FILE){*missing=true;return ASTER_OK;} /* File inputs currently have an empty selection. */
    if(type==DOM_INPUT_HIDDEN||type==DOM_INPUT_SUBMIT||type==DOM_INPUT_IMAGE||type==DOM_INPUT_RESET||
       type==DOM_INPUT_BUTTON||type==DOM_INPUT_RANGE||type==DOM_INPUT_COLOR||has(n,"readonly")||dom_control_disabled(n))return ASTER_OK;
    AsterStringView value;
    AsterStatus status=dom_edit_get(n,&value);
    if(status==ASTER_OK)*missing=!value.length;
    return status;
}
bool dom_form_control_name(const char *name)
{
    switch (*name) {
    case 'b': return !strcmp(name,"button");
    case 'f': return !strcmp(name,"fieldset");
    case 'i': return !strcmp(name,"input");
    case 'o': return !strcmp(name,"object") || !strcmp(name,"output");
    case 's': return !strcmp(name,"select");
    case 't': return !strcmp(name,"textarea");
    default: return false;
    }
}

typedef struct DomCustomError { size_t length; char text[]; } DomCustomError;

AsterStatus dom_control_set_error(AsterNode *n,AsterStringView text)
{
    DomFormControl *control=(DomFormControl *)n;
    if(!text.length && !control->error)return ASTER_OK;
    DomCustomError *next=NULL;
    if(text.length){
        if(text.length>SIZE_MAX-sizeof(*next)-1)return ASTER_LIMIT;
        next=aster_allocate(n->document->owner,sizeof(*next)+text.length+1);
        if(!next)return ASTER_NOMEM;
        size_t end=0;
        for(size_t i=0;i<text.length;++i){
            char c=text.data[i];
            if(c=='\r'){
                c='\n';
                if(i+1<text.length && text.data[i+1]=='\n')++i;
            }
            next->text[end++]=c;
        }
        next->length=end;next->text[end]=0;
    }
    aster_free(n->document->owner,control->error);
    control->error=next;
    dom_changed(n->document);
    return ASTER_OK;
}

static bool valid_email(const char *s,size_t size)
{
    size_t i=0;
    for(;i<size && s[i]!='@';++i){
        unsigned char c=(unsigned char)s[i];
        if(!html_alpha(c) && !html_digit(c) && (!c || !strchr(".!#$%&'*+-/=?^_`{|}~",c)))return false;
    }
    if(!i || i==size)return false;
    ++i;
    for(;;){
        size_t start=i;
        while(i<size && s[i]!='.'){
            unsigned char c=(unsigned char)s[i++];
            if(!html_alpha(c) && !html_digit(c) && c!='-')return false;
        }
        if(i==start || i-start>63 || s[start]=='-' || s[i-1]=='-')return false;
        if(i==size)return true;
        ++i;
    }
}

static bool email_list(AsterStringView value,bool multiple)
{
    if(!multiple)return valid_email(value.data,value.length);
    size_t start=0;
    for(size_t i=0;i<=value.length;++i){
        if(i!=value.length && value.data[i]!=',')continue;
        if(!valid_email(value.data+start,i-start))return false;
        start=i+1;
    }
    return true;
}

static AsterStatus control_flags(AsterNode *n,RadioGroups *groups,unsigned mask,unsigned *result)
{
    unsigned flags=0;
    *result=0;
    if((mask&DOM_CUSTOM_ERROR) && ((DomFormControl *)n)->error)flags|=DOM_CUSTOM_ERROR;
    if(mask&DOM_MISSING){
        bool missing=false;
        AsterStatus status=value_missing(n,groups,&missing);
        if(status!=ASTER_OK)return status;
        if(missing)flags|=DOM_MISSING;
    }
    if(dom_is(n,"input")){
        DomInputType type=dom_input_type(n);
        if((mask&DOM_BAD_INPUT) && type==DOM_INPUT_NUMBER && n->edit && n->edit->number_draft && !n->edit->value.length)
            flags|=DOM_BAD_INPUT;
        if((mask&DOM_PATTERN_MISMATCH) && type<=DOM_INPUT_EMAIL){
            AsterStatus status=dom_pattern_flags(n,type==DOM_INPUT_EMAIL && has(n,"multiple"),&flags);
            if(status!=ASTER_OK)return status;
        }
        if((mask&DOM_TYPE_MISMATCH) && (type==DOM_INPUT_URL || type==DOM_INPUT_EMAIL)){
            AsterStringView value;
            AsterStatus status=dom_edit_get(n,&value);
            if(status!=ASTER_OK)return status;
            if(value.length && type==DOM_INPUT_URL){
                WebUrl url={0};
                status=web_url_parse(n->document->owner,value.data,value.length,NULL,&url);
                if(status==ASTER_INVALID)flags|=DOM_TYPE_MISMATCH;
                else if(status!=ASTER_OK)return status;
                else web_url_free(n->document->owner,&url);
            }else if(value.length && !email_list(value,has(n,"multiple")))flags|=DOM_TYPE_MISMATCH;
        }
        if((mask&(DOM_UNDERFLOW|DOM_OVERFLOW|DOM_STEP_MISMATCH)) &&
           type>=DOM_INPUT_DATE && type<=DOM_INPUT_DATETIME){
            AsterStatus status=dom_temporal_flags(n,type,mask,&flags);
            if(status!=ASTER_OK)return status;
        }
        if((mask&(DOM_UNDERFLOW|DOM_OVERFLOW|DOM_STEP_MISMATCH)) &&
           (type==DOM_INPUT_RANGE || type==DOM_INPUT_NUMBER)){
            double value;
            AsterStatus status=dom_number_get(n,&value);
            if(status!=ASTER_OK)return status;
            if(isfinite(value)){
                DomNumberConstraints c;
                status=dom_number_constraints(n,&c);
                if(status!=ASTER_OK)return status;
                if(c.has_min && value<c.minimum)flags|=DOM_UNDERFLOW;
                if(c.has_max && value>c.maximum)flags|=DOM_OVERFLOW;
                if((mask&DOM_STEP_MISMATCH) && !dom_number_on_step(value,&c,true))flags|=DOM_STEP_MISMATCH;
            }
        }
    }
    *result=flags&mask;
    return ASTER_OK;
}

AsterStatus dom_control_flags(AsterNode *n,unsigned mask,unsigned *flags)
{return control_flags(n,NULL,mask,flags);}

/* HTML distinguishes form ownership from fieldset ancestry. Selector matching
 * inspects the constraints without firing invalid, showing feedback or focusing. */
static AsterStatus validity_of(AsterNode *node,bool form,bool fieldset,DomValidity *out)
{
    *out=DOM_VALIDITY_NONE;
    if(!form && !fieldset){
        if(!dom_control_will_validate(node))return ASTER_OK;
        unsigned flags;
        AsterStatus status=control_flags(node,NULL,DOM_ALL_CONSTRAINTS,&flags);
        if(status==ASTER_OK)*out=flags?DOM_VALIDITY_INVALID:DOM_VALIDITY_VALID;
        return status;
    }

    RadioGroups groups={0};
    AsterStatus status=ASTER_OK;
    DomValidity result=DOM_VALIDITY_VALID;
    for(AsterNode *c=form?dom_form_next_control(node,NULL):node->first;c;
        c=form?dom_form_next_control(node,c):dom_subtree_next(c,node)){
        if(!dom_form_associated(c) || !dom_control_will_validate(c))continue;
        unsigned flags;
        status=control_flags(c,form?&groups:NULL,DOM_ALL_CONSTRAINTS,&flags);
        if(status!=ASTER_OK)break;
        if(flags){result=DOM_VALIDITY_INVALID;break;}
    }
    aster_free(node->document->owner,groups.slots);
    if(status==ASTER_OK)*out=result;
    return status;
}

AsterStatus dom_selector_validity(AsterNode *node,DomValidityMemo *memo,DomValidity *out)
{
    *out=DOM_VALIDITY_NONE;
    bool form=dom_is(node,"form");
    if(!form && !dom_form_associated(node))return ASTER_OK;
    bool fieldset=dom_is(node,"fieldset");
    unsigned slot=form?0:fieldset?1:2;
    if(memo){
        if(memo->revision!=node->document->revision){
            memset(memo->nodes,0,sizeof(memo->nodes));
            memo->revision=node->document->revision;
        }
        if(memo->nodes[slot]==node){*out=memo->states[slot];return ASTER_OK;}
    }
    AsterStatus status=validity_of(node,form,fieldset,out);
    if(status==ASTER_OK && memo){memo->nodes[slot]=node;memo->states[slot]=*out;}
    return status;
}

AsterStatus dom_selector_range(AsterNode *node,int *out)
{
    *out=0;
    if(!dom_is(node,"input") || dom_control_disabled(node) || has(node,"readonly"))return ASTER_OK;
    DomInputType type=dom_input_type(node);
    bool limited=false;
    if(type==DOM_INPUT_RANGE)limited=true;
    else if(type==DOM_INPUT_NUMBER){
        DomNumberConstraints c;
        AsterStatus status=dom_number_constraints(node,&c);
        if(status!=ASTER_OK)return status;
        limited=c.has_min || c.has_max;
    }else if(type>=DOM_INPUT_DATE && type<=DOM_INPUT_DATETIME){
        DomNumberConstraints c;
        AsterStatus status=dom_temporal_constraints(node,type,false,&c);
        if(status!=ASTER_OK)return status;
        limited=c.has_min || c.has_max;
    }
    if(!limited)return ASTER_OK;
    unsigned flags=0;
    AsterStatus status=dom_control_flags(node,DOM_UNDERFLOW|DOM_OVERFLOW,&flags);
    if(status==ASTER_OK)*out=flags?2:1;
    return status;
}

AsterStatus dom_validation_message(AsterNode *n,AsterStringView *message)
{
    *message=(AsterStringView){"",0};
    if(!dom_control_will_validate(n))return ASTER_OK;
    DomCustomError *custom=((DomFormControl *)n)->error;
    if(custom){
        *message=(AsterStringView){custom->text,custom->length};
        return ASTER_OK;
    }
    unsigned flags;
    AsterStatus status=dom_control_flags(n,DOM_ALL_CONSTRAINTS,&flags);
    if(status!=ASTER_OK || !flags)return status;
    const char *lang=n->document->owner->config.preferred_language;
    bool zh=lang && html_lower((unsigned char)lang[0])=='z' && html_lower((unsigned char)lang[1])=='h' && (!lang[2] || lang[2]=='-');
    const char *text;
    if(flags&DOM_BAD_INPUT)text=zh?"请输入有效的数字。":"Enter a number.";
    else if(flags&DOM_MISSING){
        if(dom_is(n,"select") || (dom_is(n,"input") && dom_input_type(n)==DOM_INPUT_RADIO))
            text=zh?"请选择一个选项。":"Please select an option.";
        else if(dom_is(n,"input") && dom_input_type(n)==DOM_INPUT_CHECKBOX)
            text=zh?"请勾选此项。":"Please check this box.";
        else text=zh?"请填写此项。":"Please fill out this field.";
    }else if(flags&DOM_TYPE_MISMATCH){
        if(dom_input_type(n)==DOM_INPUT_EMAIL)text=zh?"请输入有效的电子邮件地址。":"Enter a valid email address.";
        else text=zh?"请输入有效的网址。":"Enter a valid URL.";
    }else if(flags&DOM_PATTERN_MISMATCH){
        AsterStringView hint=dom_control_attr(n,"title",NULL);
        if(hint.length){*message=hint;return ASTER_OK;}
        text=zh?"请按要求的格式填写。":"Please match the requested format.";
    }else if(flags&DOM_UNDERFLOW)text=zh?"输入值低于允许的最小值。":"The value is below the minimum.";
    else if(flags&DOM_OVERFLOW)text=zh?"输入值超过允许的最大值。":"The value is above the maximum.";
    else text=zh?"请输入符合步长要求的值。":"Enter a value matching the requested step.";
    *message=(AsterStringView){text,strlen(text)};
    return ASTER_OK;
}

/* Inert documents have no running script of their own. Their wrappers and
 * listeners still belong to the creating realm when validation is requested. */
static AsterStatus fire_invalid(AsterNode *n,bool checkpoints,bool *cancelled)
{
    AsterDocument *d=n->document;
    *cancelled=false;
    if(!d->script_ui_event && d->binding_owner){
        void *realm=d->binding_owner;
        for(d=d->owner->documents;d && d->script!=realm;d=d->next){}
    }
    DomUIEvent event={.kind=DOM_UI_EVENT,.cancelable=true,.script_initiated=!checkpoints};
    return d && d->script_ui_event?d->script_ui_event(d->script,n,"invalid",&event,cancelled):ASTER_OK;
}

static AsterStatus check_form(AsterNode *form,bool report,bool checkpoints,bool *valid)
{
    AsterDocument *d=form->document;
    RadioGroups groups={0};
    AsterNode **invalid=NULL;size_t count=0,capacity=0;
    AsterStatus status=ASTER_OK;
    for(AsterNode *n=NULL;(n=dom_form_next_control(form,n));){
        if(!dom_control_will_validate(n))continue;
        unsigned flags;
        status=control_flags(n,&groups,DOM_ALL_CONSTRAINTS,&flags);
        if(status!=ASTER_OK)break;
        if(!flags)continue;
        if(count==capacity){
            size_t next=capacity?capacity*2:4;
            if(next<capacity || next>SIZE_MAX/sizeof(*invalid)){status=ASTER_LIMIT;break;}
            AsterNode **p=aster_reallocate(d->owner,invalid,next*sizeof(*invalid));
            if(!p){status=ASTER_NOMEM;break;}
            invalid=p;capacity=next;
        }
        status=aster_node_retain(n);
        if(status!=ASTER_OK)break;
        invalid[count++]=n;
    }
    aster_free(d->owner,groups.slots);
    *valid=count==0;
    for(size_t i=0;status==ASTER_OK && i<count;++i){
        bool cancelled;
        status=fire_invalid(invalid[i],checkpoints,&cancelled);
        if(cancelled){aster_node_release(invalid[i]);invalid[i]=NULL;}
    }
    bool shown=false;
    for(size_t i=0;report && !shown && status==ASTER_OK && d->view_validation && i<count;++i){
        if(invalid[i] && invalid[i]->document==d)
            status=d->view_validation(d->view,invalid[i],&shown);
    }
    for(size_t i=0;i<count;++i)aster_node_release(invalid[i]);
    aster_free(d->owner,invalid);
    return status;
}

AsterStatus dom_check_validity(AsterNode *n,bool report,bool checkpoints,bool *valid)
{
    if(dom_is(n,"form"))return check_form(n,report,checkpoints,valid);
    *valid=true;
    if(!dom_control_will_validate(n))return ASTER_OK;
    unsigned flags;
    AsterStatus status=dom_control_flags(n,DOM_ALL_CONSTRAINTS,&flags);
    if(status!=ASTER_OK || !flags)return status;
    *valid=false;
    bool cancelled;
    AsterDocument *d=n->document;
    status=fire_invalid(n,checkpoints,&cancelled);
    if(status==ASTER_OK && report && !cancelled && n->document==d && d->view_validation){
        bool shown;
        status=d->view_validation(d->view,n,&shown);
    }
    return status;
}
