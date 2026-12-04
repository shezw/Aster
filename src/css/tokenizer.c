/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "syntax.h"
#include <float.h>
#include <math.h>
static unsigned peek(const CssSyntax *s,size_t offset)
{ return offset<s->input.length-s->position ? (unsigned char)s->input.data[s->position+offset] : 0; }
static bool digit(unsigned c) { return c>='0' && c<='9'; }
static bool space(unsigned c) { return c==9 || c==10 || c==32; }
static bool start(unsigned c) { return html_alpha(c) || c=='_' || c>=128; }
static bool name(unsigned c) { return start(c) || digit(c) || c=='-'; }
static bool escape_at(const CssSyntax *s,size_t offset)
{ return peek(s,offset)=='\\' && peek(s,offset+1)!=10; }
static bool ident_at(const CssSyntax *s,size_t offset)
{
    unsigned c=peek(s,offset),next=peek(s,offset+1);
    if (c=='-') return start(next) || next=='-' || escape_at(s,offset+1);
    return start(c) || escape_at(s,offset);
}
static bool number_at(const CssSyntax *s)
{
    unsigned a=peek(s,0),b=peek(s,1),c=peek(s,2);
    if (a=='+' || a=='-') return digit(b) || (b=='.' && digit(c));
    return digit(a) || (a=='.' && digit(b));
}
static int hex(unsigned c)
{ return digit(c) ? (int)c-'0' : c>='a' && c<='f' ? (int)c-'a'+10 : c>='A' && c<='F' ? (int)c-'A'+10 : -1; }
static void put(CssSyntax *s,const char *data,size_t count)
{
    if (s->status!=ASTER_OK) return;
    if (count>UINT32_MAX-s->strings.length) s->status=ASTER_LIMIT;
    else if (!html_buffer_append(s->owner,&s->strings,data,count)) s->status=ASTER_NOMEM;
}
static void point(CssSyntax *s,uint32_t cp)
{
    if (s->status!=ASTER_OK) return;
    if (!html_buffer_cp(s->owner,&s->strings,cp)) s->status=ASTER_NOMEM;
    if (s->strings.length>UINT32_MAX) s->status=ASTER_LIMIT;
}
static void escaped(CssSyntax *s)
{
    ++s->position; unsigned c=peek(s,0);
    if (hex(c)>=0) {
        uint32_t cp=0; unsigned count=0;
        while (count<6 && hex(peek(s,0))>=0) { cp=cp*16+(unsigned)hex(peek(s,0)); ++s->position; ++count; }
        if (space(peek(s,0))) ++s->position;
        point(s,!cp || cp>0x10ffff || (cp>=0xd800 && cp<=0xdfff) ? 0xfffd : cp);
    } else if (!c) point(s,0xfffd);
    else {
        size_t bytes=c<128 ? 1 : c<0xe0 ? 2 : c<0xf0 ? 3 : 4;
        put(s,s->input.data+s->position,bytes); s->position+=bytes;
    }
}
static CssSpan ident(CssSyntax *s)
{
    size_t offset=s->strings.length;
    const char *data=s->input.data;
    size_t len=s->input.length;
    for (;;) {
        size_t begin=s->position;
        while (s->position<len && name((unsigned char)data[s->position])) ++s->position;
        if (s->position>begin) put(s,data+begin,s->position-begin);
        if (escape_at(s,0)) escaped(s);
        else break;
    }
    return (CssSpan){(uint32_t)offset,(uint32_t)(s->strings.length-offset)};
}
static void numeric(CssSyntax *s,CssToken *t)
{
    size_t begin=s->position; bool negative=peek(s,0)=='-';
    if (peek(s,0)=='-' || peek(s,0)=='+') ++s->position;
    /* Keep a decimal significand and scale separately. Fractional digit
     * accumulation (0.1, then 0.01, ...) compounds binary rounding and can
     * turn an exact integer such as .68e3 into 680.0000000000001. */
    double value=0; int64_t scale=0; unsigned significant=0; t->flags=CSS_INTEGER;
    while (digit(peek(s,0))) {
        unsigned d=peek(s,0)-'0';
        if (significant<17) { value=value*10+d; if (d || significant) ++significant; }
        else ++scale;
        ++s->position;
    }
    if (peek(s,0)=='.' && digit(peek(s,1))) {
        ++s->position; t->flags=0;
        while (digit(peek(s,0))) {
            unsigned d=peek(s,0)-'0';
            if (significant<17) { value=value*10+d; --scale; if (d || significant) ++significant; }
            ++s->position;
        }
    }
    if ((peek(s,0)=='e' || peek(s,0)=='E') &&
        (digit(peek(s,1)) || ((peek(s,1)=='+' || peek(s,1)=='-') && digit(peek(s,2))))) {
        ++s->position; t->flags=0; bool minus=peek(s,0)=='-'; unsigned exponent=0;
        if (peek(s,0)=='+' || peek(s,0)=='-') ++s->position;
        while (digit(peek(s,0))) { if (exponent<10000) exponent=exponent*10+peek(s,0)-'0'; ++s->position; }
        scale+=minus ? -(int64_t)exponent : (int64_t)exponent;
    }
    if (value && scale) {
        static const double p10[]={1.,1e1,1e2,1e3,1e4,1e5,1e6,1e7,1e8,1e9,1e10,1e11,1e12,1e13,1e14,1e15};
        if (scale>308) value=DBL_MAX;
        else if (scale < -340) value=0;
        else if (scale>0) value*=(scale<=15 ? p10[scale] : pow(10,(double)scale));
        else if (scale>=-15) value/=p10[-scale];
        else if (scale>=-308) value/=pow(10,(double)-scale);
        else value=(value/1e308)/pow(10,(double)(-scale-308));
    }
    if (isinf(value)) value=DBL_MAX;
    t->number=negative ? -value : value;
    t->representation=(CssSpan){(uint32_t)s->strings.length,(uint32_t)(s->position-begin)};
    put(s,s->input.data+begin,s->position-begin);
    if (ident_at(s,0)) { t->kind=CSS_DIMENSION; t->text=ident(s); }
    else if (peek(s,0)=='%') { ++s->position; t->kind=CSS_PERCENTAGE; }
    else t->kind=CSS_NUMBER;
}
static void string(CssSyntax *s,CssToken *t,unsigned quote)
{
    ++s->position; size_t offset=s->strings.length; t->kind=CSS_STRING;
    const char *data=s->input.data;
    size_t len=s->input.length;
    for (;;) {
        size_t begin=s->position;
        while (s->position<len) {
            unsigned c=(unsigned char)data[s->position];
            if (c==quote || c==10 || c=='\\' || !c) break;
            ++s->position;
        }
        if (s->position>begin) put(s,data+begin,s->position-begin);
        unsigned c=peek(s,0);
        if (!c) { t->flags|=CSS_EOF_ERROR; break; }
        if (c==quote) { ++s->position; break; }
        if (c==10) { t->kind=CSS_BAD_STRING; break; }
        if (c=='\\') {
            if (!peek(s,1)) { ++s->position; t->flags|=CSS_EOF_ERROR; break; }
            if (peek(s,1)==10) s->position+=2;
            else escaped(s);
        }
    }
    t->text=(CssSpan){(uint32_t)offset,(uint32_t)(s->strings.length-offset)};
}
static void url(CssSyntax *s,CssToken *t)
{
    size_t offset=s->strings.length; t->kind=CSS_URL;
    while (space(peek(s,0))) ++s->position;
    for (;;) {
        unsigned c=peek(s,0);
        if (!c) { t->flags|=CSS_EOF_ERROR; break; }
        if (c==')') { ++s->position; break; }
        if (space(c)) {
            while (space(peek(s,0))) ++s->position;
            if (!peek(s,0)) { t->flags|=CSS_EOF_ERROR; break; }
            if (peek(s,0)==')') { ++s->position; break; }
            t->kind=CSS_BAD_URL; break;
        }
        if (c=='"' || c=='\'' || c=='(' || (c<32 && c!=9 && c!=10) || c==127 || (c=='\\' && !escape_at(s,0))) {
            t->kind=CSS_BAD_URL; break;
        }
        if (escape_at(s,0)) escaped(s);
        else { put(s,s->input.data+s->position,1); ++s->position; }
    }
    if (t->kind==CSS_BAD_URL) {
        while (peek(s,0) && peek(s,0)!=')') {
            if (escape_at(s,0)) escaped(s); else ++s->position;
        }
        if (peek(s,0)==')') ++s->position;
    }
    t->text=(CssSpan){(uint32_t)offset,(uint32_t)(s->strings.length-offset)};
}
static void range(CssSyntax *s,CssToken *t)
{
    t->kind=CSS_UNICODE_RANGE; s->position+=2; unsigned count=0;
    while (count<6 && hex(peek(s,0))>=0) { t->range_start=t->range_start*16+(unsigned)hex(peek(s,0)); ++s->position; ++count; }
    t->range_end=t->range_start; bool questions=false;
    while (count<6 && peek(s,0)=='?') { t->range_start*=16; t->range_end=t->range_end*16+15; ++count; ++s->position; questions=true; }
    if (!questions && peek(s,0)=='-' && hex(peek(s,1))>=0) {
        ++s->position; t->range_end=0; count=0;
        while (count<6 && hex(peek(s,0))>=0) { t->range_end=t->range_end*16+(unsigned)hex(peek(s,0)); ++count; ++s->position; }
    }
}
static CssToken next(CssSyntax *s)
{
    while (peek(s,0)=='/' && peek(s,1)=='*') {
        s->position+=2;
        while (peek(s,0) && !(peek(s,0)=='*' && peek(s,1)=='/')) ++s->position;
        if (peek(s,0)) s->position+=2;
    }
    CssToken t={.start=(uint32_t)s->position,.end=(uint32_t)s->position,.match=UINT32_MAX}; unsigned c=peek(s,0);
    if (!c) return t;
    if (space(c)) { t.kind=CSS_SPACE; do ++s->position; while (space(peek(s,0))); }
    else if (c=='"' || c=='\'') string(s,&t,c);
    else if (c=='#' && (name(peek(s,1)) || escape_at(s,1))) {
        ++s->position; t.kind=CSS_HASH; if (ident_at(s,0)) t.flags=CSS_HASH_ID; t.text=ident(s);
    } else if (c=='@' && ident_at(s,1)) { ++s->position; t.kind=CSS_AT; t.text=ident(s); }
    else if (c=='<' && peek(s,1)=='!' && peek(s,2)=='-' && peek(s,3)=='-') { s->position+=4; t.kind=CSS_CDO; }
    else if (c=='-' && peek(s,1)=='-' && peek(s,2)=='>') { s->position+=3; t.kind=CSS_CDC; }
    else if (s->unicode_ranges && (c=='u' || c=='U') && peek(s,1)=='+' && (hex(peek(s,2))>=0 || peek(s,2)=='?')) range(s,&t);
    else if (number_at(s)) numeric(s,&t);
    else if (ident_at(s,0)) {
        t.kind=CSS_IDENT; t.text=ident(s);
        if (peek(s,0)=='(') {
            ++s->position; t.kind=CSS_FUNCTION;
            if (css_equal(s,t.text,"url",true)) {
                while (space(peek(s,0)) && space(peek(s,1))) ++s->position;
                unsigned first=peek(s,0),second=peek(s,1);
                if (!(first=='"' || first=='\'' || (space(first) && (second=='"' || second=='\'')))) url(s,&t);
            }
        }
    } else {
        ++s->position;
        switch (c) {
        case ':': t.kind=CSS_COLON; break;
        case ';': t.kind=CSS_SEMICOLON; break;
        case ',': t.kind=CSS_COMMA; break;
        case '(': t.kind=CSS_OPEN_PAREN; break;
        case ')': t.kind=CSS_CLOSE_PAREN; break;
        case '[': t.kind=CSS_OPEN_SQUARE; break;
        case ']': t.kind=CSS_CLOSE_SQUARE; break;
        case '{': t.kind=CSS_OPEN_CURLY; break;
        case '}': t.kind=CSS_CLOSE_CURLY; break;
        default: t.kind=CSS_DELIM; t.text=(CssSpan){(uint32_t)s->strings.length,1}; put(s,(const char *)&s->input.data[t.start],1); break;
        }
    }
    t.end=(uint32_t)s->position; return t;
}
AsterStatus css_tokenize(Aster *a,const char *input,size_t length,bool ranges,CssSyntax *s)
{
    if (!a || !s || (!input && length)) return ASTER_INVALID;
    *s=(CssSyntax){.owner=a,.unicode_ranges=ranges};
    s->status=css_preprocess(s,input,length); uint32_t open=UINT32_MAX;
    if (s->status==ASTER_OK && length>=256) {
        size_t est_tok=length/4;
        if (est_tok<64) est_tok=64;
        if (est_tok<=UINT32_MAX/sizeof(*s->tokens)) {
            CssToken *tokens=aster_allocate(a,est_tok*sizeof(*tokens));
            if (tokens) { s->tokens=tokens; s->capacity=est_tok; }
        }
        size_t est_str=length/2+1;
        char *buf=aster_allocate(a,est_str);
        if (buf) { buf[0]=0; s->strings=(HtmlBuffer){.data=buf,.length=0,.capacity=est_str}; }
    }
    while (s->status==ASTER_OK) {
        CssToken t=next(s);
        if (s->count==s->capacity) {
            size_t capacity=s->capacity ? s->capacity*2 : 32;
            if (capacity>UINT32_MAX/sizeof(*s->tokens)) { s->status=ASTER_LIMIT; break; }
            CssToken *tokens=aster_reallocate(a,s->tokens,capacity*sizeof(*tokens));
            if (!tokens) { s->status=ASTER_NOMEM; break; }
            s->tokens=tokens; s->capacity=capacity;
        }
        uint32_t index=(uint32_t)s->count;
        if (css_open(t.kind)) { t.match=open; open=index; }
        else if (open!=UINT32_MAX) {
            CssTokenKind opening=s->tokens[open].kind;
            if ((t.kind==CSS_CLOSE_PAREN && (opening==CSS_FUNCTION || opening==CSS_OPEN_PAREN)) ||
                (t.kind==CSS_CLOSE_SQUARE && opening==CSS_OPEN_SQUARE) ||
                (t.kind==CSS_CLOSE_CURLY && opening==CSS_OPEN_CURLY)) {
                t.match=open; open=s->tokens[t.match].match; s->tokens[t.match].match=index;
            }
        }
        s->tokens[s->count++]=t;
        if (t.kind==CSS_EOF) {
            while (open!=UINT32_MAX) { uint32_t previous=s->tokens[open].match; s->tokens[open].match=index; open=previous; }
            break;
        }
    }
    return s->status;
}
