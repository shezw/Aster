/* Aster | A S T E R | 2026-11-21
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "device_internal.h"
#include "aster/device_config.h"
#include <stddef.h>
#include <string.h>

bool aster_device_kind_compiled(uint32_t kind)
{
    switch (kind) {
#include "device_kinds.inc"
    default: return kind >= ASTER_DEVICE_CUSTOM;
    }
}

AsterStatus device_ops_copy(AsterDeviceOps *out, const AsterDeviceOps *in,
    uint32_t kind, uint64_t *sync, uint64_t *async)
{
    *out = (AsterDeviceOps){0};
    *sync = *async = 0;
    if (!in || in->abi_major != ASTER_DEVICE_ABI_MAJOR ||
        in->struct_size < offsetof(AsterDeviceOps, gpio_read)) return ASTER_INVALID;
#define FITS(f) (in->struct_size >= offsetof(AsterDeviceOps, f) + sizeof(in->f))
#define COPY(f) do { if (FITS(f)) out->f = in->f; } while (0)
#define PRESENT(f) (FITS(f) && in->f)
    COPY(open); COPY(cancel); COPY(watch); COPY(unwatch); COPY(close); COPY(destroy);
#include "device_copy.inc"
#undef PRESENT
#undef COPY
#undef FITS
    if (!out->open || !out->close || (*async && !out->cancel) ||
        (!!out->watch != !!out->unwatch)) return ASTER_INVALID;
    out->abi_major = ASTER_DEVICE_ABI_MAJOR;
    out->struct_size = sizeof(*out);
    return ASTER_OK;
}

static int method_bit(uint32_t kind, AsterDeviceOperation op)
{
    (void)kind;
    switch (op) {
#include "device_bits.inc"
    default: return -1;
    }
}

bool device_method_supported(AsterDevice *d, AsterDeviceOperation op, bool sync)
{
    int bit = method_bit(d->kind, op);
    uint64_t mask = sync ? d->provider->info.sync_methods : d->provider->info.async_methods;
    return bit >= 0 && (mask & (UINT64_C(1) << bit));
}

AsterStatus device_submit(DeviceProvider *p, void *h, uint64_t id, const AsterDeviceCall *c)
{
    (void)p; (void)h; (void)id;
    switch (c->operation) {
#include "device_submit.inc"
    default: return ASTER_UNSUPPORTED;
    }
}

AsterStatus device_sync(DeviceProvider *p, void *h, const AsterDeviceCall *c,
    void *output, AsterDeviceSyncResult *r)
{
    AsterStatus st;
    size_t count = 0;
    (void)p; (void)h; (void)output; (void)r; (void)sizeof(st); (void)count;
    switch (c->operation) {
#include "device_sync.inc"
    default: return ASTER_UNSUPPORTED;
    }
}

AsterStatus device_result_check(const AsterDeviceCall *c, uint32_t value, size_t length)
{
    (void)value;
    if (length > c->result_capacity) return ASTER_LIMIT;
    switch (c->operation) {
#include "device_check.inc"
    default: return ASTER_OK;
    }
}

AsterStatus device_validate(const AsterDeviceCall *c)
{
    switch (c->operation) {
#if DEVICE_GPIO_CONFIGURE_ENABLE
    case ASTER_GPIO_CONFIGURE:
        return (c->value & ~15u) || (c->value & 6) == 6 ? ASTER_INVALID : ASTER_OK;
#endif
#if DEVICE_UART_CONFIGURE_ENABLE
    case ASTER_UART_CONFIGURE:
        return !c->selector || (c->value & ~63u) || (c->value & 24) == 24 ? ASTER_INVALID : ASTER_OK;
#endif
#if DEVICE_UART_FLUSH_ENABLE
    case ASTER_UART_FLUSH: return c->selector && c->selector <= 3 ? ASTER_OK : ASTER_INVALID;
#endif
#if DEVICE_UART_SET_SIGNALS_ENABLE
    case ASTER_UART_SET_SIGNALS:
        return (c->selector & ~3u) || (c->value & ~c->selector) ? ASTER_INVALID : ASTER_OK;
#endif
#if DEVICE_I2C_CONFIGURE_ENABLE
    case ASTER_I2C_CONFIGURE: return c->selector ? ASTER_OK : ASTER_INVALID;
#endif
#if DEVICE_I2C_ENABLE
    case ASTER_I2C_READ: case ASTER_I2C_WRITE: case ASTER_I2C_TRANSFER:
        return c->selector <= 1023 ? ASTER_OK : ASTER_INVALID;
#endif
#if DEVICE_PWM_SET_DUTY_ENABLE
    case ASTER_PWM_SET_DUTY: return c->value <= 1000 ? ASTER_OK : ASTER_INVALID;
#endif
#if DEVICE_SPI_ENABLE
    case ASTER_SPI_CONFIGURE: return c->selector && c->value <= 3 ? ASTER_OK : ASTER_INVALID;
    case ASTER_SPI_TRANSFER: return c->length == c->result_capacity ? ASTER_OK : ASTER_INVALID;
#endif
#if DEVICE_KV_SET_ENABLE
    case ASTER_KV_SET:
        return c->selector && c->selector <= c->length && device_utf8(c->data,c->selector,false)
            ? ASTER_OK : ASTER_INVALID;
#endif
#if DEVICE_KV_GET_ENABLE || DEVICE_KV_REMOVE_ENABLE
    case ASTER_KV_GET: case ASTER_KV_REMOVE:
        return c->length && device_utf8(c->data,c->length,false) ? ASTER_OK : ASTER_INVALID;
#endif
#if DEVICE_ADC_CONFIGURE_ENABLE || DEVICE_DAC_CONFIGURE_ENABLE
    case ASTER_ADC_CONFIGURE: case ASTER_DAC_CONFIGURE:
        return c->value && c->value<=32 ? ASTER_OK : ASTER_INVALID;
#endif
#if DEVICE_POWER_SET_OUTPUT_ENABLE
    case ASTER_POWER_SET_OUTPUT: return c->value<=1 ? ASTER_OK : ASTER_INVALID;
#endif
#if DEVICE_CAN_WRITE_ENABLE
    case ASTER_CAN_WRITE:
        if (c->value & ~7u || c->selector > ((c->value & 1) ? 0x1fffffffu : 0x7ffu) ||
            ((c->value & 4) && !(c->value & 2))) return ASTER_INVALID;
        if (c->length <= 8) return ASTER_OK;
        if (!(c->value & 2)) return ASTER_INVALID;
        return (c->length == 12 || c->length == 16 || c->length == 20 || c->length == 24 ||
                c->length == 32 || c->length == 48 || c->length == 64) ? ASTER_OK : ASTER_INVALID;
#endif
    default: return ASTER_OK;
    }
}

#if DEVICE_KV_SET_ENABLE
/* Native callers may supply disjoint key/value buffers. JS already submits a
 * packed entry through the common dispatcher. Drivers always receive slices. */
static AsterStatus device_kv_set_parts(AsterDevice *d, const void *key, size_t key_length,
    const void *value, size_t value_length, uint64_t timeout_ns, bool sync,
    AsterDeviceCompletion completion, void *context, uint64_t *id)
{
    if (id) *id = 0;
    if (!d || !key || !key_length || (value_length && !value) ||
        (!sync && (!completion || !id))) return ASTER_INVALID;
    DeviceSystem *system = d->system;
    if (system->owner->closed || !d->provider) return ASTER_CLOSED;
    if (system->provider_depth) return ASTER_BUSY;
    if (!device_method_supported(d, ASTER_KV_SET, sync)) return ASTER_UNSUPPORTED;
    size_t limit = system->limits.payload_bytes;
    if (key_length > UINT32_MAX || key_length > limit || value_length > limit - key_length)
        return ASTER_LIMIT;
    uint8_t *entry = aster_allocate(system->owner, key_length + value_length);
    if (!entry) return ASTER_NOMEM;
    memcpy(entry, key, key_length);
    if (value_length) memcpy(entry + key_length, value, value_length);
    AsterDeviceCall call = {.operation = ASTER_KV_SET, .selector = (uint32_t)key_length,
        .data = entry, .length = key_length + value_length, .timeout_ns = timeout_ns};
    AsterDeviceSyncResult result;
    AsterStatus status = sync ? aster_device_call_sync(d, &call, NULL, &result)
        : aster_device_call(d, &call, completion, context, id);
    aster_free(system->owner, entry);
    return status;
}
#endif

#include "device_api.inc"
