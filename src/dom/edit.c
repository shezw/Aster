/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "number.h"
static const char *const types[]={"text","search","tel","url","password","email","hidden","checkbox","radio","submit","image","reset","button","file","number","range","color","date","month","week","time","datetime-local","textarea"};
const char *dom_input_type_name(DomInputType t){return types[t];}
static AsterStringView attr(const AsterNode *n,const char *name,bool *present)
{
    if(present)*present=false;
    for(size_t i=0;i<n->attribute_count;++i){const DomAttribute *v=&n->attributes[i];if(v->ns==ASTER_NS_NONE&&!v->prefix.length&&!strcmp(html_string(&v->name),name)){if(present)*present=true;return (AsterStringView){html_string(&v->value),v->value.length};}}
    return (AsterStringView){"",0};
}
DomInputType dom_input_type(const AsterNode *n)
{
    if(dom_is(n,"textarea"))return DOM_INPUT_TEXTAREA;
    AsterStringView v=attr(n,"type",NULL);
    for(unsigned i=0;i<DOM_INPUT_TEXTAREA;++i){size_t length=strlen(types[i]);if(length!=v.length)continue;size_t k=0;while(k<length&&html_lower((unsigned char)v.data[k])==(unsigned char)types[i][k])++k;if(k==length)return (DomInputType)i;}
    return DOM_INPUT_TEXT;
}
bool dom_number_input(const AsterNode *node)
{return dom_is(node,"input") && dom_input_type(node)==DOM_INPUT_NUMBER;}
bool dom_file_input(const AsterNode *node)
{return dom_is(node,"input") && dom_input_type(node)==DOM_INPUT_FILE;}
static unsigned mode(DomInputType t)
{return t==DOM_INPUT_FILE?3:t==DOM_INPUT_CHECKBOX||t==DOM_INPUT_RADIO?2:t>=DOM_INPUT_HIDDEN&&t<=DOM_INPUT_BUTTON?1:0;}
static bool selectable(DomInputType t){return t<=DOM_INPUT_PASSWORD||t==DOM_INPUT_TEXTAREA;}
bool dom_edit_selectable(const AsterNode *n){return dom_name_in(n,"input textarea")&&selectable(dom_input_type(n));}
bool dom_edit_text_field(const AsterNode *n)
{
    if(!dom_name_in(n,"input textarea"))return false;
    DomInputType type=dom_input_type(n);
    return selectable(type)||type==DOM_INPUT_EMAIL||type==DOM_INPUT_NUMBER;
}
bool dom_has_placeholder(const AsterNode *n)
{
    if(!dom_name_in(n,"input textarea"))return false;
    bool present=false;
    attr(n,"placeholder",&present);
    return present && dom_edit_text_field(n);
}
AsterStatus dom_placeholder_shown(AsterNode *n,bool *shown)
{
    *shown=false;
    if(!dom_has_placeholder(n))return ASTER_OK;
    AsterStringView value;
    AsterStatus status=dom_edit_get(n,&value);
    if(status==ASTER_OK)*shown=!value.length && !n->edit->number_draft;
    return status;
}
uint32_t dom_next_codepoint(const char *s,size_t length,size_t *offset)
{
    unsigned char c=(unsigned char)s[(*offset)++];if(c<128)return c;
    unsigned count=c>=0xf0?3:c>=0xe0?2:c>=0xc0?1:0;uint32_t cp=count?c&((1u<<(6-count))-1):0xfffd;
    if(!count||count>length-*offset)return 0xfffd;
    for(unsigned i=0;i<count;++i){unsigned char d=(unsigned char)s[*offset];if((d&0xc0)!=0x80)return 0xfffd;++*offset;cp=(cp<<6)|(d&63);}
    return cp>0x10ffff?0xfffd:cp;
}
uint32_t dom_string_units(const char *s,size_t length)
{uint32_t units=0;for(size_t i=0;i<length;){uint32_t cp=dom_next_codepoint(s,length,&i);unsigned n=cp>0xffff?2:1;if(units>UINT32_MAX-n)return UINT32_MAX;units+=n;}return units;}
static bool space(char c){return c==' '||(c>=9&&c<=13);}
void dom_join_surrogates(HtmlBuffer *out)
{
    /* UTF-16 replacement may join two previously unpaired surrogates. Keep
     * valid pairs canonical for the UTF-8 shaping consumer without a copy. */
    size_t read=0,write=0;
    while(read<out->length){unsigned char *p=(unsigned char *)out->data+read;
        if(out->length-read>=6&&p[0]==0xed&&p[1]>=0xa0&&p[1]<=0xaf&&(p[2]&0xc0)==0x80&&p[3]==0xed&&p[4]>=0xb0&&p[4]<=0xbf&&(p[5]&0xc0)==0x80){
            uint32_t high=((p[1]&15u)<<6)|(p[2]&63u),low=((p[4]&15u)<<6)|(p[5]&63u),cp=0x10000+(high<<10)+low;
            out->data[write++]=(char)(0xf0|(cp>>18));out->data[write++]=(char)(0x80|((cp>>12)&63));out->data[write++]=(char)(0x80|((cp>>6)&63));out->data[write++]=(char)(0x80|(cp&63));read+=6;
        }else out->data[write++]=out->data[read++];
    }
    out->length=write;if(out->data)out->data[write]=0;
}
bool dom_simple_color(AsterStringView value,uint32_t *rgb)
{
    if(value.length!=7 || value.data[0]!='#')return false;
    uint32_t color=0;
    for(size_t i=1;i<7;++i){
        unsigned char c=html_lower((unsigned char)value.data[i]);
        if(!html_digit(c) && (c<'a'||c>'f'))return false;
        color=color*16+(html_digit(c)?c-'0':c-'a'+10);
    }
    if(rgb)*rgb=color;
    return true;
}
static AsterStatus sanitize(AsterNode *n,DomInputType t,const char *s,size_t length,HtmlBuffer *out)
{
    if(t==DOM_INPUT_NUMBER||t==DOM_INPUT_RANGE)return dom_number_sanitize(n,s,length,out);
    Aster *a=n->document->owner;
    if(t>=DOM_INPUT_DATE && t<=DOM_INPUT_DATETIME)return dom_temporal_sanitize(a,t,s,length,out);
    if(t==DOM_INPUT_COLOR){
        char color[]="#000000";
        if(dom_simple_color((AsterStringView){s,length},NULL))
            for(size_t i=1;i<7;++i)color[i]=(char)html_lower((unsigned char)s[i]);
        return html_buffer_append(a,out,color,7)?ASTER_OK:ASTER_NOMEM;
    }
    size_t begin=0;
    for(size_t i=0;i<length;++i)if((s[i]=='\r'||s[i]=='\n')&&(t<=DOM_INPUT_EMAIL||t==DOM_INPUT_TEXTAREA)){
        if(i>begin&&!html_buffer_append(a,out,s+begin,i-begin))return ASTER_NOMEM;
        if(t==DOM_INPUT_TEXTAREA){if(!html_buffer_append(a,out,"\n",1))return ASTER_NOMEM;if(s[i]=='\r'&&i+1<length&&s[i+1]=='\n')++i;}
        begin=i+1;
    }
    if(length>begin&&!html_buffer_append(a,out,s+begin,length-begin))return ASTER_NOMEM;
    dom_join_surrogates(out);
    if(t==DOM_INPUT_URL||t==DOM_INPUT_EMAIL){
        size_t start=0,end=out->length;while(start<end&&space(out->data[start]))++start;while(end>start&&space(out->data[end-1]))--end;
        if(start)memmove(out->data,out->data+start,end-start);out->length=end-start;if(out->data)out->data[out->length]=0;
        bool multiple=false;attr(n,"multiple",&multiple);
        if(t==DOM_INPUT_EMAIL&&multiple){size_t read=0,write=0;while(read<out->length){size_t e=read;while(e<out->length&&out->data[e]!=',')++e;size_t b=read,z=e;while(b<z&&space(out->data[b]))++b;while(z>b&&space(out->data[z-1]))--z;memmove(out->data+write,out->data+b,z-b);write+=z-b;if(e<out->length)out->data[write++]=',';read=e+1;}out->length=write;if(out->data)out->data[write]=0;}
    }
    return ASTER_OK;
}
AsterStatus dom_edit_default(AsterNode *n,HtmlBuffer *out)
{
    if(!dom_name_in(n,"input textarea"))return ASTER_INVALID;
    Aster *a=n->document->owner;
    if(dom_is(n,"input")){AsterStringView v=attr(n,"value",NULL);return !v.length||html_buffer_append(a,out,v.data,v.length)?ASTER_OK:ASTER_NOMEM;}
    /* child text content, not descendant textContent. CDATA is a Text subtype. */
    for(AsterNode *c=n->first;c;c=c->next)if((c->type==ASTER_NODE_TEXT||c->type==ASTER_NODE_CDATA)&&c->data.length&&!html_buffer_append(a,out,html_string(&c->data),c->data.length))return ASTER_NOMEM;
    return ASTER_OK;
}
AsterStringView dom_edit_visible(const struct DomEdit *edit)
{
    if(edit->number_draft)return (AsterStringView){edit->number_draft,edit->length};
    return (AsterStringView){html_string(&edit->value),edit->value.length};
}
static void clamp(struct DomEdit *e)
{if(e->start>e->length)e->start=e->length;if(e->end>e->length)e->end=e->length;}
static void notify(AsterNode *n,uint32_t start,uint32_t end,unsigned direction,bool select)
{if(n->document->control_selection&&dom_edit_selectable(n)&&(n->edit->start!=start||n->edit->end!=end||n->edit->direction!=direction))n->document->control_selection(n,select);}
static void assign(AsterNode *n,HtmlBuffer *value,bool end)
{
    struct DomEdit *e=n->edit;uint32_t start=e->start,finish=e->end;unsigned direction=e->direction;bool different=e->value.length!=value->length||(value->length&&memcmp(html_string(&e->value),value->data,value->length));
    if(e->number_draft){
        aster_free(n->document->owner,e->number_draft);
        e->number_draft=NULL;
        different=true;
    }
    if(different)++e->value_revision;
    html_buffer_free(n->document->owner,&e->value);e->value=*value;*value=(HtmlBuffer){0};e->pending=false;e->length=dom_string_units(html_string(&e->value),e->value.length);
    if(different&&end){e->start=e->end=e->length;e->direction=0;}else clamp(e);notify(n,start,finish,direction,false);
}
static AsterStatus ensure(AsterNode *n)
{
    if(n->edit&&!n->edit->pending)return ASTER_OK;
    HtmlBuffer raw={0},value={0};AsterStatus status=ASTER_OK;AsterStringView source;
    if(dom_is(n,"input"))source=attr(n,"value",NULL);
    else {status=dom_edit_default(n,&raw);source=(AsterStringView){html_string(&raw),raw.length};}
    if(status==ASTER_OK)status=sanitize(n,dom_input_type(n),source.data,source.length,&value);
    if(status==ASTER_OK&&!n->edit){n->edit=aster_allocate(n->document->owner,sizeof(*n->edit));if(!n->edit)status=ASTER_NOMEM;else *n->edit=(struct DomEdit){0};}
    if(status==ASTER_OK)assign(n,&value,false);
    html_buffer_free(n->document->owner,&raw);html_buffer_free(n->document->owner,&value);return status;
}
AsterStatus dom_edit_get(AsterNode *n,AsterStringView *out)
{
    if(!dom_name_in(n,"input textarea"))return ASTER_INVALID;DomInputType t=dom_input_type(n);unsigned m=mode(t);
    if(m){bool present=false;*out=attr(n,"value",&present);if(m==3)*out=(AsterStringView){"",0};else if(m==2&&!present)*out=(AsterStringView){"on",2};return ASTER_OK;}
    AsterStatus status=ensure(n);if(status==ASTER_OK)*out=(AsterStringView){html_string(&n->edit->value),n->edit->value.length};return status;
}
static void value_changed(AsterNode *n)
{
    AsterDocument *d=n->document;
    if(dom_input_type(n)==DOM_INPUT_RANGE && d->view_range_change){
        ++d->revision;++d->owner->document_revision;
        d->view_range_change(d->view,n);
    }else if(dom_edit_text_field(n) && d->view_control_value_change &&
             (!d->style || d->style_control_value_changed)){
        ++d->revision;++d->owner->document_revision;
        d->view_control_value_change(d->view,n);
        if(d->style_control_value_changed)d->style_control_value_changed(d->style,n);
    }else dom_changed(d);
}
AsterStatus dom_edit_set(AsterNode *n,const char *s,size_t length)
{
    if(!dom_name_in(n,"input textarea")||(length&&!s))return ASTER_INVALID;if(n->document->owner->closed)return ASTER_CLOSED;
    DomInputType t=dom_input_type(n);unsigned m=mode(t);
    if(m==3)return length?ASTER_INVALID:ASTER_OK;if(m)return dom_attribute(n,ASTER_NS_NONE,NULL,"value",s,length);
    AsterStatus status=ensure(n);if(status!=ASTER_OK)return status;
    HtmlBuffer value={0};status=sanitize(n,t,s,length,&value);
    if(status==ASTER_OK){assign(n,&value,true);n->edit->dirty=true;value_changed(n);}
    html_buffer_free(n->document->owner,&value);return status;
}
static AsterStatus selection_set(AsterNode *n,uint32_t start,uint32_t end,unsigned direction,bool *changed,bool select)
{
    if(changed)*changed=false;if(!n)return ASTER_INVALID;if(n->document->owner->closed)return ASTER_CLOSED;if(!dom_edit_text_field(n))return ASTER_UNSUPPORTED;
    AsterStatus status=ensure(n);if(status!=ASTER_OK)return status;struct DomEdit *e=n->edit;
    if(end>e->length)end=e->length;if(start>end)start=end;if(direction>2)direction=0;
    bool difference=e->start!=start||e->end!=end||e->direction!=direction;e->start=start;e->end=end;e->direction=direction;
    if(changed)*changed=difference;if(difference){if(n->document->view_selection)n->document->view_selection(n->document->view,n);if(n->document->control_selection)n->document->control_selection(n,select);}return ASTER_OK;
}
AsterStatus dom_edit_selection(AsterNode *n,uint32_t start,uint32_t end,unsigned direction,bool *changed)
{ return selection_set(n,start,end,direction,changed,true); }
AsterStatus dom_edit_user_selection(AsterNode *n,uint32_t start,uint32_t end,unsigned direction)
{ return selection_set(n,start,end,direction,NULL,false); }
/* Slice by UTF-16 units, including half of a surrogate pair. Re-encode that
 * half as WTF-8 rather than corrupting bytes or silently replacing it. */
bool dom_string_slice(Aster *a,HtmlBuffer *out,const char *s,size_t length,uint32_t from,uint32_t to)
{
    uint32_t pos=0;for(size_t i=0;i<length&&pos<to;){uint32_t cp=dom_next_codepoint(s,length,&i);if(cp<=0xffff){if(pos>=from&&!html_buffer_cp(a,out,cp))return false;++pos;}
        else {uint32_t hi=0xd800+((cp-0x10000)>>10),lo=0xdc00+((cp-0x10000)&1023);if(pos>=from&&pos+1<to){if(!html_buffer_cp(a,out,cp))return false;}
            else {if(pos>=from&&!html_buffer_cp(a,out,hi))return false;if(pos+1>=from&&pos+1<to&&!html_buffer_cp(a,out,lo))return false;}pos+=2;}}
    return true;
}
static AsterStatus replace(AsterNode *n,const char *s,size_t length,uint32_t start,uint32_t end,unsigned mode_value,bool *changed,bool select,bool *value_changed)
{
    if(value_changed)*value_changed=false;
    if(changed)*changed=false;if(!n)return ASTER_INVALID;if(n->document->owner->closed)return ASTER_CLOSED;if(!dom_edit_text_field(n))return ASTER_UNSUPPORTED;AsterStatus status=ensure(n);if(status!=ASTER_OK)return status;
    struct DomEdit *e=n->edit;e->dirty=true;if(start>end)return ASTER_INVALID;
    if(start>e->length)start=e->length;if(end>e->length)end=e->length;
    uint32_t old_start=e->start,old_end=e->end;Aster *a=n->document->owner;HtmlBuffer raw={0},value={0};
    if(!dom_string_slice(a,&raw,html_string(&e->value),e->value.length,0,start)||!html_buffer_append(a,&raw,s,length)||!dom_string_slice(a,&raw,html_string(&e->value),e->value.length,end,e->length))status=ASTER_NOMEM;
    if(status==ASTER_OK)status=sanitize(n,dom_input_type(n),html_string(&raw),raw.length,&value);
    bool different=status==ASTER_OK&&(e->value.length!=value.length||(value.length&&memcmp(html_string(&e->value),value.data,value.length)));
    if(status==ASTER_OK&&value_changed&&different&&!e->user_pending){
        if(!html_buffer_append(a,&e->before_user,html_string(&e->value),e->value.length))status=ASTER_NOMEM;
        else e->user_pending=true;
    }
    if(status==ASTER_OK){uint32_t added=dom_string_units(s,length);uint64_t new_end=(uint64_t)start+added;int64_t delta=(int64_t)added-(end-start),ss=old_start,se=old_end;
        if(mode_value==0){ss=start;se=(int64_t)new_end;}else if(mode_value==1)ss=se=start;else if(mode_value==2)ss=se=(int64_t)new_end;
        else {if(old_start>end)ss+=delta;else if(old_start>start)ss=start;if(old_end>end)se+=delta;else if(old_end>start)se=(int64_t)new_end;}
        assign(n,&value,false);dom_changed(n->document);if(value_changed)*value_changed=different;
        status=selection_set(n,(uint32_t)(ss>UINT32_MAX?UINT32_MAX:ss),(uint32_t)(se>UINT32_MAX?UINT32_MAX:se),0,changed,select);
    }
    html_buffer_free(a,&raw);html_buffer_free(a,&value);return status;
}
AsterStatus dom_edit_replace(AsterNode *n,const char *s,size_t length,uint32_t start,uint32_t end,unsigned mode_value,bool *changed)
{ return replace(n,s,length,start,end,mode_value,changed,true,NULL); }
/* Text entry may temporarily have no numeric value. Retain that text for the
 * caret and the next edit without ever exposing it as a submitted value. */
static AsterStatus number_replace(AsterNode *n,const char *text,size_t length,uint32_t start,uint32_t end,bool *changed)
{
    if(changed)*changed=false;
    if(start>end || (length && !text))return ASTER_INVALID;
    if(n->document->owner->closed)return ASTER_CLOSED;
    AsterStatus status=ensure(n);
    if(status!=ASTER_OK)return status;
    Aster *a=n->document->owner;
    struct DomEdit *e=n->edit;
    AsterStringView old=dom_edit_visible(e);
    if(start>old.length)start=(uint32_t)old.length;
    if(end>old.length)end=(uint32_t)old.length;
    HtmlBuffer raw={0},value={0};
    if(!html_buffer_append(a,&raw,old.data,start))return ASTER_NOMEM;
    bool decimal=memchr(old.data,'.',start) || memchr(old.data+end,'.',old.length-end);
    bool exponent=memchr(old.data,'e',start) || memchr(old.data,'E',start);
    const char *suffix=old.data+end;
    size_t remaining=old.length-end;
    bool exponent_after=memchr(suffix,'e',remaining) || memchr(suffix,'E',remaining);
    for(size_t i=0;i<length;++i){
        char c=text[i];
        if(c=='.'){
            if(decimal || exponent)continue;
            decimal=true;
        }else if(c=='E' || c=='e'){
            if(exponent || exponent_after)continue;
            exponent=true;
        }else if(c=='+' || c=='-'){
            if(exponent){
                char previous=raw.data[raw.length-1];
                if((previous!='e' && previous!='E') || (remaining && (*suffix=='-' || *suffix=='+')))continue;
            }
        }else if(c<'0' || c>'9')continue;
        if(!html_buffer_append(a,&raw,&c,1)){status=ASTER_NOMEM;goto done;}
    }
    if(length && raw.length==start)goto done;
    size_t caret=raw.length;
    if(!html_buffer_append(a,&raw,old.data+end,old.length-end)){status=ASTER_NOMEM;goto done;}
    if(raw.length>UINT32_MAX){status=ASTER_LIMIT;goto done;}
    if(raw.length==old.length && (!raw.length || !memcmp(raw.data,old.data,raw.length))){
        if(start!=end){
            /* A real replacement collapses the selection and dispatches input
             * even when the new characters spell the same visible value. */
            e->start=e->end=(uint32_t)caret;
            e->direction=0;
            e->dirty=true;
            if(changed)*changed=true;
            if(n->document->view_selection)n->document->view_selection(n->document->view,n);
        }
        goto done;
    }
    status=dom_number_edit_value(n,(AsterStringView){html_string(&raw),raw.length},&value);
    if(status!=ASTER_OK)goto done;
    if(!e->user_pending && !html_buffer_append(a,&e->before_user,html_string(&e->value),e->value.length)){
        status=ASTER_NOMEM;goto done;
    }
    e->user_pending=true;
    bool draft=raw.length!=value.length || (raw.length && memcmp(raw.data,value.data,raw.length));
    uint64_t revision=e->value_revision;
    assign(n,&value,false);
    if(draft){
        e->number_draft=raw.data;e->length=(uint32_t)raw.length;
        raw=(HtmlBuffer){0};
    }
    if(revision==e->value_revision)++e->value_revision;
    e->dirty=true;
    e->start=e->end=(uint32_t)caret;e->direction=0;
    dom_changed(n->document);
    if(changed)*changed=true;
done:
    html_buffer_free(a,&raw);html_buffer_free(a,&value);
    return status;
}
AsterStatus dom_edit_user_replace(AsterNode *n,const char *s,size_t length,uint32_t start,uint32_t end,bool *changed)
{
    if(dom_is(n,"input") && dom_input_type(n)==DOM_INPUT_NUMBER)
        return number_replace(n,s,length,start,end,changed);
    return replace(n,s,length,start,end,2,NULL,false,changed);
}
AsterStatus dom_edit_user_set(AsterNode *n,const char *s,size_t length,bool *changed)
{
    *changed=false;if(!dom_name_in(n,"input textarea")||(length&&!s))return ASTER_INVALID;
    if(n->document->owner->closed)return ASTER_CLOSED;
    DomInputType t=dom_input_type(n);if(mode(t))return ASTER_UNSUPPORTED;
    AsterStatus status=ensure(n);if(status!=ASTER_OK)return status;
    Aster *a=n->document->owner;struct DomEdit *e=n->edit;HtmlBuffer value={0};
    status=sanitize(n,t,s,length,&value);
    bool different=status==ASTER_OK&&(e->value.length!=value.length||(value.length&&memcmp(html_string(&e->value),value.data,value.length)));
    if(different&&!e->user_pending){
        if(!html_buffer_append(a,&e->before_user,html_string(&e->value),e->value.length))status=ASTER_NOMEM;
        else e->user_pending=true;
    }
    if(status==ASTER_OK&&different){assign(n,&value,true);e->dirty=true;value_changed(n);*changed=true;}
    html_buffer_free(a,&value);return status;
}
AsterStatus dom_edit_slice(AsterNode *n,uint32_t start,uint32_t end,HtmlBuffer *out)
{
    AsterStatus status=ensure(n);if(status!=ASTER_OK)return status;
    AsterStringView visible=dom_edit_visible(n->edit);
    return dom_string_slice(n->document->owner,out,visible.data,visible.length,start,end)?ASTER_OK:ASTER_NOMEM;
}
bool dom_edit_commit(AsterNode *n)
{
    if(!n||!n->edit||!n->edit->user_pending)return false;struct DomEdit *e=n->edit;
    bool changed=e->before_user.length!=e->value.length||(e->value.length&&memcmp(html_string(&e->value),html_string(&e->before_user),e->value.length));
    e->user_pending=false;html_buffer_free(n->document->owner,&e->before_user);
    if((changed || e->number_draft) && !n->user_interacted){
        n->user_interacted=true;
        dom_changed(n->document);
    }
    return changed;
}
AsterStatus dom_edit_attribute(AsterNode *n,AsterNamespace ns,const char *name,DomInputType previous)
{
    if(n->attributes_initializing||ns!=ASTER_NS_NONE||!dom_is(n,"input"))return ASTER_OK;DomInputType t=dom_input_type(n);unsigned before=mode(previous),after=mode(t);Aster *a=n->document->owner;
    if(!strcmp(name,"value")){if(!n->edit||after||(n->edit->dirty&&t!=DOM_INPUT_RANGE))return ASTER_OK;AsterStringView v=n->edit->dirty?(AsterStringView){html_string(&n->edit->value),n->edit->value.length}:attr(n,"value",NULL);HtmlBuffer b={0};AsterStatus s=sanitize(n,t,v.data,v.length,&b);if(s==ASTER_OK)assign(n,&b,false);html_buffer_free(a,&b);return s;}
    if(t==DOM_INPUT_RANGE&&n->edit&&(!strcmp(name,"min")||!strcmp(name,"max")||!strcmp(name,"step"))){HtmlBuffer b={0};AsterStatus status=sanitize(n,t,html_string(&n->edit->value),n->edit->value.length,&b);if(status==ASTER_OK)assign(n,&b,false);html_buffer_free(a,&b);return status;}
    if(!strcmp(name,"multiple")&&t==DOM_INPUT_EMAIL&&n->edit){HtmlBuffer b={0};AsterStatus s=sanitize(n,t,html_string(&n->edit->value),n->edit->value.length,&b);if(s==ASTER_OK)assign(n,&b,false);html_buffer_free(a,&b);return s;}
    if(strcmp(name,"type")||previous==t)return ASTER_OK;
    HtmlBuffer raw={0},value={0};AsterStatus status=ASTER_OK;
    if(!before&&n->edit) {if(n->edit->value.length&&!html_buffer_append(a,&raw,html_string(&n->edit->value),n->edit->value.length))status=ASTER_NOMEM;}
    else {AsterStringView v=attr(n,"value",NULL);status=sanitize(n,before?t:previous,v.data,v.length,&raw);}
    if(status==ASTER_OK&&!before&&(after==1||after==2)&&raw.length)status=dom_attribute(n,ASTER_NS_NONE,NULL,"value",raw.data,raw.length);
    if(status==ASTER_OK&&!after)status=sanitize(n,t,html_string(&raw),raw.length,&value);
    if(status==ASTER_OK&&!after&&!n->edit){n->edit=aster_allocate(a,sizeof(*n->edit));if(!n->edit)status=ASTER_NOMEM;else *n->edit=(struct DomEdit){0};}
    if(status==ASTER_OK&&n->edit){
        if(!after){assign(n,&value,false);if(before)n->edit->dirty=false;}
        if(after && n->edit->number_draft){
            aster_free(a,n->edit->number_draft);n->edit->number_draft=NULL;
            n->edit->length=dom_string_units(html_string(&n->edit->value),n->edit->value.length);
            clamp(n->edit);
        }
        if(after==3){html_buffer_free(a,&n->edit->value);n->edit->length=n->edit->start=n->edit->end=0;}
        if(!selectable(previous)&&selectable(t)){n->edit->start=n->edit->end=0;n->edit->direction=0;}
    }
    html_buffer_free(a,&raw);html_buffer_free(a,&value);return status;
}
void dom_edit_children(AsterNode *n)
{
    if(!n||!dom_is(n,"textarea")||!n->edit||n->edit->dirty)return;
    /* Mutation itself must remain allocation-free. Count normalized child text
     * now so successive mutations cannot accidentally restore an old range. */
    uint32_t length=0;bool cr=false;
    for(AsterNode *c=n->first;c;c=c->next)if(c->type==ASTER_NODE_TEXT||c->type==ASTER_NODE_CDATA)for(size_t i=0;i<c->data.length;){uint32_t cp=dom_next_codepoint(c->data.data,c->data.length,&i);if(cp=='\n'&&cr){cr=false;continue;}cr=cp=='\r';unsigned units=cp>0xffff?2:1;if(length<=UINT32_MAX-units)length+=units;else length=UINT32_MAX;}
    uint32_t start=n->edit->start,end=n->edit->end;unsigned direction=n->edit->direction;
    n->edit->pending=true;n->edit->length=length;clamp(n->edit);notify(n,start,end,direction,false);
}
AsterStatus dom_edit_clone(AsterNode *n,AsterNode *copy)
{
    if(!dom_name_in(n,"input textarea"))return ASTER_OK;
    if(dom_is(n,"textarea")||n->edit){AsterStatus status=ensure(n);if(status!=ASTER_OK)return status;
        /* The clone inherits the value, but the source's uncommitted numeric
         * presentation belongs to its own editor. Numeric values are ASCII. */
        uint32_t length=n->edit->number_draft?(uint32_t)n->edit->value.length:n->edit->length;
        struct DomEdit *e=aster_allocate(n->document->owner,sizeof(*e));if(!e)return ASTER_NOMEM;*e=(struct DomEdit){.length=length,.dirty=n->edit->dirty};
        if(n->edit->value.length&&!html_buffer_append(n->document->owner,&e->value,html_string(&n->edit->value),n->edit->value.length)){html_buffer_free(n->document->owner,&e->value);aster_free(n->document->owner,e);return ASTER_NOMEM;}
        dom_edit_free(copy);copy->edit=e;
    }return ASTER_OK;
}
void dom_edit_free(AsterNode *n)
{if(n->edit){aster_free(n->document->owner,n->edit->number_draft);html_buffer_free(n->document->owner,&n->edit->value);html_buffer_free(n->document->owner,&n->edit->before_user);aster_free(n->document->owner,n->edit);n->edit=NULL;}}

AsterStatus dom_edit_reset(AsterNode *n)
{
    if(!n->edit)return ASTER_OK;HtmlBuffer raw={0},value={0};AsterStatus status=dom_edit_default(n,&raw);
    if(status==ASTER_OK)status=sanitize(n,dom_input_type(n),html_string(&raw),raw.length,&value);
    if(status==ASTER_OK){uint64_t revision=n->edit->value_revision;assign(n,&value,false);
        /* Reset also invalidates an IME session whose value equals the default. */
        if(n->edit->value_revision==revision)++n->edit->value_revision;
        n->edit->dirty=false;n->edit->user_pending=false;html_buffer_free(n->document->owner,&n->edit->before_user);dom_changed(n->document);}
    html_buffer_free(n->document->owner,&raw);html_buffer_free(n->document->owner,&value);return status;
}
