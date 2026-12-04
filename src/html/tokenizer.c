/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 * HTML token state machine; semantics follow WHATWG HTML, 13.2.5. */
#include "html_internal.h"
#define END UINT32_MAX
#define WAIT (UINT32_MAX-1)
static uint32_t peek(HtmlTokenizer *t, size_t offset)
{
    size_t end=t->input_count;
    if (t->input_bound && *t->input_bound<end) end=*t->input_bound;
    size_t available=end-t->input_position;
    return offset<available ? t->input[t->input_position+offset] : t->final && !t->input_bound ? END : WAIT;
}
static bool noncharacter(uint32_t c) { return (c>=0xfdd0 && c<=0xfdef) || (c<=0x10ffff && (c&0xfffe)==0xfffe); }
static bool control(uint32_t c) { return (c<32 && !html_space(c)) || (c>=0x7f && c<=0x9f); }
static void error(HtmlTokenizer *t, const char *code)
{ if (t->error) t->error(t->context,code,t->error_line,t->error_column); }
static void input_diagnostic(HtmlTokenizer *t, uint32_t c)
{
    if (t->input_checked) return;
    t->input_checked=true;
    if (c>=0xd800 && c<=0xdfff) error(t,"surrogate-in-input-stream");
    else if (noncharacter(c)) error(t,"noncharacter-in-input-stream");
    else if (c && control(c)) error(t,"control-character-in-input-stream");
}
static inline uint32_t take(HtmlTokenizer *t)
{
    uint32_t c=peek(t,0);
    t->error_line=t->line; t->error_column=t->column;
    if (c==END || c==WAIT) return c;
    if (c>=0x20 && c<0x7f) {
        t->input_checked=false;
        ++t->input_position;
        ++t->column;
        return c;
    }
    input_diagnostic(t,c); t->input_checked=false;
    ++t->input_position;
    if (c==10) { ++t->line; t->column=1; } else t->column+=c>0xffff ? 2 : 1;
    return c;
}
static void cp(HtmlTokenizer *t, HtmlBuffer *b, uint32_t c)
{ if (!html_buffer_cp(t->owner,b,c)) t->status=ASTER_NOMEM; }
static void bytes(HtmlTokenizer *t, HtmlBuffer *b, const char *s)
{ if (!html_buffer_append(t->owner,b,s,strlen(s))) t->status=ASTER_NOMEM; }
static void character(HtmlTokenizer *t, uint32_t c)
{
    if (t->status!=ASTER_OK) return;
    HtmlToken token={.type=HTML_CHARACTER,.character=c}; t->status=t->sink(t,&token,t->context);
}
static void characters(HtmlTokenizer *t, const char *ascii)
{ for (;*ascii && t->status==ASTER_OK;++ascii) character(t,(unsigned char)*ascii); }
static void eof(HtmlTokenizer *t)
{
    if (t->status!=ASTER_OK) return;
    HtmlToken token={.type=HTML_EOF}; t->finished=true; t->status=t->sink(t,&token,t->context);
}
static void begin(HtmlTokenizer *t, HtmlTokenType type)
{
    HtmlToken *k=&t->token; k->type=type;
    html_buffer_clear(&k->name); html_buffer_clear(&k->data);
    html_buffer_clear(&k->public_id); html_buffer_clear(&k->system_id);
    k->attribute_count=0; k->self_closing=k->force_quirks=k->public_present=k->system_present=false;
}
static void emit(HtmlTokenizer *t)
{
    if (t->status!=ASTER_OK) return;
    if (t->token.type==HTML_START_TAG && !html_tokenizer_last_tag(t,html_string(&t->token.name))) {
        t->status=ASTER_NOMEM; return;
    }
    if (t->token.type==HTML_END_TAG) {
        if (t->token.attribute_count) error(t,"end-tag-with-attributes");
        if (t->token.self_closing) error(t,"end-tag-with-trailing-solidus");
    }
    t->status=t->sink(t,&t->token,t->context);
}
static void new_attribute(HtmlTokenizer *t)
{
    HtmlToken *k=&t->token;
    if (k->attribute_count==k->attribute_capacity) {
        size_t capacity=k->attribute_capacity ? k->attribute_capacity*2 : 4;
        if (capacity<k->attribute_capacity || capacity>SIZE_MAX/sizeof(HtmlAttribute)) { t->status=ASTER_LIMIT; return; }
        HtmlAttribute *a=aster_reallocate(t->owner,k->attributes,capacity*sizeof(*a));
        if (!a) { t->status=ASTER_NOMEM; return; }
        memset(a+k->attribute_capacity,0,(capacity-k->attribute_capacity)*sizeof(*a));
        k->attributes=a; k->attribute_capacity=capacity;
    }
    HtmlAttribute *a=&k->attributes[k->attribute_count++];
    html_buffer_clear(&a->name); html_buffer_clear(&a->value); a->duplicate=false;
}
static HtmlAttribute *attribute(HtmlTokenizer *t) { return &t->token.attributes[t->token.attribute_count-1]; }
static void end_attribute_name(HtmlTokenizer *t)
{
    HtmlAttribute *a=attribute(t);
    for (size_t i=0;i+1<t->token.attribute_count;++i)
        if (!strcmp(html_string(&a->name),html_string(&t->token.attributes[i].name))) {
            a->duplicate=true; error(t,"duplicate-attribute"); break;
        }
}
static uint32_t replace_null(HtmlTokenizer *t, uint32_t c)
{ if (!c) { error(t,"unexpected-null-character"); return 0xfffd; } return c; }
static bool in_attribute(HtmlTokenizer *t)
{ return t->return_state==HT_VALUE_DOUBLE || t->return_state==HT_VALUE_SINGLE || t->return_state==HT_VALUE_UNQUOTED; }
static void reference_cp(HtmlTokenizer *t, uint32_t c)
{ if (in_attribute(t)) cp(t,&attribute(t)->value,c); else character(t,c); }
static void reference_ascii(HtmlTokenizer *t, const char *s)
{ for (;*s;++s) reference_cp(t,(unsigned char)*s); }
static void reference_start(HtmlTokenizer *t)
{ t->return_state=t->state; t->state=HT_REFERENCE; html_buffer_clear(&t->temporary); bytes(t,&t->temporary,"&"); }
static void numeric_end(HtmlTokenizer *t)
{
    uint32_t c=t->numeric;
    if (!c) { error(t,"null-character-reference"); c=0xfffd; }
    else if (c>0x10ffff) { error(t,"character-reference-outside-unicode-range"); c=0xfffd; }
    else if (c>=0xd800 && c<=0xdfff) { error(t,"surrogate-character-reference"); c=0xfffd; }
    else if (noncharacter(c)) error(t,"noncharacter-character-reference");
    else if (c==13 || control(c)) {
        error(t,"control-character-reference");
        static const uint32_t remap[32]={0x20ac,0x81,0x201a,0x192,0x201e,0x2026,0x2020,0x2021,
            0x2c6,0x2030,0x160,0x2039,0x152,0x8d,0x17d,0x8f,0x90,0x2018,0x2019,0x201c,
            0x201d,0x2022,0x2013,0x2014,0x2dc,0x2122,0x161,0x203a,0x153,0x9d,0x17e,0x178};
        if (c>=0x80 && c<=0x9f) c=remap[c-0x80];
    }
    reference_cp(t,c); t->state=t->return_state;
}
/* Match without consuming. -1 means that a possible prefix needs more input. */
static int match(HtmlTokenizer *t, const char *word, bool insensitive)
{
    for (size_t i=0;word[i];++i) {
        uint32_t c=peek(t,i); if (c==WAIT) return -1;
        if ((insensitive ? html_lower(c) : c)!=(uint32_t)(unsigned char)word[i]) return 0;
    }
    return 1;
}
static void consume(HtmlTokenizer *t, size_t n) { while (n--) take(t); }
static bool special(HtmlTokenizer *t)
{
    if (t->state==HT_DECLARATION) {
        int comment=match(t,"--",false), doctype=match(t,"doctype",true), cdata=match(t,"[CDATA[",false);
        if (comment<0 || doctype<0 || cdata<0) return false;
        if (comment) { consume(t,2); begin(t,HTML_COMMENT); t->state=HT_COMMENT_START; }
        else if (doctype) { consume(t,7); begin(t,HTML_DOCTYPE); t->state=HT_DOCTYPE; }
        else if (cdata) {
            consume(t,7);
            if (t->cdata_allowed) t->state=HT_CDATA;
            else { error(t,"cdata-in-html-content"); begin(t,HTML_COMMENT); bytes(t,&t->token.data,"[CDATA["); t->state=HT_BOGUS_COMMENT; }
        } else {
            t->error_line=t->line; t->error_column=t->column;
            input_diagnostic(t,peek(t,0));
            error(t,"incorrectly-opened-comment"); begin(t,HTML_COMMENT); t->state=HT_BOGUS_COMMENT;
        }
        return true;
    }
    if (t->state==HT_NAMED_REFERENCE) {
        size_t count=t->input_count-t->input_position, matched; bool partial;
        const HtmlEntity *entity=html_entity_prefix(t->input+t->input_position,count,&matched,&partial);
        if (partial && !t->final) return false;
        if (!entity) { reference_cp(t,'&'); t->state=HT_AMBIGUOUS; return true; }
        uint32_t following=peek(t,matched);
        if (following==WAIT && entity->name[matched-1]!=';') return false;
        if (in_attribute(t) && entity->name[matched-1]!=';' && (following=='=' || html_alpha(following) || html_digit(following))) {
            reference_cp(t,'&'); consume(t,matched); reference_ascii(t,entity->name);
        } else {
            consume(t,matched);
            if (entity->name[matched-1]!=';') {
                t->error_line=t->line; t->error_column=t->column;
                error(t,"missing-semicolon-after-character-reference");
            }
            reference_cp(t,entity->first); if (entity->second) reference_cp(t,entity->second);
        }
        t->state=t->return_state; return true;
    }
    if (t->state==HT_AFTER_DOCTYPE_NAME && !html_space(peek(t,0)) && peek(t,0)!='>' && peek(t,0)!=END) {
        int pub=match(t,"public",true), sys=match(t,"system",true);
        if (pub<0 || sys<0) return false;
        if (pub || sys) { consume(t,6); t->state=pub ? HT_AFTER_PUBLIC_KEYWORD : HT_AFTER_SYSTEM_KEYWORD; }
        else {
            t->error_line=t->line; t->error_column=t->column;
            input_diagnostic(t,peek(t,0));
            error(t,"invalid-character-sequence-after-doctype-name"); t->token.force_quirks=true; t->state=HT_BOGUS_DOCTYPE;
        }
        return true;
    }
    return true;
}
static void pi_to_comment(HtmlTokenizer *t)
{ begin(t,HTML_COMMENT); bytes(t,&t->token.data,"?"); bytes(t,&t->token.data,html_string(&t->temporary)); t->state=HT_BOGUS_COMMENT; }
static void step(HtmlTokenizer *t, uint32_t c)
{
again:
    if (t->status!=ASTER_OK) return;
    switch (t->state) {
    case HT_DATA: case HT_RCDATA: case HT_RAWTEXT: case HT_SCRIPT: case HT_PLAINTEXT:
        if (c==END) { eof(t); break; }
        if (c=='&' && (t->state==HT_DATA || t->state==HT_RCDATA)) { reference_start(t); break; }
        if (c=='<' && t->state!=HT_PLAINTEXT) {
            t->text_state=t->state;
            t->state=t->state==HT_DATA ? HT_TAG_OPEN : t->state==HT_SCRIPT ? HT_SCRIPT_LT : HT_TEXT_LT;
            break;
        }
        if (!c && t->state==HT_DATA) error(t,"unexpected-null-character");
        else c=replace_null(t,c);
        character(t,c); break;
    case HT_TAG_OPEN:
        if (c=='!') t->state=HT_DECLARATION;
        else if (c=='/') t->state=HT_END_OPEN;
        else if (html_alpha(c)) { begin(t,HTML_START_TAG); t->state=HT_TAG_NAME; goto again; }
        else if (c=='?') { html_buffer_clear(&t->temporary); t->state=HT_PI_OPEN; }
        else if (c==END) { error(t,"eof-before-tag-name"); character(t,'<'); eof(t); }
        else { error(t,"invalid-first-character-of-tag-name"); character(t,'<'); t->state=HT_DATA; goto again; }
        break;
    case HT_END_OPEN:
        if (html_alpha(c)) { begin(t,HTML_END_TAG); t->state=HT_TAG_NAME; goto again; }
        else if (c=='>') { error(t,"missing-end-tag-name"); t->state=HT_DATA; }
        else if (c==END) { error(t,"eof-before-tag-name"); characters(t,"</"); eof(t); }
        else { error(t,"invalid-first-character-of-tag-name"); begin(t,HTML_COMMENT); t->state=HT_BOGUS_COMMENT; goto again; }
        break;
    case HT_TAG_NAME:
        if (html_space(c)) t->state=HT_BEFORE_ATTR;
        else if (c=='/') t->state=HT_SELF_CLOSING;
        else if (c=='>') { t->state=HT_DATA; emit(t); }
        else if (c==END) { error(t,"eof-in-tag"); eof(t); }
        else cp(t,&t->token.name,html_lower(replace_null(t,c)));
        break;
    case HT_TEXT_LT:
        if (c=='/') { html_buffer_clear(&t->temporary); t->state=HT_TEXT_END_OPEN; }
        else { character(t,'<'); t->state=t->text_state; goto again; }
        break;
    case HT_TEXT_END_OPEN:
        if (html_alpha(c)) { begin(t,HTML_END_TAG); t->state=HT_TEXT_END_NAME; goto again; }
        characters(t,"</"); t->state=t->text_state; goto again;
    case HT_TEXT_END_NAME:
        if (html_alpha(c)) { cp(t,&t->token.name,html_lower(c)); cp(t,&t->temporary,c); break; }
        if (t->last_tag.length && !strcmp(html_string(&t->last_tag),html_string(&t->token.name))) {
            if (html_space(c)) { t->state=HT_BEFORE_ATTR; break; }
            if (c=='/') { t->state=HT_SELF_CLOSING; break; }
            if (c=='>') { t->state=HT_DATA; emit(t); break; }
        }
        characters(t,"</"); characters(t,html_string(&t->temporary)); t->state=t->text_state; goto again;
    case HT_SCRIPT_LT:
        if (c=='/') { html_buffer_clear(&t->temporary); t->text_state=HT_SCRIPT; t->state=HT_TEXT_END_OPEN; }
        else if (c=='!') { characters(t,"<!"); t->state=HT_SCRIPT_ESCAPE_START; }
        else { character(t,'<'); t->state=HT_SCRIPT; goto again; }
        break;
    case HT_SCRIPT_ESCAPE_START:
        if (c=='-') { character(t,c); t->state=HT_SCRIPT_ESCAPE_DASH; break; }
        t->state=HT_SCRIPT; goto again;
    case HT_SCRIPT_ESCAPE_DASH:
        if (c=='-') { character(t,c); t->state=HT_SCRIPT_ESCAPED_DASH_DASH; break; }
        t->state=HT_SCRIPT; goto again;
    case HT_SCRIPT_ESCAPED: case HT_SCRIPT_ESCAPED_DASH: case HT_SCRIPT_ESCAPED_DASH_DASH:
        if (c==END) { error(t,"eof-in-script-html-comment-like-text"); eof(t); }
        else if (c=='-') { character(t,c); t->state=t->state==HT_SCRIPT_ESCAPED ? HT_SCRIPT_ESCAPED_DASH : HT_SCRIPT_ESCAPED_DASH_DASH; }
        else if (c=='<') t->state=HT_SCRIPT_ESCAPED_LT;
        else {
            t->state=c=='>' && t->state==HT_SCRIPT_ESCAPED_DASH_DASH ? HT_SCRIPT : HT_SCRIPT_ESCAPED;
            character(t,replace_null(t,c));
        }
        break;
    case HT_SCRIPT_ESCAPED_LT:
        if (c=='/') { html_buffer_clear(&t->temporary); t->text_state=HT_SCRIPT_ESCAPED; t->state=HT_TEXT_END_OPEN; }
        else if (html_alpha(c)) { html_buffer_clear(&t->temporary); character(t,'<'); t->state=HT_SCRIPT_DOUBLE_START; goto again; }
        else { character(t,'<'); t->state=HT_SCRIPT_ESCAPED; goto again; }
        break;
    case HT_SCRIPT_DOUBLE_START: case HT_SCRIPT_DOUBLE_END:
        if (html_alpha(c)) { cp(t,&t->temporary,html_lower(c)); character(t,c); }
        else if (html_space(c) || c=='/' || c=='>') {
            bool script=!strcmp(html_string(&t->temporary),"script");
            t->state=(t->state==HT_SCRIPT_DOUBLE_START ? script : !script) ? HT_SCRIPT_DOUBLE : HT_SCRIPT_ESCAPED;
            character(t,c);
        } else { t->state=t->state==HT_SCRIPT_DOUBLE_START ? HT_SCRIPT_ESCAPED : HT_SCRIPT_DOUBLE; goto again; }
        break;
    case HT_SCRIPT_DOUBLE: case HT_SCRIPT_DOUBLE_DASH: case HT_SCRIPT_DOUBLE_DASH_DASH:
        if (c==END) { error(t,"eof-in-script-html-comment-like-text"); eof(t); }
        else if (c=='-') { character(t,c); t->state=t->state==HT_SCRIPT_DOUBLE ? HT_SCRIPT_DOUBLE_DASH : HT_SCRIPT_DOUBLE_DASH_DASH; }
        else if (c=='<') { character(t,c); t->state=HT_SCRIPT_DOUBLE_LT; }
        else { t->state=c=='>' && t->state==HT_SCRIPT_DOUBLE_DASH_DASH ? HT_SCRIPT : HT_SCRIPT_DOUBLE; character(t,replace_null(t,c)); }
        break;
    case HT_SCRIPT_DOUBLE_LT:
        if (c=='/') { html_buffer_clear(&t->temporary); character(t,c); t->state=HT_SCRIPT_DOUBLE_END; }
        else { t->state=HT_SCRIPT_DOUBLE; goto again; }
        break;
    case HT_BEFORE_ATTR:
        if (html_space(c)) break;
        if (c=='/' || c=='>' || c==END) { t->state=HT_AFTER_ATTR; goto again; }
        new_attribute(t); if (t->status!=ASTER_OK) return;
        t->state=HT_ATTR_NAME;
        if (c=='=') { error(t,"unexpected-equals-sign-before-attribute-name"); cp(t,&attribute(t)->name,c); }
        else goto again;
        break;
    case HT_ATTR_NAME:
        if (html_space(c) || c=='/' || c=='>' || c==END || c=='=') {
            end_attribute_name(t); t->state=c=='=' ? HT_BEFORE_VALUE : HT_AFTER_ATTR;
            if (c!='=') goto again;
        } else {
            if (c=='"' || c=='\'' || c=='<') error(t,"unexpected-character-in-attribute-name");
            cp(t,&attribute(t)->name,html_lower(replace_null(t,c)));
        }
        break;
    case HT_AFTER_ATTR:
        if (html_space(c)) break;
        if (c=='/') t->state=HT_SELF_CLOSING;
        else if (c=='=') t->state=HT_BEFORE_VALUE;
        else if (c=='>') { t->state=HT_DATA; emit(t); }
        else if (c==END) { error(t,"eof-in-tag"); eof(t); }
        else { new_attribute(t); t->state=HT_ATTR_NAME; goto again; }
        break;
    case HT_BEFORE_VALUE:
        if (html_space(c)) break;
        if (c=='"') t->state=HT_VALUE_DOUBLE;
        else if (c=='\'') t->state=HT_VALUE_SINGLE;
        else if (c=='>') { error(t,"missing-attribute-value"); t->state=HT_DATA; emit(t); }
        else { t->state=HT_VALUE_UNQUOTED; goto again; }
        break;
    case HT_VALUE_DOUBLE: case HT_VALUE_SINGLE: case HT_VALUE_UNQUOTED:
        if ((t->state==HT_VALUE_DOUBLE && c=='"') || (t->state==HT_VALUE_SINGLE && c=='\'')) { t->state=HT_AFTER_VALUE; break; }
        if (t->state==HT_VALUE_UNQUOTED) {
            if (html_space(c)) { t->state=HT_BEFORE_ATTR; break; }
            if (c=='>') { t->state=HT_DATA; emit(t); break; }
            if (c=='"' || c=='\'' || c=='<' || c=='=' || c=='`') error(t,"unexpected-character-in-unquoted-attribute-value");
        }
        if (c=='&') reference_start(t);
        else if (c==END) { error(t,"eof-in-tag"); eof(t); }
        else cp(t,&attribute(t)->value,replace_null(t,c));
        break;
    case HT_AFTER_VALUE:
        if (html_space(c)) t->state=HT_BEFORE_ATTR;
        else if (c=='/') t->state=HT_SELF_CLOSING;
        else if (c=='>') { t->state=HT_DATA; emit(t); }
        else if (c==END) { error(t,"eof-in-tag"); eof(t); }
        else { error(t,"missing-whitespace-between-attributes"); t->state=HT_BEFORE_ATTR; goto again; }
        break;
    case HT_SELF_CLOSING:
        if (c=='>') { t->token.self_closing=true; t->state=HT_DATA; emit(t); }
        else if (c==END) { error(t,"eof-in-tag"); eof(t); }
        else { error(t,"unexpected-solidus-in-tag"); t->state=HT_BEFORE_ATTR; goto again; }
        break;
    case HT_BOGUS_COMMENT:
        if (c=='>') { t->state=HT_DATA; emit(t); }
        else if (c==END) { emit(t); eof(t); }
        else cp(t,&t->token.data,replace_null(t,c));
        break;
    case HT_COMMENT_START:
        if (c=='-') t->state=HT_COMMENT_START_DASH;
        else if (c=='>') { error(t,"abrupt-closing-of-empty-comment"); t->state=HT_DATA; emit(t); }
        else { t->state=HT_COMMENT; goto again; }
        break;
    case HT_COMMENT_START_DASH:
        if (c=='-') t->state=HT_COMMENT_END;
        else if (c=='>') { error(t,"abrupt-closing-of-empty-comment"); t->state=HT_DATA; emit(t); }
        else if (c==END) { error(t,"eof-in-comment"); emit(t); eof(t); }
        else { cp(t,&t->token.data,'-'); t->state=HT_COMMENT; goto again; }
        break;
    case HT_COMMENT:
        if (c=='<') { cp(t,&t->token.data,c); t->state=HT_COMMENT_LT; }
        else if (c=='-') t->state=HT_COMMENT_END_DASH;
        else if (c==END) { error(t,"eof-in-comment"); emit(t); eof(t); }
        else cp(t,&t->token.data,replace_null(t,c));
        break;
    case HT_COMMENT_LT:
        if (c=='!') { cp(t,&t->token.data,c); t->state=HT_COMMENT_BANG; }
        else if (c=='<') cp(t,&t->token.data,c);
        else { t->state=HT_COMMENT; goto again; }
        break;
    case HT_COMMENT_BANG:
        if (c=='-') t->state=HT_COMMENT_BANG_DASH;
        else { t->state=HT_COMMENT; goto again; }
        break;
    case HT_COMMENT_BANG_DASH:
        if (c=='-') t->state=HT_COMMENT_BANG_DASH_DASH;
        else { t->state=HT_COMMENT_END_DASH; goto again; }
        break;
    case HT_COMMENT_BANG_DASH_DASH:
        if (c!='>' && c!=END) error(t,"nested-comment");
        t->state=HT_COMMENT_END; goto again;
    case HT_COMMENT_END_DASH:
        if (c=='-') t->state=HT_COMMENT_END;
        else if (c==END) { error(t,"eof-in-comment"); emit(t); eof(t); }
        else { cp(t,&t->token.data,'-'); t->state=HT_COMMENT; goto again; }
        break;
    case HT_COMMENT_END:
        if (c=='>') { t->state=HT_DATA; emit(t); }
        else if (c=='!') t->state=HT_COMMENT_END_BANG;
        else if (c=='-') cp(t,&t->token.data,'-');
        else if (c==END) { error(t,"eof-in-comment"); emit(t); eof(t); }
        else { bytes(t,&t->token.data,"--"); t->state=HT_COMMENT; goto again; }
        break;
    case HT_COMMENT_END_BANG:
        if (c=='-') { bytes(t,&t->token.data,"--!"); t->state=HT_COMMENT_END_DASH; }
        else if (c=='>') { error(t,"incorrectly-closed-comment"); t->state=HT_DATA; emit(t); }
        else if (c==END) { error(t,"eof-in-comment"); emit(t); eof(t); }
        else { bytes(t,&t->token.data,"--!"); t->state=HT_COMMENT; goto again; }
        break;
    case HT_DOCTYPE:
        if (html_space(c)) t->state=HT_BEFORE_DOCTYPE_NAME;
        else if (c==END) { error(t,"eof-in-doctype"); t->token.force_quirks=true; emit(t); eof(t); }
        else { if (c!='>') error(t,"missing-whitespace-before-doctype-name"); t->state=HT_BEFORE_DOCTYPE_NAME; goto again; }
        break;
    case HT_BEFORE_DOCTYPE_NAME:
        if (html_space(c)) break;
        if (c=='>') { error(t,"missing-doctype-name"); t->token.force_quirks=true; t->state=HT_DATA; emit(t); }
        else if (c==END) { error(t,"eof-in-doctype"); t->token.force_quirks=true; emit(t); eof(t); }
        else { cp(t,&t->token.name,html_lower(replace_null(t,c))); t->state=HT_DOCTYPE_NAME; }
        break;
    case HT_DOCTYPE_NAME:
        if (html_space(c)) t->state=HT_AFTER_DOCTYPE_NAME;
        else if (c=='>') { t->state=HT_DATA; emit(t); }
        else if (c==END) { error(t,"eof-in-doctype"); t->token.force_quirks=true; emit(t); eof(t); }
        else cp(t,&t->token.name,html_lower(replace_null(t,c)));
        break;
    case HT_AFTER_DOCTYPE_NAME:
        if (html_space(c)) break;
        if (c=='>') { t->state=HT_DATA; emit(t); }
        else if (c==END) { error(t,"eof-in-doctype"); t->token.force_quirks=true; emit(t); eof(t); }
        break; /* Other input is handled by lookahead before consumption. */
    case HT_AFTER_PUBLIC_KEYWORD: case HT_BEFORE_PUBLIC: case HT_AFTER_SYSTEM_KEYWORD: case HT_BEFORE_SYSTEM: {
        bool pub=t->state==HT_AFTER_PUBLIC_KEYWORD || t->state==HT_BEFORE_PUBLIC;
        bool after=t->state==HT_AFTER_PUBLIC_KEYWORD || t->state==HT_AFTER_SYSTEM_KEYWORD;
        if (html_space(c)) { t->state=pub ? HT_BEFORE_PUBLIC : HT_BEFORE_SYSTEM; break; }
        if (c=='"' || c=='\'') {
            if (after) error(t,pub ? "missing-whitespace-after-doctype-public-keyword" : "missing-whitespace-after-doctype-system-keyword");
            if (pub) t->token.public_present=true; else t->token.system_present=true;
            t->state=pub ? (c=='"' ? HT_PUBLIC_DOUBLE : HT_PUBLIC_SINGLE) : (c=='"' ? HT_SYSTEM_DOUBLE : HT_SYSTEM_SINGLE);
        } else if (c=='>') {
            error(t,pub ? "missing-doctype-public-identifier" : "missing-doctype-system-identifier");
            t->token.force_quirks=true; t->state=HT_DATA; emit(t);
        } else if (c==END) { error(t,"eof-in-doctype"); t->token.force_quirks=true; emit(t); eof(t); }
        else {
            error(t,pub ? "missing-quote-before-doctype-public-identifier" : "missing-quote-before-doctype-system-identifier");
            t->token.force_quirks=true; t->state=HT_BOGUS_DOCTYPE; goto again;
        }
        break;
    }
    case HT_PUBLIC_DOUBLE: case HT_PUBLIC_SINGLE: case HT_SYSTEM_DOUBLE: case HT_SYSTEM_SINGLE: {
        bool pub=t->state==HT_PUBLIC_DOUBLE || t->state==HT_PUBLIC_SINGLE;
        bool double_quote=t->state==HT_PUBLIC_DOUBLE || t->state==HT_SYSTEM_DOUBLE;
        if (c==(double_quote ? '"' : '\'')) t->state=pub ? HT_AFTER_PUBLIC : HT_AFTER_SYSTEM;
        else if (c=='>') {
            error(t,pub ? "abrupt-doctype-public-identifier" : "abrupt-doctype-system-identifier");
            t->token.force_quirks=true; t->state=HT_DATA; emit(t);
        } else if (c==END) { error(t,"eof-in-doctype"); t->token.force_quirks=true; emit(t); eof(t); }
        else cp(t,pub ? &t->token.public_id : &t->token.system_id,replace_null(t,c));
        break;
    }
    case HT_AFTER_PUBLIC: case HT_BETWEEN_IDS:
        if (html_space(c)) t->state=HT_BETWEEN_IDS;
        else if (c=='>') { t->state=HT_DATA; emit(t); }
        else if (c=='"' || c=='\'') {
            if (t->state==HT_AFTER_PUBLIC) error(t,"missing-whitespace-between-doctype-public-and-system-identifiers");
            t->token.system_present=true; t->state=c=='"' ? HT_SYSTEM_DOUBLE : HT_SYSTEM_SINGLE;
        } else if (c==END) { error(t,"eof-in-doctype"); t->token.force_quirks=true; emit(t); eof(t); }
        else { error(t,"missing-quote-before-doctype-system-identifier"); t->token.force_quirks=true; t->state=HT_BOGUS_DOCTYPE; goto again; }
        break;
    case HT_AFTER_SYSTEM:
        if (html_space(c)) break;
        if (c=='>') { t->state=HT_DATA; emit(t); }
        else if (c==END) { error(t,"eof-in-doctype"); t->token.force_quirks=true; emit(t); eof(t); }
        else { error(t,"unexpected-character-after-doctype-system-identifier"); t->state=HT_BOGUS_DOCTYPE; goto again; }
        break;
    case HT_BOGUS_DOCTYPE:
        if (c=='>') { t->state=HT_DATA; emit(t); }
        else if (c==END) { emit(t); eof(t); }
        else if (!c) error(t,"unexpected-null-character");
        break;
    case HT_CDATA:
        if (c==']') t->state=HT_CDATA_BRACKET;
        else if (c==END) { error(t,"eof-in-cdata"); eof(t); }
        else character(t,c);
        break;
    case HT_CDATA_BRACKET:
        if (c==']') t->state=HT_CDATA_END;
        else { character(t,']'); t->state=HT_CDATA; goto again; }
        break;
    case HT_CDATA_END:
        if (c==']') character(t,']');
        else if (c=='>') t->state=HT_DATA;
        else { characters(t,"]]"); t->state=HT_CDATA; goto again; }
        break;
    case HT_PI_OPEN:
        if (html_alpha(c) || c=='_') { t->state=HT_PI_TARGET; goto again; }
        if (c==END) { error(t,"eof-in-processing-instruction"); eof(t); }
        else { error(t,"invalid-first-character-of-processing-instruction-target"); pi_to_comment(t); goto again; }
        break;
    case HT_PI_TARGET:
        if (html_space(c) || c=='?' || c=='>') {
            const char *s=html_string(&t->temporary); char lower[15]; size_t n=t->temporary.length;
            if (n<sizeof(lower)) { for (size_t i=0;i<n;++i) lower[i]=(char)html_lower((unsigned char)s[i]); lower[n]=0; }
            if (n<sizeof(lower) && (!strcmp(lower,"xml") || !strcmp(lower,"xml-stylesheet"))) {
                error(t,"disallowed-processing-instruction-target"); pi_to_comment(t); goto again;
            }
            begin(t,HTML_PI); bytes(t,&t->token.name,s); t->state=HT_PI_AFTER_TARGET; goto again;
        } else if (html_alpha(c) || html_digit(c) || c=='-' || c=='_') cp(t,&t->temporary,c);
        else if (c==END) { error(t,"eof-in-processing-instruction"); eof(t); }
        else { error(t,"invalid-processing-instruction-target"); pi_to_comment(t); goto again; }
        break;
    case HT_PI_AFTER_TARGET:
        if (html_space(c)) break;
        t->state=HT_PI_DATA; goto again;
    case HT_PI_DATA:
        if (c=='?') t->state=HT_PI_QUESTION;
        else if (c=='>') { t->state=HT_DATA; emit(t); }
        else if (c==END) { error(t,"eof-in-processing-instruction"); eof(t); }
        else cp(t,&t->token.data,c);
        break;
    case HT_PI_QUESTION:
        if (c=='>') { t->state=HT_DATA; emit(t); }
        else if (c==END) { error(t,"eof-in-processing-instruction"); eof(t); }
        else { cp(t,&t->token.data,'?'); t->state=HT_PI_DATA; goto again; }
        break;
    case HT_REFERENCE:
        if (html_alpha(c) || html_digit(c)) {
            /* Reconsume without repeating input-stream diagnostics. ASCII only. */
            --t->input_position; --t->column; t->state=HT_NAMED_REFERENCE;
        } else if (c=='#') { cp(t,&t->temporary,c); t->numeric=0; t->state=HT_NUMERIC_START; }
        else { reference_cp(t,'&'); t->state=t->return_state; goto again; }
        break;
    case HT_AMBIGUOUS:
        if (html_alpha(c) || html_digit(c)) reference_cp(t,c);
        else { if (c==';') error(t,"unknown-named-character-reference"); t->state=t->return_state; goto again; }
        break;
    case HT_NUMERIC_START:
        if (c=='x' || c=='X') { cp(t,&t->temporary,c); t->state=HT_HEX_START; }
        else { t->state=HT_DECIMAL_START; goto again; }
        break;
    case HT_HEX_START: case HT_DECIMAL_START:
        if (html_digit(c) || (t->state==HT_HEX_START && html_lower(c)>='a' && html_lower(c)<='f')) {
            t->state=t->state==HT_HEX_START ? HT_HEX : HT_DECIMAL; goto again;
        }
        error(t,"absence-of-digits-in-numeric-character-reference"); reference_ascii(t,html_string(&t->temporary));
        t->state=t->return_state; goto again;
    case HT_HEX: case HT_DECIMAL: {
        unsigned digit=html_digit(c) ? c-'0' : html_lower(c)>='a' && html_lower(c)<='f' ? html_lower(c)-'a'+10 : 16;
        unsigned radix=t->state==HT_HEX ? 16 : 10;
        if (digit<radix) { if (t->numeric<=0x10ffff) t->numeric=t->numeric*radix+digit; }
        else {
            if (c!=';') error(t,"missing-semicolon-after-character-reference");
            else { t->error_line=t->line; t->error_column=t->column; }
            numeric_end(t); if (c!=';') goto again;
        }
        break;
    }
    case HT_DECLARATION: case HT_NAMED_REFERENCE: break; /* Lookahead states. */
    }
}
AsterStatus html_tokenizer_run(HtmlTokenizer *t)
{
    while (!t->finished && !t->paused && t->status==ASTER_OK) {
        uint32_t c=peek(t,0); if (c==WAIT) break;
        HtmlTokenizerState before=t->state;
        if (before==HT_DECLARATION || before==HT_NAMED_REFERENCE || before==HT_AFTER_DOCTYPE_NAME) {
            if (!special(t)) break;
            if (t->state!=before || before==HT_DECLARATION || before==HT_NAMED_REFERENCE) continue;
        }
        c=take(t); step(t,c);
    }
    return t->status;
}
