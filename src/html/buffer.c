/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "html_internal.h"
bool html_buffer_append(Aster *a, HtmlBuffer *b, const char *text, size_t length)
{
    if (length>SIZE_MAX-b->length-1) return false;
    size_t needed=b->length+length+1;
    if (needed>b->capacity) {
        size_t capacity=b->capacity ? b->capacity : 32;
        while (capacity<needed) { if (capacity>SIZE_MAX/2) { capacity=needed; break; } capacity*=2; }
        char *data=aster_reallocate(a,b->data,capacity);
        if (!data) return false;
        b->data=data; b->capacity=capacity;
    }
    if (length) memcpy(b->data+b->length,text,length);
    b->length+=length; b->data[b->length]=0; return true;
}
bool html_buffer_cp(Aster *a, HtmlBuffer *b, uint32_t c)
{
    if (c<0x80 && b->length+2<=b->capacity) {
        b->data[b->length++]=(char)c;
        b->data[b->length]=0;
        return true;
    }
    char bytes[4]; size_t n;
    if (c<0x80) { bytes[0]=(char)c; n=1; }
    else if (c<0x800) { bytes[0]=(char)(0xc0|(c>>6)); bytes[1]=(char)(0x80|(c&63)); n=2; }
    else if (c<0x10000) { bytes[0]=(char)(0xe0|(c>>12)); bytes[1]=(char)(0x80|((c>>6)&63)); bytes[2]=(char)(0x80|(c&63)); n=3; }
    else { bytes[0]=(char)(0xf0|(c>>18)); bytes[1]=(char)(0x80|((c>>12)&63)); bytes[2]=(char)(0x80|((c>>6)&63)); bytes[3]=(char)(0x80|(c&63)); n=4; }
    return html_buffer_append(a,b,bytes,n);
}
void html_buffer_clear(HtmlBuffer *b) { b->length=0; if (b->data) b->data[0]=0; }
void html_buffer_free(Aster *a, HtmlBuffer *b) { aster_free(a,b->data); *b=(HtmlBuffer){0}; }
