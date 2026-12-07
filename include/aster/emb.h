/*
 * Aster | A S T E R
 * Standardized Embedded Capability Bridge (aster.emb) | 2026-12-06
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#ifndef ASTER_EMB_H
#define ASTER_EMB_H

#include "aster/aster.h"
#include "aster/ring.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct AsterEmbHandle AsterEmbHandle;

typedef enum {
    ASTER_EMB_OK = 0,
    ASTER_EMB_ERR_INVALID_ARG,
    ASTER_EMB_ERR_UNSUPPORTED,
    ASTER_EMB_ERR_DENIED,
    ASTER_EMB_ERR_NOT_FOUND,
    ASTER_EMB_ERR_BUSY,
    ASTER_EMB_ERR_TIMEOUT,
    ASTER_EMB_ERR_IO,
    ASTER_EMB_ERR_PIN_CONFLICT,
    ASTER_EMB_ERR_DISCONNECTED,
    ASTER_EMB_ERR_CANCELLED,
    ASTER_EMB_ERR_OUT_OF_MEMORY,
    ASTER_EMB_ERR_CLOSED,
    ASTER_EMB_ERR_LIMIT,
    ASTER_EMB_ERR_INTERNAL
} AsterEmbErrorCode;

typedef struct {
    AsterEmbErrorCode code;
    int32_t native_code;
    char message[128];
} AsterEmbError;

typedef enum {
    ASTER_EMB_DOMAIN_BLE = 0,
    ASTER_EMB_DOMAIN_BT,
    ASTER_EMB_DOMAIN_WLAN,
    ASTER_EMB_DOMAIN_UART,
    ASTER_EMB_DOMAIN_I2C,
    ASTER_EMB_DOMAIN_SPI,
    ASTER_EMB_DOMAIN_GPIO,
    ASTER_EMB_DOMAIN_PWM,
    ASTER_EMB_DOMAIN_ADC,
    ASTER_EMB_DOMAIN_KV,
    ASTER_EMB_DOMAIN_STORAGE,
    ASTER_EMB_DOMAIN_DISPLAY,
    ASTER_EMB_DOMAIN_INPUT,
    ASTER_EMB_DOMAIN_POWER,
    ASTER_EMB_DOMAIN_IMU,
    ASTER_EMB_DOMAIN_CUSTOM,
    ASTER_EMB_DOMAIN_COUNT
} AsterEmbDomain;

typedef enum {
    ASTER_EMB_VAL_NULL = 0,
    ASTER_EMB_VAL_BOOL,
    ASTER_EMB_VAL_INT64,
    ASTER_EMB_VAL_UINT64,
    ASTER_EMB_VAL_DOUBLE,
    ASTER_EMB_VAL_STRING,
    ASTER_EMB_VAL_BYTES,
    ASTER_EMB_VAL_ARRAY,
    ASTER_EMB_VAL_OBJECT,
    ASTER_EMB_VAL_RING
} AsterEmbValueType;

typedef struct AsterEmbValue AsterEmbValue;
typedef struct AsterEmbField AsterEmbField;

struct AsterEmbValue {
    AsterEmbValueType type;
    union {
        bool b;
        int64_t i64;
        uint64_t u64;
        double f64;
        struct { const char *data; size_t len; } str;
        struct { const uint8_t *data; size_t len; } bytes;
        struct { AsterEmbValue *items; size_t count; } arr;
        struct { AsterEmbField *fields; size_t count; } obj;
        uint64_t ring_id;
    } as;
};

struct AsterEmbField {
    const char *key;
    AsterEmbValue value;
};

typedef struct {
    size_t max_providers;
    size_t max_handles;
    size_t max_pending_requests;
    size_t max_subscriptions;
    size_t max_rings;
    size_t max_ring_bytes;
    size_t max_event_queue;
} AsterEmbLimits;

typedef struct {
    const char *name;
    AsterEmbDomain domain;
    const char *custom_namespace;
    bool is_default;
    const char *capabilities_json;
    uint64_t registration_id;
} AsterEmbInfo;

typedef struct {
    size_t providers;
    size_t active_handles;
    size_t pending_requests;
    size_t active_subscriptions;
    size_t active_rings;
    size_t ring_bytes;
    uint64_t calls_total;
    uint64_t calls_failed;
    uint64_t calls_cancelled;
    uint64_t events_emitted;
    uint64_t events_dropped;
} AsterEmbStats;

typedef void (*AsterEmbCompletion)(Aster *instance, uint64_t request_id,
                                   const AsterEmbError *error,
                                   const AsterEmbValue *result,
                                   void *context);

typedef void (*AsterEmbEventCallback)(Aster *instance, uint64_t subscription_id,
                                      const char *event_name,
                                      const AsterEmbValue *payload,
                                      void *context);

typedef void (*AsterEmbRingWatermark)(Aster *instance, uint64_t ring_id,
                                      const AsterRingStats *stats,
                                      void *context);

typedef struct {
    AsterStatus (*open)(void *provider_ctx, Aster *instance, AsterEmbHandle *handle,
                        AsterEmbError *out_err);
    void (*close)(void *provider_ctx, Aster *instance, AsterEmbHandle *handle);
    /* Optional fast synchronous method execution. If result contains allocated
     * strings/bytes/arrays/objects, allocate via aster_allocate() and set
     * *out_owned = true so Aster frees them after delivery, OR leave borrowed
     * static/stack data when called synchronously and Aster clones as needed. */
    AsterStatus (*call_sync)(void *provider_ctx, AsterEmbHandle *handle,
                             const char *method, const AsterEmbValue *args,
                             AsterEmbValue *out_result, AsterEmbError *out_err);
    /* Asynchronous method entry. Return ASTER_OK if accepted (driver calls
     * aster_emb_complete() either later or immediately before returning).
     * Return ASTER_UNSUPPORTED to let core fall back to call_sync. */
    AsterStatus (*call_async)(void *provider_ctx, AsterEmbHandle *handle,
                              uint64_t request_id, const char *method,
                              const AsterEmbValue *args, AsterEmbError *out_err);
    void (*cancel)(void *provider_ctx, AsterEmbHandle *handle, uint64_t request_id);
    AsterStatus (*subscribe)(void *provider_ctx, AsterEmbHandle *handle,
                             uint64_t sub_id, const char *event_name,
                             const AsterEmbValue *filter, AsterEmbError *out_err);
    void (*unsubscribe)(void *provider_ctx, AsterEmbHandle *handle, uint64_t sub_id);
    /* Ring source lifecycle: Aster creates & budgets the ring before calling
     * ring_open. Driver feeds aster_ring_write(ring, ...) from DMA/ISR/task.
     * Driver MUST stop writing before returning from ring_close. */
    AsterStatus (*ring_open)(void *provider_ctx, AsterEmbHandle *handle,
                             const char *source_name, AsterRing *ring,
                             const AsterEmbValue *opts, AsterEmbError *out_err);
    void (*ring_close)(void *provider_ctx, AsterEmbHandle *handle, AsterRing *ring);
    void (*destroy)(void *provider_ctx, Aster *instance);
} AsterEmbProviderOps;

typedef struct {
    const char *name;
    AsterEmbDomain domain;
    const char *custom_namespace; /* Required when domain == ASTER_EMB_DOMAIN_CUSTOM */
    bool is_default;
    const char *capabilities_json;
    AsterEmbProviderOps ops;
    void *context;
} AsterEmbProvider;

/* --- Feature & domain queries --- */
bool aster_emb_compiled(void);
bool aster_emb_domain_compiled(AsterEmbDomain domain);
const char *aster_emb_domain_name(AsterEmbDomain domain);
bool aster_emb_domain_from_name(const char *name, AsterEmbDomain *out);

/* --- Error helpers --- */
const char *aster_emb_error_code_string(AsterEmbErrorCode code);
AsterEmbErrorCode aster_emb_error_from_status(AsterStatus status);
void aster_emb_error_clear(AsterEmbError *err);
void aster_emb_error_set(AsterEmbError *err, AsterEmbErrorCode code,
                         int32_t native_code, const char *message);

/* --- Value construction, deep clone/free (budgeted), and lookup helpers --- */
AsterEmbValue aster_emb_val_null(void);
AsterEmbValue aster_emb_val_bool(bool v);
AsterEmbValue aster_emb_val_i64(int64_t v);
AsterEmbValue aster_emb_val_u64(uint64_t v);
AsterEmbValue aster_emb_val_f64(double v);
AsterEmbValue aster_emb_val_str(const char *s);
AsterEmbValue aster_emb_val_strn(const char *s, size_t len);
AsterEmbValue aster_emb_val_bytes(const void *data, size_t len);
AsterEmbValue aster_emb_val_array(AsterEmbValue *items, size_t count);
AsterEmbValue aster_emb_val_object(AsterEmbField *fields, size_t count);
AsterEmbValue aster_emb_val_ring(uint64_t ring_id);

AsterStatus aster_emb_value_clone(Aster *instance, const AsterEmbValue *src,
                                  AsterEmbValue *dst);
void aster_emb_value_free(Aster *instance, AsterEmbValue *val);

const AsterEmbValue *aster_emb_obj_get(const AsterEmbValue *obj, const char *key);
bool aster_emb_obj_get_bool(const AsterEmbValue *obj, const char *key, bool *out);
bool aster_emb_obj_get_i64(const AsterEmbValue *obj, const char *key, int64_t *out);
bool aster_emb_obj_get_u64(const AsterEmbValue *obj, const char *key, uint64_t *out);
bool aster_emb_obj_get_f64(const AsterEmbValue *obj, const char *key, double *out);
bool aster_emb_obj_get_str(const AsterEmbValue *obj, const char *key,
                           const char **out, size_t *out_len);
bool aster_emb_obj_get_bytes(const AsterEmbValue *obj, const char *key,
                             const uint8_t **out, size_t *out_len);

/* --- System configuration & provider registry --- */
void aster_emb_limits_init(AsterEmbLimits *limits);
AsterStatus aster_emb_configure(Aster *instance, const AsterEmbLimits *limits);
AsterStatus aster_emb_register(Aster *instance, const AsterEmbProvider *provider,
                               uint64_t *out_reg_id);
AsterStatus aster_emb_register_custom(Aster *instance, const char *namespace_name,
                                      const AsterEmbProvider *provider,
                                      uint64_t *out_reg_id);
AsterStatus aster_emb_unregister(Aster *instance, const char *name);

size_t aster_emb_count(const Aster *instance);
AsterStatus aster_emb_info(const Aster *instance, size_t index, AsterEmbInfo *out);
AsterStatus aster_emb_find_default(const Aster *instance, AsterEmbDomain domain,
                                   AsterEmbInfo *out);

/* --- Handle lifecycle --- */
AsterStatus aster_emb_open(Aster *instance, const char *name, AsterEmbHandle **out);
AsterStatus aster_emb_open_domain(Aster *instance, AsterEmbDomain domain,
                                  AsterEmbHandle **out);
AsterStatus aster_emb_open_custom(Aster *instance, const char *namespace_name,
                                  AsterEmbHandle **out);
AsterStatus aster_emb_close(AsterEmbHandle *handle);
AsterStatus aster_emb_handle_info(const AsterEmbHandle *handle, AsterEmbInfo *out);
void *aster_emb_handle_context(const AsterEmbHandle *handle);
void aster_emb_handle_set_context(AsterEmbHandle *handle, void *user_ctx);
Aster *aster_emb_handle_owner(const AsterEmbHandle *handle);

/* --- Provider state snapshots --- */
AsterStatus aster_emb_publish_state(Aster *instance, uint64_t reg_id,
                                    const AsterEmbValue *state);
AsterStatus aster_emb_get_state(const AsterEmbHandle *handle,
                                AsterEmbValue *out_borrowed);

/* --- Method calls (sync & async) --- */
bool aster_emb_is_sync_only(const AsterEmbHandle *handle);
AsterStatus aster_emb_call_sync_borrowed(AsterEmbHandle *handle, const char *method,
                                         const AsterEmbValue *args,
                                         AsterEmbValue *out_borrowed,
                                         AsterEmbError *out_err);
AsterStatus aster_emb_call_sync(AsterEmbHandle *handle, const char *method,
                                const AsterEmbValue *args,
                                AsterEmbValue *out_result,
                                AsterEmbError *out_err);
AsterStatus aster_emb_call(AsterEmbHandle *handle, const char *method,
                           const AsterEmbValue *args,
                           AsterEmbCompletion callback, void *context,
                           uint64_t *out_request_id);
bool aster_emb_cancel(Aster *instance, uint64_t request_id);
void aster_emb_forget_request(Aster *instance, uint64_t request_id);
AsterStatus aster_emb_complete(Aster *instance, uint64_t request_id,
                               const AsterEmbError *error,
                               const AsterEmbValue *result);

/* --- Subscriptions & events --- */
AsterStatus aster_emb_subscribe(AsterEmbHandle *handle, const char *event_name,
                                const AsterEmbValue *filter,
                                AsterEmbEventCallback callback, void *context,
                                uint64_t *out_sub_id);
bool aster_emb_unsubscribe(Aster *instance, uint64_t sub_id);
/* Emits event to all active subscriptions on reg_id matching event_name (or "*"). */
AsterStatus aster_emb_emit(Aster *instance, uint64_t reg_id,
                           const char *event_name, const AsterEmbValue *payload);
/* Emits event to a single specific subscription. */
AsterStatus aster_emb_emit_sub(Aster *instance, uint64_t sub_id,
                               const char *event_name, const AsterEmbValue *payload);

/* --- Ring channels --- */
AsterStatus aster_emb_ring_open(AsterEmbHandle *handle, const char *source_name,
                                const AsterRingConfig *config,
                                const AsterEmbValue *opts,
                                AsterEmbRingWatermark on_watermark, void *context,
                                uint64_t *out_ring_id, AsterRing **out_ring,
                                AsterEmbError *out_err);
AsterRing *aster_emb_ring_get(Aster *instance, uint64_t ring_id);
AsterStatus aster_emb_ring_close(Aster *instance, uint64_t ring_id);

/* --- Stats --- */
AsterEmbStats aster_emb_stats(const Aster *instance);

#ifdef __cplusplus
}
#endif

#endif /* ASTER_EMB_H */
