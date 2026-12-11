/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "internal.h"
#include <limits.h>
#include <math.h>

void aster_config_init(AsterConfig *c)
{
    if (!c) return;
    memset(c, 0, sizeof(*c));
    c->memory_limit = ASTER_DEFAULT_MEMORY_LIMIT;
    c->frame_interval_ns = UINT64_C(16000000);
    c->network_cache_directory = "./aster_cache";
    c->policy = (AsterPolicy){true, true, true, true, true};
}

/* Host supplies the tag; reject malformed subtags before it reaches HTTP. */
static bool language_shape(const char *tag)
{
    unsigned n=0;bool first=true;
    for(;*tag;++tag){
        unsigned c=(unsigned char)*tag;
        if(c=='-'){if(!n)return false;n=0;first=false;continue;}
        if(!((c>='A' && c<='Z') || (c>='a' && c<='z') || (!first && c>='0' && c<='9')) || ++n>8)return false;
    }
    return n!=0;
}

static AsterStatus set_user_agent_override(Aster *a, const char *ua)
{
    size_t len = 0;
    for (const char *p = ua; *p; ++p) {
        unsigned char ch = (unsigned char)*p;
        if (ch < 0x20 || ch > 0x7e) return ASTER_INVALID;
        if (len + 1 >= sizeof(a->user_agent)) return ASTER_LIMIT;
        a->user_agent[len++] = (char)ch;
    }
    if (len == 0) return ASTER_INVALID;
    a->user_agent[len] = '\0';
    return ASTER_OK;
}

static AsterStatus format_user_agent(Aster *a, const AsterPlatformIdentity *id)
{
    static const char product[] = "Aster/" ASTER_RUNTIME_VERSION;
    static const char *const forms[] = {NULL, "Desktop", "Mobile", "Embedded"};
    enum { ASTER_FORMATTED_UA_CAP = 128 };
    if ((unsigned)id->form_factor >= sizeof(forms) / sizeof(forms[0]))
        return ASTER_INVALID;
    const char *fields[] = {id->os, id->architecture, forms[id->form_factor], id->device_family};
    size_t used = sizeof(product) - 1;
    _Static_assert(sizeof(product) <= ASTER_FORMATTED_UA_CAP, "Aster version exceeds UA capacity");
    memcpy(a->user_agent, product, sizeof(product));
    for (size_t i = 0; i < sizeof(fields) / sizeof(fields[0]); i++) {
        const char *field = fields[i];
        if (!field || !*field) continue;
        if (ASTER_FORMATTED_UA_CAP - used < 5) return ASTER_LIMIT;
        const char *separator = used == sizeof(product) - 1 ? " (" : "; ";
        memcpy(a->user_agent + used, separator, 2);
        used += 2;
        for (; *field; field++) {
            unsigned char ch = (unsigned char)*field;
            if (ch < 0x20 || ch > 0x7e || strchr("();\\", ch)) return ASTER_INVALID;
            /* Leave room for the closing parenthesis and terminating NUL. */
            if (ASTER_FORMATTED_UA_CAP - used < 3) return ASTER_LIMIT;
            a->user_agent[used++] = (char)ch;
        }
    }
    if (used != sizeof(product) - 1) a->user_agent[used++] = ')';
    a->user_agent[used] = '\0';
    return ASTER_OK;
}

const char *aster_user_agent(const Aster *a)
{
    return a ? a->user_agent : NULL;
}

AsterStatus aster_create(const AsterConfig *c, Aster **out)
{
    if (!out) return ASTER_INVALID;
    *out = NULL;
    if (!c || !c->platform.allocate || !c->platform.deallocate ||
        !c->platform.now_ns || !c->platform.file_open ||
        !c->platform.file_read_at || !c->platform.file_close ||
        !isfinite(c->platform.device_pixel_ratio) || c->platform.device_pixel_ratio<0 ||
        (c->preferred_language && !language_shape(c->preferred_language)))
        return ASTER_INVALID;
    if (c->reserved_bytes > c->memory_limit ||
        sizeof(Aster) > c->memory_limit - c->reserved_bytes)
        return ASTER_NOMEM;
    Aster *a = c->platform.allocate(c->platform.context, sizeof(*a));
    if (!a) return ASTER_NOMEM;
    memset(a, 0, sizeof(*a));
    AsterStatus status = (c->user_agent_override && *c->user_agent_override)
        ? set_user_agent_override(a, c->user_agent_override)
        : format_user_agent(a, &c->platform.identity);
    if (status != ASTER_OK) {
        c->platform.deallocate(c->platform.context, a);
        return status;
    }
    a->config = *c;
    /* The platform may release the supplied identity/override strings after creation.
     * Preserve the scalar form_factor enum for UI docking and CSS media queries. */
    a->config.platform.identity = (AsterPlatformIdentity){.form_factor = c->platform.identity.form_factor};
    a->config.user_agent_override = NULL;
    if (!a->config.platform.device_pixel_ratio) a->config.platform.device_pixel_ratio=1;
    if (!a->config.preferred_language) a->config.preferred_language="en";
    if (!a->config.resource_limit_bytes) a->config.resource_limit_bytes = ASTER_DEFAULT_RESOURCE_LIMIT;
    a->memory.limit_bytes = c->memory_limit;
    a->memory.reserved_bytes = c->reserved_bytes;
    a->memory.live_bytes = a->memory.peak_bytes = sizeof(*a);
    a->memory.live_blocks = a->memory.allocation_calls = 1;
    a->next_timer_id = 1;
    /* Fail-closed multi-core guard: parallel_workers > 1 requires working
     * platform sync hooks; otherwise clamp to single-threaded execution. */
    if (a->config.platform.parallel_workers > 1u && a->config.platform.parallel_for) {
        if (!aster_sync_ensure_parallel_locks(a)) {
            a->config.platform.parallel_workers = 1u;
        }
    }
    *out = a;
    return ASTER_OK;
}

enum { ASTER_SLAB_CLASSES = 8, ASTER_SLAB_MAX_BYTES = 192, ASTER_SLAB_PAGE_BYTES = 16384 };
static const uint16_t aster_slab_sizes[ASTER_SLAB_CLASSES] = { 16, 32, 48, 64, 80, 96, 128, 192 };

typedef struct AsterSlabPage {
    struct AsterSlabPage *next_all, *prev_all;
    struct AsterSlabPage *next_avail, *prev_avail;
    AsterAllocation *free_list;
    uint16_t live_count, cap;
    uint8_t cls, on_avail;
    max_align_t align_pad;
} AsterSlabPage;

static inline unsigned aster_slab_class(size_t bytes)
{
    if (bytes <= 16) return 0;
    if (bytes <= 32) return 1;
    if (bytes <= 48) return 2;
    if (bytes <= 64) return 3;
    if (bytes <= 80) return 4;
    if (bytes <= 96) return 5;
    if (bytes <= 128) return 6;
    return 7;
}

static inline void aster_slab_avail_push(Aster *a, AsterSlabPage *pg)
{
    if (pg->on_avail) return;
    AsterSlabPage *head = (AsterSlabPage *)a->slab_avail[pg->cls];
    pg->prev_avail = NULL;
    pg->next_avail = head;
    if (head) head->prev_avail = pg;
    a->slab_avail[pg->cls] = pg;
    pg->on_avail = 1;
}

static inline void aster_slab_avail_remove(Aster *a, AsterSlabPage *pg)
{
    if (!pg->on_avail) return;
    if (pg->prev_avail) pg->prev_avail->next_avail = pg->next_avail;
    else a->slab_avail[pg->cls] = pg->next_avail;
    if (pg->next_avail) pg->next_avail->prev_avail = pg->prev_avail;
    pg->prev_avail = pg->next_avail = NULL;
    pg->on_avail = 0;
}

static AsterSlabPage *aster_slab_new_page(Aster *a, unsigned cls, bool *out_oom)
{
    *out_oom = false;
    size_t payload = aster_slab_sizes[cls];
    size_t stride = (sizeof(AsterAllocation) + payload + alignof(max_align_t) - 1u) & ~(alignof(max_align_t) - 1u);
    size_t count = (ASTER_SLAB_PAGE_BYTES - sizeof(AsterSlabPage)) / stride;
    if (count < 8) count = 8;
    size_t page_bytes = sizeof(AsterSlabPage) + count * stride;
    size_t available = a->memory.limit_bytes - a->memory.reserved_bytes - a->memory.live_bytes;
    if (a->memory.limit_bytes != SIZE_MAX && page_bytes * 4u > available)
        return NULL;
    AsterSlabPage *pg = a->config.platform.allocate(a->config.platform.context, page_bytes);
    if (!pg) { *out_oom = true; return NULL; }
    pg->prev_all = NULL;
    pg->next_all = (AsterSlabPage *)a->slab_all;
    if (a->slab_all) ((AsterSlabPage *)a->slab_all)->prev_all = pg;
    a->slab_all = pg;
    pg->next_avail = pg->prev_avail = NULL;
    pg->live_count = 0;
    pg->cap = (uint16_t)count;
    pg->cls = (uint8_t)cls;
    pg->on_avail = 0;

    unsigned char *base = (unsigned char *)(pg + 1);
    AsterAllocation *head = NULL;
    for (size_t i = count; i-- > 0; ) {
        AsterAllocation *slot = (AsterAllocation *)(base + i * stride);
        slot->data.prev = (AsterAllocation *)pg;
        slot->data.next = head;
        head = slot;
    }
    pg->free_list = head;
    aster_slab_avail_push(a, pg);
    return pg;
}

uint32_t aster_parallel_workers(const Aster *a)
{
    if (!a || !a->config.platform.parallel_for || a->config.platform.parallel_workers <= 1u ||
        !aster_sync_available(a))
        return 1u;
    return a->config.platform.parallel_workers;
}

void aster_parallel_for(Aster *a, uint32_t count, uint32_t min_grain,
                        void (*fn)(void *user, uint32_t begin, uint32_t end, uint32_t worker_id),
                        void *user)
{
    if (!count || !fn) return;
    if (!a || !a->config.platform.parallel_for || a->config.platform.parallel_workers <= 1u ||
        count <= min_grain || __atomic_load_n(&a->parallel_depth, __ATOMIC_ACQUIRE) > 0u ||
        !aster_sync_ensure_parallel_locks(a)) {
        fn(user, 0u, count, 0u);
        return;
    }
    __atomic_store_n(&a->parallel_depth, 1u, __ATOMIC_RELEASE);
    a->config.platform.parallel_for(a->config.platform.context, count, min_grain, fn, user);
    __atomic_store_n(&a->parallel_depth, 0u, __ATOMIC_RELEASE);
}

void *aster_allocate(Aster *a, size_t bytes)
{
    return aster_allocate_tagged(a, bytes, NULL);
}

void *aster_allocate_tagged(Aster *a, size_t bytes, void *tag)
{
    if (!a || a->closed) return NULL;
    if (!bytes) bytes = 1;
    bool locked = a->parallel_depth > 0u;
    if (locked) aster_lock_acquire(a, &a->alloc_lock);
    a->memory.allocation_calls++;
    size_t available = a->memory.limit_bytes - a->memory.reserved_bytes - a->memory.live_bytes;
    if(!locked && bytes<=SIZE_MAX-sizeof(AsterAllocation) && bytes+sizeof(AsterAllocation)>available && a->view_trim){
        a->view_trim(a->view);
        available=a->memory.limit_bytes-a->memory.reserved_bytes-a->memory.live_bytes;
    }
    if (bytes > SIZE_MAX - sizeof(AsterAllocation) ||
        bytes + sizeof(AsterAllocation) > available) {
        a->memory.allocation_failures++;
        if (locked) aster_lock_release(a, &a->alloc_lock);
        return NULL;
    }
    /* Only pool small objects when the platform allocator is stateless
     * (context == NULL). Stateful embedder allocators may track per-call
     * live bytes or inject per-allocation failures. */
    if (!tag && !a->config.platform.context && bytes <= ASTER_SLAB_MAX_BYTES) {
        unsigned cls = aster_slab_class(bytes);
        AsterSlabPage *pg = (AsterSlabPage *)a->slab_avail[cls];
        if (!pg) {
            bool oom = false;
            pg = aster_slab_new_page(a, cls, &oom);
            if (oom) {
                a->memory.allocation_failures++;
                if (locked) aster_lock_release(a, &a->alloc_lock);
                return NULL;
            }
        }
        if (pg && pg->free_list) {
            AsterAllocation *p = pg->free_list;
            pg->free_list = p->data.next;
            if (!pg->free_list) aster_slab_avail_remove(a, pg);
            pg->live_count++;
            p->data.size = bytes;
            p->data.owner = a;
            p->data.tag = (void *)(uintptr_t)(cls + 1u);
            p->data.prev = (AsterAllocation *)pg;
            p->data.next = NULL;
            a->memory.live_bytes += sizeof(*p) + bytes;
            a->memory.live_blocks++;
            if (a->memory.live_bytes > a->memory.peak_bytes)
                a->memory.peak_bytes = a->memory.live_bytes;
            if (locked) aster_lock_release(a, &a->alloc_lock);
            return p + 1;
        }
    }
    AsterAllocation *p = a->config.platform.allocate(a->config.platform.context,
                                                     sizeof(*p) + bytes);
    if (!p) {
        a->memory.allocation_failures++;
        if (locked) aster_lock_release(a, &a->alloc_lock);
        return NULL;
    }
    p->data.size = bytes;
    p->data.owner = a;
    p->data.tag = tag;
    p->data.prev = NULL;
    p->data.next = a->allocations;
    if (a->allocations) a->allocations->data.prev = p;
    a->allocations = p;
    a->memory.live_bytes += sizeof(*p) + bytes;
    a->memory.live_blocks++;
    if (a->memory.live_bytes > a->memory.peak_bytes)
        a->memory.peak_bytes = a->memory.live_bytes;
    if (locked) aster_lock_release(a, &a->alloc_lock);
    return p + 1;
}

void aster_free(Aster *a, void *memory)
{
    if (!a || !memory) return;
    bool locked = a->parallel_depth > 0u;
    if (locked) aster_lock_acquire(a, &a->alloc_lock);
    AsterAllocation *p = (AsterAllocation *)memory - 1;
    uintptr_t stag = (uintptr_t)p->data.tag;
    if (stag >= 1u && stag <= ASTER_SLAB_CLASSES) {
        AsterSlabPage *pg = (AsterSlabPage *)p->data.prev;
        a->memory.live_bytes -= sizeof(*p) + p->data.size;
        a->memory.live_blocks--;
        p->data.next = pg->free_list;
        pg->free_list = p;
        if (--pg->live_count == 0) {
            aster_slab_avail_remove(a, pg);
            if (pg->prev_all) pg->prev_all->next_all = pg->next_all;
            else a->slab_all = pg->next_all;
            if (pg->next_all) pg->next_all->prev_all = pg->prev_all;
            a->config.platform.deallocate(a->config.platform.context, pg);
        } else if (!pg->on_avail) {
            aster_slab_avail_push(a, pg);
        }
        if (locked) aster_lock_release(a, &a->alloc_lock);
        return;
    }
    if (p->data.prev) p->data.prev->data.next = p->data.next;
    else a->allocations = p->data.next;
    if (p->data.next) p->data.next->data.prev = p->data.prev;
    a->memory.live_bytes -= sizeof(*p) + p->data.size;
    a->memory.live_blocks--;
    a->config.platform.deallocate(a->config.platform.context, p);
    if (locked) aster_lock_release(a, &a->alloc_lock);
}

void *aster_reallocate(Aster *a, void *memory, size_t bytes)
{
    if (!memory) return bytes ? aster_allocate(a, bytes) : NULL;
    if (!bytes) { aster_free(a, memory); return NULL; }
    if (!a || a->closed) return NULL;
    AsterAllocation *p = (AsterAllocation *)memory - 1;
    if (bytes <= p->data.size) return memory;
    uintptr_t stag = (uintptr_t)p->data.tag;
    if (stag >= 1u && stag <= ASTER_SLAB_CLASSES) {
        size_t cap = aster_slab_sizes[stag - 1u];
        if (bytes <= cap) {
            bool locked = a->parallel_depth > 0u;
            if (locked) aster_lock_acquire(a, &a->alloc_lock);
            size_t delta = bytes - p->data.size;
            size_t available = a->memory.limit_bytes - a->memory.reserved_bytes - a->memory.live_bytes;
            if (!locked && delta > available && a->view_trim) {
                a->view_trim(a->view);
                available = a->memory.limit_bytes - a->memory.reserved_bytes - a->memory.live_bytes;
            }
            if (delta > available) {
                a->memory.allocation_failures++;
                if (locked) aster_lock_release(a, &a->alloc_lock);
                return NULL;
            }
            p->data.size = bytes;
            a->memory.live_bytes += delta;
            if (a->memory.live_bytes > a->memory.peak_bytes)
                a->memory.peak_bytes = a->memory.live_bytes;
            if (locked) aster_lock_release(a, &a->alloc_lock);
            return memory;
        }
        void *next = aster_allocate_tagged(a, bytes, NULL);
        if (!next) return NULL;
        memcpy(next, memory, p->data.size);
        aster_free(a, memory);
        return next;
    }
    /* Both blocks coexist during growth: charge the actual transient peak. */
    void *next = aster_allocate_tagged(a, bytes, p->data.tag);
    if (!next) return NULL;
    memcpy(next, memory, p->data.size);
    aster_free(a, memory);
    return next;
}

void aster_free_tagged(Aster *a, void *tag)
{
    if (!a || !tag) return;
    AsterAllocation *p = a->allocations;
    while (p) {
        AsterAllocation *next = p->data.next;
        if (p->data.tag == tag) aster_free(a, p + 1);
        p = next;
    }
}

AsterMemoryStats aster_memory_stats(const Aster *a)
{
    return a ? a->memory : (AsterMemoryStats){0};
}

void aster_close(Aster *a)
{
    if (!a || a->shutdown_complete) return;
    a->closed = true;
    /* A JS/native callback may request close while its C frames still hold
     * document and resource pointers. The outer pump/destroy completes it. */
    if (a->callback_depth || a->pumping) return;
    a->shutdown_complete=true;
    aster_deferred_shutdown(a);
    aster_input_shutdown(a);
    while (a->timers) {
        AsterTimer *t = a->timers;
        a->timers = t->next;
        aster_free(a, t);
    }
    if (a->executing_timer) a->executing_timer->cancelled = true;
    if (a->script_close) a->script_close(a->script);
    if (a->storage_close) a->storage_close(a);
    if (a->network_close) a->network_close(a->network);
    if (a->media_close) a->media_close(a->media);
    if (a->emb_close) a->emb_close(a->emb);
    if (a->documents_close) a->documents_close(a);
    resource_loads_shutdown(a);
    if (a->canvases_close) a->canvases_close(a);
    if (a->graphics_close) a->graphics_close(a);
    if (a->text_close) a->text_close(a->text);
    aster_resources_shutdown(a);
    aster_app_shutdown(a);
    if (a->pbt_close) a->pbt_close(a);
}

AsterStatus aster_destroy(Aster *a)
{
    if (!a) return ASTER_OK;
    if (a->pumping || a->callback_depth) return ASTER_BUSY;
    aster_close(a);
    while (a->allocations) aster_free(a, a->allocations + 1);
    AsterPlatform p = a->config.platform;
    AsterSlabPage *sp = (AsterSlabPage *)a->slab_all;
    while (sp) {
        AsterSlabPage *next = sp->next_all;
        p.deallocate(p.context, sp);
        sp = next;
    }
    aster_sync_shutdown(a);
    p.deallocate(p.context, a);
    return ASTER_OK;
}

const char *aster_status_string(AsterStatus status)
{
    static const char *const names[] = {
        "ok", "eof", "invalid argument", "out of memory", "I/O error",
        "not found", "corrupt resource", "unsupported", "denied",
        "closed", "busy", "limit exceeded", "cancelled", "timed out", "no document"
    };
    return (unsigned)status < sizeof(names)/sizeof(names[0]) ? names[status] : "unknown";
}

bool aster_network_compiled(void) { return NET_ENABLE != 0; }
bool aster_http_compiled(void) { return NET_ENABLE && HTTP_ENABLE; }
bool aster_websocket_compiled(void) { return NET_ENABLE && WEBSOCKET_ENABLE; }
bool aster_tls_compiled(void) { return NET_ENABLE && TLS_ENABLE; }
#if !EMB_ENABLE
bool aster_emb_domain_compiled(uint32_t domain) { (void)domain; return false; }
#endif
bool aster_emb_compiled(void) { return EMB_ENABLE != 0; }
void aster_wake(Aster *a)
{
    if(!a->config.platform.wake)return;
    ++a->callback_depth;
    a->config.platform.wake(a->config.platform.context);
    --a->callback_depth;
}

int64_t aster_qjs_wall_time(void *opaque)
{
    Aster *a=opaque;
    return a && a->config.platform.wall_time_ms ? a->config.platform.wall_time_ms(a->config.platform.context) : 0;
}
int aster_qjs_timezone(void *opaque,int64_t ms)
{
    Aster *a=opaque;
    return a && a->config.platform.timezone_offset_minutes ? a->config.platform.timezone_offset_minutes(a->config.platform.context,ms) : 0;
}
uint64_t aster_qjs_seed(void *opaque)
{
    Aster *a=opaque;
    return a ? a->config.platform.now_ns(a->config.platform.context) ^ (uint64_t)aster_qjs_wall_time(a) : 1;
}
