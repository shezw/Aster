/* Aster | A S T E R | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/aster.h"
#include "posix.h"
#include "vendor_memory.h"
#include "bidi.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CAP 4096
static uint32_t cp[CAP];
static TextBidiType types[CAP];
static TextBidiLevel levels[CAP];
static TextBidiIndex map[CAP];
static int expected[CAP],order[CAP];
static size_t level_count,order_count,cases,failures,equivalent_levels;
static bool json_report;
static size_t errors;
static void report_failure(size_t n,int direction,int expected_base,TextBidiBase base,unsigned line)
{
    printf("{\"line\":%u,\"direction\":%d,\"expected_base\":%d,\"actual_base\":%u,\"input\":[",line,direction,expected_base,(unsigned)base);
    for(size_t i=0;i<n;++i)printf("%s%u",i?",":"",(unsigned)cp[i]);
    printf("],\"expected_levels\":[");
    for(size_t i=0;i<level_count;++i)printf("%s%d",i?",":"",expected[i]);
    printf("],\"actual_levels\":[");
    for(size_t i=0;i<n;++i)printf("%s%u",i?",":"",(unsigned)levels[i]);
    printf("],\"expected_order\":[");
    for(size_t i=0;i<order_count;++i)printf("%s%d",i?",":"",order[i]);
    printf("],\"actual_order\":[");
    for(size_t i=0;i<n;++i)printf("%s%d",i?",":"",(int)map[i]);
    printf("]}\n");
}
static size_t numbers(char *text,int *out,int radix)
{
    size_t n=0;char *save,*t=strtok_r(text," \t\r\n",&save);
    while(t){if(n==CAP)exit(2);out[n++]=!strcmp(t,"x")?-1:(int)strtol(t,NULL,radix);t=strtok_r(NULL," \t\r\n",&save);}
    return n;
}
static uint32_t representative(const char *name)
{
    static const struct {const char *name;uint32_t cp;} samples[]={
        {"L",0x41},{"R",0x5d0},{"AL",0x627},{"EN",0x30},{"ES",0x2b},{"ET",0x24},
        {"AN",0x660},{"CS",0x2c},{"NSM",0x300},{"BN",0xad},{"B",0x2029},{"S",9},
        {"WS",0x20},{"ON",0x21},{"LRE",0x202a},{"RLE",0x202b},{"LRO",0x202d},
        {"RLO",0x202e},{"PDF",0x202c},{"LRI",0x2066},{"RLI",0x2067},{"FSI",0x2068},{"PDI",0x2069}};
    for(size_t i=0;i<sizeof(samples)/sizeof(*samples);++i)if(!strcmp(name,samples[i].name))return samples[i].cp;
    fprintf(stderr,"Unknown bidi class: %s\n",name);exit(2);
}
static void check(size_t n,int direction,int expected_base,unsigned line,Aster *a)
{
    TextBidiContext ctx={0};TextBidiBase base=direction==0?TEXT_BIDI_LTR:direction==1?TEXT_BIDI_RTL:TEXT_BIDI_AUTO;
    size_t live=aster_memory_stats(a).live_bytes;++cases;
    text_bidi_types(cp,(TextBidiIndex)n,types);
    for(size_t i=0;i<n;++i)map[i]=(TextBidiIndex)i;
    bool resolved=n==level_count && text_bidi_resolve(&ctx,cp,types,0,n,&base,levels);
    if(resolved)resolved=text_bidi_reorder(&ctx,types,n,0,base,levels,map);
    if(!resolved)++errors;
    bool ok=resolved && (expected_base<0 || (TEXT_BIDI_IS_RTL(base)?1:0)==expected_base);
    unsigned wanted_bits=0,actual_bits=0;bool exact=true;
    for(size_t i=0;i<n;++i){if(expected[i]>=0)wanted_bits|=1u<<(expected[i]&1);actual_bits|=1u<<(levels[i]&1);if(expected[i]>=0 && levels[i]!=expected[i])exact=false;}
    /* ICU upstream bidiconf.cpp accepts equivalent unidirectional levels;
     * visual order remains an exact comparison for every test vector. */
    bool equivalent=wanted_bits!=3 && wanted_bits==actual_bits;
    if(!exact && equivalent)++equivalent_levels;
    size_t j=0;
    if(ok)for(size_t i=0;i<n;++i){
        if(!equivalent && expected[i]>=0 && levels[i]!=expected[i]){ok=false;break;}
        if(map[i]<0 || (size_t)map[i]>=n){ok=false;break;}
        if(expected[map[i]]>=0){if(j>=order_count || map[i]!=order[j++]){ok=false;break;}}
    }
    if(j!=order_count)ok=false;
    text_bidi_close(&ctx);
    if(aster_memory_stats(a).live_bytes!=live){ok=false;++errors;}
    if(!ok){
        ++failures;
        if(json_report)report_failure(n,direction,expected_base,base,line);
        else if(failures<=32){fprintf(stderr,"line=%u direction=%d failed\n",line,direction);for(size_t i=0;i<n;++i)fprintf(stderr,"%X:%d/%d ",cp[i],levels[i],expected[i]);fprintf(stderr,"\nmap:");for(size_t i=0;i<n;++i)fprintf(stderr," %d",map[i]);fprintf(stderr,"\n");}
    }
}
int main(int argc,char **argv)
{
    if(argc!=3 && !(argc==4 && !strcmp(argv[3],"--json")))return 2;
    json_report=argc==4;
    FILE *f=fopen(argv[2],"r");if(!f)return 2;
    AsterConfig config;aster_config_init(&config);config.platform=aster_posix_platform();
    Aster *a=NULL;if(aster_create(&config,&a)!=ASTER_OK)return 2;
    AsterVendorScope scope={.owner=a};AsterVendorScope *prev=aster_vendor_enter(&scope);
    char line[65536];unsigned number=0;bool characters=!strcmp(argv[1],"characters");
    while(fgets(line,sizeof(line),f)){
        ++number;char *comment=strchr(line,'#');if(comment)*comment=0;
        if(!line[0] || line[0]=='\n' || line[0]=='\r')continue;
        if(!strncmp(line,"@Levels:",8)){level_count=numbers(line+8,expected,10);continue;}
        if(!strncmp(line,"@Reorder:",9)){order_count=numbers(line+9,order,10);continue;}
        if(line[0]=='@')continue;
        char *fields[5],*cursor=line;size_t nf=0;
        while(nf<5 && cursor){fields[nf++]=cursor;cursor=strchr(cursor,';');if(cursor)*cursor++=0;}
        if(nf!=(characters?5u:2u)){fprintf(stderr,"Invalid corpus line %u\n",number);return 2;}
        size_t n=0;
        if(characters){
            int input[CAP];n=numbers(fields[0],input,16);for(size_t i=0;i<n;++i)cp[i]=(uint32_t)input[i];
            level_count=numbers(fields[3],expected,10);order_count=numbers(fields[4],order,10);
            check(n,atoi(fields[1]),atoi(fields[2]),number,a);
        }else{
            char *save,*token=strtok_r(fields[0]," \t\r\n",&save);
            while(token){if(n==CAP)return 2;cp[n++]=representative(token);token=strtok_r(NULL," \t\r\n",&save);}
            int modes=(int)strtol(fields[1],NULL,16);
            if(modes&1)check(n,2,-1,number,a);
            if(modes&2)check(n,0,-1,number,a);
            if(modes&4)check(n,1,-1,number,a);
        }
    }
    if(ferror(f) || scope.failed || !cases)++errors;
    size_t peak=aster_memory_stats(a).peak_bytes;
    fclose(f);aster_vendor_leave(prev);if(aster_destroy(a)!=ASTER_OK)++errors;
    bool ok=!failures && !errors;
    if(json_report)printf("{\"cases\":%zu,\"failures\":%zu,\"errors\":%zu,\"conformant\":%s}\n",cases,failures,errors,ok?"true":"false");
    else printf("cases=%zu failures=%zu errors=%zu peak=%zu equivalent_levels=%zu passed=%s\n",cases,failures,errors,peak,equivalent_levels,ok?"true":"false");
    return ok?0:1;
}
