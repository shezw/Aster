/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "edit.h"
#include "select.h"
#include "named.h"
#include "validation.h"
AsterStringView dom_control_attr(const AsterNode *n,const char *name,bool *present)
{
    if(present)*present=false;
    for(size_t i=0;i<n->attribute_count;++i){const DomAttribute *a=&n->attributes[i];
        if(a->ns==ASTER_NS_NONE&&!a->prefix.length&&!strcmp(html_string(&a->name),name)){
            if(present)*present=true;return (AsterStringView){html_string(&a->value),a->value.length};}}
    return (AsterStringView){"",0};
}
static bool has(const AsterNode *n,const char *name)
{bool found;dom_control_attr(n,name,&found);return found;}
static AsterNode *root(const AsterNode *n)
{while(n->parent)n=n->parent;return (AsterNode *)n;}
AsterNode *dom_subtree_next(AsterNode *n,AsterNode *r)
{if(n->first)return n->first;while(n!=r&&!n->next)n=n->parent;return n==r?NULL:n->next;}
static bool equal(AsterStringView a,AsterStringView b)
{return a.length==b.length&&(!a.length||!memcmp(a.data,b.data,a.length));}
static AsterNode *id(AsterNode *r,AsterStringView name)
{
    if(!name.length)return NULL;
    for(AsterNode *n=r;n;n=dom_subtree_next(n,r)){bool present;AsterStringView value=dom_control_attr(n,"id",&present);if(present&&equal(name,value))return n;}return NULL;
}
bool dom_form_associated(const AsterNode *n)
{return n && n->type==ASTER_NODE_ELEMENT && n->ns==ASTER_NS_HTML && dom_form_control_name(html_string(&n->name));}
bool dom_control_disabled(const AsterNode *n)
{
    if(!n||!dom_name_in(n,"button input select textarea fieldset option optgroup"))return false;
    if(has(n,"disabled"))return true;
    if(dom_is(n,"option")){
        for(const AsterNode *p=n->parent;p;p=p->parent){if(dom_name_in(p,"select hr datalist option"))break;if(dom_is(p,"optgroup"))return has(p,"disabled");}return false;
    }
    if(dom_is(n,"optgroup"))return false;
    for(const AsterNode *p=n->parent;p;p=p->parent)if(dom_is(p,"fieldset")&&has(p,"disabled")){
        const AsterNode *legend=p->first;while(legend&&!dom_is(legend,"legend"))legend=legend->next;
        const AsterNode *a=n;while(a&&a!=legend)a=a->parent;if(!a)return true;
    }
    return false;
}
bool dom_picker_mutable(const AsterNode *n)
{
    if(dom_control_disabled(n))return false;
    if(dom_is(n,"select"))return true;
    if(!dom_is(n,"input"))return false;
    DomInputType type=dom_input_type(n);
    bool readonly_applies=type<=DOM_INPUT_EMAIL || type==DOM_INPUT_NUMBER ||
                          (type>=DOM_INPUT_DATE && type<=DOM_INPUT_DATETIME);
    return !readonly_applies || !has(n,"readonly");
}

static AsterStatus note_picker_box(void *found,const double rect[4])
{
    (void)rect;
    *(bool *)found=true;
    return ASTER_OK;
}

/* Used by click activation on color/file and by both showPicker methods. */
AsterStatus dom_picker_if_applicable(AsterNode *node,AsterDocument *realm)
{
    if(!dom_picker_mutable(node) || !aster_document_consume_user_activation(realm))return ASTER_OK;
    AsterDocument *doc=node->document;
    return doc->view_picker?doc->view_picker(doc->view,node):ASTER_OK;
}

AsterStatus dom_show_picker(AsterNode *node,AsterDocument *realm)
{
    if(!dom_picker_mutable(node))return ASTER_INVALID;
    /* The current Window host creates exclusively top-level contexts. A child
     * navigable must check its top-level origin here before testing activation. */
    if(!dom_transient_activation(realm))return ASTER_DENIED;
    AsterDocument *doc=node->document;
    if(dom_is(node,"select")){
        bool rendered=false;
        AsterStatus status=doc->view_rects?doc->view_rects(doc->view,node,note_picker_box,&rendered):ASTER_OK;
        if(status!=ASTER_OK)return status;
        if(!rendered)return ASTER_UNSUPPORTED;
    }
    return dom_picker_if_applicable(node,realm);
}

bool dom_radio_group(const AsterNode *a,const AsterNode *b)
{
    if(!a||!b||!dom_is(a,"input")||!dom_is(b,"input")||dom_input_type(a)!=DOM_INPUT_RADIO||dom_input_type(b)!=DOM_INPUT_RADIO||a->form_owner!=b->form_owner||root(a)!=root(b))return false;
    if(a==b)return true;
    AsterStringView name=dom_control_attr(a,"name",NULL);return name.length&&equal(name,dom_control_attr(b,"name",NULL));
}
static void exclude(AsterNode *n)
{
    if(!n->checked||!dom_is(n,"input")||dom_input_type(n)!=DOM_INPUT_RADIO)return;
    AsterNode *r=root(n);for(AsterNode *p=r;p;p=dom_subtree_next(p,r))if(p!=n&&p->checked&&dom_radio_group(n,p))p->checked=false;
}
void dom_checked_set(AsterNode *n,bool value,bool dirty)
{n->checked=value;if(dirty){n->checked_dirty=true;n->user_interacted=true;}exclude(n);dom_changed(n->document);}
AsterNode *dom_radio_checked(AsterNode *n)
{
    AsterNode *r=root(n);for(AsterNode *p=r;p;p=dom_subtree_next(p,r))if(p->checked&&(p==n||dom_radio_group(n,p)))return p;return NULL;
}
/* A single live ValidityState can also refer to an ownerless control in a
 * detached subtree. Scratch tables used for a whole form are unnecessary here. */
bool dom_radio_value_missing(AsterNode *n)
{
    if(n->checked || !dom_control_attr(n,"name",NULL).length)return false;
    bool required=has(n,"required");
    AsterNode *tree=root(n);
    for(AsterNode *p=tree;p;p=dom_subtree_next(p,tree)){
        if(p==n || (!p->checked && (required || !has(p,"required"))) || !dom_radio_group(n,p))continue;
        if(p->checked)return false;
        required=true;
    }
    return required;
}
static void owner(AsterNode *n)
{
    bool image=dom_is(n,"img");
    if(!dom_form_associated(n) && !image)return;AsterNode *form=NULL,*r=root(n);bool present;
    AsterStringView named=dom_control_attr(n,"form",&present);present=present && !image;if(present)n->document->has_explicit_form=true;
    if(present&&dom_tree_root(r,true)==n->document->root){AsterNode *found=id(r,named);if(found&&dom_is(found,"form"))form=found;}
    else for(AsterNode *p=n->parent;p;p=p->parent)if(dom_is(p,"form")){form=p;break;}
    if(n->form_owner!=form){dom_named_owner_changed(n);if(n->form_owner)n->document->owner->dom_roots_changed=true;n->form_owner=form;dom_binding_changed(n);exclude(n);}
}
static void explicit_owners(AsterDocument *d)
{
    if(!d->has_explicit_form)return;AsterNode *r=d->root;
    for(AsterNode *n=r;n;n=dom_subtree_next(n,r))if(dom_form_associated(n)&&has(n,"form"))owner(n);
}
void dom_form_tree_changed(AsterNode *node)
{
    if(!(node->subtree_flags & DOM_SUBTREE_FORM_WORK))return;
    bool ids=false,forms=false,names=false;
    for(AsterNode *n=node;n;n=dom_subtree_next(n,node)){
        if(n->type!=ASTER_NODE_ELEMENT)continue;
        if(n->attribute_count && !ids)ids=has(n,"id");
        if(n->ns!=ASTER_NS_HTML)continue;
        uint16_t df=n->dom_flags;
        if(df & (DOM_TAG_FORM_CONTROL | DOM_TAG_IMG)){
            owner(n);
            if(n->checked)exclude(n);
            if((df & DOM_TAG_FORM_CONTROL) || n->form_owner || (n->attribute_count && (has(n,"name") || has(n,"id"))))
                names=true;
        }else if(df & DOM_TAG_FORM){
            forms=true;names=true;
        }else if(df & DOM_TAG_DIALOG){
            dom_dialog_sync(n);
        }else if(df & DOM_TAG_NAMED_DOC){
            names=true;
        }
    }
    if(names || ids)++node->document->named_epoch;
    if(ids)explicit_owners(node->document);
    /* Parser-associated controls can live outside the form's descendants. */
    if(forms)for(AsterNode *n=node->document->nodes;n;n=n->all_next)if(n->form_owner&&root(n)!=root(n->form_owner))owner(n);
}
void dom_form_parser_owner(AsterNode *n,AsterNode *form)
{
    if(!form || (!dom_form_associated(n) && !dom_is(n,"img")) || (!dom_is(n,"img") && has(n,"form")) || root(n)!=root(form) || n->form_owner==form)return;
    dom_named_owner_changed(n);++n->document->named_epoch;
    n->form_owner=form;dom_binding_changed(n);exclude(n);
}
void dom_form_attribute(AsterNode *n,AsterNamespace ns,const char *name)
{
    if(ns!=ASTER_NS_NONE)return;
    char c=name[0];
    if(c!='i' && c!='n' && c!='f' && c!='t' && c!='c')return;
    bool is_id=c=='i' && !strcmp(name,"id");
    bool is_name=c=='n' && !strcmp(name,"name");
    bool is_form=c=='f' && !strcmp(name,"form");
    bool is_type=c=='t' && !strcmp(name,"type");
    if(is_id || is_name || is_form || is_type)++n->document->named_epoch;
    bool is_input=(n->dom_flags & DOM_TAG_INPUT)!=0;
    if(is_input && c=='c' && !strcmp(name,"checked") && !n->checked_dirty)n->checked=has(n,"checked");
    if((n->dom_flags & DOM_TAG_FORM_CONTROL) && is_form){n->document->has_explicit_form=true;owner(n);}
    if(!n->attributes_initializing){
        if(is_input && ((c=='c' && !strcmp(name,"checked")) || is_name || is_type))exclude(n);
        if(is_id)explicit_owners(n->document);
    }
}
static bool labelable(AsterNode *n)
{return dom_name_in(n,"button meter output progress select textarea")||(dom_is(n,"input")&&dom_input_type(n)!=DOM_INPUT_HIDDEN);}
AsterNode *dom_label_control(AsterNode *n)
{
    bool present;AsterStringView value=dom_control_attr(n,"for",&present);
    if(present){AsterNode *found=id(root(n),value);return found&&labelable(found)?found:NULL;}
    for(AsterNode *p=n->first;p;p=dom_subtree_next(p,n))if(labelable(p))return p;return NULL;
}
AsterNode *dom_label_at(AsterNode *control, int64_t index, int64_t *count)
{
    AsterNode *tree = root(control);
    *count = 0;
    for (AsterNode *n = tree; n; n = dom_subtree_next(n, tree)) {
        if (dom_is(n, "label") && dom_label_control(n) == control) {
            if ((*count)++ == index) return n;
        }
    }
    return NULL;
}

AsterStatus dom_form_reset(AsterNode *form)
{
    if(form->document->owner->closed)return ASTER_CLOSED;
    AsterNode *r=root(form);
    for(AsterNode *n=r;n;n=dom_subtree_next(n,r))if(n->form_owner==form){
        n->user_interacted=false;
        if(dom_name_in(n,"input textarea")){
            AsterStatus status=dom_edit_reset(n);if(status!=ASTER_OK)return status;
            if(dom_is(n,"input")){n->checked_dirty=false;dom_checked_set(n,has(n,"checked"),false);}
        }else if(dom_is(n,"select")){
            for(AsterNode *p=dom_select_next(n,NULL);p;p=dom_select_next(n,p)){p->selected=has(p,"selected");p->selection_dirty=false;}
            dom_select_normalize(n);dom_select_pending(n);
        }
    }
    dom_changed(form->document);return dom_controls_flush(form->document);
}

static bool type_is(const AsterNode *n,const char *value)
{
    AsterStringView t=dom_control_attr(n,"type",NULL);size_t length=strlen(value);if(t.length!=length)return false;
    for(size_t i=0;i<length;++i)if(html_lower((unsigned char)t.data[i])!=(unsigned char)value[i])return false;return true;
}
const char *dom_button_type(const AsterNode *n)
{return type_is(n,"reset")?"reset":type_is(n,"button")?"button":"submit";}
bool dom_submit_button(const AsterNode *node)
{
    if (dom_is(node,"input")) {
        DomInputType type=dom_input_type(node);
        return type==DOM_INPUT_SUBMIT || type==DOM_INPUT_IMAGE;
    }
    if (!dom_is(node,"button")) return false;
    if (type_is(node,"submit")) return true;
    if (type_is(node,"reset") || type_is(node,"button")) return false;
    return !has(node,"command") && !has(node,"commandfor") && !dom_is(node->parent,"select");
}
AsterNode *dom_form_next_control(AsterNode *form,AsterNode *previous)
{
    AsterNode *tree=root(form);
    for(AsterNode *n=previous?dom_subtree_next(previous,tree):tree;n;n=dom_subtree_next(n,tree))
        if(n->form_owner==form && dom_form_associated(n))return n;
    return NULL;
}
AsterNode *dom_form_default_button(AsterNode *form)
{
    if (!form) return NULL;
    AsterNode *tree=root(form);
    for (AsterNode *n=tree;n;n=dom_subtree_next(n,tree))
        if (n->form_owner==form && dom_submit_button(n)) return n;
    return NULL;
}
unsigned dom_activation_kind(const AsterNode *n)
{
    if(dom_is(n,"input")){DomInputType t=dom_input_type(n);return t==DOM_INPUT_CHECKBOX?1:t==DOM_INPUT_RADIO?2:t==DOM_INPUT_RESET?3:t==DOM_INPUT_SUBMIT||t==DOM_INPUT_IMAGE?6:t==DOM_INPUT_COLOR||t==DOM_INPUT_FILE?9:5;}
    if(dom_is(n,"button"))return type_is(n,"reset")?3:dom_submit_button(n)?6:5;
    if(dom_is(n,"label"))return 4;
    if(dom_summary_owner(n))return 8;
    if(dom_name_in(n,"a area")&&has(n,"href"))return 7;
    if(dom_name_in(n,"select textarea"))return 5;
    return 0;
}
AsterStatus dom_activate_unobserved(AsterNode *n)
{
    for(;n;n=dom_flat_parent(n)){unsigned kind=dom_activation_kind(n);if(!kind)continue;if(dom_control_disabled(n))return ASTER_OK;
        if(kind==1){n->indeterminate=false;dom_checked_set(n,!n->checked,true);}
        else if(kind==2)dom_checked_set(n,true,true);
        else if(kind==3&&n->form_owner)return dom_form_reset(n->form_owner);
        else if(kind==8)return dom_details_activate(n);
        else if(kind==9)return dom_picker_if_applicable(n,n->document);
        else if(kind==7)return dom_follow_link(n,true);
        else if(kind==6&&n->form_owner)return dom_form_submit(n->form_owner,n,false,true);
        else if(kind==4){AsterNode *control=dom_label_control(n);if(control)return dom_activate_unobserved(control);}
        return ASTER_OK;
    }return ASTER_OK;
}
