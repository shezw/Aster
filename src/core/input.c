/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "internal.h"
#include <math.h>
#include <float.h>
enum { RECORD_HEADER=156, MAX_TEXT=65536, MAX_PENDING_INPUT=512 };
struct AsterInputPacket { AsterInputPacket *next; AsterInput input; char text[]; };
static bool valid_utf8(const char *text, size_t size)
{
    for (size_t i=0;i<size;) {
        unsigned c=(unsigned char)text[i++], count, low=0x80, high=0xbf;
        if (c<0x80) continue;
        if (c>=0xc2 && c<=0xdf) count=1;
        else if (c>=0xe0 && c<=0xef) { count=2; if (c==0xe0) low=0xa0; if (c==0xed) high=0x9f; }
        else if (c>=0xf0 && c<=0xf4) { count=3; if (c==0xf0) low=0x90; if (c==0xf4) high=0x8f; }
        else return false;
        if (size-i<count) return false;
        unsigned d=(unsigned char)text[i++]; if (d<low || d>high) return false;
        while (--count) { d=(unsigned char)text[i++]; if (d<0x80 || d>0xbf) return false; }
    }
    return true;
}
static bool boundary(const char *text, size_t length, size_t at)
{ return at<=length && (at==length || ((unsigned char)text[at]&0xc0)!=0x80); }
static bool valid(const AsterInput *e)
{
    if (!e || (unsigned)e->type>ASTER_VIEWPORT_SHOWN || e->text_length>MAX_TEXT ||
        (e->text_length && !e->text) || (unsigned)e->pointer_type>ASTER_POINTER_TOUCH ||
        !isfinite(e->x) || !isfinite(e->y) || !isfinite(e->delta_x) || !isfinite(e->delta_y) ||
        !isfinite(e->pressure) || e->pressure<0 || e->pressure>1 || e->button < -1 || e->button>4 ||
        !memchr(e->key,0,sizeof(e->key)) || !memchr(e->code,0,sizeof(e->code)) || e->key_location>3)
        return false;
    if (!valid_utf8(e->text,e->text_length) || !valid_utf8(e->key,strlen(e->key)) ||
        !valid_utf8(e->code,strlen(e->code))) return false;
    if (e->type>=ASTER_COMPOSITION_START && e->type<=ASTER_COMPOSITION_END &&
        (e->selection_start>e->text_length || e->selection_length>e->text_length-e->selection_start ||
         !boundary(e->text,e->text_length,e->selection_start) ||
         !boundary(e->text,e->text_length,(size_t)e->selection_start+e->selection_length))) return false;
    if(e->type==ASTER_POINTER_ENTER_VIEW || e->type==ASTER_POINTER_LEAVE_VIEW)return e->pointer_type==ASTER_POINTER_MOUSE;
    return e->type!=ASTER_VIEWPORT_RESIZE || (e->width && e->height);
}
AsterStatus aster_input_handler(Aster *a, AsterInputHandler handler, void *context)
{
    if (!a) return ASTER_INVALID;
    if (a->closed) return ASTER_CLOSED;
    a->input_handler=handler; a->input_context=context; return ASTER_OK;
}
static AsterStatus post_input(Aster *a, const AsterInput *e, bool coalesce)
{
    if (!a || !valid(e)) return ASTER_INVALID;
    if (a->closed) return ASTER_CLOSED;
    if (coalesce && !e->text_length && a->input_tail) {
        AsterInput *prev = &a->input_tail->input;
        if (e->type == ASTER_POINTER_MOVE &&
            prev->type == ASTER_POINTER_MOVE &&
            prev->pointer_id == e->pointer_id &&
            prev->pointer_type == e->pointer_type &&
            prev->buttons == e->buttons &&
            prev->modifiers == e->modifiers &&
            prev->button == e->button) {
            prev->x = e->x;
            prev->y = e->y;
            prev->delta_x += e->delta_x;
            prev->delta_y += e->delta_y;
            prev->pressure = e->pressure;
            prev->timestamp_ns = e->timestamp_ns ? e->timestamp_ns : aster_now_ns(a);
            a->last_input_ns = prev->timestamp_ns;
            aster_wake(a);
            return ASTER_OK;
        }
        if (e->type == ASTER_WHEEL &&
            prev->type == ASTER_WHEEL &&
            prev->pointer_id == e->pointer_id &&
            prev->pointer_type == e->pointer_type &&
            prev->modifiers == e->modifiers &&
            prev->x == e->x && prev->y == e->y) {
            prev->delta_x += e->delta_x;
            prev->delta_y += e->delta_y;
            prev->timestamp_ns = e->timestamp_ns ? e->timestamp_ns : aster_now_ns(a);
            aster_wake(a);
            return ASTER_OK;
        }
    }
    if (a->input_count==MAX_PENDING_INPUT) return ASTER_LIMIT;
    AsterInputPacket *p=aster_allocate(a,sizeof(*p)+e->text_length+1);
    if (!p) return ASTER_NOMEM;
    *p=(AsterInputPacket){.input=*e};
    if (!p->input.timestamp_ns) p->input.timestamp_ns=aster_now_ns(a);
    a->last_input_ns = p->input.timestamp_ns;
    if (e->text_length) memcpy(p->text,e->text,e->text_length);
    p->text[e->text_length]=0; p->input.text=p->text;
    if (a->input_tail) a->input_tail->next=p; else a->input_head=p;
    a->input_tail=p; ++a->input_count;
    aster_wake(a);
    return ASTER_OK;
}
AsterStatus aster_input_post(Aster *a, const AsterInput *e)
{ return post_input(a, e, false); }
AsterStatus aster_input_post_coalesced(Aster *a, const AsterInput *e)
{ return post_input(a, e, true); }
static AsterInputPacket *pop(Aster *a)
{
    AsterInputPacket *p=a->input_head;
    a->input_head=p->next; if (!p->next) a->input_tail=NULL; --a->input_count;
    return p;
}
AsterStatus aster_input_modal_one(Aster *a,AsterStatus (*route)(void *,const AsterInput *),void *context)
{
    AsterInputPacket *p=pop(a);AsterStatus status=route(context,&p->input);aster_free(a,p);return status;
}
AsterStatus aster_input_dispatch_one(Aster *a)
{
    AsterInputPacket *p=pop(a);
    uint64_t now=aster_now_ns(a);
    uint64_t lat=(p->input.timestamp_ns && now>=p->input.timestamp_ns) ? (now-p->input.timestamp_ns) : 0;
    a->last_input_dispatch_latency_ns=lat;
    if (a->turn_ctx) {
        ++a->turn_ctx->inputs_run;
        if (lat > a->turn_ctx->max_input_latency_ns) a->turn_ctx->max_input_latency_ns = lat;
    }
    AsterStatus status=a->view_input ? a->view_input(a->view,&p->input) : ASTER_OK;
    if (!a->closed && a->input_handler) a->input_handler(a,&p->input,a->input_context);
    aster_free(a,p); return a->closed ? ASTER_CLOSED : status;
}
void aster_input_shutdown(Aster *a)
{
    while (a->input_head) { AsterInputPacket *p=a->input_head; a->input_head=p->next; aster_free(a,p); }
    a->input_tail=NULL; a->input_count=0; a->input_handler=NULL; a->input_context=NULL;
}
static void put32(uint8_t *p, uint32_t n)
{ for (unsigned i=0;i<4;++i) p[i]=(uint8_t)(n>>(8*i)); }
static uint32_t get32(const uint8_t *p)
{ return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24); }
static void put64(uint8_t *p, uint64_t n) { put32(p,(uint32_t)n); put32(p+4,(uint32_t)(n>>32)); }
static uint64_t get64(const uint8_t *p) { return get32(p)|((uint64_t)get32(p+4)<<32); }
static void put_float(uint8_t *p, float f) { uint32_t n; memcpy(&n,&f,4); put32(p,n); }
static float get_float(const uint8_t *p) { uint32_t n=get32(p); float f; memcpy(&f,&n,4); return f; }
_Static_assert(sizeof(float)==4 && FLT_RADIX==2 && FLT_MANT_DIG==24 && FLT_MAX_EXP==128,
               "AIN1 requires IEEE-754 binary32");
AsterStatus aster_input_encode(const AsterInput *e, void *buffer, size_t capacity, size_t *size)
{
    if (!size || !valid(e)) return ASTER_INVALID;
    *size=RECORD_HEADER+e->text_length;
    if (capacity<*size) return ASTER_LIMIT;
    if (!buffer) return ASTER_INVALID;
    uint8_t *p=buffer; memset(p,0,RECORD_HEADER); memcpy(p,"AIN1",4);
    put32(p+4,(uint32_t)*size); put32(p+8,e->type); put32(p+12,e->modifiers);
    put64(p+16,e->timestamp_ns); put64(p+24,e->pointer_id);
    put32(p+32,e->pointer_type); put32(p+36,e->buttons); put32(p+40,(uint32_t)e->button);
    put_float(p+44,e->x); put_float(p+48,e->y); put_float(p+52,e->delta_x); put_float(p+56,e->delta_y); put_float(p+60,e->pressure);
    put32(p+64,e->width); put32(p+68,e->height); put32(p+72,e->key_location); put32(p+76,e->repeat);
    put32(p+80,e->selection_start); put32(p+84,e->selection_length); put32(p+88,(uint32_t)e->text_length);
    memcpy(p+92,e->key,strlen(e->key)); memcpy(p+124,e->code,strlen(e->code));
    if (e->text_length) memcpy(p+RECORD_HEADER,e->text,e->text_length);
    return ASTER_OK;
}
AsterStatus aster_input_decode(const void *buffer, size_t size, AsterInput *e, size_t *consumed)
{
    if (!buffer || !e || !consumed) return ASTER_INVALID;
    *consumed=0;
    if (size<RECORD_HEADER) return ASTER_EOF;
    const uint8_t *p=buffer;
    if (memcmp(p,"AIN1",4)) return ASTER_CORRUPT;
    uint32_t bytes=get32(p+4), text=get32(p+88);
    if (text>MAX_TEXT || bytes!=RECORD_HEADER+text || get32(p+76)>1) return ASTER_CORRUPT;
    if (size<bytes) return ASTER_EOF;
    AsterInput v={.type=(AsterInputType)get32(p+8),.modifiers=get32(p+12),
        .timestamp_ns=get64(p+16),.pointer_id=get64(p+24),.pointer_type=(AsterPointerType)get32(p+32),
        .buttons=get32(p+36),.button=(int32_t)get32(p+40),.x=get_float(p+44),.y=get_float(p+48),
        .delta_x=get_float(p+52),.delta_y=get_float(p+56),.pressure=get_float(p+60),
        .width=get32(p+64),.height=get32(p+68),.key_location=get32(p+72),.repeat=get32(p+76)!=0,
        .selection_start=get32(p+80),.selection_length=get32(p+84),.text=(const char *)p+RECORD_HEADER,.text_length=text};
    memcpy(v.key,p+92,32); memcpy(v.code,p+124,32);
    if (!valid(&v)) return ASTER_CORRUPT;
    *e=v; *consumed=bytes; return ASTER_OK;
}
