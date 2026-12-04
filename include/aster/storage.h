/* Aster | Synchronous durable Web Storage provider | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_STORAGE_H
#define ASTER_STORAGE_H
#include "aster.h"

typedef enum {
    ASTER_STORAGE_LENGTH, ASTER_STORAGE_KEY, ASTER_STORAGE_GET, ASTER_STORAGE_SET,
    ASTER_STORAGE_REMOVE, ASTER_STORAGE_CLEAR, ASTER_STORAGE_KEYS
} AsterStorageOp;

typedef struct {
    AsterStorageOp op;
    bool mounted_app; /* origin identifies the mounted directory/package or the normalized HTTP(S) origin. */
    const char *origin,*key,*value;
    size_t origin_len,key_len,value_len,quota_bytes;
    uint32_t index;
} AsterStorageRequest;

/* All strings are length-delimited. Key/value bytes round-trip lone surrogate
 * code units and embedded NUL. GET and KEY emit zero or one row. KEYS emits
 * each supported key in the same order as KEY. LENGTH fills count.
 * Mutations must be atomic, including when a write exceeds its origin quota. */
typedef AsterStatus (*AsterStorageEmit)(void *result,const char *bytes,size_t length);
typedef struct {
    void *context;
    AsterStatus (*perform)(void *context,const AsterStorageRequest *,AsterStorageEmit,
                           void *result,uint32_t *count);
} AsterStorageProvider;
#endif
