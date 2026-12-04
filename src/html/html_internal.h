/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_HTML_INTERNAL_H
#define ASTER_HTML_INTERNAL_H
#include "aster/aster.h"
#include <string.h>
#include <stdint.h>

typedef struct { char *data; size_t length, capacity; } HtmlBuffer;
bool html_buffer_append(Aster *, HtmlBuffer *, const char *, size_t);
bool html_buffer_cp(Aster *, HtmlBuffer *, uint32_t);
void html_buffer_clear(HtmlBuffer *);
void html_buffer_free(Aster *, HtmlBuffer *);
static inline const char *html_string(const HtmlBuffer *b) { return b->data ? b->data : ""; }
static inline bool html_space(uint32_t c) { return c==9 || c==10 || c==12 || c==13 || c==32; }
static inline bool html_alpha(uint32_t c) { return (c>='a' && c<='z') || (c>='A' && c<='Z'); }
static inline bool html_digit(uint32_t c) { return c>='0' && c<='9'; }
static inline uint32_t html_lower(uint32_t c) { return c>='A' && c<='Z' ? c+32 : c; }

typedef enum {
    HTML_CHARACTER, HTML_START_TAG, HTML_END_TAG, HTML_COMMENT, HTML_DOCTYPE,
    HTML_PI, HTML_EOF
} HtmlTokenType;
typedef struct { HtmlBuffer name, value; bool duplicate; } HtmlAttribute;
typedef struct {
    HtmlTokenType type;
    HtmlBuffer name, data, public_id, system_id;
    HtmlAttribute *attributes;
    size_t attribute_count, attribute_capacity;
    bool self_closing, force_quirks, public_present, system_present;
    uint32_t character;
} HtmlToken;
typedef enum {
    HT_DATA, HT_RCDATA, HT_RAWTEXT, HT_SCRIPT, HT_PLAINTEXT,
    HT_TAG_OPEN, HT_END_OPEN, HT_TAG_NAME,
    HT_TEXT_LT, HT_TEXT_END_OPEN, HT_TEXT_END_NAME,
    HT_SCRIPT_LT, HT_SCRIPT_ESCAPE_START, HT_SCRIPT_ESCAPE_DASH,
    HT_SCRIPT_ESCAPED, HT_SCRIPT_ESCAPED_DASH, HT_SCRIPT_ESCAPED_DASH_DASH,
    HT_SCRIPT_ESCAPED_LT, HT_SCRIPT_DOUBLE_START, HT_SCRIPT_DOUBLE,
    HT_SCRIPT_DOUBLE_DASH, HT_SCRIPT_DOUBLE_DASH_DASH, HT_SCRIPT_DOUBLE_LT, HT_SCRIPT_DOUBLE_END,
    HT_BEFORE_ATTR, HT_ATTR_NAME, HT_AFTER_ATTR, HT_BEFORE_VALUE,
    HT_VALUE_DOUBLE, HT_VALUE_SINGLE, HT_VALUE_UNQUOTED, HT_AFTER_VALUE, HT_SELF_CLOSING,
    HT_DECLARATION, HT_BOGUS_COMMENT, HT_COMMENT_START, HT_COMMENT_START_DASH,
    HT_COMMENT, HT_COMMENT_LT, HT_COMMENT_BANG, HT_COMMENT_BANG_DASH, HT_COMMENT_BANG_DASH_DASH,
    HT_COMMENT_END_DASH, HT_COMMENT_END, HT_COMMENT_END_BANG,
    HT_DOCTYPE, HT_BEFORE_DOCTYPE_NAME, HT_DOCTYPE_NAME, HT_AFTER_DOCTYPE_NAME,
    HT_AFTER_PUBLIC_KEYWORD, HT_BEFORE_PUBLIC, HT_PUBLIC_DOUBLE, HT_PUBLIC_SINGLE,
    HT_AFTER_PUBLIC, HT_BETWEEN_IDS, HT_AFTER_SYSTEM_KEYWORD, HT_BEFORE_SYSTEM,
    HT_SYSTEM_DOUBLE, HT_SYSTEM_SINGLE, HT_AFTER_SYSTEM, HT_BOGUS_DOCTYPE,
    HT_CDATA, HT_CDATA_BRACKET, HT_CDATA_END,
    HT_PI_OPEN, HT_PI_TARGET, HT_PI_AFTER_TARGET, HT_PI_DATA, HT_PI_QUESTION,
    HT_REFERENCE, HT_NAMED_REFERENCE, HT_AMBIGUOUS, HT_NUMERIC_START,
    HT_HEX_START, HT_DECIMAL_START, HT_HEX, HT_DECIMAL
} HtmlTokenizerState;
typedef struct HtmlTokenizer HtmlTokenizer;
typedef AsterStatus (*HtmlTokenSink)(HtmlTokenizer *, const HtmlToken *, void *);
typedef void (*HtmlErrorSink)(void *, const char *, size_t line, size_t column);
struct HtmlTokenizer {
    Aster *owner;
    HtmlToken token;
    HtmlTokenizerState state, return_state, text_state;
    HtmlBuffer temporary, last_tag;
    uint32_t *input;
    size_t input_count, input_capacity, input_position;
    const size_t *input_bound; /* document.write's current insertion-point limit. */
    size_t line, column, error_line, error_column;
    uint32_t numeric;
    unsigned char utf8[4];
    unsigned utf8_count, utf8_need;
    bool final, finished, skip_lf, cdata_allowed, input_checked, paused;
    AsterStatus status;
    HtmlTokenSink sink;
    HtmlErrorSink error;
    void *context;
};
void html_tokenizer_init(HtmlTokenizer *, Aster *, HtmlTokenSink, HtmlErrorSink, void *);
void html_tokenizer_destroy(HtmlTokenizer *);
AsterStatus html_tokenizer_feed(HtmlTokenizer *, const char *, size_t, bool final);
/* Unicode input for conformance tests / DOMString input. Normal file paths use UTF-8 above. */
AsterStatus html_tokenizer_codepoints(HtmlTokenizer *, const uint32_t *, size_t, bool final);
AsterStatus html_tokenizer_run(HtmlTokenizer *);
bool html_tokenizer_last_tag(HtmlTokenizer *, const char *);
typedef struct { const char *name; uint32_t first, second; } HtmlEntity;
const HtmlEntity *html_entity_prefix(const uint32_t *, size_t, size_t *matched, bool *partial);
#endif
