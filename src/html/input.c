/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "html_internal.h"
#include <stdlib.h>
void html_tokenizer_init(HtmlTokenizer *t, Aster *a, HtmlTokenSink sink, HtmlErrorSink error, void *context)
{ *t=(HtmlTokenizer){.owner=a,.sink=sink,.error=error,.context=context,.line=1,.column=1}; }
void html_tokenizer_destroy(HtmlTokenizer *t)
{
    html_buffer_free(t->owner,&t->token.name); html_buffer_free(t->owner,&t->token.data);
    html_buffer_free(t->owner,&t->token.public_id); html_buffer_free(t->owner,&t->token.system_id);
    for (size_t i=0;i<t->token.attribute_capacity;++i) {
        html_buffer_free(t->owner,&t->token.attributes[i].name);
        html_buffer_free(t->owner,&t->token.attributes[i].value);
    }
    aster_free(t->owner,t->token.attributes); aster_free(t->owner,t->input);
    html_buffer_free(t->owner,&t->temporary); html_buffer_free(t->owner,&t->last_tag);
    *t=(HtmlTokenizer){0};
}
bool html_tokenizer_last_tag(HtmlTokenizer *t, const char *name)
{ html_buffer_clear(&t->last_tag); return html_buffer_append(t->owner,&t->last_tag,name,strlen(name)); }
static bool append(HtmlTokenizer *t, uint32_t c)
{
    if (t->skip_lf) { t->skip_lf=false; if (c==10) return true; }
    if (c==13) { c=10; t->skip_lf=true; }
    if (t->input_count==t->input_capacity) {
        size_t capacity=t->input_capacity ? t->input_capacity*2 : 256;
        if (capacity<t->input_capacity || capacity>SIZE_MAX/sizeof(uint32_t)) return false;
        uint32_t *input=aster_reallocate(t->owner,t->input,capacity*sizeof(*input));
        if (!input) return false;
        t->input=input; t->input_capacity=capacity;
    }
    t->input[t->input_count++]=c; return true;
}
static void compact(HtmlTokenizer *t)
{
    if (!t->input_position) return;
    t->input_count-=t->input_position;
    if (t->input_count) memmove(t->input,t->input+t->input_position,t->input_count*sizeof(*t->input));
    t->input_position=0;
}
AsterStatus html_tokenizer_codepoints(HtmlTokenizer *t, const uint32_t *points, size_t count, bool final)
{
    if (t->final || t->finished || (count && !points)) return ASTER_INVALID;
    if (t->status!=ASTER_OK) return t->status;
    compact(t);
    for (size_t i=0;i<count;++i) {
        if (points[i]>0x10ffff) return ASTER_INVALID;
        if (!append(t,points[i])) return t->status=ASTER_NOMEM;
    }
    t->final=final; return html_tokenizer_run(t);
}
AsterStatus html_tokenizer_feed(HtmlTokenizer *t, const char *bytes, size_t count, bool final)
{
    if (t->final || t->finished || (count && !bytes)) return ASTER_INVALID;
    if (t->status!=ASTER_OK) return t->status;
    compact(t);
    if (count && count<=SIZE_MAX-t->input_count) {
        size_t need=t->input_count+count;
        if (need>t->input_capacity && need<=SIZE_MAX/sizeof(uint32_t)) {
            size_t capacity=t->input_capacity ? t->input_capacity : 256;
            while (capacity<need) { if (capacity>SIZE_MAX/2/sizeof(uint32_t)) { capacity=need; break; } capacity*=2; }
            uint32_t *input=aster_reallocate(t->owner,t->input,capacity*sizeof(*input));
            if (!input) goto nomem;
            t->input=input; t->input_capacity=capacity;
        }
    }
    for (size_t i=0;i<count;) {
        if (!t->utf8_count && !t->skip_lf) {
            uint32_t *dst=t->input;
            size_t cnt=t->input_count,cap=t->input_capacity;
            while (i<count && cnt<cap) {
                unsigned char c=(unsigned char)bytes[i];
                if (c>=128 || c==13) break;
                dst[cnt++]=c; ++i;
            }
            t->input_count=cnt;
            if (i==count) break;
        }
        unsigned char c=(unsigned char)bytes[i];
        if (!t->utf8_count) {
            if (c<128) { if (!append(t,c)) goto nomem; ++i; continue; }
            if (c>=0xc2 && c<=0xdf) t->utf8_need=2;
            else if (c>=0xe0 && c<=0xef) t->utf8_need=3;
            else if (c>=0xf0 && c<=0xf4) t->utf8_need=4;
            else { if (!append(t,0xfffd)) goto nomem; ++i; continue; }
            t->utf8[t->utf8_count++]=c; ++i; continue;
        }
        unsigned lead=t->utf8[0];
        if ((c&0xc0)!=0x80 || (t->utf8_count==1 && ((lead==0xe0 && c<0xa0) ||
            (lead==0xed && c>=0xa0) || (lead==0xf0 && c<0x90) || (lead==0xf4 && c>=0x90)))) {
            t->utf8_count=0; if (!append(t,0xfffd)) goto nomem; continue;
        }
        t->utf8[t->utf8_count++]=c; ++i;
        if (t->utf8_count==t->utf8_need) {
            uint32_t cp=t->utf8[0] & (t->utf8_need==2 ? 31 : t->utf8_need==3 ? 15 : 7);
            for (unsigned j=1;j<t->utf8_need;++j) cp=(cp<<6)|(t->utf8[j]&63);
            t->utf8_count=0; if (!append(t,cp)) goto nomem;
        }
    }
    if (final && t->utf8_count) { t->utf8_count=0; if (!append(t,0xfffd)) goto nomem; }
    t->final=final; return html_tokenizer_run(t);
nomem: return t->status=ASTER_NOMEM;
}
