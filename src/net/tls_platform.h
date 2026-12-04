/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_TLS_PLATFORM_H
#define ASTER_TLS_PLATFORM_H
#include <stddef.h>
#include <stdint.h>
void *aster_tls_calloc(size_t, size_t);
void aster_tls_free(void *);
int64_t aster_tls_time(int64_t *);
void *aster_tls_global(unsigned);
int aster_tls_sni_name(const char *);
size_t aster_tls_psa_state_size(void);
size_t aster_tls_slots_state_size(void);
void aster_tls_psa_state_init(void);
#endif
