/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 * Legacy doctype identifier data: WHATWG HTML initial insertion mode. */
#include "tree_internal.h"
static bool prefix(const char *s,const char *p)
{ while (*p) { if (html_lower((unsigned char)*s++)!=html_lower((unsigned char)*p++)) return false; } return true; }
static bool equal(const char *s,const char *p) { return strlen(s)==strlen(p) && prefix(s,p); }
AsterDocumentMode tree_doctype_mode(const HtmlToken *t)
{
    const char *pub=html_string(&t->public_id), *sys=html_string(&t->system_id);
    if (t->force_quirks || !token_is(t,"html") || equal(pub,"-//W3O//DTD W3 HTML Strict 3.0//EN//") ||
        equal(pub,"-/W3C/DTD HTML 4.0 Transitional/EN") || equal(pub,"HTML") ||
        equal(sys,"http://www.ibm.com/data/dtd/v11/ibmxhtml1-transitional.dtd")) return ASTER_QUIRKS;
    static const char *const prefixes[]={
        "+//Silmaril//dtd html Pro v0r11 19970101//",
        "-//AS//DTD HTML 3.0 asWedit + extensions//",
        "-//AdvaSoft Ltd//DTD HTML 3.0 asWedit + extensions//",
        "-//IETF//DTD HTML 2.0 Level 1//",
        "-//IETF//DTD HTML 2.0 Level 2//",
        "-//IETF//DTD HTML 2.0 Strict Level 1//",
        "-//IETF//DTD HTML 2.0 Strict Level 2//",
        "-//IETF//DTD HTML 2.0 Strict//",
        "-//IETF//DTD HTML 2.0//",
        "-//IETF//DTD HTML 2.1E//",
        "-//IETF//DTD HTML 3.0//",
        "-//IETF//DTD HTML 3.2 Final//",
        "-//IETF//DTD HTML 3.2//",
        "-//IETF//DTD HTML 3//",
        "-//IETF//DTD HTML Level 0//",
        "-//IETF//DTD HTML Level 1//",
        "-//IETF//DTD HTML Level 2//",
        "-//IETF//DTD HTML Level 3//",
        "-//IETF//DTD HTML Strict Level 0//",
        "-//IETF//DTD HTML Strict Level 1//",
        "-//IETF//DTD HTML Strict Level 2//",
        "-//IETF//DTD HTML Strict Level 3//",
        "-//IETF//DTD HTML Strict//",
        "-//IETF//DTD HTML//",
        "-//Metrius//DTD Metrius Presentational//",
        "-//Microsoft//DTD Internet Explorer 2.0 HTML Strict//",
        "-//Microsoft//DTD Internet Explorer 2.0 HTML//",
        "-//Microsoft//DTD Internet Explorer 2.0 Tables//",
        "-//Microsoft//DTD Internet Explorer 3.0 HTML Strict//",
        "-//Microsoft//DTD Internet Explorer 3.0 HTML//",
        "-//Microsoft//DTD Internet Explorer 3.0 Tables//",
        "-//Netscape Comm. Corp.//DTD HTML//",
        "-//Netscape Comm. Corp.//DTD Strict HTML//",
        "-//O'Reilly and Associates//DTD HTML 2.0//",
        "-//O'Reilly and Associates//DTD HTML Extended 1.0//",
        "-//O'Reilly and Associates//DTD HTML Extended Relaxed 1.0//",
        "-//SQ//DTD HTML 2.0 HoTMetaL + extensions//",
        "-//SoftQuad Software//DTD HoTMetaL PRO 6.0::19990601::extensions to HTML 4.0//",
        "-//SoftQuad//DTD HoTMetaL PRO 4.0::19971010::extensions to HTML 4.0//",
        "-//Spyglass//DTD HTML 2.0 Extended//",
        "-//Sun Microsystems Corp.//DTD HotJava HTML//",
        "-//Sun Microsystems Corp.//DTD HotJava Strict HTML//",
        "-//W3C//DTD HTML 3 1995-03-24//",
        "-//W3C//DTD HTML 3.2 Draft//",
        "-//W3C//DTD HTML 3.2 Final//",
        "-//W3C//DTD HTML 3.2//",
        "-//W3C//DTD HTML 3.2S Draft//",
        "-//W3C//DTD HTML 4.0 Frameset//",
        "-//W3C//DTD HTML 4.0 Transitional//",
        "-//W3C//DTD HTML Experimental 19960712//",
        "-//W3C//DTD HTML Experimental 970421//",
        "-//W3C//DTD W3 HTML//",
        "-//W3O//DTD W3 HTML 3.0//",
        "-//WebTechs//DTD Mozilla HTML 2.0//",
        "-//WebTechs//DTD Mozilla HTML//",
    };
    for (size_t i=0;i<sizeof(prefixes)/sizeof(prefixes[0]);++i) if (prefix(pub,prefixes[i])) return ASTER_QUIRKS;
    if (prefix(pub,"-//W3C//DTD HTML 4.01 Frameset//") || prefix(pub,"-//W3C//DTD HTML 4.01 Transitional//"))
        return !t->system_id.length ? ASTER_QUIRKS : ASTER_LIMITED_QUIRKS;
    if (prefix(pub,"-//W3C//DTD XHTML 1.0 Frameset//") || prefix(pub,"-//W3C//DTD XHTML 1.0 Transitional//")) return ASTER_LIMITED_QUIRKS;
    return ASTER_NO_QUIRKS;
}
