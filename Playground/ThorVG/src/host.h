/*
 * Aster | A S T E R
 * Playground/ThorVG/src/host.h | 2026-11-15
 * @link: https://shezw.com
 * @author: shezw
 * @email: hello@shezw.com
 */
#ifndef ASTER_HOST_H
#define ASTER_HOST_H
#include <stdint.h>
typedef struct { int threads, cpu, affinity_count, affinity_cpu; } HostExecution;
HostExecution host_execution(void);
uint64_t host_thread_cpu_ns(void);
uint64_t host_now_ns(void);
uint64_t host_cpu_ns(void);
uint64_t host_rss_bytes(void);
uint64_t host_peak_rss_bytes(void);
#endif
