/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "net_internal.h"
static bool header_append(HttpRequest *r,const void *data,size_t length)
{return net_buffer_append(r->system->owner,&r->headers,data,length,r->system->limits.header_bytes,&r->status);}
static int begin(llhttp_t *parser)
{
    HttpRequest *r=parser->data;
    r->message_start=aster_now_ns(r->system->owner);
    if(++r->messages>16){r->status=ASTER_LIMIT;return -1;}
    r->headers.length=r->reason.length=r->body.length=r->field_count=r->name_offset=r->value_offset=r->response_fields=0;
    r->final_headers=r->interim=false;return 0;
}
static int reason(llhttp_t *parser,const char *data,size_t length)
{HttpRequest *r=parser->data;return net_buffer_append(r->system->owner,&r->reason,data,length,256,&r->status)?0:-1;}
static int reason_end(llhttp_t *parser)
{return reason(parser,"",1);}
static int field(llhttp_t *parser,const char *data,size_t length)
{
    HttpRequest *r=parser->data;
    if(r->field_count>=r->system->limits.header_count){r->status=ASTER_LIMIT;return -1;}
    return header_append(r,data,length)?0:-1;
}
static int field_end(llhttp_t *parser)
{
    HttpRequest *r=parser->data;if(!header_append(r,"",1))return -1;
    for(size_t i=r->name_offset;i<r->headers.length;++i)if(r->headers.data[i]>='A' && r->headers.data[i]<='Z')r->headers.data[i]+=32;
    r->value_offset=r->headers.length;return 0;
}
static int value(llhttp_t *parser,const char *data,size_t length)
{HttpRequest *r=parser->data;return header_append(r,data,length)?0:-1;}
static int value_end(llhttp_t *parser)
{
    HttpRequest *r=parser->data;if(!header_append(r,"",1))return -1;
    if(r->field_count>=r->system->limits.header_count){r->status=ASTER_LIMIT;return -1;}
    if(r->field_count==r->offset_capacity){
        size_t limit=r->system->limits.header_count;
        size_t next=r->offset_capacity?r->offset_capacity*2:8;
        if(next>limit)next=limit;
        HeaderOffset *offsets=aster_reallocate(r->system->owner,r->offsets,next*sizeof(*offsets));
        if(!offsets){r->status=ASTER_NOMEM;return -1;}
        r->offsets=offsets;r->offset_capacity=next;
    }
    r->offsets[r->field_count++]=(HeaderOffset){r->name_offset,r->value_offset};r->name_offset=r->headers.length;return 0;
}
static int headers_end(llhttp_t *parser)
{
    HttpRequest *r=parser->data;r->code=(unsigned)llhttp_get_status_code(parser);
    if(llhttp_get_http_major(parser)!=1 || llhttp_get_http_minor(parser)>1 || r->code==101){r->status=ASTER_UNSUPPORTED;return -1;}
    r->interim=r->code>=100 && r->code<200;
    if(!r->interim && r->field_count){
        r->fields=aster_allocate(r->system->owner,r->field_count*sizeof(*r->fields));
        if(!r->fields){r->status=ASTER_NOMEM;return -1;}
        r->response_fields=r->field_count;
    }
    if(r->interim){if(!r->timing.interim)r->timing.interim=r->message_start;}
    else {r->timing.headers=r->message_start;r->timing.http11=llhttp_get_http_minor(parser)==1;}
    r->final_headers=!r->interim;
    if(r->invalidates_cache && r->code>=200 && r->code<400)http_cache_invalidate(r);
    if(r->final_headers && r->cookie_enabled){
        r->status=cookie_response_headers(r);if(r->status!=ASTER_OK)return -1;
    }
    if(r->head_only)return 1;
    if((parser->flags&F_CONTENT_LENGTH) && parser->content_length>r->response_limit && r->code!=204 && r->code!=304){r->status=ASTER_LIMIT;return -1;}
    return 0;
}
static int body(llhttp_t *parser,const char *data,size_t length)
{HttpRequest *r=parser->data;return net_buffer_append(r->system->owner,&r->body,data,length,r->response_limit,&r->status)?0:-1;}
static int complete(llhttp_t *parser)
{
    HttpRequest *r=parser->data;if(r->interim)return 0;
    r->complete=true;return HPE_PAUSED;
}
static const llhttp_settings_t settings={.on_message_begin=begin,.on_status=reason,.on_status_complete=reason_end,
    .on_header_field=field,.on_header_field_complete=field_end,.on_header_value=value,.on_header_value_complete=value_end,
    .on_headers_complete=headers_end,.on_body=body,.on_message_complete=complete};
void http_parser_init(HttpRequest *r)
{llhttp_init(&r->parser,HTTP_RESPONSE,&settings);r->parser.data=r;}
AsterStatus http_parse(HttpRequest *r,const void *data,size_t length,bool eof)
{
    llhttp_errno_t error=eof?llhttp_finish(&r->parser):llhttp_execute(&r->parser,data,length);
    if(r->status!=ASTER_OK)return r->status;
    if(error==HPE_PAUSED && r->complete){
        r->persistent_response=r->keep_alive && !eof && llhttp_get_http_minor(&r->parser)==1 &&
            llhttp_should_keep_alive(&r->parser) &&
            llhttp_get_error_pos(&r->parser)==(const char *)data+length;
        return ASTER_OK;
    }
    if(error!=HPE_OK || (eof && !r->complete))return ASTER_CORRUPT;
    return ASTER_OK;
}
