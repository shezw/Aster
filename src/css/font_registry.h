/* Aster | Native font-face identity and document membership | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_FONT_REGISTRY_H
#define ASTER_CSS_FONT_REGISTRY_H
#include "font_face.h"
#include "document_style.h"
typedef enum { FONT_UNLOADED,FONT_LOADING,FONT_LOADED,FONT_ERROR } CssFontState;
typedef struct CssFontObject {
    CssFontFace face;
    CssSheet *sheet;
    uint32_t rule,layer;
    size_t references;
    HtmlBuffer base,binary;
    HtmlBuffer specified[CSS_FACE_DESCRIPTOR_COUNT];
    CssFontState state;
    bool from_script,binary_source,syntax_error,connected;
    struct CssFontLink *memberships;
    void *binding; /* Non-owning; cleared by the script wrapper finalizer. */
    void (*state_changed)(struct CssFontObject *);
} CssFontObject;
typedef struct CssFontLink {
    struct CssFontLink *next,*object_next;
    CssDocumentStyle *styles;
    uint64_t serial;
    CssFontObject *object;
} CssFontLink;
typedef struct CssFontRegistry {
    CssFontLink *rules,*members,*tail;
    uint64_t serial,revision;
} CssFontRegistry;
typedef AsterStatus (*CssFontVisitor)(CssFontObject *,void *);
CssFontObject *css_font_new(Aster *);
void css_font_retain(CssFontObject *);
void css_font_release(CssFontObject *);
void css_font_state(CssFontObject *,CssFontState);
AsterStatus css_font_set_value(CssFontObject *,CssFaceDescriptor,AsterStringView);
AsterStatus css_fonts_refresh(CssDocumentStyle *,uint64_t *);
AsterStatus css_fonts_visit(CssDocumentStyle *,CssFontVisitor,void *);
uint64_t css_font_membership(const CssFontObject *,const CssDocumentStyle *);
AsterStatus css_fonts_add(CssDocumentStyle *,CssFontObject *);
bool css_fonts_remove(CssDocumentStyle *,CssFontObject *);
void css_fonts_clear(CssDocumentStyle *);
void css_fonts_destroy(CssFontRegistry *,Aster *);
#endif
