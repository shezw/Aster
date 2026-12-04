/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_DEVICE_H
#define ASTER_DEVICE_H
#include "device_methods.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Portable configuration words. Drivers reject unavailable hardware modes. */
enum {
    ASTER_GPIO_INPUT = 0, ASTER_GPIO_OUTPUT = 1, ASTER_GPIO_PULL_UP = 2,
    ASTER_GPIO_PULL_DOWN = 4, ASTER_GPIO_OPEN_DRAIN = 8
};
enum {
    ASTER_UART_DATA_8 = 0, ASTER_UART_DATA_7 = 1, ASTER_UART_DATA_6 = 2, ASTER_UART_DATA_5 = 3,
    ASTER_UART_STOP_2 = 4, ASTER_UART_PARITY_EVEN = 8, ASTER_UART_PARITY_ODD = 16,
    ASTER_UART_RTS_CTS = 32, ASTER_UART_FLUSH_RX = 1, ASTER_UART_FLUSH_TX = 2,
    ASTER_UART_SIGNAL_DTR = 1, ASTER_UART_SIGNAL_RTS = 2
};
enum { ASTER_CAN_EXTENDED = 1, ASTER_CAN_FD = 2, ASTER_CAN_BRS = 4 };
typedef struct {
    size_t devices, handles, requests, subscriptions, event_slots;
    size_t fields, metadata_bytes; /* Per information/snapshot store, allocated on demand. */
    size_t payload_bytes; /* Maximum input/result/event payload, not preallocated. */
    uint64_t timeout_ns; /* Default request timeout; zero disables it. */
} AsterDeviceLimits;
typedef struct {
    AsterDeviceOperation operation;
    uint32_t selector, value;
    const void *data;
    size_t length, result_capacity;
    uint64_t timeout_ns; /* Zero uses configured default. */
} AsterDeviceCall;
struct AsterDeviceResult {
    uint64_t request_id;
    AsterDeviceOperation operation;
    AsterStatus status;
    uint32_t value;
    const void *data; /* Borrowed only for this callback. */
    size_t length;
};
typedef struct {
    uint64_t subscription_id, timestamp_ns;
    AsterDeviceKind kind;
    AsterDeviceEventType type;
    uint32_t value;
    const void *data; /* Borrowed only for this callback. */
    size_t length;
} AsterDeviceEvent;
typedef void (*AsterDeviceListener)(Aster *,const AsterDeviceEvent *,void *);
typedef struct { uint32_t value; size_t length; } AsterDeviceSyncResult;
#define ASTER_DEVICE_NAME_MAX 63
/* These records are an in-process ABI, not a wire encoding. Numeric data uses
 * native byte order; unaligned inputs are accepted and copied with memcpy. */
typedef enum {
    ASTER_DEVICE_BOOL=1, ASTER_DEVICE_NUMBER=2, ASTER_DEVICE_STRING=3,
    ASTER_DEVICE_BYTES=4, ASTER_DEVICE_U32=5, ASTER_DEVICE_I32=6,
    ASTER_DEVICE_U64=7, ASTER_DEVICE_I64=8
} AsterDeviceValueType;
typedef enum {
    ASTER_DEVICE_ID=1, ASTER_DEVICE_LABEL, ASTER_DEVICE_DRIVER,
    ASTER_DEVICE_VENDOR, ASTER_DEVICE_MODEL, ASTER_DEVICE_SERIAL, ASTER_DEVICE_VERSION,
    ASTER_DEVICE_FIELD_EXTENSION=0x10000
} AsterDeviceFieldID;
typedef struct {
    uint32_t id_e, type_e, name_len;
    const char *name;
    uint32_t data_len;
    const void *data;
} AsterDeviceField;
/* Count and stride permit future tail fields without changing array traversal. */
typedef struct { const void *fields; uint32_t count, field_size; } AsterDeviceFields;
#define ASTER_DEVICE_FIELDS(array) ((AsterDeviceFields){array, sizeof(array)/sizeof((array)[0]), sizeof(AsterDeviceField)})
typedef struct {
    uint64_t revision, timestamp_ns;
    const AsterDeviceField *fields; /* Borrowed until publish/unregister. */
    size_t count;
} AsterDeviceState;
typedef struct {
    uint32_t abi_major, struct_size;
    const char *name; uint32_t name_len, kind;
    const AsterDeviceOps *ops;
    void *context;
    AsterDeviceFields information, initial_state;
    uint32_t state_capacity, state_bytes; /* Two bounded arenas permit atomic, allocation-free publish. */
} AsterDeviceDescriptor;
#define ASTER_DEVICE_DESCRIPTOR_INIT { .abi_major=ASTER_DEVICE_ABI_MAJOR, .struct_size=sizeof(AsterDeviceDescriptor) }
#define ASTER_DEVICE_OPS_INIT { .abi_major=ASTER_DEVICE_ABI_MAJOR, .struct_size=sizeof(AsterDeviceOps) }
typedef struct {
    char name[ASTER_DEVICE_NAME_MAX+1];
    uint32_t kind;
    uint64_t registration_id, sync_methods, async_methods;
    const AsterDeviceField *fields; size_t count; /* Borrowed until unregister. */
} AsterDeviceInfo;
typedef struct {
    size_t devices, handles, requests, subscriptions, queued_events;
    uint64_t rejected_events;
} AsterDeviceStats;

bool aster_device_compiled(void);
/* Compiled support and registered instances are independent. */
bool aster_device_kind_compiled(uint32_t kind);
void aster_device_limits_init(AsterDeviceLimits *);
/* Owner-thread APIs. Providers may reenter complete/emit/publish while in a hook.
 * Cross-thread/ISR producers must first use their platform's owner-thread queue. */
AsterStatus aster_device_configure(Aster *,const AsterDeviceLimits *);
/* Names, information, initial state and operation tables are copied. Context ownership transfers only on
 * success. Multiple devices of the same kind may share one static ops table. */
AsterStatus aster_device_register(Aster *,const AsterDeviceDescriptor *);
/* Same registration, returning the generation token used by driver publishers. */
AsterStatus aster_device_register_driver(Aster *,const AsterDeviceDescriptor *,uint64_t *registration_id);
/* Stops driver activity and destroys its context. Existing handles become
 * closed; their owners must still call close to release the wrapper. */
AsterStatus aster_device_unregister(Aster *,const char *name);
AsterStatus aster_device_info(Aster *,size_t index,AsterDeviceInfo *);
AsterStatus aster_device_get_info(AsterDevice *,AsterDeviceInfo *);
AsterStatus aster_device_state(AsterDevice *,AsterDeviceState *);
/* Atomic full replacement, no allocation. Failure leaves state/revision intact.
 * Old registration IDs cannot update a replacement registered under the same name.
 * Notifications coalesce to the latest snapshot; they are not a transition log. */
AsterStatus aster_device_publish(Aster *,uint64_t registration_id,AsterDeviceFields);
AsterStatus aster_device_open(Aster *,const char *name,AsterDevice **);
/* Closes hardware, cancels subscriptions and invalidates this handle. Pending
 * calls complete asynchronously with CLOSED, unless the whole instance closes. */
AsterStatus aster_device_close(AsterDevice *);
/* Cancellation wins until the consumer callback starts; completed-but-queued
 * results can still be cancelled. IDs never repeat within an instance. */
bool aster_device_cancel(Aster *,uint64_t request_id);
AsterStatus aster_device_subscribe(AsterDevice *,AsterDeviceEventType,size_t payload_capacity,
                                  size_t slots,AsterDeviceListener,void *,uint64_t *id);
bool aster_device_unsubscribe(Aster *,uint64_t subscription_id);
/* Provider completion consumes the request even if output is too large: the
 * consumer receives LIMIT with no payload. Unknown/late IDs return NOT_FOUND;
 * duplicate completion returns BUSY. No allocations on these two paths. */
AsterStatus aster_device_complete(Aster *,uint64_t request_id,AsterStatus,uint32_t value,const void *,size_t);
/* Emit copies into a reserved slot. LIMIT means the caller must apply backpressure;
 * no overwrite, unbounded queue, or allocation is attempted. */
AsterStatus aster_device_emit(Aster *,uint64_t subscription_id,uint32_t value,const void *,size_t);
/* ADE1 portable event records. Decode borrows the input bytes. Replay remaps
 * the old subscription to an existing compatible subscription; caller controls
 * scheduling. The recorded timestamp is preserved, not the old handle/ID. */
AsterStatus aster_device_event_encode(const AsterDeviceEvent *,void *,size_t capacity,size_t *written);
AsterStatus aster_device_event_decode(const void *,size_t,AsterDeviceEvent *);
AsterStatus aster_device_replay(Aster *,uint64_t subscription_id,const AsterDeviceEvent *);
AsterDeviceStats aster_device_stats(const Aster *);
#ifdef __cplusplus
}
#endif
#endif
