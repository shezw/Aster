/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_SYNTAX_H
#define ASTER_CSS_SYNTAX_H
#include "html_internal.h"
#include "aster/document.h"
typedef enum {
    CSS_EOF, CSS_IDENT, CSS_FUNCTION, CSS_AT, CSS_HASH, CSS_STRING, CSS_BAD_STRING,
    CSS_URL, CSS_BAD_URL, CSS_DELIM, CSS_NUMBER, CSS_PERCENTAGE, CSS_DIMENSION,
    CSS_SPACE, CSS_CDO, CSS_CDC, CSS_COLON, CSS_SEMICOLON, CSS_COMMA,
    CSS_OPEN_PAREN, CSS_CLOSE_PAREN, CSS_OPEN_SQUARE, CSS_CLOSE_SQUARE,
    CSS_OPEN_CURLY, CSS_CLOSE_CURLY, CSS_UNICODE_RANGE
} CssTokenKind;
typedef struct { uint32_t offset, length; } CssSpan;
enum { CSS_INTEGER=1, CSS_HASH_ID=2, CSS_EOF_ERROR=4 };
typedef struct {
    uint8_t kind, flags;
    uint32_t start, end, match;
    CssSpan text, representation;
    union {
        double number;
        struct { uint32_t range_start, range_end; };
    };
} CssToken;
_Static_assert(CSS_UNICODE_RANGE <= UINT8_MAX, "CSS token kind storage");
typedef struct {
    Aster *owner;
    const HtmlBuffer *base; /* Borrowed consuming stylesheet base; not a variable's definition site. */
    HtmlBuffer input, strings;
    CssToken *tokens;
    size_t count, capacity, position;
    AsterStatus status;
    bool unicode_ranges;
} CssSyntax;
/* Input is UTF-8/WTF-8; CSS preprocessing replaces NUL/surrogate code points.
 * unicode_ranges is only enabled for font-face unicode-range descriptors (or
 * explicit legacy-token corpus transport), never ordinary selector parsing. */
AsterStatus css_tokenize(Aster *,const char *,size_t,bool unicode_ranges,CssSyntax *);
void css_syntax_destroy(CssSyntax *);
AsterStatus css_preprocess(CssSyntax *,const char *,size_t);
static inline AsterStringView css_text(const CssSyntax *s,CssSpan span)
{ return (AsterStringView){html_string(&s->strings)+span.offset,span.length}; }
bool css_equal(const CssSyntax *,CssSpan,const char *,bool ascii_fold);
bool css_open(CssTokenKind);
typedef struct { uint32_t begin, end; } CssRange;
typedef enum { CSS_RULE, CSS_AT_RULE, CSS_DECLARATION, CSS_INVALID_ITEM } CssItemKind;
typedef struct {
    CssItemKind kind;
    CssSpan name;
    CssRange prelude, block;
    bool has_block, important;
} CssItem;
typedef enum { CSS_STYLESHEET, CSS_RULE_LIST, CSS_DECLARATIONS, CSS_BLOCK_CONTENTS } CssParseMode;
/* Cursors/ranges index tokens. EOF and closing block tokens are excluded. The
 * caller owns the syntax arena; parsing one item allocates no additional RAM. */
uint32_t css_skip(const CssSyntax *,uint32_t);
uint32_t css_space(const CssSyntax *,uint32_t,uint32_t);
bool css_next_item(const CssSyntax *,CssRange *,CssParseMode,CssItem *);
bool css_declaration(const CssSyntax *,CssRange,CssItem *);
bool css_anb(const CssSyntax *,CssRange,int32_t *a,int32_t *b);
#endif
