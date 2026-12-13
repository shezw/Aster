/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "tree_internal.h"
#include "edit.h"
bool token_in(const HtmlToken *t,const char *names)
{
    const char *name=html_string(&t->name); size_t length=t->name.length;
    while (*names) { const char *end=strchr(names,' '); if (!end) end=names+strlen(names);
        if ((size_t)(end-names)==length && !memcmp(names,name,length)) return true;
        names=*end ? end+1 : end; }
    return false;
}
void tree_error(AsterHTMLParser *p,const char *code)
{
    ++p->errors;
    if (p->options.error) p->options.error(p->options.context,code,p->tokenizer.error_line,p->tokenizer.error_column);
}
bool nodes_push(AsterHTMLParser *p,HtmlNodes *v,AsterNode *n)
{
    if (v->count==v->capacity) {
        size_t capacity=v->capacity ? v->capacity*2 : 16;
        if (capacity<v->capacity || capacity>SIZE_MAX/sizeof(*v->items)) { p->status=ASTER_LIMIT; return false; }
        AsterNode **items=aster_reallocate(p->document->owner,v->items,capacity*sizeof(*items));
        if (!items) { p->status=ASTER_NOMEM; return false; }
        v->items=items; v->capacity=capacity;
    }
    v->items[v->count++]=n; return true;
}
ptrdiff_t nodes_index(HtmlNodes *v,AsterNode *n)
{ for (size_t i=0;i<v->count;++i) if (v->items[i]==n) return (ptrdiff_t)i; return -1; }
void nodes_remove(HtmlNodes *v,size_t i)
{ if (i<v->count) { memmove(v->items+i,v->items+i+1,(v->count-i-1)*sizeof(*v->items)); --v->count; } }
void tree_pop(AsterHTMLParser *p) { if (p->open.count) --p->open.count; }
void tree_pop_until(AsterHTMLParser *p,const char *name)
{ while (p->open.count) { AsterNode *n=current(p); tree_pop(p); if (dom_is(n,name)) break; } }
static bool boundary(AsterNode *n,HtmlScope scope)
{
    if (scope==HS_TABLE) return dom_name_in(n,"html table template");
    if (dom_name_in(n,"applet caption html table td th marquee object select template")) return true;
    if (scope==HS_BUTTON && dom_is(n,"button")) return true;
    if (scope==HS_LIST && dom_name_in(n,"ol ul")) return true;
    if (n->ns==ASTER_NS_MATHML) {
        const char *s=html_string(&n->name);
        return !strcmp(s,"mi") || !strcmp(s,"mo") || !strcmp(s,"mn") || !strcmp(s,"ms") || !strcmp(s,"mtext") || !strcmp(s,"annotation-xml");
    }
    if (n->ns==ASTER_NS_SVG) {
        const char *s=html_string(&n->name); return !strcmp(s,"foreignObject") || !strcmp(s,"desc") || !strcmp(s,"title");
    }
    return false;
}
bool tree_scope(AsterHTMLParser *p,const char *name,AsterNode *target,HtmlScope scope)
{
    for (size_t i=p->open.count;i;) {
        AsterNode *n=p->open.items[--i];
        if (target ? n==target : dom_is(n,name)) return true;
        if (boundary(n,scope)) return false;
    }
    return false;
}
bool tree_special(const AsterNode *n)
{
    if (!n) return false;
    if (n->ns!=ASTER_NS_HTML) return boundary((AsterNode *)n,HS_NORMAL);
    return dom_name_in(n,"address applet area article aside base basefont bgsound blockquote body br button caption center col colgroup dd details dir div dl dt embed fieldset figcaption figure footer form frame frameset h1 h2 h3 h4 h5 h6 head header hgroup hr html iframe img input keygen li link listing main marquee menu meta nav noembed noframes noscript object ol p param plaintext pre script search section select source style summary table tbody td template textarea tfoot th thead title tr track ul wbr xmp");
}
void tree_implied(AsterHTMLParser *p,const char *except,bool thorough)
{
    const char *names=thorough ? "caption colgroup dd dt li optgroup option p rb rp rt rtc tbody td tfoot th thead tr" : "dd dt li optgroup option p rb rp rt rtc";
    while (dom_name_in(current(p),names) && (!except || !dom_is(current(p),except))) tree_pop(p);
}
static AsterNode *template_target(const AsterHTMLParser *p,AsterNode *node)
{
    for (size_t i=p->template_count;i;) {
        --i;
        if (p->templates[i].element==node)
            return p->templates[i].shadow ? p->templates[i].shadow : node->template_content;
    }
    return node->template_content;
}
HtmlLocation tree_location(AsterHTMLParser *p,AsterNode *override)
{
    AsterNode *target=override ? override : current(p); HtmlLocation place={target,NULL};
    if (p->foster && dom_name_in(target,"table tbody tfoot thead tr")) {
        ptrdiff_t table=-1,templ=-1;
        for (size_t i=0;i<p->open.count;++i) {
            if (dom_is(p->open.items[i],"table")) table=(ptrdiff_t)i;
            if (dom_is(p->open.items[i],"template")) templ=(ptrdiff_t)i;
        }
        if (templ>=0 && templ>table) place=(HtmlLocation){template_target(p,p->open.items[templ]),NULL};
        else if (table<0) place=(HtmlLocation){p->open.count ? p->open.items[0] : p->document->root,NULL};
        else {
            AsterNode *n=p->open.items[table];
            if (n->parent) place=(HtmlLocation){n->parent,n};
            else place=(HtmlLocation){table>0 ? p->open.items[table-1] : p->document->root,NULL};
        }
    }
    if (place.parent && place.parent->template_content) place.parent=template_target(p,place.parent);
    return place;
}
void tree_merge_attributes(AsterHTMLParser *p,AsterNode *n,const HtmlToken *t,bool foreign)
{
    for (size_t i=0;i<t->attribute_count && p->status==ASTER_OK;++i) {
        const HtmlAttribute *a=&t->attributes[i]; if (a->duplicate) continue;
        const char *name=html_string(&a->name),*prefix=NULL; AsterNamespace ns=ASTER_NS_NONE;
        if (foreign) {
            if (!strncmp(name,"xlink:",6) && (!strcmp(name+6,"actuate") || !strcmp(name+6,"arcrole") ||
                !strcmp(name+6,"href") || !strcmp(name+6,"role") || !strcmp(name+6,"show") || !strcmp(name+6,"title") || !strcmp(name+6,"type"))) { ns=ASTER_NS_XLINK; prefix="xlink"; name+=6; }
            else if (!strcmp(name,"xml:lang") || !strcmp(name,"xml:space")) { ns=ASTER_NS_XML; prefix="xml"; name+=4; }
            else if (!strcmp(name,"xmlns")) ns=ASTER_NS_XMLNS;
            else if (!strcmp(name,"xmlns:xlink")) { ns=ASTER_NS_XMLNS; prefix="xmlns"; name+=6; }
            else if (n->ns==ASTER_NS_MATHML && !strcmp(name,"definitionurl")) name="definitionURL";
            else if (n->ns==ASTER_NS_SVG) {
                static const char *const adjusted[]={"attributeName","attributeType","baseFrequency","baseProfile","calcMode","clipPathUnits","diffuseConstant","edgeMode","filterUnits","glyphRef","gradientTransform","gradientUnits","kernelMatrix","kernelUnitLength","keyPoints","keySplines","keyTimes","lengthAdjust","limitingConeAngle","markerHeight","markerUnits","markerWidth","maskContentUnits","maskUnits","numOctaves","pathLength","patternContentUnits","patternTransform","patternUnits","pointsAtX","pointsAtY","pointsAtZ","preserveAlpha","preserveAspectRatio","primitiveUnits","refX","refY","repeatCount","repeatDur","requiredExtensions","requiredFeatures","specularConstant","specularExponent","spreadMethod","startOffset","stdDeviation","stitchTiles","surfaceScale","systemLanguage","tableValues","targetX","targetY","textLength","viewBox","viewTarget","xChannelSelector","yChannelSelector","zoomAndPan"};
                for (size_t j=0;j<sizeof(adjusted)/sizeof(adjusted[0]);++j) {
                    const char *candidate=adjusted[j]; size_t k=0;
                    while (name[k] && candidate[k] && (unsigned char)name[k]==html_lower((unsigned char)candidate[k])) ++k;
                    if (!name[k] && !candidate[k]) { name=candidate; break; }
                }
            }
        }
        bool found=false;
        for (size_t j=0;j<n->attribute_count;++j) if (n->attributes[j].ns==ns && !strcmp(html_string(&n->attributes[j].name),name)) { found=true; break; }
        if (!found) p->status=dom_attribute(n,ns,prefix,name,html_string(&a->value),a->value.length);
    }
}
static bool parser_style_source(AsterNode *node)
{
    if(dom_is(node,"style"))return true;
    if(!dom_is(node,"link"))return false;
    bool disabled=false;aster_node_attribute(node,"disabled",&disabled);if(disabled)return false;
    AsterStringView rel=aster_node_attribute(node,"rel",NULL);bool stylesheet=false;
    for(size_t at=0;at<rel.length;){
        while(at<rel.length && html_space((unsigned char)rel.data[at]))++at;
        size_t end=at;while(end<rel.length && !html_space((unsigned char)rel.data[end]))++end;
        const char *word=end-at==10?"stylesheet":end-at==9?"alternate":NULL;
        if(word){size_t i=0;while(i<end-at && html_lower((unsigned char)rel.data[at+i])==(unsigned char)word[i])++i;
            if(i==end-at){if(end-at==9)return false;stylesheet=true;}}
        at=end;
    }
    return stylesheet;
}
static AsterNode *insert_element(AsterHTMLParser *p,const HtmlToken *t,AsterNamespace ns,const char *override)
{
    if (p->status!=ASTER_OK) return NULL;
    const char *name=override ? override : html_string(&t->name);
    if (ns==ASTER_NS_SVG) name=tree_svg_name(name);
    HtmlLocation place=tree_location(p,NULL);
    if (!place.parent) place.parent=p->document->root;
    AsterDocument *doc=place.parent->document;
    AsterNode *n=NULL;
    if(!p->context && doc->custom_parse && ns==ASTER_NS_HTML){
        p->status=doc->custom_parse(doc,name,&n);
        if(p->status!=ASTER_OK)return NULL;
        /* A constructor can remove a foster-parenting insertion reference. */
        if(n){place=tree_location(p,NULL);if(!place.parent)place.parent=p->document->root;}
    }
    if(!n)n=dom_new(doc,ASTER_NODE_ELEMENT,ns,name,NULL,0);
    if (!n) { p->status=ASTER_NOMEM; return NULL; }
    if(n->script_flags & DOM_SCRIPT_ELEMENT){
        p->script_line_offset=(uint32_t)(p->tokenizer.line>INT32_MAX?INT32_MAX:p->tokenizer.line-1);
        p->script_column_offset=(uint32_t)(p->tokenizer.column>INT32_MAX?INT32_MAX:p->tokenizer.column-1);
        if(!p->runnable_fragment_scripts)n->script_flags &= ~DOM_SCRIPT_FORCE_ASYNC;
        if(!doc->inert_template){
            if(!p->context)n->script_flags |= DOM_SCRIPT_PARSER;
            else if(!p->runnable_fragment_scripts)n->script_flags |= DOM_SCRIPT_STARTED;
        }
    }
    if (t->attribute_count>1) {
        size_t unique=0;
        for (size_t i=0;i<t->attribute_count;++i) if (!t->attributes[i].duplicate) ++unique;
        p->status=dom_attributes_reserve(n,unique);
        if (p->status!=ASTER_OK) return n;
    }
    n->attributes_initializing=true;tree_merge_attributes(p,n,t,ns!=ASTER_NS_HTML);n->attributes_initializing=false;
    n->parser_stylesheet=!p->context && !p->inert_template_count && parser_style_source(n);
    if (p->status!=ASTER_OK || !nodes_push(p,&p->open,n)) return n;
    AsterStatus status=aster_node_insert(place.parent,n,place.before);
    if (status!=ASTER_OK) { if (status==ASTER_INVALID) tree_error(p,"invalid-tree-insertion"); else p->status=status; }
    else if(!p->inert_template_count && p->form && dom_tree_root(n,false)==dom_tree_root(p->form,false)) dom_form_parser_owner(n,p->form);
    return n;
}
AsterNode *tree_insert(AsterHTMLParser *p,const HtmlToken *t,AsterNamespace ns,const char *override)
{
    AsterDocument *doc=p->document;
    if(p->context || !doc->custom_drain)return insert_element(p,t,ns,override);
    ++doc->custom_parser_scope;
    AsterNode *n=insert_element(p,t,ns,override);
    doc->custom_drain(doc->script);
    --doc->custom_parser_scope;
    return n;
}
void tree_character(AsterHTMLParser *p,uint32_t c)
{
    HtmlLocation place=tree_location(p,NULL); if (!place.parent || place.parent->type==ASTER_NODE_DOCUMENT) return;
    AsterNode *before=place.before ? place.before->prev : place.parent->last;
    if (!before || before->type!=ASTER_NODE_TEXT) {
        before=dom_new(place.parent->document,ASTER_NODE_TEXT,ASTER_NS_NONE,NULL,NULL,0);
        if (!before) { p->status=ASTER_NOMEM; return; }
        dom_insert(place.parent,before,place.before);
    }
    if (!html_buffer_cp(p->document->owner,&before->data,c)) p->status=ASTER_NOMEM;
    else {
        dom_edit_children(before->parent);
        if (!p->context) {
            bool style_p = before->parent && ((before->parent->dom_flags & DOM_TAG_STYLE_LINK) ||
                (before->parent->ns==ASTER_NS_SVG && before->parent->name.length==5 && !strcmp(html_string(&before->parent->name),"style")));
            if (style_p) dom_changed(before->document);
            else dom_changed_dom(before->document);
        }
    }
}
void tree_comment(AsterHTMLParser *p,const HtmlToken *t,AsterNode *override)
{
    HtmlLocation place=override ? (HtmlLocation){override,NULL} : tree_location(p,NULL);
    if (!place.parent) place.parent=p->document->root;
    AsterNode *n=dom_new(place.parent->document,t->type==HTML_PI ? ASTER_NODE_PI : ASTER_NODE_COMMENT,
                        ASTER_NS_NONE,t->type==HTML_PI ? html_string(&t->name) : NULL,html_string(&t->data),t->data.length);
    if (!n) p->status=ASTER_NOMEM; else dom_insert(place.parent,n,place.before);
}
bool tree_template_push(AsterHTMLParser *p,HtmlInsertionMode mode,AsterNode *element,AsterNode *shadow)
{
    if (p->template_count==p->template_capacity) {
        size_t cap=p->template_capacity ? p->template_capacity*2 : 8;
        if (cap<p->template_capacity || cap>SIZE_MAX/sizeof(*p->templates)) { p->status=ASTER_LIMIT; return false; }
        HtmlTemplateEntry *m=aster_reallocate(p->document->owner,p->templates,cap*sizeof(*m));
        if (!m) { p->status=ASTER_NOMEM; return false; } p->templates=m; p->template_capacity=cap;
    }
    p->templates[p->template_count++]=(HtmlTemplateEntry){.mode=mode,.element=element,.shadow=shadow};
    if (!shadow) ++p->inert_template_count;
    return true;
}
void tree_template_pop(AsterHTMLParser *p)
{
    if (!p->template_count) return;
    if (!p->templates[--p->template_count].shadow && p->inert_template_count) --p->inert_template_count;
}
void tree_reset_mode(AsterHTMLParser *p)
{
    for (size_t i=p->open.count;i;) {
        --i; AsterNode *n=(i==0 && p->context) ? p->context : p->open.items[i];
        if (i && dom_name_in(n,"td th")) { p->mode=HM_CELL; return; }
        if (dom_is(n,"tr")) { p->mode=HM_ROW; return; }
        if (dom_name_in(n,"tbody thead tfoot")) { p->mode=HM_TABLE_BODY; return; }
        if (dom_is(n,"caption")) { p->mode=HM_CAPTION; return; }
        if (dom_is(n,"colgroup")) { p->mode=HM_COLGROUP; return; }
        if (dom_is(n,"table")) { p->mode=HM_TABLE; return; }
        if (dom_is(n,"template") && p->template_count) { p->mode=p->templates[p->template_count-1].mode; return; }
        if (i && dom_is(n,"head")) { p->mode=HM_HEAD; return; }
        if (dom_is(n,"body")) { p->mode=HM_BODY; return; }
        if (dom_is(n,"frameset")) { p->mode=HM_FRAMESET; return; }
        if (dom_is(n,"html")) { p->mode=p->head ? HM_AFTER_HEAD : HM_BEFORE_HEAD; return; }
        if (!i) { p->mode=HM_BODY; return; }
    }
    p->mode=HM_BODY;
}
