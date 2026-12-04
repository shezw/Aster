/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "tree_internal.h"
static bool start(const HtmlToken *t,const char *s) { return t->type==HTML_START_TAG && token_is(t,s); }
static bool end(const HtmlToken *t,const char *s) { return t->type==HTML_END_TAG && token_is(t,s); }
static bool whitespace(const HtmlToken *t) { return t->type==HTML_CHARACTER && html_space(t->character); }
static bool comment(const HtmlToken *t) { return t->type==HTML_COMMENT || t->type==HTML_PI; }
static AsterNode *implicit(AsterHTMLParser *p,const char *name)
{ HtmlToken t={.type=HTML_START_TAG,.name={(char *)name,strlen(name),0}}; return tree_insert(p,&t,ASTER_NS_HTML,NULL); }
static void raw(AsterHTMLParser *p,const HtmlToken *t,HtmlTokenizerState state)
{ tree_insert(p,t,ASTER_NS_HTML,NULL); p->tokenizer.state=state; p->original_mode=p->mode; p->mode=HM_TEXT; }
static bool ascii_ci_equal(AsterStringView v,const char *word)
{
    size_t len=strlen(word);
    if (v.length!=len) return false;
    for (size_t i=0;i<len;++i) if (html_lower((unsigned char)v.data[i])!=(unsigned char)word[i]) return false;
    return true;
}
static AsterNode *attach_declarative_shadow(AsterHTMLParser *p,AsterNode *templ)
{
    if (!templ || !p->allow_declarative_shadow || p->status!=ASTER_OK) return NULL;
    AsterStringView mode=aster_node_attribute(templ,"shadowrootmode",NULL);
    bool open=ascii_ci_equal(mode,"open"), closed=ascii_ci_equal(mode,"closed");
    if (!open && !closed) return NULL;
    AsterNode *host=templ->parent;
    if (p->context && host && p->open.count && host==p->open.items[0]) host=p->context;
    if (!host || host->type!=ASTER_NODE_ELEMENT || host->template_content) return NULL;
    if (host->document->custom_shadow_disabled &&
        host->document->custom_shadow_disabled(host->document->script,host)) return NULL;
    DomShadow init={.closed=closed,.declarative=true};
    aster_node_attribute(templ,"shadowrootdelegatesfocus",&init.delegates_focus);
    aster_node_attribute(templ,"shadowrootclonable",&init.clonable);
    aster_node_attribute(templ,"shadowrootserializable",&init.serializable);
    AsterNode *shadow=NULL;
    AsterStatus status=dom_attach_shadow(host,&init,&shadow);
    if (status==ASTER_UNSUPPORTED) return NULL;
    if (status!=ASTER_OK) { p->status=status; return NULL; }
    if (templ->parent) dom_unlink(templ);
    return shadow;
}
static void close_template(AsterHTMLParser *p)
{
    tree_implied(p,NULL,true);
    if (!dom_is(current(p),"template")) tree_error(p,"misnested-template");
    tree_pop_until(p,"template"); tree_format_clear(p);
    tree_template_pop(p);
    tree_reset_mode(p);
}
static bool has_template(AsterHTMLParser *p)
{ for (size_t i=0;i<p->open.count;++i) if (dom_is(p->open.items[i],"template")) return true; return false; }
bool tree_html(AsterHTMLParser *p,const HtmlToken *t,HtmlInsertionMode mode)
{
    switch (mode) {
    case HM_INITIAL:
        if (whitespace(t)) return true;
        if (comment(t)) { tree_comment(p,t,p->document->root); return true; }
        if (t->type==HTML_DOCTYPE) {
            if (!token_is(t,"html") || t->public_present || (t->system_present && strcmp(html_string(&t->system_id),"about:legacy-compat"))) tree_error(p,"nonconforming-doctype");
            AsterNode *n=dom_new(p->document,ASTER_NODE_DOCTYPE,ASTER_NS_NONE,html_string(&t->name),NULL,0);
            if (!n) { p->status=ASTER_NOMEM; return true; }
            DomDocumentType *type=(DomDocumentType *)n;
            if (!html_buffer_append(p->document->owner,&type->public_id,html_string(&t->public_id),t->public_id.length) ||
                !html_buffer_append(p->document->owner,&type->system_id,html_string(&t->system_id),t->system_id.length)) p->status=ASTER_NOMEM;
            if (aster_node_insert(p->document->root,n,NULL)!=ASTER_OK) tree_error(p,"doctype-insertion-rejected");
            p->document->mode=tree_doctype_mode(t); p->mode=HM_BEFORE_HTML; return true;
        }
        tree_error(p,"missing-doctype"); p->document->mode=ASTER_QUIRKS; p->mode=HM_BEFORE_HTML; return false;
    case HM_BEFORE_HTML:
        if (t->type==HTML_DOCTYPE) { tree_error(p,"duplicate-doctype"); return true; }
        if (comment(t)) { tree_comment(p,t,p->document->root); return true; }
        if (whitespace(t)) return true;
        if (start(t,"html")) { tree_insert(p,t,ASTER_NS_HTML,NULL); p->mode=HM_BEFORE_HEAD; return true; }
        if (t->type==HTML_END_TAG && !token_in(t,"head body html br")) { tree_error(p,"end-tag-before-html"); return true; }
        implicit(p,"html"); p->mode=HM_BEFORE_HEAD; return false;
    case HM_BEFORE_HEAD:
        if (whitespace(t)) return true;
        if (comment(t)) { tree_comment(p,t,NULL); return true; }
        if (t->type==HTML_DOCTYPE) { tree_error(p,"doctype-before-head"); return true; }
        if (start(t,"html")) return tree_body(p,t);
        if (start(t,"head")) { p->head=tree_insert(p,t,ASTER_NS_HTML,NULL); p->mode=HM_HEAD; return true; }
        if (t->type==HTML_END_TAG && !token_in(t,"head body html br")) { tree_error(p,"end-tag-before-head"); return true; }
        p->head=implicit(p,"head"); p->mode=HM_HEAD; return false;
    case HM_HEAD:
        if (whitespace(t)) { tree_character(p,t->character); return true; }
        if (comment(t)) { tree_comment(p,t,NULL); return true; }
        if (t->type==HTML_DOCTYPE) { tree_error(p,"doctype-in-head"); return true; }
        if (start(t,"html")) return tree_body(p,t);
        if (t->type==HTML_START_TAG && token_in(t,"base basefont bgsound link meta")) {
            tree_insert(p,t,ASTER_NS_HTML,NULL); tree_pop(p); p->acknowledged=true; return true;
        }
        if (start(t,"title")) { raw(p,t,HT_RCDATA); return true; }
        if ((start(t,"noscript") && p->options.scripting) || (t->type==HTML_START_TAG && token_in(t,"noframes style"))) { raw(p,t,HT_RAWTEXT); return true; }
        if (start(t,"noscript")) { tree_insert(p,t,ASTER_NS_HTML,NULL); p->mode=HM_HEAD_NOSCRIPT; return true; }
        if (start(t,"script")) { raw(p,t,HT_SCRIPT); return true; }
        if (end(t,"head")) { tree_pop(p); p->mode=HM_AFTER_HEAD; return true; }
        if (start(t,"template")) {
            AsterNode *templ=tree_insert(p,t,ASTER_NS_HTML,NULL); tree_format_push(p,NULL,NULL); p->frameset_ok=false;
            p->mode=HM_TEMPLATE;
            AsterNode *shadow=attach_declarative_shadow(p,templ);
            tree_template_push(p,HM_TEMPLATE,templ,shadow); return true;
        }
        if (end(t,"template")) {
            if (!has_template(p)) tree_error(p,"template-not-open"); else close_template(p);
            return true;
        }
        if (start(t,"head") || (t->type==HTML_END_TAG && !token_in(t,"body html br"))) { tree_error(p,"unexpected-head-token"); return true; }
        tree_pop(p); p->mode=HM_AFTER_HEAD; return false;
    case HM_HEAD_NOSCRIPT:
        if (t->type==HTML_DOCTYPE) { tree_error(p,"doctype-in-noscript"); return true; }
        if (start(t,"html")) return tree_body(p,t);
        if (end(t,"noscript")) { tree_pop(p); p->mode=HM_HEAD; return true; }
        if (whitespace(t) || comment(t) || (t->type==HTML_START_TAG && token_in(t,"basefont bgsound link meta noframes style"))) return tree_html(p,t,HM_HEAD);
        if ((t->type==HTML_START_TAG && token_in(t,"head noscript")) || (t->type==HTML_END_TAG && !token_is(t,"br"))) { tree_error(p,"unexpected-noscript-token"); return true; }
        tree_error(p,"unexpected-noscript-content"); tree_pop(p); p->mode=HM_HEAD; return false;
    case HM_AFTER_HEAD:
        if (whitespace(t)) { tree_character(p,t->character); return true; }
        if (comment(t)) { tree_comment(p,t,NULL); return true; }
        if (t->type==HTML_DOCTYPE) { tree_error(p,"doctype-after-head"); return true; }
        if (start(t,"html")) return tree_body(p,t);
        if (start(t,"body")) { tree_insert(p,t,ASTER_NS_HTML,NULL); p->frameset_ok=false; p->mode=HM_BODY; return true; }
        if (start(t,"frameset")) { tree_insert(p,t,ASTER_NS_HTML,NULL); p->mode=HM_FRAMESET; return true; }
        if (t->type==HTML_START_TAG && token_in(t,"base basefont bgsound link meta noframes script style template title")) {
            tree_error(p,"head-token-after-head"); if (!nodes_push(p,&p->open,p->head)) return true;
            bool result=tree_html(p,t,HM_HEAD); ptrdiff_t at=nodes_index(&p->open,p->head);
            if (at>=0) nodes_remove(&p->open,(size_t)at); return result;
        }
        if (end(t,"template")) return tree_html(p,t,HM_HEAD);
        if (start(t,"head") || (t->type==HTML_END_TAG && !token_in(t,"body html br"))) { tree_error(p,"unexpected-after-head-token"); return true; }
        implicit(p,"body"); p->frameset_ok=true; p->mode=HM_BODY; return false;
    case HM_BODY: return tree_body(p,t);
    case HM_TEXT:
        if (t->type==HTML_CHARACTER) { tree_character(p,t->character); return true; }
        if (t->type==HTML_EOF) { tree_error(p,"eof-in-text-element"); tree_pop(p); p->mode=p->original_mode; return false; }
        if (t->type==HTML_END_TAG) {
            if (dom_is(current(p),"script") && p->options.scripting && !p->context && !p->inert_template_count) p->pending_script=current(p);
            tree_pop(p); p->mode=p->original_mode; return true;
        }
        return true;
    case HM_TABLE: case HM_TABLE_TEXT: case HM_CAPTION: case HM_COLGROUP: case HM_TABLE_BODY: case HM_ROW: case HM_CELL:
        return tree_table(p,t,mode);
    case HM_TEMPLATE:
        if (t->type==HTML_CHARACTER || comment(t) || t->type==HTML_DOCTYPE) return tree_body(p,t);
        if ((t->type==HTML_START_TAG && token_in(t,"base basefont bgsound link meta noframes script style template title")) || end(t,"template")) return tree_html(p,t,HM_HEAD);
        if (t->type==HTML_END_TAG) { tree_error(p,"end-tag-in-template"); return true; }
        if (t->type==HTML_EOF) {
            if (!has_template(p)) { p->complete=true; return true; }
            tree_error(p,"eof-in-template"); tree_pop_until(p,"template"); tree_format_clear(p);
            tree_template_pop(p);
            tree_reset_mode(p); return false;
        }
        if (t->type==HTML_START_TAG && token_in(t,"caption colgroup tbody tfoot thead")) p->mode=HM_TABLE;
        else if (start(t,"col")) p->mode=HM_COLGROUP;
        else if (start(t,"tr")) p->mode=HM_TABLE_BODY;
        else if (t->type==HTML_START_TAG && token_in(t,"td th")) p->mode=HM_ROW;
        else p->mode=HM_BODY;
        if (p->template_count) p->templates[p->template_count-1].mode=p->mode;
        return false;
    case HM_AFTER_BODY:
        if (whitespace(t) || start(t,"html")) return tree_body(p,t);
        if (comment(t)) { tree_comment(p,t,p->open.count ? p->open.items[0] : p->document->root); return true; }
        if (t->type==HTML_DOCTYPE) { tree_error(p,"doctype-after-body"); return true; }
        if (end(t,"html")) {
            if (p->context) tree_error(p,"html-end-in-fragment"); else p->mode=HM_AFTER_AFTER_BODY;
            return true;
        }
        if (t->type==HTML_EOF) { p->complete=true; return true; }
        tree_error(p,"unexpected-after-body-token"); p->mode=HM_BODY; return false;
    case HM_FRAMESET:
        if (whitespace(t)) { tree_character(p,t->character); return true; }
        if (comment(t)) { tree_comment(p,t,NULL); return true; }
        if (t->type==HTML_DOCTYPE) { tree_error(p,"doctype-in-frameset"); return true; }
        if (start(t,"html")) return tree_body(p,t);
        if (start(t,"frameset")) { tree_insert(p,t,ASTER_NS_HTML,NULL); return true; }
        if (end(t,"frameset")) {
            if (dom_is(current(p),"html")) { tree_error(p,"frameset-end-at-root"); return true; }
            tree_pop(p); if (!p->context && !dom_is(current(p),"frameset")) p->mode=HM_AFTER_FRAMESET;
            return true;
        }
        if (start(t,"frame")) { tree_insert(p,t,ASTER_NS_HTML,NULL); tree_pop(p); p->acknowledged=true; return true; }
        if (start(t,"noframes")) return tree_html(p,t,HM_HEAD);
        if (t->type==HTML_EOF) { if (!dom_is(current(p),"html")) tree_error(p,"unclosed-frameset"); p->complete=true; return true; }
        tree_error(p,"unexpected-frameset-token"); return true;
    case HM_AFTER_FRAMESET:
        if (whitespace(t)) { tree_character(p,t->character); return true; }
        if (comment(t)) { tree_comment(p,t,NULL); return true; }
        if (t->type==HTML_DOCTYPE) { tree_error(p,"doctype-after-frameset"); return true; }
        if (start(t,"html")) return tree_body(p,t);
        if (end(t,"html")) { p->mode=HM_AFTER_AFTER_FRAMESET; return true; }
        if (start(t,"noframes")) return tree_html(p,t,HM_HEAD);
        if (t->type==HTML_EOF) { p->complete=true; return true; }
        tree_error(p,"unexpected-after-frameset-token"); return true;
    case HM_AFTER_AFTER_BODY: case HM_AFTER_AFTER_FRAMESET:
        if (comment(t)) { tree_comment(p,t,p->document->root); return true; }
        if (t->type==HTML_DOCTYPE || whitespace(t) || start(t,"html")) return tree_body(p,t);
        if (t->type==HTML_EOF) { p->complete=true; return true; }
        if (mode==HM_AFTER_AFTER_FRAMESET && start(t,"noframes")) return tree_html(p,t,HM_HEAD);
        tree_error(p,"unexpected-after-document-token");
        if (mode==HM_AFTER_AFTER_BODY) { p->mode=HM_BODY; return false; }
        return true;
    }
    p->status=ASTER_CORRUPT; return true;
}
