/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_STYLE_REUSE_H
#define ASTER_CSS_STYLE_REUSE_H
#include "document_style_internal.h"
typedef struct {CssStyleReuse *cache;size_t at;bool probe,equal,same_document;} CssReuseScan;
bool css_reuse_eligible(const NodeStyle *);
bool css_reuse_probe(CssDocumentStyle *,NodeStyle *,NodeStyle *,CssReuseScan *);
bool css_reuse_probe_vis_pe(CssDocumentStyle *,NodeStyle *,NodeStyle *,CssReuseScan *);
bool css_reuse_probe_vars(CssDocumentStyle *,NodeStyle *,NodeStyle *,CssReuseScan *);
bool css_reuse_inline_valid(const CssDocumentStyle *,const NodeStyle *,const NodeStyle *);
void css_reuse_sync_attributes(NodeStyle *);
AsterStatus css_reuse_record(CssDocumentStyle *,NodeStyle *,CssReuseScan *);
AsterStatus css_reuse_match(CssReuseScan *,CssSheet *,uint32_t,CssOrigin,uint32_t,uint64_t);
AsterStatus css_reuse_copy_matches(CssDocumentStyle *,NodeStyle *,CssStyleReuse *);
bool css_reuse_matches(const CssReuseScan *);
bool css_reuse_static_match(const CssReuseScan *,CssSheet *,uint32_t,CssOrigin,uint64_t *);
bool css_reuse_sheet_known(const CssReuseScan *,const CssSheet *);
void css_reuse_commit(CssDocumentStyle *,NodeStyle *,NodeStyle *);
void css_reuse_forget(CssDocumentStyle *,NodeStyle *);
#endif
