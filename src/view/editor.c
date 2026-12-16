/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "control.h"
#include "ui.h"
#include <math.h>
bool view_editor_usable(AsterView *v,AsterNode *n,bool edit)
{
    if(!n||!dom_edit_text_field(n)||n!=v->focus||n->document!=v->document||!view_ancestor(v->document->root,n)||view_disabled(n))return false;
    bool readonly=false;view_control_attr(n,"readonly",&readonly);return !edit||!readonly;
}
static ViewNode *box(AsterView *v,AsterNode *n,uint32_t *index)
{
    for(uint32_t i=1;i<v->count;++i)if(v->nodes[i].node==n&&view_node_real(&v->nodes[i])&&v->nodes[i].control&&v->nodes[i].control->layout){if(index)*index=i;return &v->nodes[i];}
    return NULL;
}
AsterStatus view_editor_reveal(AsterView *v,AsterNode *n)
{
    AsterStatus status=aster_view_update(v);if(status!=ASTER_OK)return status;uint32_t index;ViewNode *b=box(v,n,&index);if(!b)return ASTER_OK;
    uint32_t at=n->edit->direction==2?n->edit->start:n->edit->end;AsterTextCaret c;
    status=aster_text_caret(b->control->layout,(AsterTextPosition){view_control_byte(b,at,true),ASTER_TEXT_DOWNSTREAM},&c);if(status!=ASTER_OK)return status;
    double x,y;view_scroll_offset(v,index,&x,&y);double left=c.x,top=c.y;
    double width=b->box.content_width-b->control->spin_width;
    if(left<x)x=left;else if(left+VIEW_CARET_WIDTH>x+width)x=left+VIEW_CARET_WIDTH-width;
    if(top<y)y=top;else if(top+c.height>y+b->box.content_height)y=top+c.height-b->box.content_height;
    return aster_view_scroll_to(v,n,x,y);
}
static AsterStatus boundary(AsterView *v,AsterNode *n,uint32_t units,bool next,uint32_t *out)
{
    AsterStatus status=aster_view_update(v);if(status!=ASTER_OK)return status;ViewNode *b=box(v,n,NULL);if(!b)return ASTER_NOT_FOUND;
    uint32_t byte;status=aster_text_grapheme_boundary(b->control->layout,view_control_byte(b,units,next),next,&byte);
    if(status==ASTER_OK)*out=view_control_units(b,byte);return status;
}
static AsterStatus edit(AsterView *v,AsterNode *n,const AsterInput *e,const char *type,AsterStringView text,int deletion)
{
    if(!view_editor_usable(v,n,true))return ASTER_OK;AsterStringView old;AsterStatus status=dom_edit_get(n,&old);if(status!=ASTER_OK)return status;
    if(!text.length&&!deletion)return ASTER_OK;
    DomUIEvent event={.kind=DOM_UI_INPUT,.input=e,.input_type=type,.data=text,.data_null=deletion!=0||!strcmp(type,"insertLineBreak"),.bubbles=true,.cancelable=true,.composed=true};
    bool cancelled=false;status=view_ui_event(v,n,"beforeinput",&event,&cancelled);
    if(status!=ASTER_OK||cancelled||!view_editor_usable(v,n,true))return status;
    status=dom_edit_get(n,&old);if(status!=ASTER_OK)return status;
    uint32_t start=n->edit->start,end=n->edit->end;
    if(deletion&&start==end){
        uint32_t other;status=boundary(v,n,start,deletion>0,&other);if(status!=ASTER_OK)return status;
        if(deletion>0)end=other;else start=other;
    }
    if(!text.length&&start==end)return ASTER_OK;
    bool changed=false;status=dom_edit_user_replace(n,text.data,text.length,start,end,&changed);if(status!=ASTER_OK)return status;
    event.cancelable=false;if(changed)status=view_ui_event(v,n,"input",&event,NULL);
    if(status==ASTER_OK&&view_editor_usable(v,n,false))status=view_editor_reveal(v,n);
    return status;
}
AsterStatus view_editor_text(AsterView *v,AsterNode *n,const AsterInput *e)
{
    if(view_composition_active(v)){AsterInput end=*e;end.type=ASTER_COMPOSITION_END;return view_composition_input(v,n,&end);}
    AsterStatus status=view_composition_finish(v);if(status!=ASTER_OK)return status;
    return edit(v,n,e,"insertText",(AsterStringView){e->text,e->text_length},0);
}
AsterStatus view_editor_key(AsterView *v,AsterNode *n,const AsterInput *e)
{
    if(!view_editor_usable(v,n,false)||view_composition_active(v))return ASTER_OK;
    if((e->modifiers&(ASTER_MOD_CONTROL|ASTER_MOD_META)) && !(e->modifiers&ASTER_MOD_ALT) &&
       (!strcmp(e->key,"a") || !strcmp(e->key,"A"))){
        AsterStringView value;AsterStatus status=dom_edit_get(n,&value);if(status!=ASTER_OK)return status;
        status=dom_edit_selection(n,0,n->edit->length,0,NULL);
        return status==ASTER_OK?view_editor_reveal(v,n):status;
    }
    if(!e->modifiers && dom_input_type(n)==DOM_INPUT_NUMBER &&
       (!strcmp(e->key,"ArrowUp") || !strcmp(e->key,"ArrowDown"))){
        if(!view_editor_usable(v,n,true))return ASTER_OK;
        return view_number_step(v,n,!strcmp(e->key,"ArrowDown")?-1:1,true);
    }
    bool whole=(e->modifiers&ASTER_MOD_CONTROL)!=0;
    if((e->modifiers&(ASTER_MOD_META|ASTER_MOD_ALT))||(whole&&strcmp(e->key,"Home")&&strcmp(e->key,"End")))return ASTER_OK;
    if(!strcmp(e->key,"Backspace"))return edit(v,n,e,"deleteContentBackward",(AsterStringView){"",0},-1);
    if(!strcmp(e->key,"Delete"))return edit(v,n,e,"deleteContentForward",(AsterStringView){"",0},1);
    if(!strcmp(e->key,"Enter"))return dom_is(n,"textarea")?edit(v,n,e,"insertLineBreak",(AsterStringView){"\n",1},0):view_editor_commit(v,n);
    bool left=!strcmp(e->key,"ArrowLeft"),right=!strcmp(e->key,"ArrowRight"),home=!strcmp(e->key,"Home"),end=!strcmp(e->key,"End");
    if(!left&&!right&&!home&&!end)return ASTER_OK;
    AsterStringView value;AsterStatus status=dom_edit_get(n,&value);if(status!=ASTER_OK)return status;
    struct DomEdit *d=n->edit;uint32_t at=d->direction==2?d->start:d->end,anchor=d->direction==2?d->end:d->start;
    bool shift=(e->modifiers&ASTER_MOD_SHIFT)!=0;
    if((home||end)&&whole)at=home?0:d->length;
    else if(home||end){
        status=aster_view_update(v);if(status!=ASTER_OK)return status;ViewNode *b=box(v,n,NULL);if(!b)return ASTER_OK;
        AsterTextCaret caret;status=aster_text_caret(b->control->layout,(AsterTextPosition){view_control_byte(b,at,true),ASTER_TEXT_DOWNSTREAM},&caret);if(status!=ASTER_OK)return status;
        const AsterTextLine *line=&aster_text_lines(b->control->layout)[caret.line];at=view_control_units(b,home?line->begin:line->end);
    }
    else if(!shift&&d->start!=d->end)at=left?d->start:d->end;
    else {status=boundary(v,n,at,right,&at);if(status!=ASTER_OK)return status;}
    if(!shift)anchor=at;
    status=dom_edit_selection(n,at<anchor?at:anchor,at>anchor?at:anchor,at<anchor?2:at>anchor?1:0,NULL);
    return status==ASTER_OK?view_editor_reveal(v,n):status;
}
AsterStatus view_control_offset_at(AsterView *v,uint32_t index,double px,double py,uint32_t *offset)
{
    ViewNode *b=&v->nodes[index];*offset=0;
    if(!b->control->layout || b->control->placeholder || !view_local_point(v,index,&px,&py))return ASTER_OK;
    double x,y;view_scroll_offset(v,index,&x,&y);
    AsterTextPosition pos;
    AsterStatus status=aster_text_hit_test(b->control->layout,(float)(px-b->x-b->control->x+x),
                                          (float)(py-b->y-b->control->y+y),&pos);
    if(status==ASTER_OK)*offset=view_control_units(b,pos.offset);
    return status;
}

AsterStatus view_editor_point(AsterView *v,AsterNode *n,const AsterInput *e,bool extend,uint32_t *anchor)
{
    AsterStatus status=view_composition_finish(v);if(status!=ASTER_OK||!view_editor_usable(v,n,false))return status;status=aster_view_update(v);if(status!=ASTER_OK)return status;
    uint32_t index;ViewNode *b=box(v,n,&index);if(!b)return ASTER_OK;
    uint32_t at=0;status=view_control_offset_at(v,index,e->x,e->y,&at);
    if(status!=ASTER_OK)return status;
    if(!extend)*anchor=at;
    status=dom_edit_selection(n,at<*anchor?at:*anchor,at>*anchor?at:*anchor,at<*anchor?2:at>*anchor?1:0,NULL);
    return status==ASTER_OK?view_editor_reveal(v,n):status;
}

AsterStatus view_editor_commit(AsterView *v,AsterNode *n)
{
    if(!dom_edit_commit(n))return ASTER_OK;
    if(v->owner->closed)return ASTER_CLOSED;
    if(n->document!=v->document||!view_ancestor(v->document->root,n))return ASTER_OK;
    return v->document->script_event?v->document->script_event(v->document->script,n,"change",true):ASTER_OK;
}

AsterStatus aster_view_caret_rect(AsterView *v,AsterRect *out)
{
    if(!v||!out)return ASTER_INVALID;*out=(AsterRect){0};
    DomWidget *w=view_ui_modal(v->ui);
    if(w) {
        if(w->kind!=UI_PROMPT || w->focus || !v->ui->caret.height)return ASTER_NOT_FOUND;
        *out=v->ui->caret;return ASTER_OK;
    }
    AsterNode *n=v->focus;if(!view_editor_usable(v,n,true)||!v->window_focused)return ASTER_NOT_FOUND;
    AsterStatus status=aster_view_update(v);if(status!=ASTER_OK)return status;
    uint32_t index;ViewNode *b=box(v,n,&index);if(!b)return ASTER_NOT_FOUND;
    uint32_t offset=n->edit->direction==2?n->edit->start:n->edit->end;
    return view_control_caret_geometry(v,index,offset,1,out);
}

static bool ascii_ci_eq(AsterStringView sv,const char *lit)
{
    size_t len=strlen(lit);
    if(sv.length!=len)return false;
    for(size_t i=0;i<len;++i)if(html_lower((unsigned char)sv.data[i])!=(unsigned char)lit[i])return false;
    return true;
}

static AsterImePurpose editor_ime_purpose(const AsterNode *n)
{
    if(!n)return ASTER_IME_PURPOSE_NONE;
    AsterStringView mode=aster_node_attribute(n,"inputmode",NULL);
    if(mode.length){
        if(ascii_ci_eq(mode,"none"))return ASTER_IME_PURPOSE_NONE;
        if(ascii_ci_eq(mode,"text"))return ASTER_IME_PURPOSE_TEXT;
        if(ascii_ci_eq(mode,"search"))return ASTER_IME_PURPOSE_SEARCH;
        if(ascii_ci_eq(mode,"url"))return ASTER_IME_PURPOSE_URL;
        if(ascii_ci_eq(mode,"email"))return ASTER_IME_PURPOSE_EMAIL;
        if(ascii_ci_eq(mode,"tel"))return ASTER_IME_PURPOSE_TEL;
        if(ascii_ci_eq(mode,"numeric"))return ASTER_IME_PURPOSE_NUMERIC;
        if(ascii_ci_eq(mode,"decimal"))return ASTER_IME_PURPOSE_DECIMAL;
    }
    if(dom_is(n,"textarea"))return ASTER_IME_PURPOSE_MULTILINE;
    switch(dom_input_type(n)){
    case DOM_INPUT_SEARCH: return ASTER_IME_PURPOSE_SEARCH;
    case DOM_INPUT_URL: return ASTER_IME_PURPOSE_URL;
    case DOM_INPUT_EMAIL: return ASTER_IME_PURPOSE_EMAIL;
    case DOM_INPUT_TEL: return ASTER_IME_PURPOSE_TEL;
    case DOM_INPUT_NUMBER: return ASTER_IME_PURPOSE_DECIMAL;
    case DOM_INPUT_PASSWORD: return ASTER_IME_PURPOSE_PASSWORD;
    default: return ASTER_IME_PURPOSE_TEXT;
    }
}

static AsterStatus query_ime_state(AsterView *v,bool allow_update,AsterImeState *out)
{
    *out=(AsterImeState){0};
    DomWidget *w=view_ui_modal(v->ui);
    if(w){
        if(w->kind==UI_PROMPT && !w->focus){
            out->active=true;
            out->composing=w->editing;
            out->purpose=ASTER_IME_PURPOSE_TEXT;
            out->caret=v->ui->caret;
            out->control=v->ui->caret;
        }
        return ASTER_OK;
    }
    AsterNode *n=v->focus;
    if(!view_editor_usable(v,n,true) || !v->window_focused)return ASTER_OK;
    if(allow_update && !v->busy){
        AsterStatus status=aster_view_update(v);
        if(status!=ASTER_OK)return status;
    }
    out->active=true;
    out->composing=view_composition_active(v);
    out->purpose=editor_ime_purpose(n);
    uint32_t index=0;ViewNode *b=box(v,n,&index);
    if(b){
        uint32_t offset=n->edit->direction==2?n->edit->start:n->edit->end;
        (void)view_control_caret_geometry(v,index,offset,1,&out->caret);
        out->control=view_client_bounds(v,index);
    }
    return ASTER_OK;
}

AsterStatus aster_view_ime_state(AsterView *v,AsterImeState *out)
{
    if(!v || !out)return ASTER_INVALID;
    return query_ime_state(v,true,out);
}

void aster_view_set_ime_callback(AsterView *v,AsterImeCallback cb,void *context)
{
    if(!v)return;
    v->ime_changed=cb;
    v->ime_context=context;
    v->ime_initialized=false;
}

static bool rect_nearly_eq(AsterRect a,AsterRect b)
{
    return fabs(a.x-b.x)<0.5 && fabs(a.y-b.y)<0.5 && fabs(a.width-b.width)<0.5 && fabs(a.height-b.height)<0.5;
}

void view_ime_notify(AsterView *v)
{
    if(!v || !v->ime_changed || v->owner->closed)return;
    AsterImeState state={0};
    if(query_ime_state(v,!v->busy,&state)!=ASTER_OK)return;
    if(v->ime_initialized &&
       state.active==v->last_ime.active &&
       state.composing==v->last_ime.composing &&
       state.purpose==v->last_ime.purpose &&
       rect_nearly_eq(state.caret,v->last_ime.caret) &&
       rect_nearly_eq(state.control,v->last_ime.control))
        return;
    v->last_ime=state;
    v->ime_initialized=true;
    ++v->owner->callback_depth;
    v->ime_changed(v->ime_context,v,&state);
    --v->owner->callback_depth;
}

AsterStatus view_control_caret_geometry(AsterView *v,uint32_t index,uint32_t offset,double width,AsterRect *out)
{
    ViewNode *b=&v->nodes[index];
    if(!b->control->layout){*out=(AsterRect){0};return ASTER_OK;}
    AsterTextCaret caret;
    AsterStatus status=aster_text_caret(b->control->layout,(AsterTextPosition){view_control_byte(b,offset,true),ASTER_TEXT_DOWNSTREAM},&caret);
    if(status!=ASTER_OK)return status;double x,y;view_scroll_offset(v,index,&x,&y);
    *out=view_client_rect(v,index,(AsterRect){b->x+b->control->x+caret.x-x,b->y+b->control->y+caret.y-y,width,caret.height});return ASTER_OK;
}
