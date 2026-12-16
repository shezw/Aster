/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "control.h"
#include "../dom/editor_commands.h"
#include "../dom/live_range.h"
struct ViewComposition {
    Aster *owner;
    AsterNode *node;
    HtmlBuffer text;
    size_t references;
    uint64_t revision;
    uint32_t start,end;
    bool updated,ce_mode;
    uint32_t ce_units;
};
static void release(ViewComposition *c)
{
    if(!c||--c->references)return;Aster *a=c->owner;
    html_buffer_free(a,&c->text);aster_node_release(c->node);aster_free(a,c);
}
void view_composition_forget(AsterView *v)
{
    ViewComposition *c=v->composition;
    if(!c)return;
    v->composition=NULL;view_repaint_full(v);release(c);
}
static bool unchanged(AsterView *v,const ViewComposition *c)
{
    if(v->composition!=c)return false;
    if(c->ce_mode)return c->node && c->node->document==v->document && c->revision==v->document->revision;
    return c->node->edit&&c->revision==c->node->edit->value_revision;
}
static bool target_usable(AsterView *v,const ViewComposition *c)
{
    return c->ce_mode ? view_contenteditable_usable(v,c->node) : view_editor_usable(v,c->node,true);
}
bool view_composition_active(AsterView *v)
{ return v->composition&&unchanged(v,v->composition); }
bool view_composition_range(AsterView *v,AsterNode *n,uint32_t *begin,uint32_t *end)
{
    ViewComposition *c=v->composition;if(!c||c->ce_mode||c->node!=n||!unchanged(v,c)||!c->updated)return false;
    *begin=c->start;*end=c->end;return true;
}
static AsterStatus event(AsterView *v,ViewComposition *c,const AsterInput *source,const char *type,AsterStringView data,bool cancelable,bool *cancelled)
{
    const DomUIEvent e={.kind=DOM_UI_COMPOSITION,.input=source,.data=data,.bubbles=true,.cancelable=cancelable,.composed=true};
    return view_ui_event(v,c->node,type,&e,cancelled);
}
static AsterStatus finish(AsterView *v,ViewComposition *c,const AsterInput *source,bool valid)
{
    if(v->composition!=c)return ASTER_OK;
    /* A local reference keeps the event's data and target alive when script
     * detaches the control, changes focus or starts another composition. */
    if(!valid)v->composition_suppressed=true;
    view_composition_forget(v);
    if(v->owner->closed)return ASTER_CLOSED;
    if(valid&&c->updated&&!c->ce_mode){AsterStatus s=dom_edit_user_selection(c->node,c->end,c->end,0);if(s!=ASTER_OK)return s;}
    return event(v,c,source,"compositionend",valid&&c->updated?(AsterStringView){html_string(&c->text),c->text.length}:(AsterStringView){"",0},false,NULL);
}
AsterStatus view_composition_finish(AsterView *v)
{
    ViewComposition *c=v->composition;if(!c)return ASTER_OK;++c->references;
    AsterStatus status=finish(v,c,NULL,unchanged(v,c));release(c);return status;
}
static AsterStatus start(AsterView *v,AsterNode *n,const AsterInput *e)
{
    v->composition_suppressed=false;
    AsterStatus status=view_composition_finish(v);
    bool is_field=view_editor_usable(v,n,true);
    bool is_ce=!is_field && view_contenteditable_usable(v,n);
    if(status!=ASTER_OK||(!is_field && !is_ce))return status;
    ViewComposition *c=aster_allocate(v->owner,sizeof(*c));if(!c)return ASTER_NOMEM;
    if(is_field){
        AsterStringView value;status=dom_edit_get(n,&value);
        if(status!=ASTER_OK){aster_free(v->owner,c);return status;}
        *c=(ViewComposition){.owner=v->owner,.node=n,.references=1,.revision=n->edit->value_revision,.start=n->edit->start,.end=n->edit->end};
    }else{
        *c=(ViewComposition){.owner=v->owner,.node=n,.references=1,.revision=v->document->revision,.ce_mode=true};
    }
    status=aster_node_retain(n);if(status!=ASTER_OK){aster_free(v->owner,c);return status;}
    if(is_field)status=dom_edit_slice(n,c->start,c->end,&c->text);
    else if(v->document->selection && dom_point_order(v->document->selection->start,v->document->selection->end)!=0)
        status=dom_range_text(v->document->selection,&c->text);
    if(status==ASTER_OK){
        ++c->references;v->composition=c;bool cancelled=false;
        status=event(v,c,e,"compositionstart",(AsterStringView){html_string(&c->text),c->text.length},true,&cancelled);
        if(status!=ASTER_OK||cancelled||!unchanged(v,c)||!target_usable(v,c)){
            if(cancelled || !unchanged(v,c))v->composition_suppressed=true;
            if(v->composition==c)view_composition_forget(v);
        }
    }
    release(c);return status;
}
static AsterStatus update(AsterView *v,ViewComposition *c,const AsterInput *e,bool ending)
{
    if(!unchanged(v,c)||!target_usable(v,c))return finish(v,c,e,false);
    HtmlBuffer text={0};if(!html_buffer_append(v->owner,&text,e->text?e->text:"",e->text_length))return ASTER_NOMEM;
    AsterStringView data={html_string(&text),text.length};
    AsterStatus status=event(v,c,e,"compositionupdate",data,false,NULL);
    if(status==ASTER_OK&&unchanged(v,c)&&target_usable(v,c)){
        const DomUIEvent before={.kind=DOM_UI_INPUT,.input=e,.input_type="insertCompositionText",.data=data,.is_composing=true,.bubbles=true,.composed=true};
        status=view_ui_event(v,c->node,"beforeinput",&before,NULL);
    }
    if(status==ASTER_OK&&unchanged(v,c)&&target_usable(v,c)){
        if(c->ce_mode){
            AsterNode *host=dom_contenteditable_host(c->node);
            bool changed=false;
            if(host){
                if(c->updated && c->ce_units>0 && v->document->selection &&
                   v->document->selection->start.node->type==ASTER_NODE_TEXT &&
                   v->document->selection->start.offset>=c->ce_units){
                    DomPoint end_pt=v->document->selection->start;
                    DomPoint start_pt={end_pt.node,end_pt.offset-c->ce_units};
                    status=dom_selection_points(v->document,start_pt,end_pt);
                }
                if(status==ASTER_OK)status=dom_contenteditable_replace(v->document,host,data.data,data.length,0,false,&changed);
                if(status==ASTER_OK){
                    c->ce_units=dom_string_units(data.data,data.length);
                    c->revision=v->document->revision;
                    c->updated=true;
                    html_buffer_free(v->owner,&c->text);c->text=text;text=(HtmlBuffer){0};
                    if(changed){
                        const DomUIEvent input={.kind=DOM_UI_INPUT,.input=e,.input_type="insertCompositionText",.data={html_string(&c->text),c->text.length},.is_composing=true,.bubbles=true,.composed=true};
                        status=view_ui_event(v,c->node,"input",&input,NULL);
                    }
                    view_repaint_full(v);
                }
            }
        }else{
            bool changed=false;status=dom_edit_user_replace(c->node,data.data,data.length,c->start,c->end,&changed);
            if(status==ASTER_OK){
                struct DomEdit *edit=c->node->edit;
                if(dom_input_type(c->node)==DOM_INPUT_NUMBER){
                    /* A numeric edit can discard some or all of the IME text.
                     * Anchor the next replacement to the range actually inserted
                     * so a subsequent commit cannot overwrite adjacent digits. */
                    if(changed)c->end=edit->end;
                }else{
                    uint64_t end=(uint64_t)c->start+dom_string_units(data.data,data.length);
                    c->end=end>edit->length?edit->length:(uint32_t)end;
                }
                if(c->start>c->end)c->start=c->end;
                c->revision=edit->value_revision;c->updated=true;html_buffer_free(v->owner,&c->text);c->text=text;text=(HtmlBuffer){0};
                const char *raw=e->text?e->text:"";
                uint32_t sel_start=e->selection_start>e->text_length?(uint32_t)e->text_length:e->selection_start;
                uint32_t sel_len=e->selection_length>e->text_length-sel_start?(uint32_t)(e->text_length-sel_start):e->selection_length;
                uint32_t begin=ending?c->end:c->start+dom_string_units(raw,sel_start);
                uint32_t end_selection=ending?c->end:begin+dom_string_units(raw+sel_start,sel_len);
                if(begin>c->end)begin=c->end;
                if(end_selection>c->end)end_selection=c->end;
                status=dom_edit_user_selection(c->node,begin,end_selection,0);
                if(status==ASTER_OK&&changed){
                    const DomUIEvent input={.kind=DOM_UI_INPUT,.input=e,.input_type="insertCompositionText",.data={html_string(&c->text),c->text.length},.is_composing=true,.bubbles=true,.composed=true};
                    status=view_ui_event(v,c->node,"input",&input,NULL);
                }
                view_repaint_full(v);
            }
        }
    }
    html_buffer_free(v->owner,&text);
    if(status==ASTER_OK&&v->composition==c){
        if(!unchanged(v,c)||!target_usable(v,c))status=finish(v,c,e,false);
        else if(!c->ce_mode)status=view_editor_reveal(v,c->node);
    }
    return status;
}
AsterStatus view_composition_input(AsterView *v,AsterNode *n,const AsterInput *e)
{
    if(e->type==ASTER_COMPOSITION_START)return start(v,n,e);
    ViewComposition *c=v->composition;
    if(!c){
        if(v->composition_suppressed){
            if(e->type==ASTER_COMPOSITION_END)v->composition_suppressed=false;
            return ASTER_OK;
        }
        /* Harden against hosts that emit UPDATE or END without a preceding START. */
        if(!e->text_length || (!view_editor_usable(v,n,true) && !view_contenteditable_usable(v,n)))return ASTER_OK;
        if(e->type==ASTER_COMPOSITION_END)return view_editor_text(v,n,e);
        AsterInput begin=*e;begin.type=ASTER_COMPOSITION_START;begin.text=NULL;begin.text_length=0;begin.selection_start=0;begin.selection_length=0;
        AsterStatus st=start(v,n,&begin);
        if(st!=ASTER_OK || !v->composition)return st;
        c=v->composition;
    }
    ++c->references;
    bool ending=e->type==ASTER_COMPOSITION_END;
    bool same=c->text.length==e->text_length&&(!e->text_length||!memcmp(html_string(&c->text),e->text,e->text_length));
    AsterStatus status=ASTER_OK;
    if(!ending||(!same&&(c->updated||e->text_length))||(!c->updated&&e->text_length))status=update(v,c,e,ending);
    if(status==ASTER_OK&&ending&&v->composition==c)status=finish(v,c,e,unchanged(v,c));
    if(status!=ASTER_OK&&v->composition==c&&!unchanged(v,c))view_composition_forget(v);
    if(ending)v->composition_suppressed=false;
    release(c);return status;
}
