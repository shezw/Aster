/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "serialize.h"
#include <math.h>
#include <stdio.h>
static bool put(Aster *a,HtmlBuffer *out,const char *s) { return html_buffer_append(a,out,s,strlen(s)); }
static bool hex_escape(Aster *a,HtmlBuffer *out,unsigned char c)
{
    const char hex[]="0123456789abcdef"; char text[4]={'\\',hex[c>>4],hex[c&15],' '};
    if (c<16) { text[1]=text[2]; text[2]=' '; return html_buffer_append(a,out,text,3); }
    return html_buffer_append(a,out,text,4);
}
static AsterStatus identifier(Aster *a,AsterStringView value,HtmlBuffer *out,bool start_rules,bool fold)
{
    for (size_t i=0;i<value.length;++i) {
        unsigned char c=(unsigned char)value.data[i]; bool digit=c>='0' && c<='9';
        if (fold && c>='A' && c<='Z') c+=32;
        if (!c) { if (!html_buffer_cp(a,out,0xfffd)) return ASTER_NOMEM; }
        else if (c<32 || c==127 || (start_rules && digit && (!i || (i==1 && value.data[0]=='-')))) {
            if (!hex_escape(a,out,c)) return ASTER_NOMEM;
        } else {
            bool plain=c>=128 || c=='-' || c=='_' || digit || (c>='A' && c<='Z') || (c>='a' && c<='z');
            if ((!plain || (start_rules && c=='-' && value.length==1)) && !put(a,out,"\\")) return ASTER_NOMEM;
            char byte=(char)c; if (!html_buffer_append(a,out,&byte,1)) return ASTER_NOMEM;
        }
    }
    return ASTER_OK;
}
AsterStatus css_serialize_identifier(Aster *a,AsterStringView value,HtmlBuffer *out)
{ return identifier(a,value,out,true,false); }
AsterStatus css_serialize_string(Aster *a,AsterStringView value,HtmlBuffer *out)
{
    if (!put(a,out,"\"")) return ASTER_NOMEM;
    for (size_t i=0;i<value.length;++i) {
        unsigned char c=(unsigned char)value.data[i];
        if (!c) { if (!html_buffer_cp(a,out,0xfffd)) return ASTER_NOMEM; }
        else if (c<32 || c==127) { if (!hex_escape(a,out,c)) return ASTER_NOMEM; }
        else {
            if ((c=='"' || c=='\\') && !put(a,out,"\\")) return ASTER_NOMEM;
            if (!html_buffer_append(a,out,value.data+i,1)) return ASTER_NOMEM;
        }
    }
    return put(a,out,"\"") ? ASTER_OK : ASTER_NOMEM;
}
static AsterStatus number(Aster *a,double value,bool precise,HtmlBuffer *out)
{
    char text[64]; int length=snprintf(text,sizeof(text),precise ? "%.17g" : "%.15g",value);
    if (length<0 || (size_t)length>=sizeof(text)) return ASTER_LIMIT;
    /* No locale-sensitive decimal separator reaches CSS. */
    for (int i=0;i<length;++i) if (text[i]==',') text[i]='.';
    return html_buffer_append(a,out,text,(size_t)length) ? ASTER_OK : ASTER_NOMEM;
}
AsterStatus css_serialize_number(Aster *a,double value,HtmlBuffer *out) { return number(a,value,false,out); }
static bool same_text(const HtmlBuffer *a,const HtmlBuffer *b)
{ return a->length==b->length && (!a->length || !memcmp(a->data,b->data,a->length)); }
AsterStatus css_serialize_join(Aster *a,const HtmlBuffer *parts,size_t count,bool four,HtmlBuffer *out)
{
    if (four) {
        if (count==4 && same_text(&parts[1],&parts[3])) --count;
        if (count==3 && same_text(&parts[0],&parts[2])) --count;
        if (count==2 && same_text(&parts[0],&parts[1])) --count;
    } else if (count==2 && same_text(&parts[0],&parts[1])) --count;
    for (size_t i=0;i<count;++i) {
        if (i && !put(a,out," ")) return ASTER_NOMEM;
        if (!html_buffer_append(a,out,html_string(&parts[i]),parts[i].length)) return ASTER_NOMEM;
    }
    return ASTER_OK;
}
AsterStatus css_serialize_family(Aster *a,const CssSyntax *s,CssRange r,HtmlBuffer *out)
{
    HtmlBuffer name={0}; AsterStatus status=ASTER_OK; uint32_t i=r.begin;
    const char *generics[]={"serif","sans-serif","cursive","fantasy","monospace","system-ui","ui-serif","ui-sans-serif","ui-monospace","ui-rounded","math","fangsong"};
    while (i<r.end && status==ASTER_OK) {
        bool quoted=false; size_t count=0; uint32_t first=css_space(s,i,r.end); html_buffer_clear(&name);
        while (i<r.end && s->tokens[i].kind!=CSS_COMMA) {
            const CssToken *t=&s->tokens[i++]; if (t->kind==CSS_SPACE) continue;
            AsterStringView part=css_text(s,t->text); quoted|=t->kind==CSS_STRING;
            if ((count++ && !put(a,&name," ")) || !html_buffer_append(a,&name,part.data,part.length)) { status=ASTER_NOMEM; break; }
        }
        if (status!=ASTER_OK) break;
        quoted|=count>1;
        for (size_t n=0;n<name.length;++n) {
            unsigned char c=(unsigned char)name.data[n];
            if (c<128 && c!='-' && c!='_' && !(c>='A' && c<='Z') && !(c>='a' && c<='z') && !(c>='0' && c<='9')) quoted=true;
            if ((n==0 || (n==1 && name.data[0]=='-')) && c>='0' && c<='9') quoted=true;
        }
        if (!quoted) for (size_t n=0;n<sizeof(generics)/sizeof(*generics);++n)
            if (css_equal(s,s->tokens[first].text,generics[n],true)) {
                for (size_t j=0;j<name.length;++j) name.data[j]=(char)html_lower((unsigned char)name.data[j]); break;
            }
        status=quoted ? css_serialize_string(a,(AsterStringView){html_string(&name),name.length},out) :
            css_serialize_identifier(a,(AsterStringView){html_string(&name),name.length},out);
        if (i<r.end) { ++i; if (status==ASTER_OK && !put(a,out,", ")) status=ASTER_NOMEM; }
    }
    html_buffer_free(a,&name); return status;
}
static char delimiter(const CssSyntax *s,const CssToken *t)
{ return t->kind==CSS_DELIM && t->text.length==1 ? css_text(s,t->text).data[0] : 0; }
static bool separator(const CssSyntax *s,const CssToken *a,const CssToken *b)
{
    char ac=delimiter(s,a),bc=delimiter(s,b);
    bool ident=b->kind==CSS_IDENT || b->kind==CSS_FUNCTION || b->kind==CSS_URL || b->kind==CSS_BAD_URL;
    bool number=b->kind==CSS_NUMBER || b->kind==CSS_PERCENTAGE || b->kind==CSS_DIMENSION;
    bool name=ident || number || bc=='-' || b->kind==CSS_CDC;
    if (a->kind==CSS_IDENT) return name || b->kind==CSS_OPEN_PAREN;
    if (a->kind==CSS_AT || a->kind==CSS_HASH || a->kind==CSS_DIMENSION || ac=='#' || ac=='-') return name;
    if (a->kind==CSS_NUMBER) return ident || number || b->kind==CSS_CDC || bc=='%';
    if (ac=='@') return ident || bc=='-' || b->kind==CSS_CDC;
    if (ac=='.' || ac=='+') return number;
    return ac=='/' && bc=='*';
}
static AsterStatus token(Aster *a,const CssSyntax *s,const CssToken *t,bool fold,bool preserve_number_type,HtmlBuffer *out)
{
    AsterStringView value=css_text(s,t->text); AsterStatus status;
    switch (t->kind) {
    case CSS_IDENT: return identifier(a,value,out,true,fold && !(value.length>=2 && value.data[0]=='-' && value.data[1]=='-'));
    case CSS_FUNCTION:
        status=identifier(a,value,out,true,fold); if (status!=ASTER_OK) return status;
        return put(a,out,"(") ? ASTER_OK : ASTER_NOMEM;
    case CSS_AT: case CSS_HASH:
        if (!put(a,out,t->kind==CSS_AT ? "@" : "#")) return ASTER_NOMEM;
        return identifier(a,value,out,t->kind==CSS_AT || (t->flags&CSS_HASH_ID),false);
    case CSS_STRING: return css_serialize_string(a,value,out);
    case CSS_URL:
        if (!put(a,out,"url(")) return ASTER_NOMEM;
        for (size_t i=0;i<value.length;++i) {
            unsigned char c=(unsigned char)value.data[i];
            if (c<=32 || c==127) { if (!hex_escape(a,out,c)) return ASTER_NOMEM; }
            else {
                if ((c=='(' || c==')' || c=='"' || c=='\'' || c=='\\') && !put(a,out,"\\")) return ASTER_NOMEM;
                if (!html_buffer_append(a,out,value.data+i,1)) return ASTER_NOMEM;
            }
        }
        return put(a,out,")") ? ASTER_OK : ASTER_NOMEM;
    case CSS_NUMBER: case CSS_PERCENTAGE: case CSS_DIMENSION: {
        size_t begin=out->length;
        if (preserve_number_type && t->representation.length) {
            AsterStringView original=css_text(s,t->representation);
            status=html_buffer_append(a,out,original.data,original.length) ? ASTER_OK : ASTER_NOMEM;
        } else status=number(a,t->number,preserve_number_type,out);
        if (status!=ASTER_OK) return status;
        if (preserve_number_type && !(t->flags&CSS_INTEGER) && !strpbrk(out->data+begin,".eE"))
            if (!put(a,out,".0")) return ASTER_NOMEM;
        if (t->kind==CSS_PERCENTAGE) return put(a,out,"%") ? ASTER_OK : ASTER_NOMEM;
        if (t->kind==CSS_DIMENSION) {
            if (value.length>1 && (value.data[0]=='e' || value.data[0]=='E') &&
                ((value.data[1]>='0' && value.data[1]<='9') || value.data[1]=='-' || value.data[1]=='+')) {
                if (!hex_escape(a,out,(unsigned char)value.data[0])) return ASTER_NOMEM;
                ++value.data; --value.length;
            }
            return identifier(a,value,out,false,fold);
        }
        return ASTER_OK;
    }
    case CSS_DELIM:
        if (value.length==1 && value.data[0]=='\\') return put(a,out,"\\\n") ? ASTER_OK : ASTER_NOMEM;
        return html_buffer_append(a,out,value.data,value.length) ? ASTER_OK : ASTER_NOMEM;
    case CSS_SPACE: return put(a,out," ") ? ASTER_OK : ASTER_NOMEM;
    case CSS_COLON: return put(a,out,":") ? ASTER_OK : ASTER_NOMEM;
    case CSS_SEMICOLON: return put(a,out,";") ? ASTER_OK : ASTER_NOMEM;
    case CSS_COMMA: return put(a,out,",") ? ASTER_OK : ASTER_NOMEM;
    case CSS_OPEN_PAREN: return put(a,out,"(") ? ASTER_OK : ASTER_NOMEM;
    case CSS_CLOSE_PAREN: return put(a,out,")") ? ASTER_OK : ASTER_NOMEM;
    case CSS_OPEN_SQUARE: return put(a,out,"[") ? ASTER_OK : ASTER_NOMEM;
    case CSS_CLOSE_SQUARE: return put(a,out,"]") ? ASTER_OK : ASTER_NOMEM;
    case CSS_OPEN_CURLY: return put(a,out,"{") ? ASTER_OK : ASTER_NOMEM;
    case CSS_CLOSE_CURLY: return put(a,out,"}") ? ASTER_OK : ASTER_NOMEM;
    case CSS_CDO: return put(a,out,"<!--") ? ASTER_OK : ASTER_NOMEM;
    case CSS_CDC: return put(a,out,"-->") ? ASTER_OK : ASTER_NOMEM;
    default: return ASTER_INVALID;
    }
}
AsterStatus css_serialize_media_tokens(Aster *a,const CssSyntax *s,CssRange r,HtmlBuffer *out)
{
    CssTokenKind previous=CSS_EOF;bool space=false;
    for(uint32_t i=r.begin;i<r.end;++i){
        const CssToken *t=&s->tokens[i];
        if(t->kind==CSS_SPACE){space=true;continue;}
        if(previous!=CSS_EOF && previous!=CSS_OPEN_PAREN && previous!=CSS_FUNCTION &&
           t->kind!=CSS_CLOSE_PAREN && t->kind!=CSS_COLON && t->kind!=CSS_COMMA &&
           (space || previous==CSS_COLON || previous==CSS_COMMA) && !put(a,out," "))return ASTER_NOMEM;
        AsterStatus st=token(a,s,t,true,false,out);
        if(st!=ASTER_OK)return st;
        previous=t->kind;space=false;
    }
    return ASTER_OK;
}
AsterStatus css_serialize_tokens(Aster *a,const CssSyntax *s,CssRange r,bool fold,bool preserve_number_type,HtmlBuffer *out)
{
    if (!a || !s || !out || r.end>=s->count || r.begin>r.end) return ASTER_INVALID;
    CssTokenKind opens[128]; size_t depth=0; const CssToken *previous=NULL;
    for (uint32_t i=r.begin;i<r.end;++i) {
        const CssToken *t=&s->tokens[i];
        if (previous && separator(s,previous,t) && !put(a,out,"/**/")) return ASTER_NOMEM;
        AsterStatus status=token(a,s,t,fold,preserve_number_type,out); if (status!=ASTER_OK) return status;
        if (css_open(t->kind)) { if (depth==128) return ASTER_LIMIT; opens[depth++]=t->kind; }
        else if (t->kind==CSS_CLOSE_PAREN || t->kind==CSS_CLOSE_SQUARE || t->kind==CSS_CLOSE_CURLY) { if (depth) --depth; }
        previous=t;
    }
    while (depth) { CssTokenKind kind=opens[--depth]; if (!put(a,out,kind==CSS_OPEN_SQUARE ? "]" : kind==CSS_OPEN_CURLY ? "}" : ")")) return ASTER_NOMEM; }
    return ASTER_OK;
}

/* style, weight, size, line-height, family, in shorthand order. */
AsterStatus css_serialize_font(Aster *owner,const HtmlBuffer parts[5],bool computed,HtmlBuffer *out)
{
    for (unsigned i=0;i<5;++i) {
        const char *value=html_string(&parts[i]);
        if ((i==0 || i==1 || i==3) && !strcmp(value,"normal")) continue;
        if (computed && i==1 && !strcmp(value,"400")) continue;
        if (out->length) {
            const char *separator=i==3?" / ":" ";
            if (!html_buffer_append(owner,out,separator,strlen(separator))) return ASTER_NOMEM;
        }
        if (!html_buffer_append(owner,out,value,parts[i].length)) return ASTER_NOMEM;
    }
    return ASTER_OK;
}
