/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_DOCUMENT_STYLE_H
#define ASTER_CSS_DOCUMENT_STYLE_H
#include "computed.h"
#include "declaration_block.h"
#include "pseudo.h"
typedef struct CssDocumentStyle CssDocumentStyle;
/* Discover connected style/link sources without computing a style tree.
 * Only documents with an active script/view consumer start resource work. */
AsterStatus css_document_resources_update(AsterDocument *);
bool css_document_resources_pending(const AsterDocument *,bool blocking_only);
void css_document_resources_cancel(AsterDocument *);
/* One cache per document, owned by its document lifetime. The view updates the
 * environment on resize/font changes and supplies interaction selector state. */
AsterStatus css_document_style_create(AsterDocument *,const CssComputeEnvironment *,CssDocumentStyle **);
/* The UA sheet and native paint must use the same document-local theme. */
bool css_document_uses_celadon(const CssDocumentStyle *);
void css_document_scripting_changed(AsterDocument *);
void css_document_style_configure(CssDocumentStyle *,const CssComputeEnvironment *,const AsterSelectorContext *);
void css_document_style_invalidate(CssDocumentStyle *);
bool css_document_has_containers(const CssDocumentStyle *);
bool css_document_container_update(CssDocumentStyle *,AsterNode *,double width,double height);
/* Interaction changes still rematch selectors, but don't invalidate the font/
 * viewport environment of otherwise identical computed-style inputs. */
void css_document_style_interaction(CssDocumentStyle *,unsigned changed_states);
bool css_document_state_change(CssDocumentStyle *,AsterNode *,unsigned);
bool css_document_local_pending(const CssDocumentStyle *);
bool css_document_background_subject(const AsterNode *);
uint8_t css_document_shadow_subject(const AsterNode *);
uint64_t css_document_geometry_revision(const CssDocumentStyle *);
bool css_document_geometry_stable(const CssDocumentStyle *);
bool css_document_paint_fast_only(const CssDocumentStyle *);
bool css_document_paint_z_changed(const CssDocumentStyle *);
void css_document_paint_fast_reset(CssDocumentStyle *);
uint64_t css_document_environment_revision(const CssDocumentStyle *);
bool css_document_media_matches(const AsterDocument *,const CssSyntax *);
typedef AsterStatus (*CssFontFaceVisitor)(CssSheet *,uint32_t rule,uint32_t layer,void *);
/* Active @font-face rules in document/import order, with the owning sheet's
 * base URL. The visitor may retain sheets, but must not mutate the document. */
AsterStatus css_document_font_faces(CssDocumentStyle *,CssFontFaceVisitor,void *);
AsterStatus css_document_style_flush(CssDocumentStyle *);
AsterStatus css_document_style_flush_at(CssDocumentStyle *,uint64_t);
/* Explicit frame sampling; getters don't advance a clock during tree building. */
AsterStatus css_document_style_tick(CssDocumentStyle *,uint64_t,CssMotionMask *changed,bool *structural);
void css_document_motion_present(CssDocumentStyle *,uint64_t presented_ns);
void css_document_style_reference(CssDocumentStyle *,AsterNode *,double,double);
bool css_document_style_motion_active(const CssDocumentStyle *);
bool css_document_style_events_pending(const CssDocumentStyle *);
void css_document_style_cancel_events(CssDocumentStyle *);
bool css_document_style_needs_update(const CssDocumentStyle *);
bool css_document_style_batch_pending(const CssDocumentStyle *);
AsterStatus css_document_style_dispatch(CssDocumentStyle *,size_t *remaining);
/* A capable view keeps fixed-size contained children out of early cascade and layout. */
typedef struct { AsterNode *previous;double bottom;AsterNode *spacer;const CssComputed *spacer_style; } CssWindowCursor;
typedef bool (*CssWindowPolicy)(void *,AsterNode *,const CssComputed *,const CssComputed *,CssWindowCursor *,bool *initially_visible);
void css_document_window_policy(CssDocumentStyle *,CssWindowPolicy,void *);
int css_document_window_state(const AsterNode *);
bool css_document_window_set(CssDocumentStyle *,AsterNode *,bool open);
enum { CSS_CONTENT_VISIBLE, CSS_CONTENT_AUTO, CSS_CONTENT_HIDDEN }; /* content-visibility keyword order */
/* Flush first; borrowed computed styles expire at the next update attempt.
 * Text nodes use their element parent's computed style. Disconnected nodes
 * have no computed style in the document's rendering tree. */
AsterStatus css_document_style_get(CssDocumentStyle *,AsterNode *,const CssComputed **);
uint64_t css_document_style_version(const AsterNode *);
uint64_t css_document_visual_style_version(const AsterNode *);
/* Queries may request an inherited default style even without a matching rule;
 * render-tree discovery leaves such unneeded styles unallocated. */
AsterStatus css_document_selection_colors(CssDocumentStyle *,AsterNode *,CssComputedValue colors[2],bool *authored);
AsterStatus css_document_pseudo_get(CssDocumentStyle *,AsterNode *,CssPseudo,bool query,const CssComputed **);
void css_document_pseudo_reference(CssDocumentStyle *,AsterNode *,CssPseudo,double,double);
/* ASTER_NOT_FOUND requests descendant text content for an unrendered root. */
AsterStatus css_rendered_text(AsterNode *,HtmlBuffer *);
void css_document_style_destroy(CssDocumentStyle *);
/* Shared with the eventual view: acquire leaves an existing environment alone. */
AsterStatus css_document_style_acquire(AsterDocument *,CssDocumentStyle **);
AsterStatus css_document_inline(CssDocumentStyle *,AsterNode *,const CssDeclarationBlock **);
/* Atomically update the attribute and retain the native block. Takes ownership
 * only on success. Caller uses clone() before editing a borrowed block. */
AsterStatus css_document_inline_commit(CssDocumentStyle *,AsterNode *,CssDeclarationBlock *);
/* Fast in-place inline declaration mutation with deferred style-attribute
 * serialization when no observer or live Attr node requires eager text. */
AsterStatus css_document_inline_set(CssDocumentStyle *,AsterNode *,AsterStringView key,AsterStringView value,bool important,bool *used);
AsterStatus css_document_inline_set_prop(CssDocumentStyle *,AsterNode *,CssProperty prop,AsterStringView key,AsterStringView value,bool important,bool *used);
#endif
