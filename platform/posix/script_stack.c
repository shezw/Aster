/* Desktop thread stack measurement for the script runtime. */
#if defined(__APPLE__) && !defined(_DARWIN_C_SOURCE)
#define _DARWIN_C_SOURCE 1
#elif defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif
#include <pthread.h>
#include <stdint.h>
#include <stddef.h>

size_t aster_script_native_stack_available(void)
{
#if defined(__GNUC__) || defined(__clang__)
    uintptr_t sp = (uintptr_t)__builtin_frame_address(0);
#else
    volatile unsigned char frame = 0;
    uintptr_t sp = (uintptr_t)&frame;
#endif
#if defined(__APPLE__)
    pthread_t self = pthread_self();
    void *top = pthread_get_stackaddr_np(self);
    size_t size = pthread_get_stacksize_np(self);
    uintptr_t high = (uintptr_t)top;
    if (!high || !size || size > high) return 0;
    uintptr_t low = high - size;
    if (sp <= low || sp > high) return 0;
    return (size_t)(sp - low);
#elif defined(__linux__)
    pthread_attr_t attr;
    if (pthread_getattr_np(pthread_self(), &attr) != 0) return 0;
    void *base = NULL;
    size_t size = 0;
    int ok = pthread_attr_getstack(&attr, &base, &size);
    pthread_attr_destroy(&attr);
    if (ok != 0 || !base || !size) return 0;
    uintptr_t low = (uintptr_t)base;
    if (size > UINTPTR_MAX - low) return 0;
    uintptr_t high = low + size;
    if (sp <= low || sp > high) return 0;
    return (size_t)(sp - low);
#else
    (void)sp;
    return 0;
#endif
}
