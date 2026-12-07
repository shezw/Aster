/*
 * Aster | A S T E R
 * Structured AsterEmbValue, AsterEmbError, and budgeted deep-copy helpers | 2026-12-06
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#include "emb_internal.h"
#include <string.h>

const char *aster_emb_error_code_string(AsterEmbErrorCode code)
{
    static const char *const names[] = {
        "OK", "INVALID_ARG", "UNSUPPORTED", "DENIED", "NOT_FOUND",
        "BUSY", "TIMEOUT", "IO_ERROR", "PIN_CONFLICT", "DISCONNECTED",
        "CANCELLED", "OUT_OF_MEMORY", "CLOSED", "LIMIT", "INTERNAL"
    };
    return (unsigned)code < sizeof(names) / sizeof(names[0]) ? names[code] : "INTERNAL";
}

AsterEmbErrorCode aster_emb_error_from_status(AsterStatus status)
{
    switch (status) {
    case ASTER_OK:          return ASTER_EMB_OK;
    case ASTER_INVALID:     return ASTER_EMB_ERR_INVALID_ARG;
    case ASTER_NOMEM:       return ASTER_EMB_ERR_OUT_OF_MEMORY;
    case ASTER_IO:          return ASTER_EMB_ERR_IO;
    case ASTER_NOT_FOUND:   return ASTER_EMB_ERR_NOT_FOUND;
    case ASTER_UNSUPPORTED: return ASTER_EMB_ERR_UNSUPPORTED;
    case ASTER_DENIED:      return ASTER_EMB_ERR_DENIED;
    case ASTER_CLOSED:      return ASTER_EMB_ERR_CLOSED;
    case ASTER_BUSY:        return ASTER_EMB_ERR_BUSY;
    case ASTER_LIMIT:       return ASTER_EMB_ERR_LIMIT;
    case ASTER_CANCELLED:   return ASTER_EMB_ERR_CANCELLED;
    case ASTER_TIMEOUT:     return ASTER_EMB_ERR_TIMEOUT;
    default:                return ASTER_EMB_ERR_INTERNAL;
    }
}

void aster_emb_error_clear(AsterEmbError *err)
{
    if (!err) return;
    memset(err, 0, sizeof(*err));
}

void aster_emb_error_set(AsterEmbError *err, AsterEmbErrorCode code,
                         int32_t native_code, const char *message)
{
    if (!err) return;
    err->code = code;
    err->native_code = native_code;
    if (message && *message) {
        size_t len = strlen(message);
        if (len >= sizeof(err->message)) len = sizeof(err->message) - 1u;
        memcpy(err->message, message, len);
        err->message[len] = '\0';
    } else {
        const char *fallback = aster_emb_error_code_string(code);
        size_t len = strlen(fallback);
        if (len >= sizeof(err->message)) len = sizeof(err->message) - 1u;
        memcpy(err->message, fallback, len);
        err->message[len] = '\0';
    }
}

char *emb_strndup(Aster *a, const char *s, size_t len)
{
    if (!s) return NULL;
    char *copy = (char *)aster_allocate(a, len + 1u);
    if (!copy) return NULL;
    if (len) memcpy(copy, s, len);
    copy[len] = '\0';
    return copy;
}

char *emb_strdup(Aster *a, const char *s)
{
    return s ? emb_strndup(a, s, strlen(s)) : NULL;
}

AsterEmbValue aster_emb_val_null(void)
{
    AsterEmbValue v;
    memset(&v, 0, sizeof(v));
    v.type = ASTER_EMB_VAL_NULL;
    return v;
}

AsterEmbValue aster_emb_val_bool(bool b)
{
    AsterEmbValue v = aster_emb_val_null();
    v.type = ASTER_EMB_VAL_BOOL;
    v.as.b = b;
    return v;
}

AsterEmbValue aster_emb_val_i64(int64_t x)
{
    AsterEmbValue v = aster_emb_val_null();
    v.type = ASTER_EMB_VAL_INT64;
    v.as.i64 = x;
    return v;
}

AsterEmbValue aster_emb_val_u64(uint64_t x)
{
    AsterEmbValue v = aster_emb_val_null();
    v.type = ASTER_EMB_VAL_UINT64;
    v.as.u64 = x;
    return v;
}

AsterEmbValue aster_emb_val_f64(double x)
{
    AsterEmbValue v = aster_emb_val_null();
    v.type = ASTER_EMB_VAL_DOUBLE;
    v.as.f64 = x;
    return v;
}

AsterEmbValue aster_emb_val_strn(const char *s, size_t len)
{
    AsterEmbValue v = aster_emb_val_null();
    v.type = ASTER_EMB_VAL_STRING;
    v.as.str.data = s ? s : "";
    v.as.str.len = s ? len : 0u;
    return v;
}

AsterEmbValue aster_emb_val_str(const char *s)
{
    return aster_emb_val_strn(s, s ? strlen(s) : 0u);
}

AsterEmbValue aster_emb_val_bytes(const void *data, size_t len)
{
    AsterEmbValue v = aster_emb_val_null();
    v.type = ASTER_EMB_VAL_BYTES;
    v.as.bytes.data = (const uint8_t *)data;
    v.as.bytes.len = data ? len : 0u;
    return v;
}

AsterEmbValue aster_emb_val_array(AsterEmbValue *items, size_t count)
{
    AsterEmbValue v = aster_emb_val_null();
    v.type = ASTER_EMB_VAL_ARRAY;
    v.as.arr.items = items;
    v.as.arr.count = items ? count : 0u;
    return v;
}

AsterEmbValue aster_emb_val_object(AsterEmbField *fields, size_t count)
{
    AsterEmbValue v = aster_emb_val_null();
    v.type = ASTER_EMB_VAL_OBJECT;
    v.as.obj.fields = fields;
    v.as.obj.count = fields ? count : 0u;
    return v;
}

AsterEmbValue aster_emb_val_ring(uint64_t ring_id)
{
    AsterEmbValue v = aster_emb_val_null();
    v.type = ASTER_EMB_VAL_RING;
    v.as.ring_id = ring_id;
    return v;
}

static AsterStatus clone_rec(Aster *a, const AsterEmbValue *src, AsterEmbValue *dst, unsigned depth)
{
    *dst = aster_emb_val_null();
    if (!src) return ASTER_OK;
    if (depth > 16u) return ASTER_LIMIT;

    switch (src->type) {
    case ASTER_EMB_VAL_NULL:
    case ASTER_EMB_VAL_BOOL:
    case ASTER_EMB_VAL_INT64:
    case ASTER_EMB_VAL_UINT64:
    case ASTER_EMB_VAL_DOUBLE:
    case ASTER_EMB_VAL_RING:
        *dst = *src;
        return ASTER_OK;
    case ASTER_EMB_VAL_STRING: {
        char *s = emb_strndup(a, src->as.str.data ? src->as.str.data : "", src->as.str.len);
        if (!s) return ASTER_NOMEM;
        dst->type = ASTER_EMB_VAL_STRING;
        dst->as.str.data = s;
        dst->as.str.len = src->as.str.len;
        return ASTER_OK;
    }
    case ASTER_EMB_VAL_BYTES: {
        dst->type = ASTER_EMB_VAL_BYTES;
        if (!src->as.bytes.len || !src->as.bytes.data) {
            dst->as.bytes.data = NULL;
            dst->as.bytes.len = 0u;
            return ASTER_OK;
        }
        uint8_t *buf = (uint8_t *)aster_allocate(a, src->as.bytes.len);
        if (!buf) return ASTER_NOMEM;
        memcpy(buf, src->as.bytes.data, src->as.bytes.len);
        dst->as.bytes.data = buf;
        dst->as.bytes.len = src->as.bytes.len;
        return ASTER_OK;
    }
    case ASTER_EMB_VAL_ARRAY: {
        dst->type = ASTER_EMB_VAL_ARRAY;
        if (!src->as.arr.count || !src->as.arr.items) return ASTER_OK;
        if (src->as.arr.count > SIZE_MAX / sizeof(AsterEmbValue)) return ASTER_NOMEM;
        AsterEmbValue *items = (AsterEmbValue *)aster_allocate(a, src->as.arr.count * sizeof(*items));
        if (!items) return ASTER_NOMEM;
        memset(items, 0, src->as.arr.count * sizeof(*items));
        dst->as.arr.items = items;
        dst->as.arr.count = src->as.arr.count;
        for (size_t i = 0; i < src->as.arr.count; ++i) {
            AsterStatus st = clone_rec(a, &src->as.arr.items[i], &items[i], depth + 1u);
            if (st != ASTER_OK) {
                aster_emb_value_free(a, dst);
                return st;
            }
        }
        return ASTER_OK;
    }
    case ASTER_EMB_VAL_OBJECT: {
        dst->type = ASTER_EMB_VAL_OBJECT;
        if (!src->as.obj.count || !src->as.obj.fields) return ASTER_OK;
        if (src->as.obj.count > SIZE_MAX / sizeof(AsterEmbField)) return ASTER_NOMEM;
        AsterEmbField *fields = (AsterEmbField *)aster_allocate(a, src->as.obj.count * sizeof(*fields));
        if (!fields) return ASTER_NOMEM;
        memset(fields, 0, src->as.obj.count * sizeof(*fields));
        dst->as.obj.fields = fields;
        dst->as.obj.count = src->as.obj.count;
        for (size_t i = 0; i < src->as.obj.count; ++i) {
            const char *k = src->as.obj.fields[i].key;
            fields[i].key = emb_strdup(a, k ? k : "");
            if (!fields[i].key) {
                aster_emb_value_free(a, dst);
                return ASTER_NOMEM;
            }
            AsterStatus st = clone_rec(a, &src->as.obj.fields[i].value, &fields[i].value, depth + 1u);
            if (st != ASTER_OK) {
                aster_emb_value_free(a, dst);
                return st;
            }
        }
        return ASTER_OK;
    }
    default:
        return ASTER_INVALID;
    }
}

AsterStatus aster_emb_value_clone(Aster *a, const AsterEmbValue *src, AsterEmbValue *dst)
{
    if (!a || !dst) return ASTER_INVALID;
    return clone_rec(a, src, dst, 0u);
}

void aster_emb_value_free(Aster *a, AsterEmbValue *val)
{
    if (!a || !val) return;
    switch (val->type) {
    case ASTER_EMB_VAL_STRING:
        if (val->as.str.data) aster_free(a, (void *)val->as.str.data);
        break;
    case ASTER_EMB_VAL_BYTES:
        if (val->as.bytes.data) aster_free(a, (void *)val->as.bytes.data);
        break;
    case ASTER_EMB_VAL_ARRAY:
        if (val->as.arr.items) {
            for (size_t i = 0; i < val->as.arr.count; ++i)
                aster_emb_value_free(a, &val->as.arr.items[i]);
            aster_free(a, val->as.arr.items);
        }
        break;
    case ASTER_EMB_VAL_OBJECT:
        if (val->as.obj.fields) {
            for (size_t i = 0; i < val->as.obj.count; ++i) {
                if (val->as.obj.fields[i].key)
                    aster_free(a, (void *)val->as.obj.fields[i].key);
                aster_emb_value_free(a, &val->as.obj.fields[i].value);
            }
            aster_free(a, val->as.obj.fields);
        }
        break;
    default:
        break;
    }
    *val = aster_emb_val_null();
}

const AsterEmbValue *aster_emb_obj_get(const AsterEmbValue *obj, const char *key)
{
    if (!obj || obj->type != ASTER_EMB_VAL_OBJECT || !key) return NULL;
    for (size_t i = 0; i < obj->as.obj.count; ++i) {
        if (obj->as.obj.fields[i].key && !strcmp(obj->as.obj.fields[i].key, key))
            return &obj->as.obj.fields[i].value;
    }
    return NULL;
}

bool aster_emb_obj_get_bool(const AsterEmbValue *obj, const char *key, bool *out)
{
    const AsterEmbValue *v = aster_emb_obj_get(obj, key);
    if (!v || v->type != ASTER_EMB_VAL_BOOL) return false;
    if (out) *out = v->as.b;
    return true;
}

bool aster_emb_obj_get_i64(const AsterEmbValue *obj, const char *key, int64_t *out)
{
    const AsterEmbValue *v = aster_emb_obj_get(obj, key);
    if (!v) return false;
    if (v->type == ASTER_EMB_VAL_INT64) { if (out) *out = v->as.i64; return true; }
    if (v->type == ASTER_EMB_VAL_UINT64 && v->as.u64 <= (uint64_t)INT64_MAX) {
        if (out) *out = (int64_t)v->as.u64;
        return true;
    }
    if (v->type == ASTER_EMB_VAL_DOUBLE) { if (out) *out = (int64_t)v->as.f64; return true; }
    return false;
}

bool aster_emb_obj_get_u64(const AsterEmbValue *obj, const char *key, uint64_t *out)
{
    const AsterEmbValue *v = aster_emb_obj_get(obj, key);
    if (!v) return false;
    if (v->type == ASTER_EMB_VAL_UINT64) { if (out) *out = v->as.u64; return true; }
    if (v->type == ASTER_EMB_VAL_INT64 && v->as.i64 >= 0) {
        if (out) *out = (uint64_t)v->as.i64;
        return true;
    }
    if (v->type == ASTER_EMB_VAL_DOUBLE && v->as.f64 >= 0.0) {
        if (out) *out = (uint64_t)v->as.f64;
        return true;
    }
    return false;
}

bool aster_emb_obj_get_f64(const AsterEmbValue *obj, const char *key, double *out)
{
    const AsterEmbValue *v = aster_emb_obj_get(obj, key);
    if (!v) return false;
    if (v->type == ASTER_EMB_VAL_DOUBLE) { if (out) *out = v->as.f64; return true; }
    if (v->type == ASTER_EMB_VAL_INT64)  { if (out) *out = (double)v->as.i64; return true; }
    if (v->type == ASTER_EMB_VAL_UINT64) { if (out) *out = (double)v->as.u64; return true; }
    return false;
}

bool aster_emb_obj_get_str(const AsterEmbValue *obj, const char *key,
                           const char **out, size_t *out_len)
{
    const AsterEmbValue *v = aster_emb_obj_get(obj, key);
    if (!v || v->type != ASTER_EMB_VAL_STRING) return false;
    if (out) *out = v->as.str.data;
    if (out_len) *out_len = v->as.str.len;
    return true;
}

bool aster_emb_obj_get_bytes(const AsterEmbValue *obj, const char *key,
                             const uint8_t **out, size_t *out_len)
{
    const AsterEmbValue *v = aster_emb_obj_get(obj, key);
    if (!v || v->type != ASTER_EMB_VAL_BYTES) return false;
    if (out) *out = v->as.bytes.data;
    if (out_len) *out_len = v->as.bytes.len;
    return true;
}
