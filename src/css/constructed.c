/* Aster | Adopted styles in the author cascade | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "constructed.h"
#include "document_style_internal.h"
#include "media.h"

AsterStatus css_constructed_create(AsterDocument *doc,AsterStringView base,AsterStringView media,bool disabled,CssConstructed **out)
{
    *out=NULL;
    CssConstructed *s=aster_allocate(doc->owner,sizeof(*s));
    if(!s)return ASTER_NOMEM;
    *s=(CssConstructed){.document=doc,.references=1,.disabled=disabled};
    AsterStatus st=css_sheet_parse(doc->owner,"",0,&s->parsed);
    if(st==ASTER_OK && base.length && !html_buffer_append(doc->owner,&s->parsed->base,base.data,base.length))st=ASTER_NOMEM;
    if(st==ASTER_OK && media.length)st=css_tokenize(doc->owner,media.data,media.length,false,&s->media);
    if(st!=ASTER_OK){css_constructed_release(s);return st;}
    *out=s;
    return ASTER_OK;
}

void css_constructed_release(CssConstructed *s)
{
    if(!s || --s->references)return;
    Aster *a=s->parsed?s->parsed->owner:s->document->owner;
    html_buffer_free(a,&s->href);html_buffer_free(a,&s->title);
    css_sheet_destroy(s->parsed);
    css_syntax_destroy(&s->media);
    aster_free(a,s);
}

static void invalidate(CssDocumentStyle *d)
{
    d->sheet_scope.first=d->sheet_scope.last=NULL;
    d->source_revision=0;
    css_document_style_invalidate(d);
    if(d->document->view_invalidate)d->document->view_invalidate(d->document->view);
}

void css_constructed_changed(CssConstructed *s)
{
    if(s->associated && !s->owner_node)return;
    CssDocumentStyle *d=s->document->style;
    if(!d)return;
    if(s->references>1)invalidate(d);
}

AsterStatus css_constructed_parse(CssConstructed *s,AsterStringView text,CssSheet **out)
{
    AsterStatus st=css_sheet_parse(s->document->owner,text.data,text.length,out);
    if(st!=ASTER_OK)return st;
    CssSheet *sheet=*out;
    /* Constructed sheets never start imports; keep the parsed local rules. */
    aster_free(sheet->owner,sheet->imports);
    sheet->imports=NULL;sheet->import_count=sheet->import_capacity=0;
    HtmlBuffer *base=&s->parsed->base;
    if(base->length && !html_buffer_append(sheet->owner,&sheet->base,base->data,base->length)){
        css_sheet_destroy(sheet);*out=NULL;return ASTER_NOMEM;
    }
    return ASTER_OK;
}

void css_constructed_replace(CssConstructed *s,CssSheet *parsed)
{
    CssSheet *old=s->parsed;s->parsed=parsed;
    if(s->owner_node){
        NodeStyle *entry=s->owner_node->style_data;
        css_sheet_retain(parsed);
        css_sheet_destroy(entry->source.sheet);
        entry->source.sheet=parsed;
    }
    css_constructed_changed(s);
    css_sheet_destroy(old);
}

CssShadowStyles *css_shadow_styles(AsterDocument *doc,DomShadow *tree)
{
    if(!tree)return &((CssDocumentStyle *)doc->style)->sheet_scope;
    if(!tree->styles){
        tree->styles=aster_allocate(doc->owner,sizeof(*tree->styles));
        if(tree->styles)*tree->styles=(CssShadowStyles){0};
    }
    return tree->styles;
}

AsterStatus css_adopt_set(AsterNode *root,size_t index,CssConstructed *s)
{
    AsterDocument *doc=root->document;
    if(s->associated || s->document!=doc)return ASTER_DENIED;
    CssDocumentStyle *d;
    AsterStatus st=css_document_style_acquire(doc,&d);
    if(st!=ASTER_OK)return st;
    CssShadowStyles *scope=css_shadow_styles(doc,root->shadow);
    if(!scope)return ASTER_NOMEM;
    if(index>scope->adoption_count)return ASTER_INVALID;
    if(index<scope->adoption_count && scope->adoptions[index].handle==s)return ASTER_OK;
    if(index==scope->adoption_capacity){
        size_t cap=scope->adoption_capacity?scope->adoption_capacity*2:4;
        if(cap<=index || cap>SIZE_MAX/sizeof(*scope->adoptions))return ASTER_LIMIT;
        CssAdoption *items=aster_reallocate(d->owner,scope->adoptions,cap*sizeof(*items));
        if(!items)return ASTER_NOMEM;
        scope->adoptions=items;scope->adoption_capacity=cap;
    }
    invalidate(d);
    ++s->references;
    if(index<scope->adoption_count)css_constructed_release(scope->adoptions[index].handle);
    else ++scope->adoption_count;
    scope->adoptions[index]=(CssAdoption){.handle=s};
    return ASTER_OK;
}

AsterStatus css_adopt_truncate(AsterNode *root,size_t length)
{
    CssDocumentStyle *d=root->document->style;
    if(!d)return length?ASTER_INVALID:ASTER_OK;
    CssShadowStyles *scope=root->shadow?root->shadow->styles:&d->sheet_scope;
    if(!scope)return length?ASTER_INVALID:ASTER_OK;
    if(length>scope->adoption_count)return ASTER_INVALID;
    if(length==scope->adoption_count)return ASTER_OK;
    invalidate(d);
    while(scope->adoption_count>length)css_constructed_release(scope->adoptions[--scope->adoption_count].handle);
    return ASTER_OK;
}

void css_adopt_append_sources(CssDocumentStyle *d,CssShadowStyles *scope)
{
    for(size_t i=0;i<scope->adoption_count;++i){
        CssAdoption *a=&scope->adoptions[i];
        CssConstructed *s=a->handle;
        if(s->disabled || (s->media.count && !css_media_matches(&s->media,(CssRange){0,(uint32_t)s->media.count-1},&d->environment)))continue;
        a->source.sheet=s->parsed;
        css_document_append_source(scope,&a->source);
    }
}

void css_adopt_clear(CssDocumentStyle *d,CssShadowStyles *scope)
{
    aster_free(d->owner,scope->owners);scope->owners=NULL;scope->owner_count=scope->owner_capacity=0;
    css_layers_clear(d->owner,scope);
    while(scope->adoption_count)css_constructed_release(scope->adoptions[--scope->adoption_count].handle);
    aster_free(d->owner,scope->adoptions);
}
