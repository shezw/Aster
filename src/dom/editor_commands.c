/* Aster | Document selection and clipboard default actions | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "editor_commands.h"
#include "edit.h"
#include "live_range.h"

DomEditCommand dom_edit_command_name(const char *name,size_t length)
{
    static const char *const names[]={"","copy","cut","selectall","paste","inserttext","delete","forwarddelete"};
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
    if(command==DOM_COMMAND_SELECT_ALL || command==DOM_COMMAND_INSERT_TEXT ||
       command==DOM_COMMAND_DELETE || command==DOM_COMMAND_FORWARD_DELETE)
        return d->view || d->script;
    if(!d->view)return false;
    if(command==DOM_COMMAND_PASTE)return d->owner->config.platform.clipboard_read_text!=NULL;
    return (command==DOM_COMMAND_COPY || command==DOM_COMMAND_CUT) && d->owner->config.platform.clipboard_write_text;
}

bool dom_edit_command_enabled(AsterDocument *d,DomEditCommand command)
{
    if(!dom_edit_command_supported(d,command))return false;
    if(command==DOM_COMMAND_SELECT_ALL || command==DOM_COMMAND_INSERT_TEXT ||
       command==DOM_COMMAND_DELETE || command==DOM_COMMAND_FORWARD_DELETE)return true;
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

AsterNode *dom_contenteditable_host(const AsterNode *n)
{
    const AsterNode *host=NULL;
    for(const AsterNode *p=n;p;p=p->parent){
        if(dom_content_editable(p))host=p;
        else if(host)break;
    }
    return (AsterNode *)host;
}

static AsterNode *editable_active(AsterDocument *d)
{
    AsterNode *n=d->view_active?d->view_active(d->view):NULL;
    if(n && dom_content_editable(n) && !dom_control_disabled(n))return dom_contenteditable_host(n);
    if(d->selection && dom_content_editable(d->selection->start.node))return dom_contenteditable_host(d->selection->start.node);
    return NULL;
}

static bool ce_within(const AsterNode *host,const AsterNode *node)
{
    for(;node;node=node->parent)if(node==host)return true;
    return false;
}

static bool ce_plaintext_only(const AsterNode *host)
{
    for(const AsterNode *p=host;p;p=p->parent){
        bool found=false;
        AsterStringView v=aster_node_attribute(p,"contenteditable",&found);
        if(!found)continue;
        if(v.length==14){
            const char *kw="plaintext-only";
            size_t i=0;while(i<14 && html_lower((unsigned char)v.data[i])==(unsigned char)kw[i])++i;
            if(i==14)return true;
        }
        return false;
    }
    return false;
}

static uint32_t ce_step_units(const char *s,size_t len,uint32_t offset,int dir)
{
    uint32_t pos=0,prev=0;
    for(size_t i=0;i<len;){
        uint32_t cp=dom_next_codepoint(s,len,&i);
        uint32_t step=cp>0xffff?2:1;
        if(dir<0){
            if(pos>=offset)return prev;
            prev=pos;
        }else if(pos>=offset){
            return pos+step;
        }
        pos+=step;
    }
    return dir<0?prev:pos;
}

static AsterNode *ce_child_at(AsterNode *parent,uint32_t index)
{
    AsterNode *c=parent->first;
    while(c && index--){c=c->next;}
    return c;
}

static AsterNode *ce_adjacent_leaf(AsterNode *host,AsterNode *node,int dir)
{
    AsterNode *p=node;
    while(p && p!=host){
        AsterNode *sib=dir<0?p->prev:p->next;
        if(sib){
            p=sib;
            while(p->first && !dom_is(p,"br"))p=dir<0?p->last:p->first;
            if(p->type==ASTER_NODE_TEXT || dom_is(p,"br"))return p;
        }else p=p->parent;
    }
    return NULL;
}

static AsterNode *ce_last_text(AsterNode *host)
{
    AsterNode *last=NULL;
    for(AsterNode *p=host->first;p;p=dom_subtree_next(p,host))
        if(p->type==ASTER_NODE_TEXT)last=p;
    return last;
}

static AsterStatus ce_ensure_selection(AsterDocument *d,AsterNode *host)
{
    if(d->selection && ce_within(host,d->selection->start.node) && ce_within(host,d->selection->end.node))
        return ASTER_OK;
    AsterNode *t=ce_last_text(host);
    DomPoint pt=t?(DomPoint){t,dom_point_length(t)}:(DomPoint){host,dom_point_length(host)};
    return dom_selection_points(d,pt,pt);
}

static AsterStatus ce_splice_text(AsterNode *tn,uint32_t from,uint32_t to,const char *ins,size_t ins_len,uint32_t *out_caret)
{
    Aster *a=tn->document->owner;
    HtmlBuffer next={0};
    uint32_t total=dom_point_length(tn);
    if(from>total)from=total;
    if(to>total)to=total;
    if(from>to)from=to;
    if(!dom_string_slice(a,&next,html_string(&tn->data),tn->data.length,0,from) ||
       (ins_len && !html_buffer_append(a,&next,ins,ins_len)) ||
       !dom_string_slice(a,&next,html_string(&tn->data),tn->data.length,to,total)){
        html_buffer_free(a,&next);
        return ASTER_NOMEM;
    }
    dom_join_surrogates(&next);
    AsterStatus st=aster_node_set_data(tn,html_string(&next),next.length);
    html_buffer_free(a,&next);
    if(st==ASTER_OK && out_caret)*out_caret=from+dom_string_units(ins,ins_len);
    return st;
}

AsterStatus dom_contenteditable_replace(AsterDocument *d,AsterNode *host,const char *text,size_t length,int deletion,bool insert_break,bool *changed)
{
    if(changed)*changed=false;
    if(!d || !host || !dom_content_editable(host))return ASTER_INVALID;
    if(d->owner->closed)return ASTER_CLOSED;
    AsterStatus st=ce_ensure_selection(d,host);
    if(st!=ASTER_OK || !d->selection)return st;
    DomLiveRange *sel=d->selection;
    bool did=false;
    if(dom_point_order(sel->start,sel->end)!=0){
        st=dom_range_contents(sel,DOM_RANGE_DELETE,NULL,NULL,NULL);
        if(st!=ASTER_OK)return st;
        did=true;
        if(!d->selection || !ce_within(host,d->selection->start.node)){
            st=ce_ensure_selection(d,host);
            if(st!=ASTER_OK || !d->selection)return st;
        }
        sel=d->selection;
    }else if(deletion!=0){
        DomPoint pt=sel->start;
        if(pt.node->type==ASTER_NODE_TEXT){
            uint32_t ulen=dom_point_length(pt.node);
            if(deletion<0 && pt.offset>0){
                uint32_t prev_u=ce_step_units(html_string(&pt.node->data),pt.node->data.length,pt.offset,-1);
                uint32_t caret=prev_u;
                st=ce_splice_text(pt.node,prev_u,pt.offset,"",0,&caret);
                if(st==ASTER_OK)st=dom_selection_points(d,(DomPoint){pt.node,caret},(DomPoint){pt.node,caret});
                did=st==ASTER_OK;
            }else if(deletion>0 && pt.offset<ulen){
                uint32_t next_u=ce_step_units(html_string(&pt.node->data),pt.node->data.length,pt.offset,1);
                uint32_t caret=pt.offset;
                st=ce_splice_text(pt.node,pt.offset,next_u,"",0,&caret);
                if(st==ASTER_OK)st=dom_selection_points(d,(DomPoint){pt.node,caret},(DomPoint){pt.node,caret});
                did=st==ASTER_OK;
            }else{
                AsterNode *adj=ce_adjacent_leaf(host,pt.node,deletion);
                if(adj && dom_is(adj,"br")){
                    AsterNode *parent=adj->parent;
                    uint32_t idx=dom_node_index(adj);
                    st=aster_node_remove(adj);
                    if(st==ASTER_OK)st=dom_selection_points(d,(DomPoint){parent,idx},(DomPoint){parent,idx});
                    did=st==ASTER_OK;
                }else if(adj && adj->type==ASTER_NODE_TEXT && dom_point_length(adj)>0){
                    uint32_t alen=dom_point_length(adj);
                    uint32_t from=deletion<0?ce_step_units(html_string(&adj->data),adj->data.length,alen,-1):0;
                    uint32_t to=deletion<0?alen:ce_step_units(html_string(&adj->data),adj->data.length,0,1);
                    uint32_t caret=from;
                    st=ce_splice_text(adj,from,to,"",0,&caret);
                    if(st==ASTER_OK)st=dom_selection_points(d,(DomPoint){adj,caret},(DomPoint){adj,caret});
                    did=st==ASTER_OK;
                }
            }
        }else if(pt.node->type==ASTER_NODE_ELEMENT){
            AsterNode *child=NULL;
            if(deletion<0 && pt.offset>0)child=ce_child_at(pt.node,pt.offset-1);
            else if(deletion>0)child=ce_child_at(pt.node,pt.offset);
            if(child && dom_is(child,"br")){
                uint32_t idx=dom_node_index(child);
                st=aster_node_remove(child);
                if(st==ASTER_OK)st=dom_selection_points(d,(DomPoint){pt.node,idx},(DomPoint){pt.node,idx});
                did=st==ASTER_OK;
            }else if(child && child->type==ASTER_NODE_TEXT && dom_point_length(child)>0){
                uint32_t clen=dom_point_length(child);
                uint32_t from=deletion<0?ce_step_units(html_string(&child->data),child->data.length,clen,-1):0;
                uint32_t to=deletion<0?clen:ce_step_units(html_string(&child->data),child->data.length,0,1);
                uint32_t caret=from;
                st=ce_splice_text(child,from,to,"",0,&caret);
                if(st==ASTER_OK)st=dom_selection_points(d,(DomPoint){child,caret},(DomPoint){child,caret});
                did=st==ASTER_OK;
            }
        }
        if(st!=ASTER_OK)return st;
        sel=d->selection;
    }
    if(insert_break){
        if(ce_plaintext_only(host)){
            text="\n";length=1;insert_break=false;
        }else if(sel){
            DomPoint pt=sel->start;
            AsterNode *br=dom_new(d,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"br",NULL,0);
            if(!br)return ASTER_NOMEM;
            AsterNode *parent=pt.node->type==ASTER_NODE_TEXT?pt.node->parent:pt.node;
            AsterNode *before=NULL;
            if(pt.node->type==ASTER_NODE_TEXT){
                uint32_t ulen=dom_point_length(pt.node);
                if(pt.offset==0)before=pt.node;
                else if(pt.offset>=ulen)before=pt.node->next;
                else{
                    HtmlBuffer tail_buf={0};
                    if(!dom_string_slice(d->owner,&tail_buf,html_string(&pt.node->data),pt.node->data.length,pt.offset,ulen)){
                        dom_discard(br);return ASTER_NOMEM;
                    }
                    AsterNode *tail=dom_new(d,ASTER_NODE_TEXT,ASTER_NS_NONE,NULL,html_string(&tail_buf),tail_buf.length);
                    html_buffer_free(d->owner,&tail_buf);
                    if(!tail){dom_discard(br);return ASTER_NOMEM;}
                    uint32_t ignored=0;
                    st=ce_splice_text(pt.node,pt.offset,ulen,"",0,&ignored);
                    if(st!=ASTER_OK){dom_discard(tail);dom_discard(br);return st;}
                    st=aster_node_insert(parent,tail,pt.node->next);
                    if(st!=ASTER_OK){dom_discard(tail);dom_discard(br);return st;}
                    before=tail;
                }
            }else{
                before=ce_child_at(parent,pt.offset);
            }
            st=aster_node_insert(parent,br,before);
            if(st!=ASTER_OK){dom_discard(br);return st;}
            uint32_t after_idx=dom_node_index(br)+1;
            st=dom_selection_points(d,(DomPoint){parent,after_idx},(DomPoint){parent,after_idx});
            did=st==ASTER_OK;
        }
    }
    if(st==ASTER_OK && length>0 && sel){
        DomPoint pt=sel->start;
        if(pt.node->type==ASTER_NODE_TEXT){
            uint32_t caret=pt.offset;
            st=ce_splice_text(pt.node,pt.offset,pt.offset,text,length,&caret);
            if(st==ASTER_OK)st=dom_selection_points(d,(DomPoint){pt.node,caret},(DomPoint){pt.node,caret});
            did=st==ASTER_OK;
        }else if(pt.node->type==ASTER_NODE_ELEMENT){
            AsterNode *tn=dom_new(d,ASTER_NODE_TEXT,ASTER_NS_NONE,NULL,text,length);
            if(!tn)return ASTER_NOMEM;
            AsterNode *before=ce_child_at(pt.node,pt.offset);
            st=aster_node_insert(pt.node,tn,before);
            if(st!=ASTER_OK){dom_discard(tn);return st;}
            uint32_t caret=dom_string_units(text,length);
            st=dom_selection_points(d,(DomPoint){tn,caret},(DomPoint){tn,caret});
            did=st==ASTER_OK;
        }
    }
    if(changed)*changed=did;
    return st;
}

AsterStatus dom_contenteditable_move_caret(AsterDocument *d,AsterNode *host,int dir,bool extend)
{
    if(!d || !host || !dom_content_editable(host))return ASTER_INVALID;
    AsterStatus st=ce_ensure_selection(d,host);
    if(st!=ASTER_OK || !d->selection)return st;
    DomLiveRange *sel=d->selection;
    DomPoint anchor=d->selection_backward?sel->end:sel->start;
    DomPoint focus=d->selection_backward?sel->start:sel->end;
    if(!extend && dom_point_order(sel->start,sel->end)!=0){
        DomPoint edge=dir<0?sel->start:sel->end;
        return dom_selection_points(d,edge,edge);
    }
    DomPoint next=focus;
    if(focus.node->type==ASTER_NODE_TEXT){
        uint32_t ulen=dom_point_length(focus.node);
        if(dir<0 && focus.offset>0)
            next.offset=ce_step_units(html_string(&focus.node->data),focus.node->data.length,focus.offset,-1);
        else if(dir>0 && focus.offset<ulen)
            next.offset=ce_step_units(html_string(&focus.node->data),focus.node->data.length,focus.offset,1);
        else{
            AsterNode *adj=ce_adjacent_leaf(host,focus.node,dir);
            if(adj && adj->type==ASTER_NODE_TEXT)
                next=(DomPoint){adj,dir<0?dom_point_length(adj):0};
        }
    }else if(focus.node->type==ASTER_NODE_ELEMENT){
        uint32_t clen=dom_point_length(focus.node);
        if(dir<0 && focus.offset>0){
            AsterNode *c=ce_child_at(focus.node,focus.offset-1);
            next=c && c->type==ASTER_NODE_TEXT?(DomPoint){c,dom_point_length(c)}:(DomPoint){focus.node,focus.offset-1};
        }else if(dir>0 && focus.offset<clen){
            AsterNode *c=ce_child_at(focus.node,focus.offset);
            next=c && c->type==ASTER_NODE_TEXT?(DomPoint){c,0}:(DomPoint){focus.node,focus.offset+1};
        }
    }
    return dom_selection_points(d,extend?anchor:next,next);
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
    AsterNode *ce_host=!field?editable_active(d):NULL;
    if(!cancelled && field && (!cut || can_cut(field)) && dom_input_type(field)!=DOM_INPUT_PASSWORD){
        AsterStringView value;
        st=dom_edit_get(field,&value);
        if(st==ASTER_OK && field->edit->start!=field->edit->end){
            st=dom_edit_slice(field,field->edit->start,field->edit->end,&data.plain);
            data.supplied=st==ASTER_OK;
        }
    }else if(!cancelled && !field && d->selection && (!cut || ce_host)){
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
    if(st!=ASTER_OK || cancelled || !cut)goto done;
    if(field && field==control(d) && can_cut(field)){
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
    }else if(!field && ce_host && ce_host==editable_active(d)){
        st=aster_node_retain(ce_host);
        if(st!=ASTER_OK)goto done;
        DomUIEvent input={.kind=DOM_UI_INPUT,.input_type="deleteByCut",.data_null=true,.bubbles=true,
                          .cancelable=true,.composed=true,.script_initiated=!shortcut};
        st=dispatch(d,ce_host,"beforeinput",&input,&cancelled);
        if(st==ASTER_OK && !d->owner->closed && !cancelled && editable_active(d)==ce_host){
            bool changed=false;
            st=dom_contenteditable_replace(d,ce_host,"",0,0,false,&changed);
            input.cancelable=false;
            if(st==ASTER_OK && changed)st=dispatch(d,ce_host,"input",&input,NULL);
        }
        aster_node_release(ce_host);
    }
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
    AsterNode *ce_host=!field?editable_active(d):NULL;
    if((!field || !can_paste(field)) && !ce_host)goto done;
    if(!data.plain.length)goto done;
    AsterNode *dest=field?field:ce_host;
    st=aster_node_retain(dest);
    if(st!=ASTER_OK)goto done;
    AsterStringView text={html_string(&data.plain),data.plain.length};
    DomUIEvent input={.kind=DOM_UI_INPUT,.input_type="insertFromPaste",.data=text,.bubbles=true,
                      .cancelable=true,.composed=true,.script_initiated=!shortcut};
    st=dispatch(d,dest,"beforeinput",&input,&cancelled);
    if(st==ASTER_OK && !d->owner->closed && !cancelled){
        bool changed=false;
        if(field && control(d)==field && can_paste(field)){
            AsterStringView existing;
            st=dom_edit_get(field,&existing);
            if(st==ASTER_OK)st=dom_edit_user_replace(field,text.data,text.length,field->edit->start,field->edit->end,&changed);
        }else if(ce_host && editable_active(d)==ce_host){
            st=dom_contenteditable_replace(d,ce_host,text.data,text.length,0,false,&changed);
        }
        input.cancelable=false;
        if(st==ASTER_OK && changed)st=dispatch(d,dest,"input",&input,NULL);
    }
    aster_node_release(dest);
done:
    html_buffer_free(d->owner,&data.plain);aster_node_release(target);
    return d->owner->closed?ASTER_CLOSED:st;
}

static AsterStatus edit_text_command(AsterDocument *d,DomEditCommand command,AsterStringView value,bool shortcut,bool *performed)
{
    AsterNode *field=control(d);
    AsterNode *ce_host=!field?editable_active(d):NULL;
    if(field && !can_paste(field))field=NULL;
    if(!field && !ce_host)return ASTER_OK;
    AsterNode *dest=field?field:ce_host;
    AsterStatus st=aster_node_retain(dest);
    if(st!=ASTER_OK)return st;
    int del=command==DOM_COMMAND_DELETE?-1:command==DOM_COMMAND_FORWARD_DELETE?1:0;
    const char *input_type=del<0?"deleteContentBackward":del>0?"deleteContentForward":"insertText";
    DomUIEvent ev={.kind=DOM_UI_INPUT,.input_type=input_type,.data=del?((AsterStringView){"",0}):value,
                   .data_null=del!=0,.bubbles=true,.cancelable=true,.composed=true,.script_initiated=!shortcut};
    bool cancelled=false;
    st=dispatch(d,dest,"beforeinput",&ev,&cancelled);
    if(st==ASTER_OK && !d->owner->closed && !cancelled){
        bool changed=false;
        if(field && control(d)==field && can_paste(field)){
            AsterStringView cur;
            st=dom_edit_get(field,&cur);
            if(st==ASTER_OK){
                uint32_t s=field->edit->start,e=field->edit->end;
                if(del && s==e){
                    if(del<0 && s>0)s=ce_step_units(cur.data,cur.length,s,-1);
                    else if(del>0 && e<field->edit->length)e=ce_step_units(cur.data,cur.length,e,1);
                }
                st=dom_edit_user_replace(field,del?"":value.data,del?0:value.length,s,e,&changed);
            }
        }else if(ce_host && editable_active(d)==ce_host){
            st=dom_contenteditable_replace(d,ce_host,del?"":value.data,del?0:value.length,del,false,&changed);
        }
        ev.cancelable=false;
        if(st==ASTER_OK && changed)st=dispatch(d,dest,"input",&ev,NULL);
        *performed=st==ASTER_OK;
    }
    aster_node_release(dest);
    return d->owner->closed?ASTER_CLOSED:st;
}

AsterStatus dom_edit_command_run_value(AsterDocument *d,DomEditCommand command,AsterStringView value,bool shortcut,bool *performed)
{
    *performed=false;
    if(d->editing_command || !dom_edit_command_supported(d,command))return ASTER_OK;
    if(!shortcut && !dom_edit_command_enabled(d,command))return ASTER_OK;
    d->editing_command=true;
    AsterStatus st=ASTER_OK;
    if(command==DOM_COMMAND_SELECT_ALL){
        AsterNode *field=control(d);
        AsterNode *ce_host=!field?editable_active(d):NULL;
        if(field)st=dom_edit_user_selection(field,0,UINT32_MAX,1);
        else {
            AsterNode *root=ce_host?ce_host:body(d);
            st=dom_selection_points(d,(DomPoint){root,0},(DomPoint){root,dom_point_length(root)});
        }
        *performed=st==ASTER_OK;
    }else if(command==DOM_COMMAND_INSERT_TEXT || command==DOM_COMMAND_DELETE || command==DOM_COMMAND_FORWARD_DELETE){
        st=edit_text_command(d,command,value,shortcut,performed);
    }else if(command==DOM_COMMAND_PASTE){
        st=paste(d,shortcut);
        *performed=st==ASTER_OK;
    }else{
        st=clipboard(d,command==DOM_COMMAND_CUT,shortcut);
        *performed=st==ASTER_OK;
    }
    d->editing_command=false;
    return st==ASTER_DENIED || st==ASTER_UNSUPPORTED || st==ASTER_IO || st==ASTER_LIMIT?ASTER_OK:st;
}

AsterStatus dom_edit_command_run(AsterDocument *d,DomEditCommand command,bool shortcut,bool *performed)
{ return dom_edit_command_run_value(d,command,(AsterStringView){"",0},shortcut,performed); }
