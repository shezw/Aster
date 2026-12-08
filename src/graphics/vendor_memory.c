/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "vendor_memory.h"
#include "internal.h"
static _Thread_local AsterVendorScope *active;
AsterVendorScope *aster_vendor_enter(AsterVendorScope *scope)
{
    AsterVendorScope *previous = active;
    active = scope;
    return previous;
}
void aster_vendor_leave(AsterVendorScope *previous) { active = previous; }
void *aster_vendor_malloc(size_t bytes)
{
    if (!active) return NULL;
    void *p = aster_allocate_tagged(active->owner, bytes, active->tag);
    if (!p) active->failed = true;
    return p;
}
void *aster_vendor_calloc(size_t count, size_t bytes)
{
    if (bytes && count > SIZE_MAX / bytes) {
        if (active) active->failed = true;
        return NULL;
    }
    void *p = aster_vendor_malloc(count * bytes);
    if (p) memset(p, 0, count * bytes);
    return p;
}
void *aster_vendor_realloc(void *memory, size_t bytes)
{
    if (!memory) return aster_vendor_malloc(bytes);
    AsterAllocation *p = (AsterAllocation *)memory - 1;
    void *next = aster_reallocate(p->data.owner, memory, bytes);
    if (!next && bytes && active) active->failed = true;
    return next;
}
void aster_vendor_free(void *memory)
{
    if (memory) aster_free(((AsterAllocation *)memory - 1)->data.owner, memory);
}
char *aster_vendor_strndup(const char *text, size_t limit)
{
    size_t n = 0;
    while (n < limit && text[n]) ++n;
    if (n == SIZE_MAX) return NULL;
    char *copy = aster_vendor_malloc(n + 1);
    if (copy) { memcpy(copy, text, n); copy[n] = 0; }
    return copy;
}
char *aster_vendor_strdup(const char *text) { return aster_vendor_strndup(text, strlen(text)); }
void *aster_vendor_lock_acquire(void)
{
    Aster *a = active ? active->owner : NULL;
    if (!a || !__atomic_load_n(&a->parallel_depth, __ATOMIC_ACQUIRE) || !a->vendor_lock.handle)
        return NULL;
    aster_lock_acquire(a, &a->vendor_lock);
    return a;
}
void aster_vendor_lock_release(void *token)
{
    if (!token) return;
    Aster *a = (Aster *)token;
    aster_lock_release(a, &a->vendor_lock);
}
