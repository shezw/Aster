/* Aster | Dew BiDi experiment instrumentation | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_BIDI_DEW_PROBE_H
#define ASTER_BIDI_DEW_PROBE_H
#include "touch_frame.h"
#include "esp_system.h"
#include "soc/rtc_cntl_reg.h"
#include <stdio.h>
static uint64_t bidi_probe_ns;
static uint64_t bidi_probe_now(void *ctx) { (void)ctx;return bidi_probe_ns; }
static int64_t bidi_probe_wall(void *ctx) { (void)ctx;return (int64_t)(bidi_probe_ns/1000000); }
static void bidi_probe_record(const char *phase,DewRuntime *run,const uint32_t *pixels,int64_t elapsed)
{
    AsterMemoryStats m=aster_memory_stats(run->instance);
    uint32_t hash=2166136261u;
    for(size_t i=0;i<DEW_WIDTH*DEW_HEIGHT;++i){hash^=pixels[i];hash*=16777619u;}
    printf("BIDI phase=%s live=%u peak=%u psram_free=%u psram_min=%u internal_free=%u stack_free=%u hash=%08"PRIx32" elapsed_us=%"PRId64"\n",
        phase,(unsigned)m.live_bytes,(unsigned)m.peak_bytes,
        (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
        (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM),
        (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
        (unsigned)uxTaskGetStackHighWaterMark(NULL),hash,elapsed);
    fflush(stdout);
}
static void bidi_dew_probe(DewRuntime *run,const uint32_t *pixels,bool *exception)
{
    static const struct { const char *name; int x,y;unsigned ms; } steps[]={
        {"settle",-2,0,500},{"library_down",515,552,20},{"library_up",-1,0,20},
        {"library_settled",-2,0,700},{"drag_down",515,480,20},{"drag_mid",515,340,20},
        {"drag_end",515,180,20},{"drag_up",-1,0,20},{"list_settled",-2,0,700},
        {"player_down",170,552,20},{"player_up",-1,0,20},{"player_settled",-2,0,700},
        {"revisit_down",515,552,20},{"revisit_up",-1,0,20},{"revisit_settled",-2,0,700}};
    DewTouchFrame touch={0};AsterStatus status=ASTER_OK;
    bidi_probe_record("initial",run,pixels,0);
    for(size_t i=0;i<sizeof(steps)/sizeof(*steps) && status==ASTER_OK && !*exception;++i){
        bidi_probe_ns+=(uint64_t)steps[i].ms*1000000;
        int64_t begin=esp_timer_get_time();
        if(steps[i].x>=0){DewContact point={.id=1,.x=steps[i].x,.y=steps[i].y};status=dew_touch_frame(&touch,run->instance,&point,1);}
        else if(steps[i].x==-1)status=dew_touch_frame(&touch,run->instance,NULL,0);
        for(unsigned frame=0;frame<3 && status==ASTER_OK;++frame){
            bidi_probe_ns+=1000000;
            AsterPixelRect dirty={0};uint64_t next;
            status=dew_frame(run,&dirty,&next);
            if(status==ASTER_OK && dew_panel_present(&run->target,dirty)!=ESP_OK)status=ASTER_IO;
            aster_view_presented(run->view);vTaskDelay(1);
        }
        bidi_probe_record(steps[i].name,run,pixels,esp_timer_get_time()-begin);
    }
    printf("BIDI_DONE status=%s exception=%d\n",aster_status_string(status),*exception);fflush(stdout);
    /* Return to ROM download mode so the host can restore the saved Flash. */
    vTaskDelay(pdMS_TO_TICKS(1000));
    REG_WRITE(RTC_CNTL_OPTION1_REG,RTC_CNTL_FORCE_DOWNLOAD_BOOT);
    esp_restart();
}
#endif
