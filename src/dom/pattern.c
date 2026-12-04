/* Aster | A S T E R | HTML pattern compilation and whole-value validation
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "validation.h"
#include "edit.h"
#include "regexp_env.h"
#include "libregexp.h"
#include <limits.h>

/* Bytecode and temporary buffers use the control's instance allocator, even
 * when a caller is executing JavaScript. A syntax error is cached separately
 * from a resource failure, which must propagate and remain retryable. */
static uint8_t invalid_pattern;
typedef struct {
    Aster *owner;
    uintptr_t stack_top;
    uint64_t start;
    AsterStatus status;
} PatternRun;

#if defined(__GNUC__) || defined(__clang__)
#define PATTERN_STACK_HERE() ((uintptr_t)__builtin_frame_address(0))
#else
#define PATTERN_STACK_HERE() ((uintptr_t)&(volatile char){0})
#endif

static void *resize(void *opaque,void *p,size_t size)
{
    PatternRun *run=opaque;
    void *next=aster_reallocate(run->owner,p,size);
    if(size && !next)run->status=ASTER_NOMEM;
    return next;
}

static int check_stack(void *opaque,size_t extra)
{
    PatternRun *run=opaque;
    uintptr_t here=PATTERN_STACK_HERE();
    size_t used=here>run->stack_top?here-run->stack_top:run->stack_top-here;
    size_t limit=run->owner->config.pattern_stack_limit_bytes;
    if(!limit)limit=64*1024;
    if(used>limit || extra>limit-used ||
       (run->owner->script_regexp_guard && run->owner->script_regexp_guard(run->owner->script,true))){
        run->status=ASTER_LIMIT;
        return 1;
    }
    return 0;
}

static int check_timeout(void *opaque)
{
    PatternRun *run=opaque;
    if(aster_now_ns(run->owner)-run->start>=UINT64_C(1000000000) ||
       (run->owner->script_regexp_guard && run->owner->script_regexp_guard(run->owner->script,false))){
        run->status=ASTER_TIMEOUT;
        return 1;
    }
    return 0;
}

void dom_pattern_clear(AsterNode *node)
{
    DomInputControl *input=(DomInputControl *)node;
    if(input->pattern!=&invalid_pattern)aster_free(node->document->owner,input->pattern);
    input->pattern=NULL;
}

static AsterStatus compile_pattern(DomInputControl *input,AsterStringView source,AsterRegExpEnv *env)
{
    PatternRun *run=env->context;
    char error[128];
    int length;
    if(source.length>INT_MAX/2-7)return ASTER_LIMIT;
    uint8_t *code=lre_compile(&length,error,sizeof(error),source.data,source.length,LRE_FLAG_UNICODE_SETS,env);
    if(!code){
        if(run->status!=ASTER_OK)return run->status;
        if(!strcmp(error,"out of memory"))return ASTER_NOMEM;
        if(!strncmp(error,"too many ",9))return ASTER_LIMIT;
        input->pattern=&invalid_pattern;
        return ASTER_OK;
    }
    aster_free(run->owner,code);

    /* HTML first validates the author's source in isolation. Only then may
     * the wrapper introduce its grouping and whole-value anchors. */
    char *anchored=aster_allocate(run->owner,source.length+7);
    if(!anchored)return ASTER_NOMEM;
    memcpy(anchored,"^(?:",4);
    memcpy(anchored+4,source.data,source.length);
    memcpy(anchored+4+source.length,")$",3);
    input->pattern=lre_compile(&length,error,sizeof(error),anchored,source.length+6,LRE_FLAG_UNICODE_SETS,env);
    aster_free(run->owner,anchored);
    if(!input->pattern)return run->status!=ASTER_OK?run->status:ASTER_LIMIT;
    return ASTER_OK;
}

static AsterStatus match(const uint8_t *code,const char *s,size_t bytes,AsterRegExpEnv *env,bool *matches)
{
    PatternRun *run=env->context;
    if(bytes>INT_MAX/2)return ASTER_LIMIT;
    uint16_t local_units[64],*units=NULL;
    uint8_t *local_captures[16],**captures=local_captures;
    const uint8_t *subject=(const uint8_t *)s;
    size_t length=bytes;
    size_t i=0;
    while(i<bytes && subject[i]<128)++i;
    if(i<bytes){
        size_t count=bytes<=64?bytes:dom_string_units(s,bytes);
        units=count<=64?local_units:aster_allocate(run->owner,count*sizeof(*units));
        if(!units)return ASTER_NOMEM;
        length=0;
        for(i=0;i<bytes;){
            uint32_t cp=dom_next_codepoint(s,bytes,&i);
            if(cp>0xffff){
                cp-=0x10000;
                units[length++]=(uint16_t)(0xd800+(cp>>10));
                cp=0xdc00+(cp&1023);
            }
            units[length++]=(uint16_t)cp;
        }
        subject=(const uint8_t *)units;
    }
    int count=lre_get_alloc_count(code);
    if(count>16)captures=aster_allocate(run->owner,(size_t)count*sizeof(*captures));
    int result=captures?lre_exec(captures,code,subject,0,(int)length,units!=NULL,env):LRE_RET_MEMORY_ERROR;
    if(captures!=local_captures)aster_free(run->owner,captures);
    if(units!=local_units)aster_free(run->owner,units);
    *matches=result==1;
    if(result==LRE_RET_TIMEOUT)return ASTER_TIMEOUT;
    return result<0?ASTER_NOMEM:ASTER_OK;
}

AsterStatus dom_pattern_flags(AsterNode *node,bool multiple_email,unsigned *flags)
{
    bool present;
    AsterStringView source=dom_control_attr(node,"pattern",&present);
    if(!present)return ASTER_OK;
    AsterStringView value;
    AsterStatus status=dom_edit_get(node,&value);
    if(status!=ASTER_OK || !value.length)return status;
    Aster *owner=node->document->owner;
    PatternRun run={owner,PATTERN_STACK_HERE(),aster_now_ns(owner),ASTER_OK};
    AsterRegExpEnv env={&run,resize,check_stack,check_timeout};
    DomInputControl *input=(DomInputControl *)node;
    if(!input->pattern){
        status=compile_pattern(input,source,&env);
        if(status!=ASTER_OK)return status;
    }
    if(input->pattern==&invalid_pattern)return ASTER_OK;
    size_t start=0;
    for(;;){
        const char *comma=multiple_email?memchr(value.data+start,',',value.length-start):NULL;
        size_t end=comma?(size_t)(comma-value.data):value.length;
        bool matches;
        status=match(input->pattern,value.data+start,end-start,&env,&matches);
        if(status!=ASTER_OK)return status;
        if(!matches){*flags|=DOM_PATTERN_MISMATCH;break;}
        if(!comma)break;
        start=end+1;
    }
    return ASTER_OK;
}
