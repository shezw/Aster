/*
 * Aster | A S T E R
 * Playground/ThorVG/src/host.c | 2026-11-15
 * @link: https://shezw.com
 * @author: shezw
 * @email: hello@shezw.com
 */
#define _POSIX_C_SOURCE 200809L
#if !defined(__APPLE__)
#define _GNU_SOURCE
#endif
#if defined(__APPLE__)
#define _DARWIN_C_SOURCE 1
#endif
#include "host.h"
#include <time.h>
#include <stdio.h>
#include <sys/resource.h>
#if defined(__APPLE__)
#include <mach/mach.h>
#else
#include <unistd.h>
#include <sched.h>
#include <dirent.h>
#endif
HostExecution host_execution(void)
{
    HostExecution info = {-1,-1,-1,-1};
#if defined(__linux__)
    cpu_set_t mask;
    CPU_ZERO(&mask);
    if (sched_getaffinity(0,sizeof(mask),&mask)==0) {
        info.affinity_count=CPU_COUNT(&mask);
        if (info.affinity_count==1)
            for (int i=0; i<CPU_SETSIZE; ++i) if (CPU_ISSET(i,&mask)) info.affinity_cpu=i;
    }
    info.cpu=sched_getcpu();
    DIR *dir=opendir("/proc/self/task");
    if (dir) {
        info.threads=0;
        struct dirent *entry;
        while ((entry=readdir(dir))) if (entry->d_name[0]!='.') ++info.threads;
        closedir(dir);
    }
#elif defined(__APPLE__)
    thread_act_array_t threads; mach_msg_type_number_t count;
    if (task_threads(mach_task_self(),&threads,&count)==KERN_SUCCESS) {
        info.threads=(int)count;
        for (mach_msg_type_number_t i=0;i<count;++i) mach_port_deallocate(mach_task_self(),threads[i]);
        vm_deallocate(mach_task_self(),(vm_address_t)threads,count*sizeof(*threads));
    }
#endif
    return info;
}
uint64_t host_thread_cpu_ns(void)
{
    struct timespec t;
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID,&t)!=0) return 0;
    return (uint64_t)t.tv_sec*1000000000+(uint64_t)t.tv_nsec;
}
uint64_t host_now_ns(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000 + (uint64_t)t.tv_nsec;
}
uint64_t host_cpu_ns(void)
{
    struct timespec t;
    clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t);
    return (uint64_t)t.tv_sec * 1000000000 + (uint64_t)t.tv_nsec;
}
uint64_t host_rss_bytes(void)
{
#if defined(__APPLE__)
    mach_task_basic_info_data_t info;
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
    if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, (task_info_t)&info, &count) != KERN_SUCCESS) return 0;
    return info.resident_size;
#else
    unsigned long total = 0, resident = 0;
    FILE *f = fopen("/proc/self/statm", "r");
    if (!f) return 0;
    int n = fscanf(f, "%lu %lu", &total, &resident);
    fclose(f);
    return n == 2 ? (uint64_t)resident * (uint64_t)sysconf(_SC_PAGESIZE) : 0;
#endif
}
uint64_t host_peak_rss_bytes(void)
{
    struct rusage r;
    if (getrusage(RUSAGE_SELF, &r) != 0) return 0;
#if defined(__APPLE__)
    return (uint64_t)r.ru_maxrss;
#else
    return (uint64_t)r.ru_maxrss * 1024;
#endif
}
