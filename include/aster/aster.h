/*
 * Aster | A S T E R
 * Runtime and host contract | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#ifndef ASTER_ASTER_H
#define ASTER_ASTER_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

#define ASTER_DEFAULT_MEMORY_LIMIT ((size_t)8 * 1024 * 1024)
#define ASTER_STANDARD_MEMORY_LIMIT ((size_t)16 * 1024 * 1024)
#define ASTER_DEFAULT_RESOURCE_LIMIT ((size_t)256 * 1024)
#ifndef ASTER_MAX_FPS
#define ASTER_MAX_FPS 120u
#endif
#ifndef ASTER_DEFAULT_FPS
#define ASTER_DEFAULT_FPS 60u
#endif
#ifndef ASTER_FIXED_JS_FRAMES
/* 0 = follow dynamic FPS; otherwise a compile-time fixed JS rAF tier. */
#define ASTER_FIXED_JS_FRAMES 0u
#endif
typedef struct Aster Aster;
typedef struct AsterResource AsterResource;
typedef enum {
    ASTER_FPS_0   = 0,
    ASTER_FPS_1   = 1,
    ASTER_FPS_5   = 5,
    ASTER_FPS_10  = 10,
    ASTER_FPS_30  = 30,
    ASTER_FPS_60  = 60,
    ASTER_FPS_90  = 90,
    ASTER_FPS_120 = 120,
    ASTER_FPS_MAX = 0xFFFFu /* Resolves to compile-time ASTER_MAX_FPS. */
} AsterFpsTier;
typedef enum {
    ASTER_ACTIVITY_NONE       = 0,
    ASTER_ACTIVITY_INPUT      = 1u << 0,
    ASTER_ACTIVITY_SCROLL     = 1u << 1,
    ASTER_ACTIVITY_CSS_MOTION = 1u << 2,
    ASTER_ACTIVITY_RAF        = 1u << 3,
    ASTER_ACTIVITY_UI_MOTION  = 1u << 4,
    ASTER_ACTIVITY_DIRTY      = 1u << 5,
    ASTER_ACTIVITY_VISIBLE    = 1u << 6
} AsterFrameActivityFlags;
typedef struct {
    uint32_t flags;             /* Bitmask of AsterFrameActivityFlags. */
    uint32_t current_fps;       /* Resolved effective frame rate in Hz. */
    uint32_t js_fps;            /* Resolved effective JS rAF rate in Hz. */
    AsterFpsTier tier;          /* Active configured tier. */
    uint64_t last_pump_ns;      /* Duration of the last aster_pump_for call. */
    uint64_t last_render_ns;    /* Duration of the last view render_changes call. */
    uint64_t last_present_ns;   /* Last host-reported presentation duration. */
    uint64_t last_input_ns;     /* Monotonic timestamp of the last input event. */
    uint64_t frame_count;       /* Total non-empty rendered frames. */
    uint32_t last_dirty_pixels; /* Pixels painted in the last render_changes call. */
} AsterFrameMetrics;
typedef void (*AsterFpsObserver)(Aster *instance, AsterFpsTier tier, uint32_t effective_fps, void *context);
typedef enum {
    ASTER_OK, ASTER_EOF, ASTER_INVALID, ASTER_NOMEM, ASTER_IO,
    ASTER_NOT_FOUND, ASTER_CORRUPT, ASTER_UNSUPPORTED, ASTER_DENIED,
    ASTER_CLOSED, ASTER_BUSY, ASTER_LIMIT, ASTER_CANCELLED, ASTER_TIMEOUT,
    ASTER_NO_DOCUMENT /* Navigation response leaves the current document active. */
} AsterStatus;

typedef enum {
    ASTER_FORM_UNSPECIFIED, ASTER_FORM_DESKTOP, ASTER_FORM_MOBILE, ASTER_FORM_EMBEDDED
} AsterFormFactor;

typedef enum {
    ASTER_SCROLLBAR_OVERLAY = 0,
    ASTER_SCROLLBAR_CLASSIC = 1
} AsterScrollbarMode;

/* Target identity for the User-Agent. All fields are optional.
 * Strings are read only during aster_create. Use printable ASCII excluding
 * the UA delimiters ( ) ; and backslash. */
typedef struct {
    const char *os;
    const char *architecture;
    AsterFormFactor form_factor;
    const char *device_family;
} AsterPlatformIdentity;

/* Web-exposed screen and work area, in logical CSS pixels. color_depth counts
 * RGB bits (no alpha or padding); zero selects the Web default of 24. */
typedef struct {
    int32_t width, height, avail_width, avail_height;
    uint32_t color_depth;
} AsterScreenInfo;

/* Callbacks and context must outlive the instance. File reads may be short;
 * read_at must report the actual byte count. No POSIX/SDL types cross this API. */
/* Semantic lock classes requested by Aster core and owned by the platform.
 * The platform controls lock storage and memory placement (e.g. internal shared
 * SRAM on SMP MCUs rather than non-shareable external PSRAM).
 *
 * Capability & degradation contract:
 *  - ASTER_LOCK_MUTEX: non-recursive blocking mutex; required when
 *    parallel_workers > 1. Holding it may call platform allocators; never used
 *    from ISRs.
 *  - ASTER_LOCK_FAST: optional short critical-section lock (microsecond pure
 *    memory updates; core never allocates, blocks, or invokes callbacks while
 *    holding it). Platforms may map this to an IRQ-safe shared-SRAM spinlock
 *    (RTOS SMP), IRQ/scheduler disable (single-core RTOS), os_unfair_lock
 *    (macOS), or futex mutex (Linux). Returning NULL from create() falls back
 *    to ASTER_LOCK_MUTEX.
 *  - ASTER_LOCK_RW: optional reader-writer lock. If create() returns NULL or
 *    read_lock/read_unlock are NULL, core falls back to ASTER_LOCK_MUTEX or
 *    exclusive lock/unlock. */
typedef enum {
    ASTER_LOCK_MUTEX = 0,
    ASTER_LOCK_FAST  = 1,
    ASTER_LOCK_RW    = 2
} AsterLockKind;

typedef struct {
    void *(*create)(void *context, AsterLockKind kind);
    void  (*destroy)(void *context, void *lock, AsterLockKind kind);
    void  (*lock)(void *context, void *lock, AsterLockKind kind);
    void  (*unlock)(void *context, void *lock, AsterLockKind kind);
    /* Optional non-blocking try-lock; NULL reports unsupported (returns false). */
    bool  (*try_lock)(void *context, void *lock, AsterLockKind kind);
    /* Optional shared reader hooks for ASTER_LOCK_RW; NULL falls back to lock/unlock. */
    void  (*read_lock)(void *context, void *lock);
    void  (*read_unlock)(void *context, void *lock);
} AsterSyncOps;

typedef struct {
    void *context;
    void *(*allocate)(void *context, size_t bytes);
    void (*deallocate)(void *context, void *memory);
    uint64_t (*now_ns)(void *context);
    void (*wake)(void *context);
    AsterStatus (*file_open)(void *context, const char *path,
                             void **file, uint64_t *size);
    AsterStatus (*file_read_at)(void *context, void *file, uint64_t offset,
                                void *buffer, size_t capacity, size_t *read);
    void (*file_close)(void *context, void *file);
    /* Optional wall clock and local UTC offset (minutes west of UTC).
     * Without these callbacks Date uses epoch zero and UTC respectively. */
    int64_t (*wall_time_ms)(void *context);
    int (*timezone_offset_minutes)(void *context, int64_t wall_time_ms);
    /* Optional cryptographically secure random byte provider (uniform, seeded).
     * TLS requires it for every handshake; XML parsing requires 16 random bytes;
     * errors propagate without OS calls or a predictable fallback in core. */
    AsterStatus (*random_bytes)(void *context, void *output, size_t length);
    /* Optional navigator.platform value. Keep the string immutable and alive
     * for the lifetime of the instance. */
    const char *platform_name;
    /* Device pixels per CSS pixel on the platform's primary surface.
     * A window-specific measurement overrides this in AsterViewConfig.
     * Zero preserves the 1:1 default for existing hosts. */
    double device_pixel_ratio;
    AsterPlatformIdentity identity;
    /* Optional host-owned snapshot for this instance's output display. Keep it
     * alive until destruction and update it on the runtime thread. Without a
     * positive screen extent the view acts as a virtual full-screen display. */
    const AsterScreenInfo *screen;
    /* Optional plain-text clipboard writer. Borrowed, NUL-terminated UTF-8;
     * length excludes the terminator. Hosts can reject unrepresentable text. */
    AsterStatus (*clipboard_write_text)(void *context,const char *text,size_t length);
    /* Optional plain-text clipboard reader. Writes UTF-8 bytes into buffer up to
     * capacity and stores the required/actual byte count in *length. Return
     * ASTER_LIMIT with *length set to required size when capacity is too small
     * (core caps paste reads at 64 KiB). NULL disables clipboard paste reads. */
    AsterStatus (*clipboard_read_text)(void *context,char *buffer,size_t capacity,size_t *length);
    /* Optional synchronous fork-join parallel dispatch across host CPU cores.
     * Splits [0, count) across up to parallel_workers participants (worker_id 0 =
     * caller, 1..N-1 = worker threads) and returns only after all slices complete.
     * NULL or parallel_workers <= 1 executes single-threaded on the caller thread. */
    uint32_t parallel_workers;
    void (*parallel_for)(void *context, uint32_t count, uint32_t min_grain,
                         void (*fn)(void *user, uint32_t begin, uint32_t end, uint32_t worker_id),
                         void *user);
    /* Optional zero-copy read-only view for embedded/ROM files. Returned
     * pointer must remain valid until file_close is called on this handle. */
    const void *(*file_map)(void *context, void *file);
    /* Optional read-only file mapping for demand-paged binary bundles (PBT).
     * Platforms without OS mmap leave both hooks NULL. */
    bool (*file_mmap_ro)(void *context, const char *path,
                         const void **base, size_t *size, int *fd, void **handle);
    void (*file_munmap)(void *context, void *handle,
                        const void *base, size_t size, int fd);
    /* Optional platform synchronization primitives. Required when
     * parallel_workers > 1: if create/destroy/lock/unlock are absent (or core
     * lock creation fails), Aster fails closed by clamping effective
     * parallel_workers to 1 rather than running lockless or spinning on PSRAM. */
    AsterSyncOps sync;
} AsterPlatform;

typedef struct {
    bool local_files;
    bool network;
    bool remote_resources;
    bool remote_to_local;
    bool emb;
} AsterPolicy;

typedef struct {
    AsterPlatform platform;
    size_t memory_limit;
    /* Deducted from the heap budget; caller accounts for static/stack RAM.
     * Zero means unmeasured, not proof of zero static/stack usage. */
    size_t reserved_bytes;
    AsterPolicy policy;
    /* Optional explicit frame interval override in ns. Zero derives the interval
     * from fps_tier (default ASTER_FPS_60). Calling aster_set_fps_tier clears this. */
    uint64_t frame_interval_ns;
    /* Active discrete FPS tier (default ASTER_FPS_60). Controlled by host/OS or app. */
    AsterFpsTier fps_tier;
    /* Lock JS requestAnimationFrame to fixed_js_fps instead of following fps_tier.
     * Compile-time ASTER_FIXED_JS_FRAMES > 0 always forces this on. */
    bool fixed_js_frames;
    AsterFpsTier fixed_js_fps;
    /* Permit JS aster.fps.set() to switch tiers (default true). Set false for OS-only policy. */
    bool allow_script_fps_control;
    /* Per-resource default for buffered loading. Zero selects 256 KiB.
     * HTTP transport limits and the instance heap budget still apply. */
    size_t resource_limit_bytes;
    /* Optional preferred BCP 47 language tag for Web content and requests.
     * Keep the string immutable and alive until destruction. NULL selects "en". */
    const char *preferred_language;
    /* Host preferences shared by CSS @media and Window.matchMedia. */
    bool prefers_dark_color_scheme, prefers_reduced_motion;
    /* Disable native page-text selection gestures and document selection ink.
     * Script Selection/Range and text-entry control selections remain available. */
    bool disable_page_text_selection;
    /* Persistent network-file cache. Relative paths use the host working directory.
     * Keep immutable until destroy. NULL or "" disables disk caching. */
    const char *network_cache_directory;
    /* Stack allowance for recursive native HTML pattern compilation, measured
     * from validation entry. Zero selects 64 KiB. Set to available headroom on
     * a dedicated task stack; an executing JS realm enforces its own guard too. */
    size_t pattern_stack_limit_bytes;
    /* Optional full User-Agent override for desktop web compatibility (printable
     * ASCII, up to 255 bytes). NULL preserves the default Aster/<ver> UA. */
    const char *user_agent_override;
    /* Element scroll container scrollbar layout policy.
     * Default ASTER_SCROLLBAR_OVERLAY keeps existing floating overlay tracks
     * with zero layout reservation. ASTER_SCROLLBAR_CLASSIC reserves track and
     * stable gutter space in element scroll containers; viewport stays overlay. */
    AsterScrollbarMode scrollbar_mode;
    /* Classic scrollbar thickness in CSS px for `scrollbar-width: auto`.
     * Zero selects 15 CSS px when scrollbar_mode is ASTER_SCROLLBAR_CLASSIC.
     * Explicit values must be in 1..64. */
    uint8_t classic_scrollbar_width;
} AsterConfig;

typedef struct {
    size_t limit_bytes, reserved_bytes, live_bytes, peak_bytes, live_blocks;
    uint64_t allocation_calls, allocation_failures;
} AsterMemoryStats;

typedef enum {
    ASTER_BUDGET_TIER_CONSTRAINED = 0, /* <= 8 MiB (MCU / minimum budget) */
    ASTER_BUDGET_TIER_STANDARD    = 1, /* > 8 MiB and <= 16 MiB (comparison / embedded tier) */
    ASTER_BUDGET_TIER_DESKTOP     = 2  /* > 16 MiB or SIZE_MAX (desktop / high-RAM tier) */
} AsterBudgetTier;

typedef enum {
    ASTER_FEATURE_DESKTOP        = 1u << 0,
    ASTER_FEATURE_MCU_OPTIMIZE   = 1u << 1,
    ASTER_FEATURE_CAIRO          = 1u << 2,
    ASTER_FEATURE_THORVG         = 1u << 3,
    ASTER_FEATURE_GPU            = 1u << 4,
    ASTER_FEATURE_SVG            = 1u << 5,
    ASTER_FEATURE_XML            = 1u << 6,
    ASTER_FEATURE_NET            = 1u << 7,
    ASTER_FEATURE_HTTP           = 1u << 8,
    ASTER_FEATURE_WEBSOCKET      = 1u << 9,
    ASTER_FEATURE_TLS            = 1u << 10,
    ASTER_FEATURE_WOFF2          = 1u << 11,
    ASTER_FEATURE_WEBP           = 1u << 12,
    ASTER_FEATURE_BACKDROP       = 1u << 13,
    ASTER_FEATURE_SYSTEM_INTL    = 1u << 14,
    ASTER_FEATURE_INDEXED_DB     = 1u << 15,
    ASTER_FEATURE_EMB            = 1u << 16,
    ASTER_FEATURE_INSPECTOR      = 1u << 17,
    ASTER_FEATURE_CMD_CONSOLE    = 1u << 18,
    ASTER_FEATURE_PBT_JIT        = 1u << 19,
    ASTER_FEATURE_HEADLESS_ONLY  = 1u << 20,
    ASTER_FEATURE_IFRAME         = 1u << 21,
    ASTER_FEATURE_ROMAN          = 1u << 22
} AsterBuildFeatureFlags;

typedef struct {
    const char *profile;   /* Normalized ASTER_PROFILE name (e.g. "DESKTOP_FULL", "MCU_MINIMAL"). */
    uint32_t features;     /* Bitmask of AsterBuildFeatureFlags compiled into this binary. */
    uint8_t audio_tier;    /* Compile-time ASTER_AUDIO_SOLUTION (0=NONE..3=FULL). */
    uint8_t video_tier;    /* Compile-time ASTER_VIDEO_SOLUTION (0=NONE..3=FULL). */
    uint16_t max_fps;      /* Compile-time ASTER_MAX_FPS. */
} AsterBuildInfo;

AsterBuildInfo aster_build_info(void);
AsterBudgetTier aster_budget_tier(const Aster *instance);

void aster_config_init(AsterConfig *config);
AsterStatus aster_create(const AsterConfig *config, Aster **instance);
/* Stable until destroy. NULL for a NULL instance. Up to 127 bytes plus NUL. */
const char *aster_user_agent(const Aster *instance);
/* All runtime calls are owner-thread calls. Cross-thread producers must hand
 * work to their host's owner-thread queue before invoking Aster. */
void aster_close(Aster *instance);
/* Cannot destroy inside a callback. close() is allowed there. */
AsterStatus aster_destroy(Aster *instance);
const char *aster_status_string(AsterStatus status);
AsterMemoryStats aster_memory_stats(const Aster *instance);
void *aster_allocate(Aster *instance, size_t bytes);
void *aster_reallocate(Aster *instance, void *memory, size_t bytes);
void aster_free(Aster *instance, void *memory);

/* Instance monotonic clock, also the timestamp domain of queued input. */
uint64_t aster_now_ns(const Aster *instance);

/* Dynamic FPS tier utilities and runtime control (policy owned by host/OS/app). */
uint32_t aster_fps_max(void);
bool aster_fps_tier_valid(AsterFpsTier tier);
uint32_t aster_fps_resolve(AsterFpsTier tier);
uint64_t aster_fps_interval_ns(AsterFpsTier tier);
AsterStatus aster_fps_parse_tier(const char *text, AsterFpsTier *out);
AsterStatus aster_set_fps_tier(Aster *instance, AsterFpsTier tier);
AsterFpsTier aster_get_fps_tier(const Aster *instance);
uint32_t aster_get_fps(const Aster *instance);
uint64_t aster_get_frame_interval_ns(const Aster *instance);
uint32_t aster_get_js_fps(const Aster *instance);
uint64_t aster_get_js_frame_interval_ns(const Aster *instance);
bool aster_is_js_fps_fixed(const Aster *instance);
AsterStatus aster_set_js_fps_fixed(Aster *instance, bool fixed, AsterFpsTier tier);
void aster_set_fps_observer(Aster *instance, AsterFpsObserver observer, void *context);
AsterFrameMetrics aster_frame_metrics(const Aster *instance);
void aster_frame_report_present(Aster *instance, uint64_t present_ns);

typedef void (*AsterTask)(Aster *instance, void *context);
AsterStatus aster_timer_start(Aster *instance, uint64_t delay_ns,
                              uint64_t interval_ns, AsterTask task,
                              void *context, uint64_t *id);
bool aster_timer_cancel(Aster *instance, uint64_t id);
/* Runs at most max_tasks input/timer/frame callbacks or native event dispatches.
 * JS listeners and microtasks share the script execution-time guard.
 * UINT64_MAX next_delay means idle; pending rendering events participate. */
AsterStatus aster_pump(Aster *instance, size_t max_tasks,
                       uint64_t *next_delay_ns);

/* Also limit the time spent starting ordinary tasks in this batch. The current
 * task, microtasks and rendering opportunity run to their usual boundary.
 * Zero admits at most one ordinary task; UINT64_MAX disables the time limit.
 * Ready tasks left behind request an immediate next turn via next_delay_ns. */
AsterStatus aster_pump_for(Aster *instance, size_t max_tasks, uint64_t task_batch_ns,
                           uint64_t *next_delay_ns);

typedef enum {
    ASTER_TURN_COMPLETE, /* All currently due work completed and no incomplete checkpoint remains. */
    ASTER_TURN_YIELDED,  /* Stopped at a safe budget boundary; pending work must be resumed. */
    ASTER_TURN_LIMIT,    /* Hard execution or resource limit exceeded (e.g. execution_limit_ns). */
    ASTER_TURN_CLOSED,   /* Instance is closed. */
    ASTER_TURN_BUSY,     /* Re-entrant call rejected while pumping or inside a callback. */
    ASTER_TURN_ERROR     /* Invalid arguments or runtime failure (inspect report->status). */
} AsterTurnState;

typedef enum {
    ASTER_TURN_PENDING_NONE       = 0,
    ASTER_TURN_PENDING_MICROTASKS = 1u << 0,
    ASTER_TURN_PENDING_TASKS      = 1u << 1,
    ASTER_TURN_PENDING_RENDER     = 1u << 2,
    ASTER_TURN_PENDING_INPUT      = 1u << 3,
    ASTER_TURN_PENDING_IDLE       = 1u << 4
} AsterTurnPendingFlags;

/* Host-selected soft budget for a single aster_pump_turn call.
 * Does not relax or reset AsterScriptConfig.execution_limit_ns; single
 * synchronous JS frames remain indivisible under the existing hard guard. */
typedef struct {
    size_t max_tasks;        /* Required (>= 1). Max ordinary tasks / render callbacks per turn. */
    size_t max_microtasks;   /* Max microtask jobs per turn; 0 disables count-based yielding. */
    uint64_t time_budget_ns; /* Soft turn time budget in ns; 0 or UINT64_MAX disables time yielding. */
    bool prioritize_input;   /* Bounded input priority + fast render handoff (default true via init). */
} AsterTurnBudget;

typedef struct {
    AsterTurnState state;
    AsterStatus status;
    uint32_t pending;        /* Bitmask of AsterTurnPendingFlags. */
    size_t tasks_run;
    size_t microtasks_run;
    size_t inputs_run;
    uint64_t elapsed_ns;
    uint64_t max_input_latency_ns; /* Max enqueue-to-dispatch latency for inputs dispatched this turn. */
    uint64_t next_delay_ns;  /* 0 when yielded/ready; UINT64_MAX when idle. */
    bool had_script_exception; /* Uncaught JS error; distinct from ASTER_TURN_LIMIT hard interrupt. */
} AsterTurnReport;

void aster_turn_budget_init(AsterTurnBudget *budget);
const char *aster_turn_state_string(AsterTurnState state);
/* Opt-in budgeted scheduling turn. May yield at safe top-level boundaries
 * (between microtask jobs, between ordinary tasks, and between render sub-steps)
 * without allowing later tasks or rendering to overtake an incomplete microtask
 * checkpoint. Never reports ASTER_TURN_COMPLETE while ready work remains. */
AsterTurnState aster_pump_turn(Aster *instance, const AsterTurnBudget *budget,
                               AsterTurnReport *report);

/* Mount a directory or .astp/.zip file once. Entry verification is performed;
 * HTML execution is a separate document-layer operation. */
AsterStatus aster_mount(Aster *instance, const char *path);
AsterStatus aster_resource_open(Aster *instance, const char *relative_path,
                                AsterResource **resource);
uint64_t aster_resource_size(const AsterResource *resource);
AsterStatus aster_resource_read(AsterResource *resource, void *buffer,
                                size_t capacity, size_t *read);
/* Native files and ZIP STORE only. A valid seek clears a latched I/O read
 * error, allowing retry; integrity errors and DEFLATE streams are not reset. */
AsterStatus aster_resource_seek(AsterResource *resource, uint64_t offset);
void aster_resource_close(AsterResource *resource);
AsterStatus aster_resource_read_all(Aster *instance, const char *path,
                                    size_t limit, unsigned char **data,
                                    size_t *size);

/* File-level hot-update overlay mounted above directory or .astp/.zip app
 * storage. Overlay buffers live on the host heap so development hot-reload
 * patches never perturb the inspected instance's memory budget. */
typedef struct {
    const char *path;
    size_t size;
    bool deleted;
    uint8_t sha256[32];
} AsterOverlayEntry;
typedef void (*AsterOverlayVisitor)(void *context, const AsterOverlayEntry *entry);
AsterStatus aster_overlay_put(Aster *instance, const char *relative_path,
                              const void *data, size_t size);
/* tombstone=false removes the overlay (reverts to base directory/.astp);
 * tombstone=true hides the underlying file (returns ASTER_NOT_FOUND). */
AsterStatus aster_overlay_delete(Aster *instance, const char *relative_path,
                                 bool tombstone);
void aster_overlay_clear(Aster *instance);
size_t aster_overlay_count(const Aster *instance);
size_t aster_overlay_bytes(const Aster *instance);
AsterStatus aster_overlay_list(const Aster *instance,
                               AsterOverlayVisitor visitor, void *context);
bool aster_network_compiled(void);

#ifdef __cplusplus
}
#endif
#endif
