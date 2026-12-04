/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_DEVICE_MOCK_H
#define ASTER_DEVICE_MOCK_H
#include "device.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Install the enabled desktop fixtures, rolling back this batch on failure. */
AsterStatus aster_device_mock_install(Aster *,uint64_t latency_ns);
/* Register one independent, named simulator with the normal device lifecycle. */
AsterStatus aster_device_mock_register(Aster *,const char *name,AsterDeviceKind,uint64_t latency_ns);
#ifdef __cplusplus
}
#endif
#endif
