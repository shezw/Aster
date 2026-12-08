/* Aster | A S T E R | Platform-delegated lock wrapper with capability fallback | 2026-12-08
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "internal.h"
#include <string.h>

bool aster_sync_available(const Aster *a)
{
    if (!a) return false;
    const AsterSyncOps *s = &a->config.platform.sync;
    return s->create && s->destroy && s->lock && s->unlock;
}

bool aster_sync_has_try_lock(const Aster *a)
{
    return aster_sync_available(a) && a->config.platform.sync.try_lock != NULL;
}

bool aster_lock_init(Aster *a, AsterLock *lock, AsterLockKind kind)
{
    if (!lock) return false;
    memset(lock, 0, sizeof(*lock));
    lock->requested = kind;
    lock->effective = kind;
    if (!aster_sync_available(a)) return false;

    const AsterSyncOps *s = &a->config.platform.sync;
    void *ctx = a->config.platform.context;
    void *h = s->create(ctx, kind);
    if (h) {
        lock->handle = h;
        lock->effective = kind;
        lock->rw_native = (kind == ASTER_LOCK_RW && s->read_lock && s->read_unlock);
        return true;
    }
    /* Automatic capability degradation: unsupported FAST or RW falls back to MUTEX. */
    if (kind != ASTER_LOCK_MUTEX) {
        h = s->create(ctx, ASTER_LOCK_MUTEX);
        if (h) {
            lock->handle = h;
            lock->effective = ASTER_LOCK_MUTEX;
            lock->rw_native = false;
            return true;
        }
    }
    return false;
}

void aster_lock_destroy(Aster *a, AsterLock *lock)
{
    if (!lock || !lock->handle) return;
    if (a && a->config.platform.sync.destroy) {
        a->config.platform.sync.destroy(a->config.platform.context,
                                        lock->handle, lock->effective);
    }
    memset(lock, 0, sizeof(*lock));
}

void aster_lock_acquire(Aster *a, AsterLock *lock)
{
    if (!a || !lock || !lock->handle) return;
    a->config.platform.sync.lock(a->config.platform.context,
                                 lock->handle, lock->effective);
}

void aster_lock_release(Aster *a, AsterLock *lock)
{
    if (!a || !lock || !lock->handle) return;
    a->config.platform.sync.unlock(a->config.platform.context,
                                   lock->handle, lock->effective);
}

bool aster_lock_try_acquire(Aster *a, AsterLock *lock)
{
    if (!a || !lock || !lock->handle) return false;
    if (!a->config.platform.sync.try_lock) return false;
    return a->config.platform.sync.try_lock(a->config.platform.context,
                                            lock->handle, lock->effective);
}

void aster_lock_read_acquire(Aster *a, AsterLock *lock)
{
    if (!a || !lock || !lock->handle) return;
    if (lock->rw_native) {
        a->config.platform.sync.read_lock(a->config.platform.context, lock->handle);
    } else {
        a->config.platform.sync.lock(a->config.platform.context,
                                     lock->handle, lock->effective);
    }
}

void aster_lock_read_release(Aster *a, AsterLock *lock)
{
    if (!a || !lock || !lock->handle) return;
    if (lock->rw_native) {
        a->config.platform.sync.read_unlock(a->config.platform.context, lock->handle);
    } else {
        a->config.platform.sync.unlock(a->config.platform.context,
                                       lock->handle, lock->effective);
    }
}

bool aster_sync_ensure_parallel_locks(Aster *a)
{
    if (!a) return false;
    if (a->alloc_lock.handle && a->vendor_lock.handle) return true;
    if (!aster_sync_available(a)) return false;

    /* Both core locks span platform.allocate() calls (alloc_lock directly;
     * vendor_lock around ThorVG container growth), so they must be blocking
     * MUTEX locks, never IRQ-disabling FAST spinlocks. */
    if (!a->alloc_lock.handle && !aster_lock_init(a, &a->alloc_lock, ASTER_LOCK_MUTEX)) {
        return false;
    }
    if (!a->vendor_lock.handle && !aster_lock_init(a, &a->vendor_lock, ASTER_LOCK_MUTEX)) {
        aster_lock_destroy(a, &a->alloc_lock);
        return false;
    }
    return true;
}

void aster_sync_shutdown(Aster *a)
{
    if (!a) return;
    aster_lock_destroy(a, &a->vendor_lock);
    aster_lock_destroy(a, &a->alloc_lock);
}
