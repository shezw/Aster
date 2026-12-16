/* Aster | HTTP response content codings | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "net_internal.h"
#include "miniz.h"
#if defined(ASTER_HTTP_BROTLI) && ASTER_HTTP_BROTLI
#include <brotli/decode.h>
#endif

typedef struct {const unsigned char *data;size_t size;} Bytes;
typedef enum {CODING_UNKNOWN,CODING_IDENTITY,CODING_GZIP,CODING_DEFLATE,CODING_BROTLI} Coding;

static uint32_t little32(const unsigned char *p)
{return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}

static bool take(Bytes *input,size_t count)
{
    if(count>input->size)return false;
    input->data+=count;input->size-=count;return true;
}

static bool gzip_header(Bytes *input)
{
    Bytes header=*input;
    if(!take(input,10) || header.data[0]!=0x1f || header.data[1]!=0x8b || header.data[2]!=8)return false;
    unsigned flags=header.data[3];
    if(flags&0xe0)return false;
    if(flags&4){
        if(input->size<2)return false;
        size_t extra=(size_t)input->data[0]+256u*input->data[1];
        if(!take(input,2+extra))return false;
    }
    for(unsigned bit=8;bit<=16;bit*=2){
        if(flags&bit){
            const unsigned char *end=memchr(input->data,0,input->size);
            if(!end)return false;
            take(input,(size_t)(end-input->data)+1);
        }
    }
    if(flags&2){
        uint32_t crc=(uint32_t)mz_crc32(0,header.data,header.size-input->size);
        if(input->size<2 || input->data[0]!=(crc&255) || input->data[1]!=((crc>>8)&255))return false;
        take(input,2);
    }
    return true;
}

static AsterStatus inflate_member(HttpRequest *r,tinfl_decompressor *state,Bytes *input,
                                  NetBuffer *out,bool zlib)
{
    size_t start=out->length;
    tinfl_init(state);
    for(;;){
        AsterStatus error=ASTER_OK;
        if(out->length==out->capacity && out->length<r->response_limit &&
           !net_buffer_reserve(r->system->owner,out,out->length+1,r->response_limit,&error))return error;
        size_t in_size=input->size,space=out->capacity-out->length;
        unsigned char *member=(unsigned char *)out->data+start;
        unsigned flags=TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF|TINFL_FLAG_HAS_MORE_INPUT;
        if(zlib)flags|=TINFL_FLAG_PARSE_ZLIB_HEADER;
        tinfl_status status=tinfl_decompress(state,input->data,&in_size,member,
                                             (unsigned char *)out->data+out->length,&space,flags);
        take(input,in_size);out->length+=space;
        if(status==TINFL_STATUS_DONE)return ASTER_OK;
        if(status!=TINFL_STATUS_HAS_MORE_OUTPUT)return ASTER_CORRUPT;
        if(out->length>=r->response_limit)return ASTER_LIMIT;
    }
}

static AsterStatus decode_layer(HttpRequest *r,Coding coding)
{
    Aster *a=r->system->owner;
    tinfl_decompressor *state=aster_allocate(a,sizeof(*state));
    if(!state)return ASTER_NOMEM;
    NetBuffer out={0};
    Bytes input={(const unsigned char *)r->body.data,r->body.length};
    AsterStatus status=ASTER_OK;
    do{
        size_t start=out.length;
        bool gzip=coding==CODING_GZIP;
        if(gzip && !gzip_header(&input)){status=ASTER_CORRUPT;break;}
        status=inflate_member(r,state,&input,&out,!gzip);
        if(status!=ASTER_OK)break;
        if(gzip){
            size_t decoded=out.length-start;
            if(input.size<8 || little32(input.data+4)!=(uint32_t)decoded ||
               little32(input.data)!=(uint32_t)mz_crc32(0,(unsigned char *)out.data+start,decoded)){
                status=ASTER_CORRUPT;break;
            }
            take(&input,8);
        }else if(input.size){status=ASTER_CORRUPT;break;}
    }while(input.size);
    aster_free(a,state);
    if(status==ASTER_OK){net_buffer_free(a,&r->body);r->body=out;}
    else net_buffer_free(a,&out);
    return status;
}

#if defined(ASTER_HTTP_BROTLI) && ASTER_HTTP_BROTLI
static void *brotli_alloc(void *opaque,size_t size)
{return aster_allocate(opaque,size);}
static void brotli_free(void *opaque,void *address)
{aster_free(opaque,address);}

static AsterStatus decode_brotli(HttpRequest *r)
{
    Aster *a=r->system->owner;
    uint64_t failures=a->memory.allocation_failures;
    BrotliDecoderState *decoder=BrotliDecoderCreateInstance(brotli_alloc,brotli_free,a);
    if(!decoder)return ASTER_NOMEM;
    NetBuffer out={0};
    const uint8_t *next_in=(const uint8_t *)r->body.data;
    size_t avail_in=r->body.length;
    AsterStatus status=ASTER_OK;
    for(;;){
        uint8_t probe=0;
        uint8_t *next_out=NULL;
        size_t avail_out=0;
        bool at_limit=out.length==r->response_limit;
        if(at_limit){
            next_out=&probe;
            avail_out=1;
        }else{
            if(out.length==out.capacity){
                size_t grow=out.capacity?out.capacity:4096u;
                size_t want=grow>r->response_limit-out.length?r->response_limit:out.length+grow;
                if(!net_buffer_reserve(a,&out,want,r->response_limit,&status))break;
            }
            next_out=(uint8_t *)out.data+out.length;
            avail_out=out.capacity-out.length;
        }
        size_t before_out=avail_out;
        BrotliDecoderResult res=BrotliDecoderDecompressStream(decoder,&avail_in,&next_in,&avail_out,&next_out,NULL);
        size_t produced=before_out-avail_out;
        if(at_limit){
            if(produced){status=ASTER_LIMIT;break;}
        }else{
            out.length+=produced;
        }
        if(res==BROTLI_DECODER_RESULT_SUCCESS){
            if(avail_in)status=ASTER_CORRUPT;
            break;
        }
        if(res==BROTLI_DECODER_RESULT_NEEDS_MORE_OUTPUT)continue;
        if(res==BROTLI_DECODER_RESULT_NEEDS_MORE_INPUT){status=ASTER_CORRUPT;break;}
        status=(a->memory.allocation_failures!=failures ||
                BrotliDecoderGetErrorCode(decoder)==BROTLI_DECODER_ERROR_ALLOC_CONTEXT_MODES ||
                BrotliDecoderGetErrorCode(decoder)==BROTLI_DECODER_ERROR_ALLOC_TREE_GROUPS ||
                BrotliDecoderGetErrorCode(decoder)==BROTLI_DECODER_ERROR_ALLOC_CONTEXT_MAP ||
                BrotliDecoderGetErrorCode(decoder)==BROTLI_DECODER_ERROR_ALLOC_RING_BUFFER_1 ||
                BrotliDecoderGetErrorCode(decoder)==BROTLI_DECODER_ERROR_ALLOC_RING_BUFFER_2 ||
                BrotliDecoderGetErrorCode(decoder)==BROTLI_DECODER_ERROR_ALLOC_BLOCK_TYPE_TREES)
               ?ASTER_NOMEM:ASTER_CORRUPT;
        break;
    }
    BrotliDecoderDestroyInstance(decoder);
    if(status==ASTER_OK){net_buffer_free(a,&r->body);r->body=out;}
    else net_buffer_free(a,&out);
    return status;
}
#endif

static bool token_is(const char *start,size_t length,const char *expected)
{
    if(strlen(expected)!=length)return false;
    for(size_t i=0;i<length;++i){
        unsigned char c=(unsigned char)start[i];
        if(c>='A' && c<='Z')c+=32;
        if(c!=(unsigned char)expected[i])return false;
    }
    return true;
}
static Coding coding_of(const char *start,const char *end)
{
    while(start<end && (*start==' ' || *start=='\t'))++start;
    while(start<end && (end[-1]==' ' || end[-1]=='\t'))--end;
    size_t length=(size_t)(end-start);
    if(!length || token_is(start,length,"identity"))return CODING_IDENTITY;
    if(token_is(start,length,"gzip") || token_is(start,length,"x-gzip"))return CODING_GZIP;
    if(token_is(start,length,"deflate"))return CODING_DEFLATE;
#if defined(ASTER_HTTP_BROTLI) && ASTER_HTTP_BROTLI
    if(token_is(start,length,"br"))return CODING_BROTLI;
#endif
    return CODING_UNKNOWN;
}

AsterStatus http_decode_content(HttpRequest *r)
{
    if(!r->web_request || !r->body.length || r->head_only ||
       r->code==204 || r->code==205 || r->code==304)return ASTER_OK;
    /* Fetch preserves the encoded body if ANY coding is unknown. Check the
     * whole list before changing bytes, then undo the encodings in reverse. */
    for(unsigned pass=0;pass<2;++pass){
        for(size_t i=r->response_fields;i>0;--i){
            const AsterHttpHeader *field=&r->fields[i-1];
            if(strcmp(field->name,"content-encoding")){
                if(!pass && !strcmp(field->name,"location") &&
                   (r->code==301 || r->code==302 || r->code==303 || r->code==307 || r->code==308))return ASTER_OK;
                continue;
            }
            const char *value=field->value,*end=value+strlen(value);
            while(end>value){
                const char *start=end;
                while(start>value && start[-1]!=',')--start;
                Coding coding=coding_of(start,end);
                if(coding==CODING_UNKNOWN)return ASTER_OK;
                if(pass && coding!=CODING_IDENTITY){
#if defined(ASTER_HTTP_BROTLI) && ASTER_HTTP_BROTLI
                    AsterStatus status=coding==CODING_BROTLI?decode_brotli(r):decode_layer(r,coding);
#else
                    AsterStatus status=decode_layer(r,coding);
#endif
                    if(status!=ASTER_OK)return status;
                }
                if(start==value)break;
                end=start-1;
            }
        }
    }
    return ASTER_OK;
}
