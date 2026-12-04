/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_DEVICE_INTERNAL_H
#define ASTER_DEVICE_INTERNAL_H
#include "aster/device.h"
#include "internal.h"
typedef struct DeviceSystem DeviceSystem;
typedef struct DeviceProvider DeviceProvider;
typedef struct DeviceRequest DeviceRequest;
typedef struct DeviceSubscription DeviceSubscription;
enum { DEVICE_BUCKETS=32 };
typedef struct {
    AsterDeviceField *fields; unsigned char *bytes;
    size_t count, capacity, byte_capacity;
} DeviceFields;
struct DeviceProvider {
    DeviceProvider *next, *hash_next;
    AsterDeviceOps ops;
    void *context;
    AsterDeviceInfo info;
    uint64_t revision, timestamp;
    DeviceFields information, state[2];
    unsigned state_active;
};
struct AsterDevice {
    AsterDevice *next;
    DeviceSystem *system;
    DeviceProvider *provider;
    void *handle;
    AsterDeviceKind kind;
};
struct DeviceSystem {
    Aster *owner;
    AsterDeviceLimits limits;
    AsterDeviceStats stats;
    DeviceProvider *providers;
    DeviceProvider *buckets[DEVICE_BUCKETS];
    AsterDevice *handles;
    DeviceRequest *requests;
    DeviceSubscription *subscriptions;
    uint64_t next_id;
    unsigned provider_depth;
};
struct DeviceRequest {
    DeviceRequest *next;
    DeviceSystem *system;
    AsterDevice *device;
    AsterDeferred delivery;
    AsterDeviceCall call;
    AsterDeviceCompletion completion;
    void *context;
    uint64_t id, timer;
    AsterStatus status;
    uint32_t value;
    size_t length;
    bool ready;
    unsigned char payload[];
};
typedef struct {
    AsterDeferred delivery;
    DeviceSubscription *subscription;
    uint64_t timestamp;
    uint32_t value;
    size_t length;
    bool occupied;
    unsigned char *payload;
} DeviceEventSlot;
struct DeviceSubscription {
    DeviceSubscription *next;
    DeviceSystem *system;
    AsterDevice *device;
    uint64_t id;
    AsterDeviceListener listener;
    void *context;
    AsterDeviceEventType type;
    AsterDeviceKind kind;
    size_t capacity, count, dispatching;
    bool closed;
    DeviceEventSlot slots[];
};
AsterStatus device_system(Aster *,bool create,DeviceSystem **);
void device_enter(DeviceSystem *);
void device_leave(DeviceSystem *);
bool device_method_supported(AsterDevice *,AsterDeviceOperation,bool synchronous);
bool device_event(AsterDeviceKind,AsterDeviceEventType);
void device_request_discard(DeviceRequest *);
void device_request_forget(Aster *,uint64_t);
void device_request_cancel(DeviceRequest *,AsterStatus);
void device_subscription_close(DeviceSubscription *);
bool device_utf8(const void *data,size_t size,bool name);
AsterStatus device_fields_measure(AsterDeviceFields,size_t,size_t *,const AsterDeviceField **identity);
AsterStatus device_fields_create(Aster *,DeviceFields *,size_t count,size_t bytes);
void device_fields_destroy(Aster *,DeviceFields *);
AsterStatus device_fields_copy(DeviceFields *,AsterDeviceFields);
AsterStatus device_ops_copy(AsterDeviceOps *,const AsterDeviceOps *,uint32_t,uint64_t *,uint64_t *);
AsterStatus device_submit(DeviceProvider *,void *,uint64_t,const AsterDeviceCall *);
AsterStatus device_sync(DeviceProvider *,void *,const AsterDeviceCall *,void *,AsterDeviceSyncResult *);
AsterStatus aster_device_call(AsterDevice *,const AsterDeviceCall *,AsterDeviceCompletion,void *,uint64_t *);
AsterStatus aster_device_call_sync(AsterDevice *,const AsterDeviceCall *,void *,AsterDeviceSyncResult *);
AsterStatus device_validate(const AsterDeviceCall *);
AsterStatus device_result_check(const AsterDeviceCall *,uint32_t,size_t);
void device_state_changed(DeviceSystem *,DeviceProvider *);
#endif
