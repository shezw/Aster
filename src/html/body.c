/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "tree_internal.h"
static const char *blocks="address article aside blockquote center details dialog dir div dl fieldset figcaption figure footer header hgroup main menu nav ol p search section summary ul";
static const char *headings="h1 h2 h3 h4 h5 h6";
static const char *formatting="a b big code em font i nobr s small strike strong tt u";
static void implicit(AsterHTMLParser *p,const char *name)
{ HtmlToken t={.type=HTML_START_TAG,.name={(char *)name,strlen(name),0}}; tree_insert(p,&t,ASTER_NS_HTML,NULL); }
static void close_p(AsterHTMLParser *p)
{
    tree_implied(p,"p",false); if (!dom_is(current(p),"p")) tree_error(p,"misnested-p"); tree_pop_until(p,"p");
}
static void maybe_close_p(AsterHTMLParser *p)
{ if (tree_scope(p,"p",NULL,HS_BUTTON)) close_p(p); }
static bool in_template(AsterHTMLParser *p)
{ return p->template_count>0; }
static void unfinished(AsterHTMLParser *p)
{
    for (size_t i=0;i<p->open.count;++i)
        if (!dom_name_in(p->open.items[i],"dd dt li optgroup option p rb rp rt rtc tbody td tfoot th thead tr body html")) {
            tree_error(p,"unclosed-element"); break;
        }
}
static void raw(AsterHTMLParser *p,const HtmlToken *t,HtmlTokenizerState state)
{
    tree_insert(p,t,ASTER_NS_HTML,NULL); p->tokenizer.state=state;
    p->original_mode=p->mode; p->mode=HM_TEXT;
}
static bool attr_is(const HtmlToken *t,const char *name,const char *value)
{
    for (size_t i=0;i<t->attribute_count;++i) if (!strcmp(html_string(&t->attributes[i].name),name)) {
        const char *s=html_string(&t->attributes[i].value); size_t j=0;
        while (s[j] && value[j] && html_lower((unsigned char)s[j])==(unsigned char)value[j]) ++j;
        return !s[j] && !value[j];
    }
    return false;
}
bool tree_body(AsterHTMLParser *p,const HtmlToken *t)
{
    const char *name=html_string(&t->name);
    if (t->type==HTML_CHARACTER) {
        if (!t->character) { tree_error(p,"null-in-body"); return true; }
        tree_reconstruct(p); tree_character(p,t->character);
        if (!html_space(t->character)) p->frameset_ok=false;
        return true;
    }
    if (t->type==HTML_COMMENT || t->type==HTML_PI) { tree_comment(p,t,NULL); return true; }
    if (t->type==HTML_DOCTYPE) { tree_error(p,"doctype-in-body"); return true; }
    if (t->type==HTML_EOF) {
        if (p->template_count) return tree_html(p,t,HM_TEMPLATE);
        unfinished(p); p->complete=true; return true;
    }
    if (t->type==HTML_START_TAG) {
        if (token_is(t,"html")) {
            tree_error(p,"html-start-in-body");
            if (!in_template(p) && p->open.count) tree_merge_attributes(p,p->open.items[0],t,false);
        } else if (token_in(t,"base basefont bgsound link meta noframes script style template title")) return tree_html(p,t,HM_HEAD);
        else if (token_is(t,"body")) {
            tree_error(p,"body-start-in-body");
            if (p->open.count>1 && dom_is(p->open.items[1],"body") && !in_template(p)) {
                p->frameset_ok=false; tree_merge_attributes(p,p->open.items[1],t,false);
            }
        } else if (token_is(t,"frameset")) {
            tree_error(p,"frameset-in-body");
            if (p->open.count>1 && dom_is(p->open.items[1],"body") && p->frameset_ok) {
                dom_unlink(p->open.items[1]); p->open.count=1; tree_insert(p,t,ASTER_NS_HTML,NULL); p->mode=HM_FRAMESET;
            }
        } else if (token_in(t,blocks)) { maybe_close_p(p); tree_insert(p,t,ASTER_NS_HTML,NULL); }
        else if (token_in(t,headings)) {
            maybe_close_p(p); if (dom_name_in(current(p),headings)) { tree_error(p,"nested-heading"); tree_pop(p); }
            tree_insert(p,t,ASTER_NS_HTML,NULL);
        } else if (token_in(t,"pre listing")) {
            maybe_close_p(p); tree_insert(p,t,ASTER_NS_HTML,NULL); p->skip_newline=true; p->frameset_ok=false;
        } else if (token_is(t,"form")) {
            if (p->form && !in_template(p)) tree_error(p,"nested-form");
            else { maybe_close_p(p); AsterNode *n=tree_insert(p,t,ASTER_NS_HTML,NULL); if (!in_template(p)) p->form=n; }
        } else if (token_in(t,"li dd dt")) {
            p->frameset_ok=false;
            for (size_t i=p->open.count;i;) {
                AsterNode *n=p->open.items[--i];
                if (token_is(t,"li") ? dom_is(n,"li") : dom_name_in(n,"dd dt")) {
                    tree_implied(p,html_string(&n->name),false);
                    if (current(p)!=n) tree_error(p,"misnested-list-item");
                    p->open.count=i; break;
                }
                if (tree_special(n) && !dom_name_in(n,"address div p")) break;
            }
            maybe_close_p(p); tree_insert(p,t,ASTER_NS_HTML,NULL);
        } else if (token_is(t,"plaintext")) {
            maybe_close_p(p); tree_insert(p,t,ASTER_NS_HTML,NULL); p->tokenizer.state=HT_PLAINTEXT;
        } else if (token_is(t,"button")) {
            if (tree_scope(p,"button",NULL,HS_NORMAL)) { tree_error(p,"nested-button"); tree_implied(p,NULL,false); tree_pop_until(p,"button"); }
            tree_reconstruct(p); tree_insert(p,t,ASTER_NS_HTML,NULL); p->frameset_ok=false;
        } else if (token_in(t,formatting)) {
            if (token_is(t,"a")) for (size_t i=p->formatting.count;i;) {
                AsterNode *n=p->formatting.items[--i].node; if (!n) break;
                if (dom_is(n,"a")) {
                    tree_error(p,"nested-anchor"); tree_adoption(p,t);
                    ptrdiff_t at=tree_format_index(p,n); if (at>=0) tree_format_remove(p,(size_t)at);
                    at=nodes_index(&p->open,n); if (at>=0) nodes_remove(&p->open,(size_t)at);
                    break;
                }
            }
            tree_reconstruct(p);
            if (token_is(t,"nobr") && tree_scope(p,"nobr",NULL,HS_NORMAL)) {
                tree_error(p,"nested-nobr"); tree_adoption(p,t); tree_reconstruct(p);
            }
            AsterNode *n=tree_insert(p,t,ASTER_NS_HTML,NULL); if (n) tree_format_push(p,n,t);
        } else if (token_in(t,"applet marquee object")) {
            tree_reconstruct(p); tree_insert(p,t,ASTER_NS_HTML,NULL); tree_format_push(p,NULL,NULL); p->frameset_ok=false;
        } else if (token_is(t,"table")) {
            if (p->document->mode!=ASTER_QUIRKS) maybe_close_p(p);
            tree_insert(p,t,ASTER_NS_HTML,NULL); p->frameset_ok=false; p->mode=HM_TABLE;
        } else if (token_in(t,"area br embed img keygen wbr input param source track hr image")) {
            if (token_is(t,"input")) {
                if (dom_is(p->context,"select")) { tree_error(p,"input-in-select-fragment"); return true; }
                if (tree_scope(p,"select",NULL,HS_NORMAL)) { tree_error(p,"input-in-select"); tree_pop_until(p,"select"); }
            }
            if (token_is(t,"hr")) {
                maybe_close_p(p);
                if (tree_scope(p,"select",NULL,HS_NORMAL)) {
                    tree_implied(p,NULL,false);
                    if (tree_scope(p,"option",NULL,HS_NORMAL) || tree_scope(p,"optgroup",NULL,HS_NORMAL)) tree_error(p,"hr-in-option");
                }
            }
            bool simple=token_in(t,"param source track hr");
            if (!simple) tree_reconstruct(p);
            if (token_is(t,"image")) tree_error(p,"legacy-image-tag");
            tree_insert(p,t,ASTER_NS_HTML,token_is(t,"image") ? "img" : NULL); tree_pop(p); p->acknowledged=true;
            if (!token_in(t,"param source track") && !(token_is(t,"input") && attr_is(t,"type","hidden"))) p->frameset_ok=false;
        } else if (token_is(t,"textarea")) {
            raw(p,t,HT_RCDATA); p->skip_newline=true; p->frameset_ok=false;
        } else if (token_is(t,"xmp")) {
            maybe_close_p(p); tree_reconstruct(p); p->frameset_ok=false; raw(p,t,HT_RAWTEXT);
        } else if (token_is(t,"iframe")) { p->frameset_ok=false; raw(p,t,HT_RAWTEXT); }
        else if (token_is(t,"noembed") || (token_is(t,"noscript") && p->options.scripting)) raw(p,t,HT_RAWTEXT);
        else if (token_is(t,"select")) {
            if (dom_is(p->context,"select")) tree_error(p,"nested-select-fragment");
            else if (tree_scope(p,"select",NULL,HS_NORMAL)) { tree_error(p,"nested-select"); tree_pop_until(p,"select"); }
            else { tree_reconstruct(p); tree_insert(p,t,ASTER_NS_HTML,NULL); p->frameset_ok=false; }
        } else if (token_in(t,"option optgroup")) {
            bool option=token_is(t,"option");
            if (tree_scope(p,"select",NULL,HS_NORMAL)) {
                tree_implied(p,option ? "optgroup" : NULL,false);
                if (tree_scope(p,"option",NULL,HS_NORMAL) || (!option && tree_scope(p,"optgroup",NULL,HS_NORMAL))) tree_error(p,"misnested-option");
            } else if (dom_is(current(p),"option")) tree_pop(p);
            tree_reconstruct(p); tree_insert(p,t,ASTER_NS_HTML,NULL);
        } else if (token_in(t,"rb rtc rp rt")) {
            if (tree_scope(p,"ruby",NULL,HS_NORMAL)) {
                bool text=token_in(t,"rp rt"); tree_implied(p,text ? "rtc" : NULL,false);
                if (!dom_is(current(p),"ruby") && !(text && dom_is(current(p),"rtc"))) tree_error(p,"misnested-ruby");
            }
            tree_insert(p,t,ASTER_NS_HTML,NULL);
        } else if (token_in(t,"math svg")) {
            tree_reconstruct(p); tree_insert(p,t,token_is(t,"math") ? ASTER_NS_MATHML : ASTER_NS_SVG,NULL);
            if (t->self_closing) { tree_pop(p); p->acknowledged=true; }
        } else if (token_in(t,"caption col colgroup frame head tbody td tfoot th thead tr")) tree_error(p,"table-token-in-body");
        else { tree_reconstruct(p); tree_insert(p,t,ASTER_NS_HTML,NULL); }
        return true;
    }
    if (t->type==HTML_END_TAG) {
        if (token_is(t,"template")) return tree_html(p,t,HM_HEAD);
        if (token_in(t,"body html")) {
            if (!tree_scope(p,"body",NULL,HS_NORMAL)) { tree_error(p,"body-not-in-scope"); return true; }
            unfinished(p); p->mode=HM_AFTER_BODY; return token_is(t,"body");
        }
        if (token_in(t,formatting)) { tree_adoption(p,t); return true; }
        if (token_is(t,"p")) {
            if (!tree_scope(p,"p",NULL,HS_BUTTON)) { tree_error(p,"p-not-in-scope"); implicit(p,"p"); }
            close_p(p); return true;
        }
        if (token_is(t,"br")) {
            tree_error(p,"end-tag-br"); HtmlToken start={.type=HTML_START_TAG,.name={(char *)"br",2,0}};
            return tree_body(p,&start);
        }
        if (token_is(t,"form") && !in_template(p)) {
            AsterNode *form=p->form; p->form=NULL;
            if (!form || !tree_scope(p,NULL,form,HS_NORMAL)) { tree_error(p,"form-not-in-scope"); return true; }
            tree_implied(p,NULL,false); if (current(p)!=form) tree_error(p,"misnested-form");
            ptrdiff_t i=nodes_index(&p->open,form); if (i>=0) nodes_remove(&p->open,(size_t)i);
            return true;
        }
        if (token_in(t,"address article aside blockquote button center details dialog dir div dl fieldset figcaption figure footer header hgroup listing main menu nav ol pre search section select summary ul form li dd dt applet marquee object") || token_in(t,headings)) {
            bool heading=token_in(t,headings), found=false;
            if (heading) {
                static const char *const h[]={"h1","h2","h3","h4","h5","h6"};
                for (size_t i=0;i<6;++i) if (tree_scope(p,h[i],NULL,HS_NORMAL)) found=true;
            } else found=tree_scope(p,name,NULL,token_is(t,"li") ? HS_LIST : HS_NORMAL);
            if (!found) { tree_error(p,"end-tag-not-in-scope"); return true; }
            tree_implied(p,token_in(t,"li dd dt") ? name : NULL,false);
            if (!dom_is(current(p),name)) tree_error(p,"misnested-block-end-tag");
            if (heading) { while (p->open.count) { AsterNode *n=current(p); tree_pop(p); if (dom_name_in(n,headings)) break; } }
            else tree_pop_until(p,name);
            if (token_in(t,"applet marquee object")) tree_format_clear(p);
        } else tree_generic_end(p,t);
    }
    return true;
}
