/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#define _POSIX_C_SOURCE 200809L
#define _FILE_OFFSET_BITS 64
#include "posix.h"
#ifdef __APPLE__
#include <TargetConditionals.h>
#include <os/lock.h>
#endif
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
static void *allocate(void *ctx, size_t n) { (void)ctx; return malloc(n); }
static void deallocate(void *ctx, void *p) { (void)ctx; free(p); }
static uint64_t now_ns(void *ctx)
{
    (void)ctx;
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t) != 0) return 0;
    return (uint64_t)t.tv_sec * UINT64_C(1000000000) + (uint64_t)t.tv_nsec;
}
static int64_t wall_time_ms(void *ctx)
{
    (void)ctx; struct timespec t;
    if (clock_gettime(CLOCK_REALTIME,&t)!=0) return 0;
    return (int64_t)t.tv_sec*1000+t.tv_nsec/1000000;
}
static int timezone_offset(void *ctx,int64_t milliseconds)
{
    (void)ctx; int64_t seconds=milliseconds/1000; time_t time=(time_t)seconds;
    if ((int64_t)time!=seconds) return 0;
    struct tm local; char zone[16];
    if (!localtime_r(&time,&local) || strftime(zone,sizeof(zone),"%z",&local)!=5) return 0;
    int minutes=((zone[1]-'0')*10+zone[2]-'0')*60+(zone[3]-'0')*10+zone[4]-'0';
    return zone[0]=='-' ? minutes : -minutes;
}
static AsterStatus file_open(void *ctx, const char *path, void **out, uint64_t *size)
{
    (void)ctx;
    *out = NULL;
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return errno == ENOENT ? ASTER_NOT_FOUND : ASTER_IO;
    struct stat s;
    if (fstat(fd, &s) != 0 || !S_ISREG(s.st_mode) || s.st_size < 0) {
        close(fd);
        return ASTER_IO;
    }
    *out = (void *)(intptr_t)((intptr_t)fd + 1);
    *size = (uint64_t)s.st_size;
    return ASTER_OK;
}
static AsterStatus file_read(void *ctx, void *file, uint64_t offset,
                              void *buffer, size_t capacity, size_t *read)
{
    (void)ctx;
    *read = 0;
    if (offset > INT64_MAX) return ASTER_LIMIT;
    if (capacity > (size_t)SSIZE_MAX) capacity = (size_t)SSIZE_MAX;
    ssize_t n;
    do { n = pread((int)((intptr_t)file - 1), buffer, capacity, (off_t)offset); }
    while (n < 0 && errno == EINTR);
    if (n < 0) return ASTER_IO;
    *read = (size_t)n;
    return n || !capacity ? ASTER_OK : ASTER_EOF;
}
static void file_close(void *ctx, void *file)
{
    (void)ctx;
    if (file) close((int)((intptr_t)file - 1));
}
static bool file_mmap_ro(void *ctx, const char *path,
                         const void **base, size_t *size, int *fd, void **handle)
{
    (void)ctx;
    if (!path || !*path || !base || !size) return false;
    *base = NULL;
    *size = 0;
    if (fd) *fd = -1;
    if (handle) *handle = NULL;
    int f = open(path, O_RDONLY | O_CLOEXEC);
    if (f < 0) return false;
    struct stat st;
    if (fstat(f, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0) {
        close(f);
        return false;
    }
    size_t sz = (size_t)st.st_size;
    void *m = mmap(NULL, sz, PROT_READ, MAP_PRIVATE, f, 0);
    if (m == MAP_FAILED) {
        close(f);
        return false;
    }
    *base = m;
    *size = sz;
    if (fd) *fd = f;
    else close(f);
    return true;
}
static void file_munmap(void *ctx, void *handle,
                        const void *base, size_t size, int fd)
{
    (void)ctx;
    (void)handle;
    if (base && size) munmap((void *)base, size);
    if (fd >= 0) close(fd);
}
static AsterStatus random_bytes(void *context,void *output,size_t length)
{
    (void)context; int fd=open("/dev/urandom",O_RDONLY | O_CLOEXEC);
    if (fd<0) return ASTER_IO;
    unsigned char *p=output; AsterStatus status=ASTER_OK;
    while (length) {
        ssize_t n=read(fd,p,length>(size_t)SSIZE_MAX ? (size_t)SSIZE_MAX : length);
        if (n<0 && errno==EINTR) continue;
        if (n<=0) { status=ASTER_IO; break; }
        p+=n; length-=(size_t)n;
    }
    close(fd); return status;
}
static void *sync_create(void *ctx, AsterLockKind kind)
{
    (void)ctx;
    if (kind == ASTER_LOCK_RW) {
        pthread_rwlock_t *rw = malloc(sizeof(*rw));
        if (!rw) return NULL;
        if (pthread_rwlock_init(rw, NULL) != 0) {
            free(rw);
            return NULL;
        }
        return rw;
    }
#if defined(__APPLE__)
    if (kind == ASTER_LOCK_FAST) {
        os_unfair_lock *l = malloc(sizeof(*l));
        if (!l) return NULL;
        *l = OS_UNFAIR_LOCK_INIT;
        return l;
    }
#endif
    if (kind == ASTER_LOCK_MUTEX || kind == ASTER_LOCK_FAST) {
        pthread_mutex_t *m = malloc(sizeof(*m));
        if (!m) return NULL;
        if (pthread_mutex_init(m, NULL) != 0) {
            free(m);
            return NULL;
        }
        return m;
    }
    return NULL;
}
static void sync_destroy(void *ctx, void *lock, AsterLockKind kind)
{
    (void)ctx;
    if (!lock) return;
    if (kind == ASTER_LOCK_RW) {
        pthread_rwlock_t *rw = lock;
        (void)pthread_rwlock_destroy(rw);
        free(rw);
        return;
    }
#if defined(__APPLE__)
    if (kind == ASTER_LOCK_FAST) {
        free(lock);
        return;
    }
#endif
    pthread_mutex_t *m = lock;
    (void)pthread_mutex_destroy(m);
    free(m);
}
static void sync_lock(void *ctx, void *lock, AsterLockKind kind)
{
    (void)ctx;
    if (kind == ASTER_LOCK_RW) {
        (void)pthread_rwlock_wrlock((pthread_rwlock_t *)lock);
        return;
    }
#if defined(__APPLE__)
    if (kind == ASTER_LOCK_FAST) {
        os_unfair_lock_lock((os_unfair_lock *)lock);
        return;
    }
#endif
    (void)pthread_mutex_lock((pthread_mutex_t *)lock);
}
static void sync_unlock(void *ctx, void *lock, AsterLockKind kind)
{
    (void)ctx;
    if (kind == ASTER_LOCK_RW) {
        (void)pthread_rwlock_unlock((pthread_rwlock_t *)lock);
        return;
    }
#if defined(__APPLE__)
    if (kind == ASTER_LOCK_FAST) {
        os_unfair_lock_unlock((os_unfair_lock *)lock);
        return;
    }
#endif
    (void)pthread_mutex_unlock((pthread_mutex_t *)lock);
}
static bool sync_try_lock(void *ctx, void *lock, AsterLockKind kind)
{
    (void)ctx;
    if (kind == ASTER_LOCK_RW) {
        return pthread_rwlock_trywrlock((pthread_rwlock_t *)lock) == 0;
    }
#if defined(__APPLE__)
    if (kind == ASTER_LOCK_FAST) {
        return os_unfair_lock_trylock((os_unfair_lock *)lock);
    }
#endif
    return pthread_mutex_trylock((pthread_mutex_t *)lock) == 0;
}
static void sync_read_lock(void *ctx, void *lock)
{
    (void)ctx;
    (void)pthread_rwlock_rdlock((pthread_rwlock_t *)lock);
}
static void sync_read_unlock(void *ctx, void *lock)
{
    (void)ctx;
    (void)pthread_rwlock_unlock((pthread_rwlock_t *)lock);
}
static bool ascii_ieq(const char *a, const char *b)
{
    for (; *a && *b; ++a, ++b) {
        unsigned char ca = (unsigned char)*a, cb = (unsigned char)*b;
        if (ca >= 'A' && ca <= 'Z') ca = (unsigned char)(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'Z') cb = (unsigned char)(cb - 'A' + 'a');
        if (ca != cb) return false;
    }
    return *a == *b;
}
AsterStatus aster_posix_apply_environment(AsterConfig *config)
{
    if (!config) return ASTER_INVALID;
    const char *value=getenv("ASTER_DISABLE_PAGE_TEXT_SELECTION");
    if (value) {
        if (!strcmp(value,"1")) config->disable_page_text_selection=true;
        else if (!strcmp(value,"0")) config->disable_page_text_selection=false;
        else return ASTER_INVALID;
    }
    const char *fps=getenv("ASTER_FPS");
    if (fps) {
        AsterFpsTier tier;
        if (aster_fps_parse_tier(fps,&tier)!=ASTER_OK) return ASTER_INVALID;
        config->fps_tier=tier;
        config->frame_interval_ns=0;
    }
    const char *fixed_js=getenv("ASTER_FIXED_JS_FRAMES");
    if (fixed_js) {
        if (ascii_ieq(fixed_js,"off") || ascii_ieq(fixed_js,"follow")) {
            config->fixed_js_frames=false;
        } else {
            AsterFpsTier tier;
            if (aster_fps_parse_tier(fixed_js,&tier)!=ASTER_OK) return ASTER_INVALID;
            config->fixed_js_frames=true;
            config->fixed_js_fps=tier;
        }
    }
    const char *allow_script_fps=getenv("ASTER_ALLOW_SCRIPT_FPS");
    if (allow_script_fps) {
        if (!strcmp(allow_script_fps,"1")) config->allow_script_fps_control=true;
        else if (!strcmp(allow_script_fps,"0")) config->allow_script_fps_control=false;
        else return ASTER_INVALID;
    }
    const char *sb_mode=getenv("ASTER_SCROLLBAR_MODE");
    if (sb_mode) {
        if (ascii_ieq(sb_mode,"overlay")) config->scrollbar_mode=ASTER_SCROLLBAR_OVERLAY;
        else if (ascii_ieq(sb_mode,"classic")) config->scrollbar_mode=ASTER_SCROLLBAR_CLASSIC;
        else return ASTER_INVALID;
    }
    const char *sb_width=getenv("ASTER_CLASSIC_SCROLLBAR_WIDTH");
    if (sb_width) {
        if (!*sb_width) return ASTER_INVALID;
        unsigned parsed=0;
        for (const char *p=sb_width;*p;++p) {
            if (*p<'0' || *p>'9') return ASTER_INVALID;
            parsed=parsed*10u+(unsigned)(*p-'0');
            if (parsed>64u) return ASTER_INVALID;
        }
        if (parsed==0u) return ASTER_INVALID;
        config->classic_scrollbar_width=(uint8_t)parsed;
    }
    return ASTER_OK;
}
AsterPlatform aster_posix_platform(void)
{
#if defined(__APPLE__)
    const char *name="MacIntel";
#elif defined(__linux__) && defined(__aarch64__)
    const char *name="Linux aarch64";
#elif defined(__linux__) && defined(__x86_64__)
    const char *name="Linux x86_64";
#elif defined(__linux__)
    const char *name="Linux";
#else
    const char *name="POSIX";
#endif
    AsterPlatformIdentity identity = {0};
#if defined(__APPLE__) && TARGET_OS_OSX
    identity.os = "macOS";
    identity.device_family = "Macintosh";
    identity.form_factor = ASTER_FORM_DESKTOP;
#elif defined(__linux__)
    identity.os = "Linux";
#endif
#if defined(__aarch64__) || defined(__arm64__)
    identity.architecture = "arm64";
#elif defined(__arm__) && defined(__ARM_ARCH) && __ARM_ARCH == 7
    identity.architecture = "armv7";
#elif defined(__arm__)
    identity.architecture = "arm";
#elif defined(__x86_64__)
    identity.architecture = "x86_64";
#elif defined(__i386__)
    identity.architecture = "x86";
#elif defined(__riscv) && __riscv_xlen == 64
    identity.architecture = "riscv64";
#endif
    return (AsterPlatform){.allocate = allocate, .deallocate = deallocate,
        .now_ns = now_ns, .file_open = file_open, .file_read_at = file_read,
        .file_close = file_close, .wall_time_ms=wall_time_ms, .timezone_offset_minutes=timezone_offset,
        .random_bytes=random_bytes,.platform_name=name,.device_pixel_ratio=1,.identity=identity,
        .file_mmap_ro=file_mmap_ro,.file_munmap=file_munmap,
        .sync={.create=sync_create,.destroy=sync_destroy,.lock=sync_lock,.unlock=sync_unlock,
               .try_lock=sync_try_lock,.read_lock=sync_read_lock,.read_unlock=sync_read_unlock}};
}
