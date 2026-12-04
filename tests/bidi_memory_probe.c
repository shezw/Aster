/* Aster | BiDi mixed-text memory probe | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/text.h"
#include "posix.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int argc,char **argv)
{
    if(argc!=2)return 2;
    const size_t repeats[]={1,16,256,2048};
    const char sample[]="abc (אבג) مرحبا 123 \xf0\x9f\x98\x80 ";
    for(size_t test=0;test<sizeof(repeats)/sizeof(*repeats);++test){
        AsterConfig config;aster_config_init(&config);config.platform=aster_posix_platform();config.memory_limit=8*1024*1024;
        Aster *a=NULL;AsterText *text=NULL;AsterTextLayout *layout=NULL;
        AsterStatus status=aster_create(&config,&a);
        if(status==ASTER_OK)status=aster_mount(a,argv[1]);
        if(status==ASTER_OK)status=aster_text_create(a,64*1024,&text);
        uint32_t id;
        if(status==ASTER_OK)status=aster_text_add_font(text,"NotoSans-Regular.ttf",&id);
        if(status==ASTER_OK)status=aster_text_add_font(text,"NotoNaskhArabic-Regular.ttf",&id);
        size_t live=aster_memory_stats(a).live_bytes,n=(sizeof(sample)-1)*repeats[test];
        char *input=malloc(n+1);if(!input)return 2;
        for(size_t i=0;i<repeats[test];++i)memcpy(input+i*(sizeof(sample)-1),sample,sizeof(sample)-1);
        input[n]=0;
        AsterTextStyle style={.size=20,.line_height=30,.max_width=240};
        if(status==ASTER_OK)status=aster_text_layout(text,input,n,&style,&layout);
        AsterMemoryStats m=aster_memory_stats(a);
        AsterTextMetrics metrics=layout?aster_text_metrics(layout):(AsterTextMetrics){0};
        printf("{\"repeats\":%zu,\"utf8_bytes\":%zu,\"baseline_live\":%zu,\"peak\":%zu,\"peak_above_baseline\":%zu,\"lines\":%zu,\"glyphs\":%zu,\"status\":\"%s\"}\n",
            repeats[test],n,live,m.peak_bytes,m.peak_bytes-live,metrics.lines,metrics.glyphs,aster_status_string(status));
        if(layout)aster_text_layout_destroy(layout);
        if(text)aster_text_destroy(text);
        if(a && aster_destroy(a)!=ASTER_OK)return 1;
        free(input);if(status!=ASTER_OK)return 1;
    }
    return 0;
}
