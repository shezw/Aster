/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_NUMERIC_INTERNAL_H
#define ASTER_CSS_NUMERIC_INTERNAL_H
#include "values.h"
typedef enum { EX_CONSTANT,EX_PERCENT,EX_ADD,EX_SUBTRACT,EX_MULTIPLY,EX_DIVIDE,EX_MIN,EX_MAX,EX_CLAMP } ExprOp;
/* Dimensions fit the existing node's alignment padding. Retaining them is
 * necessary to serialize folded constants inside typed arithmetic. */
/* The temporary specified-value compiler borrows a unit span in the evaluation
 * cache slot. Those nodes are only serialized, never evaluated or retained. */
typedef struct { double value;union {double computed;CssSpan unit;}; uint32_t a,b; ExprOp op; int8_t length,angle,time,percent_power; } ExprNode;
struct CssNumericExpression {
    Aster *owner;
    ExprNode *nodes;
    size_t count,capacity,references;
    uint32_t root;
    AsterStatus status;
};
AsterStatus css_numeric_serialize_specified(const CssNumericExpression *,const CssSyntax *,HtmlBuffer *);
#endif
