/*
 * Aster | A S T E R
 * Desktop & CI Mock Providers for aster.emb | 2026-12-06
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#ifndef ASTER_EMB_MOCK_H
#define ASTER_EMB_MOCK_H

#include "aster/emb.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Installs desktop mock providers for all compiled domains plus sample
 * custom services ("p1s", "diag"). latency_ns controls simulated async delay
 * (0 = deferred next pump tick). */
AsterStatus aster_emb_mock_install(Aster *instance, uint64_t latency_ns);
AsterStatus aster_emb_mock_register(Aster *instance, const char *name,
                                    AsterEmbDomain domain, bool is_default,
                                    uint64_t latency_ns);

#ifdef __cplusplus
}
#endif

#endif /* ASTER_EMB_MOCK_H */
