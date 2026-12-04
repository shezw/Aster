/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_IMPORTS_H
#define ASTER_CSS_IMPORTS_H
#include "computed.h"
typedef AsterStatus (*CssSheetVisitor)(CssSheet *,void *);
/* Visit active imports in source order before the containing sheet. */
AsterStatus css_sheet_visit(CssSheet *,const CssComputeEnvironment *,CssSheetVisitor,void *);
#endif
