/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "style_reuse.h"
typedef struct {CssSheet *sheet;uint32_t rule;CssOrigin origin;uint32_t layer;uint64_t specificity;} Match;
struct CssStyleReuse {
    Aster *owner;
    Match *matches;
    size_t count,capacity;
    uint64_t attributes,parent_version,computed_version,environment,root_version,document_revision;
    bool valid;
};
bool css_reuse_eligible(const NodeStyle *n)
{
    /* Effects and instance styles keep their existing reconciliation path.
     * Image/SVG presentation hints are outside the matched-rule sequence. */
    /* Exposed nodes also depend on matching selectors in enclosing scopes. */
    if(n && n->node->document->shadow_count && aster_node_attribute(n->node,"part",NULL).length)return false;
    if(n && n->motion){
        if(n->motion->animations)return false;
        for(unsigned i=0;i<CSS_MOTION_VALUE_COUNT;++i)
            if(css_transition_running(n->motion->values[i]))return false;
    }
    bool ok_ns=n && (n->node->ns==ASTER_NS_HTML
#if SVG_ENABLE
        || (n->node->ns==ASTER_NS_SVG && strcmp(html_string(&n->node->name),"style"))
#endif
    );
    return ok_ns && !n->pseudo && !dom_name_in(n->node,"td th style link") && !dom_image_input(n->node) &&
        (!n->computed || (!n->computed->animation_active && !css_document_animations_specified(n->computed)));
}
static void clear(CssStyleReuse *c)
{
    c->valid=false;
    for(size_t i=0;i<c->count;++i)css_sheet_destroy(c->matches[i].sheet);
    c->count=0;
}
void css_reuse_forget(CssDocumentStyle *d,NodeStyle *n)
{
    if(!n->reuse)return;
    clear(n->reuse);aster_free(d->owner,n->reuse->matches);aster_free(d->owner,n->reuse);n->reuse=NULL;
}
static uint64_t parent_input_version(const NodeStyle *n,const NodeStyle *parent)
{
    if(!parent)return 0;
    return n->computed->inherits_noninherited?parent->computed_version:parent->inherited_version;
}
bool css_reuse_probe(CssDocumentStyle *d,NodeStyle *n,NodeStyle *parent,CssReuseScan *scan)
{
    CssStyleReuse *c=n->reuse;
    if((d->has_containers && n->style_parent!=parent) || !css_reuse_eligible(n) || !n->computed || !c || !c->valid ||
       c->environment!=d->reuse_epoch || c->attributes!=n->node->attribute_revision ||
       c->computed_version!=n->computed_version || c->root_version!=d->reuse_root_version ||
       c->parent_version!=parent_input_version(n,parent))return false;
    *scan=(CssReuseScan){.cache=c,.probe=true,.equal=true,.same_document=c->document_revision==d->document->revision};return true;
}
bool css_reuse_probe_vis_pe(CssDocumentStyle *d,NodeStyle *n,NodeStyle *parent,CssReuseScan *scan)
{
    CssStyleReuse *c=n->reuse;
    if((d->has_containers && n->style_parent!=parent) || !parent || !parent->inherited_vis_pe_only || !css_reuse_eligible(n) || !n->computed || !c || !c->valid ||
       n->computed->inherits_noninherited ||
       c->environment!=d->reuse_epoch || c->attributes!=n->node->attribute_revision ||
       c->computed_version!=n->computed_version || c->root_version!=d->reuse_root_version ||
       c->parent_version!=parent->inherited_prev_version)return false;
    *scan=(CssReuseScan){.cache=c,.probe=true,.equal=true,.same_document=c->document_revision==d->document->revision};return true;
}
bool css_reuse_probe_vars(CssDocumentStyle *d,NodeStyle *n,NodeStyle *parent,CssReuseScan *scan)
{
    CssStyleReuse *c=n->reuse;
    if((d->has_containers && n->style_parent!=parent) || !parent || !parent->inherited_vars_only || !css_reuse_eligible(n) || !n->computed || !c || !c->valid ||
       n->computed->inherits_noninherited || n->computed->uses_variables ||
       c->environment!=d->reuse_epoch || c->attributes!=n->node->attribute_revision ||
       c->computed_version!=n->computed_version || c->root_version!=d->reuse_root_version ||
       c->parent_version!=parent->inherited_prev_version)return false;
    for(const NodeStyle *p=n->pseudos;p;p=p->pseudo_next){
        if(!p->computed || p->computed->uses_variables || p->motion || p->computed->animation_active ||
           css_document_animations_specified(p->computed))return false;
    }
    *scan=(CssReuseScan){.cache=c,.probe=true,.equal=true,.same_document=c->document_revision==d->document->revision};return true;
}
bool css_reuse_inline_valid(const CssDocumentStyle *d,const NodeStyle *n,const NodeStyle *parent)
{
    const CssStyleReuse *c=n?n->reuse:NULL;
    if(!c || !c->valid || (d->has_containers && n->style_parent!=parent) || !css_reuse_eligible(n) || !n->computed)return false;
    return c->environment==d->reuse_epoch && c->computed_version==n->computed_version &&
        c->root_version==d->reuse_root_version && c->parent_version==parent_input_version(n,parent);
}
void css_reuse_sync_attributes(NodeStyle *n)
{
    if(n && n->reuse && n->reuse->valid && n->reuse->attributes+1==n->node->attribute_revision)
        n->reuse->attributes=n->node->attribute_revision;
}
AsterStatus css_reuse_record(CssDocumentStyle *d,NodeStyle *n,CssReuseScan *scan)
{
    if(!n->reuse){n->reuse=aster_allocate(d->owner,sizeof(*n->reuse));if(!n->reuse)return ASTER_NOMEM;
        *n->reuse=(CssStyleReuse){.owner=d->owner};}
    clear(n->reuse);*scan=(CssReuseScan){.cache=n->reuse};return ASTER_OK;
}
AsterStatus css_reuse_match(CssReuseScan *scan,CssSheet *sheet,uint32_t rule,CssOrigin origin,uint32_t layer,uint64_t specificity)
{
    CssStyleReuse *c=scan->cache;
    if(scan->probe){
        if(scan->at>=c->count)scan->equal=false;
        else{const Match *m=&c->matches[scan->at];
            if(m->sheet!=sheet || m->rule!=rule || m->origin!=origin || m->layer!=layer || m->specificity!=specificity)scan->equal=false;}
        ++scan->at;return ASTER_OK;
    }
    if(c->count==c->capacity){
        size_t capacity=c->capacity?c->capacity*2:4;
        if(capacity<c->capacity || capacity>SIZE_MAX/sizeof(*c->matches))return ASTER_LIMIT;
        Match *next=aster_reallocate(c->owner,c->matches,capacity*sizeof(*next));if(!next)return ASTER_NOMEM;
        c->matches=next;c->capacity=capacity;
    }
    /* Retention prevents address reuse from confusing a replaced stylesheet
     * with the previous immutable parsed arena. Compare actual rule identity
     * and specificity; no probabilistic hash is used as a correctness gate. */
    css_sheet_retain(sheet);c->matches[c->count++]=(Match){sheet,rule,origin,layer,specificity};return ASTER_OK;
}
AsterStatus css_reuse_copy_matches(CssDocumentStyle *d,NodeStyle *node,CssStyleReuse *source)
{
    CssReuseScan record={0};
    AsterStatus status=css_reuse_record(d,node,&record);
    for(size_t i=0;i<source->count && status==ASTER_OK;++i){
        const Match *m=&source->matches[i];
        status=css_reuse_match(&record,m->sheet,m->rule,m->origin,m->layer,m->specificity);
    }
    return status;
}
bool css_reuse_matches(const CssReuseScan *scan)
{return scan->equal && scan->at==scan->cache->count;}
bool css_reuse_sheet_known(const CssReuseScan *scan,const CssSheet *sheet)
{
    for(size_t i=0;i<scan->cache->count;++i)if(scan->cache->matches[i].sheet==sheet)return true;
    return false;
}
bool css_reuse_static_match(const CssReuseScan *scan,CssSheet *sheet,uint32_t rule,CssOrigin origin,uint64_t *specificity)
{
    if(scan->at>=scan->cache->count)return false;
    const Match *m=&scan->cache->matches[scan->at];
    if(m->sheet!=sheet || m->rule!=rule || m->origin!=origin)return false;
    *specificity=m->specificity;return true;
}
void css_reuse_commit(CssDocumentStyle *d,NodeStyle *n,NodeStyle *parent)
{
    CssStyleReuse *c=n->reuse;if(!c)return;
    c->attributes=n->node->attribute_revision;c->parent_version=parent_input_version(n,parent);
    c->computed_version=n->computed_version;c->environment=d->reuse_epoch;c->root_version=d->reuse_root_version;c->valid=true;
    c->document_revision=d->document->revision;
}
