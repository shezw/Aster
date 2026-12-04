/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "tree_internal.h"
static bool start(const HtmlToken *t,const char *s) { return t->type==HTML_START_TAG && token_is(t,s); }
static bool end(const HtmlToken *t,const char *s) { return t->type==HTML_END_TAG && token_is(t,s); }
static void clear_to(AsterHTMLParser *p,const char *names)
{ while (p->open.count && !dom_name_in(current(p),names)) tree_pop(p); }
static void implicit(AsterHTMLParser *p,const char *name)
{ HtmlToken t={.type=HTML_START_TAG,.name={(char *)name,strlen(name),0}}; tree_insert(p,&t,ASTER_NS_HTML,NULL); }
static bool table_scope(AsterHTMLParser *p,const char *name) { return tree_scope(p,name,NULL,HS_TABLE); }
static bool body_scope(AsterHTMLParser *p) { return table_scope(p,"tbody") || table_scope(p,"thead") || table_scope(p,"tfoot"); }
static void close_cell(AsterHTMLParser *p)
{
    tree_implied(p,NULL,false);
    if (!dom_name_in(current(p),"td th")) tree_error(p,"misnested-cell");
    while (p->open.count) { AsterNode *n=current(p); tree_pop(p); if (dom_name_in(n,"td th")) break; }
    tree_format_clear(p); p->mode=HM_ROW;
}
static bool fallback(AsterHTMLParser *p,const HtmlToken *t)
{ tree_error(p,"foster-parented-token"); bool saved=p->foster; p->foster=true; bool used=tree_body(p,t); p->foster=saved; return used; }
static bool hidden(const HtmlToken *t)
{
    for (size_t i=0;i<t->attribute_count;++i) if (!strcmp(html_string(&t->attributes[i].name),"type")) {
        const HtmlBuffer *b=&t->attributes[i].value;
        if (b->length!=6) return false;
        for (size_t j=0;j<6;++j) if (html_lower((unsigned char)b->data[j])!=(unsigned char)"hidden"[j]) return false;
        return true;
    }
    return false;
}
bool tree_table(AsterHTMLParser *p,const HtmlToken *t,HtmlInsertionMode mode)
{
    switch (mode) {
    case HM_TABLE:
        if (t->type==HTML_CHARACTER && dom_name_in(current(p),"table tbody template tfoot thead tr")) {
            html_buffer_clear(&p->pending_text); p->original_mode=p->mode; p->mode=HM_TABLE_TEXT; return false;
        }
        if (t->type==HTML_COMMENT || t->type==HTML_PI) { tree_comment(p,t,NULL); return true; }
        if (t->type==HTML_DOCTYPE) { tree_error(p,"doctype-in-table"); return true; }
        if (start(t,"caption")) {
            clear_to(p,"table template html"); tree_format_push(p,NULL,NULL); tree_insert(p,t,ASTER_NS_HTML,NULL); p->mode=HM_CAPTION; return true;
        }
        if (start(t,"colgroup")) { clear_to(p,"table template html"); tree_insert(p,t,ASTER_NS_HTML,NULL); p->mode=HM_COLGROUP; return true; }
        if (start(t,"col")) { clear_to(p,"table template html"); implicit(p,"colgroup"); p->mode=HM_COLGROUP; return false; }
        if (t->type==HTML_START_TAG && token_in(t,"tbody tfoot thead")) {
            clear_to(p,"table template html"); tree_insert(p,t,ASTER_NS_HTML,NULL); p->mode=HM_TABLE_BODY; return true;
        }
        if (t->type==HTML_START_TAG && token_in(t,"td th tr")) {
            clear_to(p,"table template html"); implicit(p,"tbody"); p->mode=HM_TABLE_BODY; return false;
        }
        if (start(t,"table")) {
            tree_error(p,"nested-table"); if (!table_scope(p,"table")) return true;
            tree_pop_until(p,"table"); tree_reset_mode(p); return false;
        }
        if (end(t,"table")) {
            if (!table_scope(p,"table")) { tree_error(p,"table-not-in-scope"); return true; }
            tree_pop_until(p,"table"); tree_reset_mode(p); return true;
        }
        if (t->type==HTML_END_TAG && token_in(t,"body caption col colgroup html tbody td tfoot th thead tr")) { tree_error(p,"unexpected-table-end-tag"); return true; }
        if ((t->type==HTML_START_TAG && token_in(t,"style script template")) || end(t,"template")) return tree_html(p,t,HM_HEAD);
        if (start(t,"input") && hidden(t)) {
            tree_error(p,"hidden-input-in-table"); tree_insert(p,t,ASTER_NS_HTML,NULL); tree_pop(p); p->acknowledged=true; return true;
        }
        if (start(t,"form")) {
            tree_error(p,"form-in-table");
            if (!p->form || p->template_count) { AsterNode *n=tree_insert(p,t,ASTER_NS_HTML,NULL); if (!p->template_count) p->form=n; tree_pop(p); }
            return true;
        }
        if (t->type==HTML_EOF) return tree_body(p,t);
        return fallback(p,t);
    case HM_TABLE_TEXT:
        if (t->type==HTML_CHARACTER) {
            if (!t->character) { tree_error(p,"null-in-table-text"); return true; }
            if (!html_buffer_append(p->document->owner,&p->pending_text,(const char *)&t->character,sizeof(t->character))) p->status=ASTER_NOMEM;
            return true;
        } else {
            bool spaces=true;
            for (size_t i=0;i<p->pending_text.length;i+=sizeof(uint32_t)) {
                uint32_t cp; memcpy(&cp,p->pending_text.data+i,sizeof(cp)); if (!html_space(cp)) { spaces=false; break; }
            }
            if (!spaces) tree_error(p,"nonspace-table-text");
            bool saved=p->foster; if (!spaces) p->foster=true;
            for (size_t i=0;i<p->pending_text.length && p->status==ASTER_OK;i+=sizeof(uint32_t)) {
                HtmlToken character={.type=HTML_CHARACTER}; memcpy(&character.character,p->pending_text.data+i,sizeof(uint32_t));
                if (spaces) tree_character(p,character.character); else tree_body(p,&character);
            }
            p->foster=saved; html_buffer_clear(&p->pending_text); p->mode=p->original_mode; return false;
        }
    case HM_CAPTION:
        if (end(t,"caption") || (t->type==HTML_START_TAG && token_in(t,"caption col colgroup tbody td tfoot th thead tr")) || end(t,"table")) {
            if (!table_scope(p,"caption")) { tree_error(p,"caption-not-in-scope"); return true; }
            tree_implied(p,NULL,false); if (!dom_is(current(p),"caption")) tree_error(p,"misnested-caption");
            tree_pop_until(p,"caption"); tree_format_clear(p); p->mode=HM_TABLE;
            return end(t,"caption");
        }
        if (t->type==HTML_END_TAG && token_in(t,"body col colgroup html tbody td tfoot th thead tr")) { tree_error(p,"unexpected-caption-end-tag"); return true; }
        return tree_body(p,t);
    case HM_COLGROUP:
        if (t->type==HTML_CHARACTER && html_space(t->character)) { tree_character(p,t->character); return true; }
        if (t->type==HTML_COMMENT || t->type==HTML_PI) { tree_comment(p,t,NULL); return true; }
        if (t->type==HTML_DOCTYPE) { tree_error(p,"doctype-in-colgroup"); return true; }
        if (start(t,"html")) return tree_body(p,t);
        if (start(t,"col")) { tree_insert(p,t,ASTER_NS_HTML,NULL); tree_pop(p); p->acknowledged=true; return true; }
        if (end(t,"col")) { tree_error(p,"end-tag-col"); return true; }
        if (start(t,"template") || end(t,"template")) return tree_html(p,t,HM_HEAD);
        if (t->type==HTML_EOF) return tree_body(p,t);
        if (!dom_is(current(p),"colgroup")) { tree_error(p,"colgroup-not-current"); return true; }
        tree_pop(p); p->mode=HM_TABLE; return end(t,"colgroup");
    case HM_TABLE_BODY:
        if (start(t,"tr")) { clear_to(p,"tbody tfoot thead template html"); tree_insert(p,t,ASTER_NS_HTML,NULL); p->mode=HM_ROW; return true; }
        if (t->type==HTML_START_TAG && token_in(t,"th td")) {
            tree_error(p,"missing-table-row"); clear_to(p,"tbody tfoot thead template html"); implicit(p,"tr"); p->mode=HM_ROW; return false;
        }
        if (t->type==HTML_END_TAG && token_in(t,"tbody tfoot thead")) {
            if (!table_scope(p,html_string(&t->name))) { tree_error(p,"table-section-not-in-scope"); return true; }
            clear_to(p,"tbody tfoot thead template html"); tree_pop(p); p->mode=HM_TABLE; return true;
        }
        if ((t->type==HTML_START_TAG && token_in(t,"caption col colgroup tbody tfoot thead")) || end(t,"table")) {
            if (!body_scope(p)) { tree_error(p,"no-table-section-in-scope"); return true; }
            clear_to(p,"tbody tfoot thead template html"); tree_pop(p); p->mode=HM_TABLE; return false;
        }
        if (t->type==HTML_END_TAG && token_in(t,"body caption col colgroup html td th tr")) { tree_error(p,"unexpected-table-section-end-tag"); return true; }
        return tree_table(p,t,HM_TABLE);
    case HM_ROW:
        if (t->type==HTML_START_TAG && token_in(t,"th td")) {
            clear_to(p,"tr template html"); tree_insert(p,t,ASTER_NS_HTML,NULL); p->mode=HM_CELL; tree_format_push(p,NULL,NULL); return true;
        }
        if (end(t,"tr") || (t->type==HTML_START_TAG && token_in(t,"caption col colgroup tbody tfoot thead tr")) || end(t,"table") ||
            (t->type==HTML_END_TAG && token_in(t,"tbody tfoot thead"))) {
            if (t->type==HTML_END_TAG && token_in(t,"tbody tfoot thead") && !table_scope(p,html_string(&t->name))) {
                tree_error(p,"table-section-not-in-scope"); return true;
            }
            if (!table_scope(p,"tr")) { tree_error(p,"row-not-in-scope"); return true; }
            clear_to(p,"tr template html"); tree_pop(p); p->mode=HM_TABLE_BODY; return end(t,"tr");
        }
        if (t->type==HTML_END_TAG && token_in(t,"body caption col colgroup html td th")) { tree_error(p,"unexpected-row-end-tag"); return true; }
        return tree_table(p,t,HM_TABLE);
    case HM_CELL:
        if (t->type==HTML_END_TAG && token_in(t,"td th")) {
            if (!table_scope(p,html_string(&t->name))) { tree_error(p,"cell-not-in-scope"); return true; }
            close_cell(p); return true;
        }
        if ((t->type==HTML_START_TAG && token_in(t,"caption col colgroup tbody td tfoot th thead tr")) ||
            (t->type==HTML_END_TAG && token_in(t,"table tbody tfoot thead tr"))) {
            if (t->type==HTML_END_TAG && !table_scope(p,html_string(&t->name))) { tree_error(p,"cell-ancestor-not-in-scope"); return true; }
            if (!table_scope(p,"td") && !table_scope(p,"th")) { tree_error(p,"no-cell-in-scope"); return true; }
            close_cell(p); return false;
        }
        if (t->type==HTML_END_TAG && token_in(t,"body caption col colgroup html")) { tree_error(p,"unexpected-cell-end-tag"); return true; }
        return tree_body(p,t);
    default: p->status=ASTER_CORRUPT; return true;
    }
}
