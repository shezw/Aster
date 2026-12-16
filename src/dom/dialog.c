/* Aster | Native HTML dialog lifecycle | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "dom_internal.h"

static bool within(const AsterNode *root,const AsterNode *node)
{
    for(;node;node=node->parent?node->parent:dom_shadow_host(node))if(node==root)return true;
    return false;
}
bool dom_dialog_open(AsterNode *node)
{
    bool present=false;
    aster_node_attribute(node,"open",&present);
    return present;
}
bool dom_modal(const AsterNode *node)
{ return dom_is(node,"dialog") && ((const DomDialog *)node)->modal; }

bool dom_dialog_allows(AsterDocument *doc,const AsterNode *node)
{ return !doc->top_modal || within(&doc->top_modal->node,node); }

const char *dom_dialog_closed_by(AsterNode *node)
{
    AsterStringView attr=aster_node_attribute(node,"closedby",NULL);
    static const char *const values[]={"any","closerequest","none"};
    for(size_t i=0;i<3;++i){
        const char *key=values[i];
        if(attr.length!=strlen(key))continue;
        size_t n=0;while(n<attr.length && (attr.data[n]|32)==key[n])++n;
        if(n==attr.length)return key;
    }
    return dom_modal(node)?"closerequest":"none";
}

void dom_dialog_unlink(DomDialog *dialog)
{
    if(!dialog->listed)return;
    AsterDocument *doc=dialog->node.document;
    if(doc->top_modal==dialog){
        doc->top_modal=dialog->older;
        while(doc->top_modal && !doc->top_modal->modal)doc->top_modal=doc->top_modal->older;
    }
    if(dialog->newer)dialog->newer->older=dialog->older;
    else doc->dialogs=dialog->older;
    if(dialog->older)dialog->older->newer=dialog->newer;
    dialog->older=dialog->newer=NULL;
    dialog->previous_focus=NULL;
    dialog->group=dialog->watcher=0;
    dialog->listed=dialog->modal=false;
}
/* Watchers created without intervening activation can share one Escape. */
static size_t groups(const AsterDocument *doc)
{
    uint64_t last=0;size_t count=0;
    for(const DomDialog *d=doc->dialogs;d;d=d->older)
        if(d->group && d->group!=last){last=d->group;++count;}
    return count;
}
void dom_dialog_sync(AsterNode *node)
{
    DomDialog *dialog=(DomDialog *)node;
    if(!dom_dialog_open(node)){
        dialog->group=dialog->watcher=0;
        if(!dialog->modal)dom_dialog_unlink(dialog);
        return;
    }
    AsterDocument *doc=node->document;
    if(dialog->watcher || !within(doc->root,node))return;
    uint64_t last=0;
    for(DomDialog *d=doc->dialogs;d && !last;d=d->older)last=d->group;
    dialog->watcher=++doc->watcher_serial;
    dialog->group=!last || groups(doc)<doc->allowed_close_groups?dialog->watcher:last;
    doc->next_close_group=true;
    if(dialog->listed)return;
    dialog->older=doc->dialogs;
    if(dialog->older)dialog->older->newer=dialog;
    doc->dialogs=dialog;
    dialog->listed=true;
}
void dom_dialog_detach(AsterNode *root)
{
    for(DomDialog *d=root->document->dialogs,*next;d;d=next){
        next=d->older;
        if(within(root,&d->node))dom_dialog_unlink(d);
        else if(within(root,d->previous_focus))d->previous_focus=NULL;
    }
}

static AsterStatus toggle_before(AsterNode *node,bool opening,AsterNode *source,bool *cancelled)
{
    AsterDocument *doc=node->document;
    DomUIEvent event={.kind=DOM_UI_TOGGLE,.related=source,.cancelable=opening,
                      .old_url=opening?(AsterStringView){"closed",6}:(AsterStringView){"open",4},
                      .new_url=opening?"open":"closed"};
    return doc->script_ui_event?doc->script_ui_event(doc->script,node,"beforetoggle",&event,cancelled):ASTER_OK;
}

AsterStatus dom_dialog_show(AsterNode *node,bool modal)
{
    DomDialog *dialog=(DomDialog *)node;
    AsterDocument *doc=node->document;
    if(dom_dialog_open(node))return modal==dialog->modal?ASTER_OK:ASTER_BUSY;
    if(modal && (!within(doc->root,node) || (!doc->view && !doc->script)))return ASTER_BUSY;
    bool cancelled=false;
    AsterStatus status=toggle_before(node,true,NULL,&cancelled);
    if(status!=ASTER_OK || cancelled || dom_dialog_open(node) ||
       (modal && (node->document!=doc || !within(doc->root,node))))return status;
    doc=node->document;
    status=aster_node_set_attribute(node,"open","",0);
    if(status!=ASTER_OK)return status;
    if(within(doc->root,node)){
        dom_dialog_sync(node);
        dialog->modal=modal;
        if(modal)doc->top_modal=dialog;
        dialog->previous_focus=doc->view_active?doc->view_active(doc->view):NULL;
    }
    if(doc->toggle_or_close_task)status=doc->toggle_or_close_task(node,false,true);
    if(status==ASTER_OK && doc->view_dialog_focus)status=doc->view_dialog_focus(doc->view,node);
    return status;
}
AsterStatus dom_dialog_result(AsterNode *node,AsterStringView value)
{
    DomDialog *dialog=(DomDialog *)node;
    HtmlBuffer next={0};
    if(value.length && !html_buffer_append(node->document->owner,&next,value.data,value.length))return ASTER_NOMEM;
    html_buffer_free(node->document->owner,&dialog->result);dialog->result=next;
    return ASTER_OK;
}
static AsterStatus close_dialog(AsterNode *node,const AsterStringView *result,bool request,bool history,bool *veto)
{
    if(!dom_dialog_open(node))return ASTER_OK;
    AsterDocument *doc=node->document;
    if(request){
        DomDialog *dialog=(DomDialog *)node;
        if(dialog->cancelling || !dialog->watcher || !within(doc->root,node))return ASTER_OK;
        uint64_t watcher=dialog->watcher;
        bool cancelled=false;
        DomUIEvent event={.kind=DOM_UI_EVENT,
            .cancelable=!history || (doc->history_activation && groups(doc)<doc->allowed_close_groups)};
        dialog->cancelling=true;
        AsterStatus status=doc->script_ui_event?doc->script_ui_event(doc->script,node,"cancel",&event,&cancelled):ASTER_OK;
        dialog->cancelling=false;
        if(cancelled){doc->history_activation=false;if(veto)*veto=true;}
        if(status!=ASTER_OK || cancelled || watcher!=dialog->watcher || !dom_dialog_open(node))return status;
    }
    AsterStatus status=toggle_before(node,false,NULL,NULL);
    if(status!=ASTER_OK || !dom_dialog_open(node))return status;
    doc=node->document;
    DomDialog *dialog=(DomDialog *)node;
    HtmlBuffer next={0};
    if(result && result->length && !html_buffer_append(doc->owner,&next,result->data,result->length))return ASTER_NOMEM;
    AsterNode *focus=dialog->previous_focus;
    bool restore=focus && (dialog->modal || (doc->view_active && within(node,doc->view_active(doc->view))));
    status=aster_node_remove_attribute(node,"open");
    if(status!=ASTER_OK){html_buffer_free(doc->owner,&next);return status;}
    dom_dialog_unlink(dialog);
    if(result){html_buffer_free(doc->owner,&dialog->result);dialog->result=next;}
    if(doc->toggle_or_close_task)status=doc->toggle_or_close_task(node,false,false);
    if(status==ASTER_OK && restore && doc->view_focus)status=doc->view_focus(doc->view,focus,true,-1);
    if(status==ASTER_OK && doc->toggle_or_close_task)status=doc->toggle_or_close_task(node,true,false);
    return status;
}

AsterStatus dom_dialog_close(AsterNode *node,const AsterStringView *result,bool request)
{ return close_dialog(node,result,request,false,NULL); }

AsterStatus dom_dialog_escape(AsterDocument *doc,bool *processed)
{
    AsterStatus status=ASTER_OK;
    DomDialog *first=doc->dialogs;
    while(first && !first->group)first=first->older;
    if(first){
        uint64_t group=first->group;
        size_t count=0;
        for(DomDialog *d=first;d;d=d->older){
            if(!d->group)continue;
            if(d->group!=group)break;
            ++count;
        }
        /* JS can remove, reopen or adopt a dialog from its cancel handler. */
        typedef struct { AsterNode *node; uint64_t watcher; } Pending;
        Pending local[4],*pending=local;
        if(count>4){
            if(count>SIZE_MAX/sizeof(*pending))return ASTER_LIMIT;
            pending=aster_allocate(doc->owner,count*sizeof(*pending));
            if(!pending)return ASTER_NOMEM;
        }
        size_t kept=0;
        for(DomDialog *d=first;d && kept<count;d=d->older)if(d->group==group){
            status=aster_node_retain(&d->node);if(status!=ASTER_OK)break;
            pending[kept++]=(Pending){&d->node,d->watcher};
        }
        bool veto=false;
        for(size_t i=0;i<kept && !veto && status==ASTER_OK;++i){
            DomDialog *d=(DomDialog *)pending[i].node;
            if(d->watcher!=pending[i].watcher || d->node.document!=doc || !strcmp(dom_dialog_closed_by(&d->node),"none"))continue;
            *processed=true;
            status=close_dialog(&d->node,NULL,true,true,&veto);
        }
        for(size_t i=0;i<kept;++i)aster_node_release(pending[i].node);
        if(pending!=local)aster_free(doc->owner,pending);
        if(doc->allowed_close_groups>1)--doc->allowed_close_groups;
    }
    if(status==ASTER_OK && !*processed && doc->popovers){
        for(DomPopover *p=doc->popovers;p;p=p->older){
            if(p->state==DOM_POPOVER_AUTO){
                *processed=true;
                return dom_popover_hide(p->node,true);
            }
        }
    }
    if(status==ASTER_OK && !*processed && doc->fullscreen){
        dom_fullscreen_set(doc,NULL);
        *processed=true;
    }
    return status;
}

static bool ascii_ci_eq(AsterStringView v,const char *lit)
{
    size_t len=strlen(lit);
    if(v.length!=len)return false;
    for(size_t i=0;i<len;++i)if(html_lower((unsigned char)v.data[i])!=(unsigned char)lit[i])return false;
    return true;
}
DomPopoverState dom_popover_state(const AsterNode *node)
{
    if(!node || node->type!=ASTER_NODE_ELEMENT || node->ns!=ASTER_NS_HTML)return DOM_POPOVER_NONE;
    bool present=false;
    AsterStringView val=aster_node_attribute(node,"popover",&present);
    if(!present)return DOM_POPOVER_NONE;
    if(!val.length || ascii_ci_eq(val,"auto"))return DOM_POPOVER_AUTO;
    if(ascii_ci_eq(val,"hint"))return DOM_POPOVER_HINT;
    return DOM_POPOVER_MANUAL;
}
bool dom_popover_open(const AsterNode *node)
{ return node && node->popover_open; }
static DomPopover *find_popover(AsterDocument *doc,const AsterNode *node)
{
    for(DomPopover *p=doc->popovers;p;p=p->older)if(p->node==node)return p;
    return NULL;
}
static void unlink_popover(AsterDocument *doc,DomPopover *p)
{
    if(p->newer)p->newer->older=p->older;
    else doc->popovers=p->older;
    if(p->older)p->older->newer=p->newer;
    p->node->popover_open=false;
    aster_free(doc->owner,p);
    dom_changed(doc);
}
static bool flat_within(const AsterNode *ancestor,const AsterNode *node)
{
    for(AsterNode *p=(AsterNode *)node;p;p=dom_flat_parent(p))if(p==ancestor)return true;
    return false;
}
static bool popover_ancestor_of(const DomPopover *candidate,const AsterNode *node,const AsterNode *source)
{
    if(flat_within(candidate->node,node))return true;
    if(source && flat_within(candidate->node,source))return true;
    return false;
}
AsterStatus dom_popover_show_source(AsterNode *node,AsterNode *source)
{
    DomPopoverState state=dom_popover_state(node);
    if(state==DOM_POPOVER_NONE)return ASTER_INVALID;
    AsterDocument *doc=node->document;
    if(node->popover_open)return ASTER_OK;
    if(!within(doc->root,node) || dom_modal(node))return ASTER_BUSY;
    if(source && (source->document!=doc || !within(doc->root,source)))source=NULL;
    bool cancelled=false;
    AsterStatus status=toggle_before(node,true,source,&cancelled);
    if(status!=ASTER_OK || cancelled || node->popover_open)return status;
    state=dom_popover_state(node);
    if(state==DOM_POPOVER_NONE || node->document!=doc || !within(doc->root,node) || dom_modal(node))return ASTER_OK;
    if(source && (source->document!=doc || !within(doc->root,source)))source=NULL;
    if(state==DOM_POPOVER_AUTO){
        for(;;){
            DomPopover *target=NULL;
            for(DomPopover *p=doc->popovers;p;p=p->older){
                if(p->state==DOM_POPOVER_AUTO && !popover_ancestor_of(p,node,source)){target=p;break;}
            }
            if(!target)break;
            status=dom_popover_hide(target->node,true);
            if(status!=ASTER_OK)return status;
        }
    }
    if(node->popover_open || dom_popover_state(node)==DOM_POPOVER_NONE || node->document!=doc || !within(doc->root,node))
        return ASTER_OK;
    DomPopover *entry=aster_allocate(doc->owner,sizeof(*entry));
    if(!entry)return ASTER_NOMEM;
    *entry=(DomPopover){.older=doc->popovers,.node=node,.invoker=source,.state=dom_popover_state(node)};
    if(doc->popovers)doc->popovers->newer=entry;
    doc->popovers=entry;
    node->popover_open=true;
    dom_changed(doc);
    if(doc->toggle_or_close_task)status=doc->toggle_or_close_task(node,false,true);
    return status;
}
AsterStatus dom_popover_show(AsterNode *node)
{ return dom_popover_show_source(node,NULL); }
AsterStatus dom_popover_hide(AsterNode *node,bool fire_events)
{
    if(!node)return ASTER_INVALID;
    if(!node->popover_open)return dom_popover_state(node)==DOM_POPOVER_NONE?ASTER_INVALID:ASTER_OK;
    AsterDocument *doc=node->document;
    DomPopover *entry=find_popover(doc,node);
    if(!entry){node->popover_open=false;return ASTER_OK;}
    if(entry->state==DOM_POPOVER_AUTO){
        while(entry->newer){
            DomPopover *top=doc->popovers;
            while(top && top!=entry && top->state!=DOM_POPOVER_AUTO)top=top->older;
            if(!top || top==entry)break;
            AsterStatus st=dom_popover_hide(top->node,fire_events);
            if(st!=ASTER_OK)return st;
            entry=find_popover(doc,node);
            if(!entry)return ASTER_OK;
        }
    }
    if(fire_events){
        AsterStatus status=toggle_before(node,false,NULL,NULL);
        if(status!=ASTER_OK || !node->popover_open)return status;
        doc=node->document;
        entry=find_popover(doc,node);
        if(!entry){node->popover_open=false;return ASTER_OK;}
    }
    unlink_popover(doc,entry);
    if(fire_events && doc->toggle_or_close_task)return doc->toggle_or_close_task(node,false,false);
    return ASTER_OK;
}
AsterStatus dom_popover_toggle_source(AsterNode *node,int force,AsterNode *source,bool *out_open)
{
    if(dom_popover_state(node)==DOM_POPOVER_NONE)return ASTER_INVALID;
    bool show=force<0?!node->popover_open:(force>0);
    AsterStatus status=show?dom_popover_show_source(node,source):dom_popover_hide(node,true);
    if(status==ASTER_OK && out_open)*out_open=node->popover_open;
    return status;
}
AsterStatus dom_popover_toggle(AsterNode *node,int force,bool *out_open)
{ return dom_popover_toggle_source(node,force,NULL,out_open); }
AsterNode *dom_popover_target_get(AsterNode *invoker,bool resolve_attr)
{
    if(!invoker || invoker->type!=ASTER_NODE_ELEMENT)return NULL;
    AsterDocument *doc=invoker->document;
    for(DomPopoverTarget *e=doc->popover_targets;e;e=e->next){
        if(e->invoker==invoker)return e->target;
    }
    if(!resolve_attr)return NULL;
    AsterStringView id=aster_node_attribute(invoker,"popovertarget",NULL);
    if(!id.length)return NULL;
    AsterNode *scope=dom_tree_root(invoker,false);
    for(AsterNode *n=scope;n;n=dom_subtree_next(n,scope)){
        if(n->type!=ASTER_NODE_ELEMENT)continue;
        AsterStringView nid=aster_node_attribute(n,"id",NULL);
        if(nid.length==id.length && !memcmp(nid.data,id.data,id.length))return n;
    }
    return NULL;
}
AsterStatus dom_popover_target_set(AsterNode *invoker,AsterNode *target)
{
    if(!invoker || invoker->type!=ASTER_NODE_ELEMENT)return ASTER_INVALID;
    AsterDocument *doc=invoker->document;
    DomPopoverTarget **slot=&doc->popover_targets;
    while(*slot && (*slot)->invoker!=invoker)slot=&(*slot)->next;
    if(!target){
        if(*slot){DomPopoverTarget *old=*slot;*slot=old->next;aster_free(doc->owner,old);}
        return ASTER_OK;
    }
    if(target->document!=doc)return ASTER_INVALID;
    if(*slot){(*slot)->target=target;return ASTER_OK;}
    DomPopoverTarget *entry=aster_allocate(doc->owner,sizeof(*entry));
    if(!entry)return ASTER_NOMEM;
    *entry=(DomPopoverTarget){.next=doc->popover_targets,.invoker=invoker,.target=target};
    doc->popover_targets=entry;
    return ASTER_OK;
}
void dom_popover_target_forget(AsterNode *node)
{
    if(!node || !node->document->popover_targets)return;
    AsterDocument *doc=node->document;
    for(DomPopoverTarget **slot=&doc->popover_targets;*slot;){
        DomPopoverTarget *e=*slot;
        if(e->invoker==node || e->target==node){*slot=e->next;aster_free(doc->owner,e);}
        else slot=&e->next;
    }
}
void dom_popover_sync(AsterNode *node)
{
    if(!node || !node->popover_open)return;
    DomPopover *entry=find_popover(node->document,node);
    if(!entry){node->popover_open=false;return;}
    DomPopoverState next=dom_popover_state(node);
    if(next==DOM_POPOVER_NONE || next!=entry->state)unlink_popover(node->document,entry);
}
void dom_popover_detach(AsterNode *root)
{
    AsterDocument *doc=root->document;
    for(DomPopover *p=doc->popovers,*next;p;p=next){
        next=p->older;
        if(within(root,p->node))unlink_popover(doc,p);
        else if(p->invoker && within(root,p->invoker))p->invoker=NULL;
    }
}
AsterStatus dom_popover_light_dismiss(AsterDocument *doc,const AsterNode *hit)
{
    if(!doc || !doc->popovers)return ASTER_OK;
    /* Find the topmost open auto popover containing hit (following invoker links
     * for nested portal popovers). Close everything newer than that ancestor. */
    DomPopover *keep=NULL;
    if(hit){
        for(DomPopover *p=doc->popovers;p;p=p->older){
            if(p->state==DOM_POPOVER_AUTO && flat_within(p->node,hit)){keep=p;break;}
        }
    }
    for(;;){
        DomPopover *target=NULL;
        for(DomPopover *p=doc->popovers;p;p=p->older){
            if(p==keep)break;
            if(p->state==DOM_POPOVER_AUTO){
                /* Keep ancestor popovers that contain keep's invoker chain. */
                bool protected=false;
                for(const DomPopover *c=keep;c && c->invoker;){
                    if(flat_within(p->node,c->invoker)){protected=true;break;}
                    DomPopover *owner=NULL;
                    for(DomPopover *q=c->older;q;q=q->older)
                        if(flat_within(q->node,c->invoker)){owner=q;break;}
                    c=owner;
                }
                if(!protected){target=p;break;}
            }
        }
        if(!target)break;
        AsterStatus st=dom_popover_hide(target->node,true);
        if(st!=ASTER_OK)return st;
        if(keep && !find_popover(doc,keep->node))keep=NULL;
    }
    return ASTER_OK;
}
bool dom_fullscreen(const AsterNode *node)
{ return node && node->document && node->document->fullscreen==node; }
bool dom_fullscreen_allows(AsterDocument *doc,const AsterNode *node)
{ return !doc || !doc->fullscreen || within(doc->fullscreen,node); }
void dom_fullscreen_set(AsterDocument *doc,AsterNode *node)
{
    if(!doc)return;
    if(node && (node->document!=doc || !within(doc->root,node)))node=NULL;
    if(doc->fullscreen==node)return;
    doc->fullscreen=node;
    dom_changed(doc);
}
void dom_fullscreen_detach(AsterNode *root)
{
    if(!root || !root->document || !root->document->fullscreen)return;
    if(within(root,root->document->fullscreen)){
        root->document->fullscreen=NULL;
        dom_changed(root->document);
    }
}
