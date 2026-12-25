/*
 * Aster | A S T E R
 * Internal WebRTC Engine Registry & Thread-Safe Event Queue | 2026-12-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#ifndef ASTER_RTC_INTERNAL_H
#define ASTER_RTC_INTERNAL_H

#include "aster/rtc.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*AsterRtcListenerFn)(void *opaque, const AsterRtcEvent *ev);

void     aster_rtc_pump_core(void *rtc_core);
uint64_t aster_rtc_next_id(Aster *owner);
uint64_t aster_rtc_add_listener(Aster *owner, AsterRtcListenerFn fn, void *opaque);
void     aster_rtc_remove_listener(Aster *owner, uint64_t listener_id);

#ifdef __cplusplus
}
#endif

#endif /* ASTER_RTC_INTERNAL_H */
