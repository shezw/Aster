/* Aster | Native font-face identity and document membership | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "font_registry.h"
#include "document_style_internal.h"
#include "serialize.h"

CssFontObject *css_font_new(Aster *a)
{
    CssFontObject *f=aster_allocate(a,sizeof(*f));
    if(f)*f=(CssFontObject){.references=1,.face={.owner=a,.weight={400,400},.stretch={100,100}}};
    return f;
}
void css_font_retain(CssFontObject *f){++f->references;}
void css_font_release(CssFontObject *f)
{
    if(!f || --f->references)return;
    Aster *a=f->face.owner;
    for(unsigned i=0;i<CSS_FACE_DESCRIPTOR_COUNT;++i)html_buffer_free(a,&f->specified[i]);
    html_buffer_free(a,&f->base);html_buffer_free(a,&f->binary);
    css_sheet_destroy(f->sheet);css_font_face_destroy(&f->face);aster_free(a,f);
}
static void loading(AsterDocument *document,bool started)
{
    if(started){if(!document->pending_fonts)++document->font_load_epoch;++document->pending_fonts;}
    else --document->pending_fonts;
}
void css_font_state(CssFontObject *f,CssFontState state)
{
    if(state==f->state)return;
    if(state==FONT_LOADING || f->state==FONT_LOADING){
        for(CssFontLink *p=f->memberships;p;p=p->object_next)loading(p->styles->document,state==FONT_LOADING);
    }
    f->state=state;if(f->state_changed)f->state_changed(f);
}
AsterStatus css_font_set_value(CssFontObject *f,CssFaceDescriptor key,AsterStringView value)
{
    HtmlBuffer copy={0};Aster *a=f->face.owner;
    if(key!=CSS_FACE_SRC && !html_buffer_append(a,&copy,value.data,value.length))return ASTER_NOMEM;
    AsterStatus status=css_font_descriptor(&f->face,key,value);
    if(key==CSS_FACE_FAMILY && f->from_script){
        /* A script can supply a literal family that cannot be represented
         * by an unquoted CSS identifier sequence without changing it. */
        bool quoted=value.length && (value.data[0]=='"' || value.data[0]=='\'');
        bool normalized=status==ASTER_OK && !quoted &&
            (value.length!=f->face.family.length || memcmp(value.data,html_string(&f->face.family),value.length));
        if(status==ASTER_INVALID || normalized){
            html_buffer_clear(&copy);
            status=css_serialize_string(a,value,&copy);
            if(status==ASTER_OK)status=css_font_descriptor(&f->face,key,(AsterStringView){copy.data,copy.length});
        }
    }
    if(status==ASTER_OK){html_buffer_free(a,&f->specified[key]);f->specified[key]=copy;}
    else html_buffer_free(a,&copy);
    return status;
}
static void invalidate(CssDocumentStyle *d)
{
    css_document_style_invalidate(d);
    if(d->document->view_fonts_changed)d->document->view_fonts_changed(d->document->view);
    aster_wake(d->owner);
}
uint64_t css_font_membership(const CssFontObject *f,const CssDocumentStyle *d)
{
    for(const CssFontLink *link=f->memberships;link;link=link->object_next)
        if(link->styles==d)return link->serial;
    return 0;
}
static CssFontLink *new_link(CssDocumentStyle *d,CssFontObject *object)
{
    CssFontLink *link=aster_allocate(d->owner,sizeof(*link));
    if(link){
        *link=(CssFontLink){.object=object,.object_next=object->memberships,.styles=d,.serial=++d->font_registry.serial};
        if(object->state==FONT_LOADING)loading(d->document,true);
        object->memberships=link;++d->font_registry.revision;css_font_retain(object);
    }
    return link;
}
static void unlink_font(Aster *a,CssFontLink *link)
{
    CssFontLink **p=&link->object->memberships;
    while(*p!=link)p=&(*p)->object_next;
    if(link->object->state==FONT_LOADING)loading(link->styles->document,false);
    *p=link->object_next;++link->styles->font_registry.revision;css_font_release(link->object);aster_free(a,link);
}
AsterStatus css_fonts_add(CssDocumentStyle *d,CssFontObject *f)
{
    CssFontRegistry *r=&d->font_registry;
    if(css_font_membership(f,d))return ASTER_OK;
    if(f->connected)return ASTER_INVALID;
    CssFontLink *link=new_link(d,f);if(!link)return ASTER_NOMEM;
    if(r->tail)r->tail->next=link;else r->members=link;r->tail=link;
    invalidate(d);return ASTER_OK;
}
bool css_fonts_remove(CssDocumentStyle *d,CssFontObject *f)
{
    CssFontRegistry *r=&d->font_registry;CssFontLink *prev=NULL;
    for(CssFontLink **p=&r->members;*p;prev=*p,p=&(*p)->next)if((*p)->object==f){
        CssFontLink *link=*p;*p=link->next;if(r->tail==link)r->tail=prev;
        unlink_font(d->owner,link);invalidate(d);return true;
    }
    return false;
}
void css_fonts_clear(CssDocumentStyle *d)
{
    CssFontRegistry *r=&d->font_registry;
    if(!r->members)return;
    while(r->members){CssFontLink *link=r->members;r->members=link->next;unlink_font(d->owner,link);}
    r->tail=NULL;invalidate(d);
}
void css_fonts_destroy(CssFontRegistry *r,Aster *a)
{
    while(r->rules){CssFontLink *p=r->rules;r->rules=p->next;p->object->connected=false;unlink_font(a,p);}
    while(r->members){CssFontLink *p=r->members;r->members=p->next;unlink_font(a,p);}
}
typedef struct {CssDocumentStyle *document;CssFontLink **position;} RuleTraversal;
static AsterStatus rule_face(CssSheet *sheet,uint32_t rule,uint32_t layer,void *opaque)
{
    RuleTraversal *visit=opaque;CssDocumentStyle *d=visit->document;CssFontLink **p=visit->position;
    while(*p && ((*p)->object->sheet!=sheet || (*p)->object->rule!=rule))p=&(*p)->next;
    CssFontLink *link=*p;
    if(link){if(p!=visit->position)++d->font_registry.revision;*p=link->next;}
    else{
        CssFontObject *object=css_font_new(d->owner);if(!object)return ASTER_NOMEM;
        object->sheet=sheet;css_sheet_retain(sheet);object->rule=rule;
        AsterStatus status=css_font_face_parse(sheet,rule,&object->face);
        /* Parsing errors clear the descriptor, including its allocator. */
        object->face.owner=d->owner;
        if(status==ASTER_OK){link=new_link(d,object);if(!link)status=ASTER_NOMEM;}
        css_font_release(object);if(status!=ASTER_OK || !link)return status;
    }
    link->next=*visit->position;*visit->position=link;visit->position=&link->next;
    if(link->object->layer!=layer){link->object->layer=layer;++d->font_registry.revision;}
    link->object->connected=true;return ASTER_OK;
}
AsterStatus css_fonts_refresh(CssDocumentStyle *d,uint64_t *revision)
{
    CssFontRegistry *r=&d->font_registry;RuleTraversal visit={d,&r->rules};
    AsterStatus status=css_document_font_faces(d,rule_face,&visit);
    if(status!=ASTER_OK)return status;
    while(*visit.position){CssFontLink *old=*visit.position;*visit.position=old->next;old->object->connected=false;unlink_font(d->owner,old);}
    if(revision)*revision=r->revision;
    return ASTER_OK;
}
AsterStatus css_fonts_visit(CssDocumentStyle *d,CssFontVisitor callback,void *context)
{
    CssFontRegistry *r=&d->font_registry;
    AsterStatus status=css_fonts_refresh(d,NULL);
    for(CssFontLink *p=r->rules;p && status==ASTER_OK;p=p->next)if(p->object->face.valid)status=callback(p->object,context);
    for(CssFontLink *p=r->members;p && status==ASTER_OK;p=p->next)status=callback(p->object,context);
    return status;
}
