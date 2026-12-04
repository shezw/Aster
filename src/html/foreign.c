/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "tree_internal.h"
static bool ascii_equal(const char *a,const char *b)
{ while (*a && *b) { if (html_lower((unsigned char)*a++)!=html_lower((unsigned char)*b++)) return false; } return *a==*b; }
static AsterNode *adjusted(AsterHTMLParser *p) { return p->open.count==1 && p->context ? p->context : current(p); }
static bool math_text(AsterNode *n)
{
    if (!n || n->ns!=ASTER_NS_MATHML) return false;
    const char *s=html_string(&n->name);
    return !strcmp(s,"mi") || !strcmp(s,"mo") || !strcmp(s,"mn") || !strcmp(s,"ms") || !strcmp(s,"mtext");
}
static bool integration(AsterNode *n)
{
    if (!n) return false;
    const char *s=html_string(&n->name);
    if (n->ns==ASTER_NS_SVG) return !strcmp(s,"foreignObject") || !strcmp(s,"desc") || !strcmp(s,"title");
    if (n->ns==ASTER_NS_MATHML && !strcmp(s,"annotation-xml")) {
        AsterStringView value=aster_node_attribute(n,"encoding",NULL);
        return ascii_equal(value.data,"text/html") || ascii_equal(value.data,"application/xhtml+xml");
    }
    return false;
}
bool tree_use_html(AsterHTMLParser *p,const HtmlToken *t)
{
    AsterNode *n=adjusted(p);
    if (!n || n->ns==ASTER_NS_HTML || t->type==HTML_EOF) return true;
    if (math_text(n) && (t->type==HTML_CHARACTER || (t->type==HTML_START_TAG && !token_in(t,"mglyph malignmark")))) return true;
    if (n->ns==ASTER_NS_MATHML && !strcmp(html_string(&n->name),"annotation-xml") && t->type==HTML_START_TAG && token_is(t,"svg")) return true;
    return integration(n) && (t->type==HTML_CHARACTER || t->type==HTML_START_TAG);
}
const char *tree_svg_name(const char *name)
{
    static const char *const names[]={"altGlyph","altGlyphDef","altGlyphItem","animateColor","animateMotion","animateTransform","clipPath","feBlend","feColorMatrix","feComponentTransfer","feComposite","feConvolveMatrix","feDiffuseLighting","feDisplacementMap","feDistantLight","feDropShadow","feFlood","feFuncA","feFuncB","feFuncG","feFuncR","feGaussianBlur","feImage","feMerge","feMergeNode","feMorphology","feOffset","fePointLight","feSpecularLighting","feSpotLight","feTile","feTurbulence","foreignObject","glyphRef","linearGradient","radialGradient","textPath"};
    for (size_t i=0;i<sizeof(names)/sizeof(names[0]);++i) if (ascii_equal(name,names[i])) return names[i];
    return name;
}
bool tree_foreign(AsterHTMLParser *p,const HtmlToken *t)
{
    if (t->type==HTML_CHARACTER) {
        uint32_t c=t->character;
        if (!c) { tree_error(p,"null-in-foreign-content"); c=0xfffd; }
        else if (!html_space(c)) p->frameset_ok=false;
        tree_character(p,c); return true;
    }
    if (t->type==HTML_COMMENT || t->type==HTML_PI) { tree_comment(p,t,NULL); return true; }
    if (t->type==HTML_DOCTYPE) { tree_error(p,"doctype-in-foreign-content"); return true; }
    bool breakout=t->type==HTML_END_TAG && token_in(t,"br p");
    if (t->type==HTML_START_TAG) {
        breakout=token_in(t,"b big blockquote body br center code dd div dl dt em embed h1 h2 h3 h4 h5 h6 head hr i img li listing menu meta nobr ol p pre ruby s small span strong strike sub sup table tt u ul var");
        if (token_is(t,"font")) for (size_t i=0;i<t->attribute_count;++i)
            if (!strcmp(html_string(&t->attributes[i].name),"color") || !strcmp(html_string(&t->attributes[i].name),"face") || !strcmp(html_string(&t->attributes[i].name),"size")) breakout=true;
    }
    if (breakout) {
        tree_error(p,"html-token-in-foreign-content");
        while (current(p) && current(p)->ns!=ASTER_NS_HTML && !math_text(current(p)) && !integration(current(p))) tree_pop(p);
        return false;
    }
    if (t->type==HTML_START_TAG) {
        AsterNode *n=adjusted(p); tree_insert(p,t,n ? n->ns : ASTER_NS_HTML,NULL);
        if (t->self_closing) { tree_pop(p); p->acknowledged=true; }
        return true;
    }
    if (t->type==HTML_END_TAG) {
        AsterNode *n=current(p);
        if (n && !ascii_equal(html_string(&n->name),html_string(&t->name))) tree_error(p,"misnested-foreign-end-tag");
        for (size_t i=p->open.count;i;) {
            n=p->open.items[--i];
            if (ascii_equal(html_string(&n->name),html_string(&t->name))) { p->open.count=i; return true; }
            if (i && p->open.items[i-1]->ns==ASTER_NS_HTML) return false;
        }
        return true;
    }
    return false;
}
