/* Aster | Indexed database backing-store contract | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_INDEXED_DB_H
#define ASTER_INDEXED_DB_H
#include "aster.h"

typedef struct { const void *data; size_t size; } AsterIdbBytes;
typedef struct AsterIdbTxn AsterIdbTxn;
typedef enum { ASTER_IDB_READ, ASTER_IDB_WRITE, ASTER_IDB_UPGRADE } AsterIdbMode;

typedef enum {
    ASTER_IDB_VERSION, ASTER_IDB_DROP, ASTER_IDB_CREATE_STORE, ASTER_IDB_DROP_STORE,
    ASTER_IDB_STORES, ASTER_IDB_GET, ASTER_IDB_ADD, ASTER_IDB_PUT, ASTER_IDB_REMOVE,
    ASTER_IDB_CLEAR, ASTER_IDB_SCAN, ASTER_IDB_REMOVE_RANGE, ASTER_IDB_COUNT,
    ASTER_IDB_INDEXES, ASTER_IDB_CREATE_INDEX, ASTER_IDB_DROP_INDEX,
    ASTER_IDB_SCAN_INDEX, ASTER_IDB_COUNT_INDEX, ASTER_IDB_CAPABILITIES,
    ASTER_IDB_ADD_INDEXED, ASTER_IDB_PUT_INDEXED
} AsterIdbOp;
/* CAPABILITIES returns a mask through count_out on a live transaction. The
 * legacy request prefix and provider function table keep their layout. */
enum { ASTER_IDB_HAS_INDEXES=1, ASTER_IDB_HAS_GENERATORS=2 };
/* The runtime derives encoded keys from a stored clone. The provider owns
 * indexing, ordering and atomic replacement of entries within a request. */
typedef AsterStatus (*AsterIdbIndexRow)(void *,AsterIdbBytes key,AsterIdbBytes primary,AsterIdbBytes value);
typedef AsterStatus (*AsterIdbIndexKey)(void *,AsterIdbBytes);
typedef AsterStatus (*AsterIdbExtract)(void *,AsterIdbBytes metadata,AsterIdbBytes clone,
                                      AsterIdbIndexKey emit,void *consumer);
/* The provider advances the store's key generator atomically with the write.
 * generate returns borrowed buffers valid until perform returns. */
typedef AsterStatus (*AsterIdbGenerate)(void *,uint64_t,AsterIdbBytes *key,AsterIdbBytes *value);
typedef struct {
    AsterIdbOp op;
    AsterIdbBytes store, key, value;
    uint64_t version;
    /* For SCAN, absent bounds have size zero. Encoded record keys are never empty.
     * A nonzero limit bounds the number of rows consumed in this operation. */
    AsterIdbBytes lower, upper;
    bool lower_open, upper_open, reverse, keys_only;
    uint64_t *count_out; /* required for COUNT */
    uint32_t limit;
    AsterIdbBytes index;
    bool unique,unique_direction;
    /* Nonempty for cursor continuation within a duplicate index key. */
    AsterIdbBytes after_primary;
    AsterIdbIndexRow index_row;
    AsterIdbExtract extract;
    void *extract_context;
    AsterIdbGenerate generate;
    void *generate_context;
    uint64_t generator_floor; /* proposed next number for an explicit numeric key */
} AsterIdbRequest;

/* key and value are borrowed until the callback returns. GET (0 or 1 row)
 * and SCAN yield encoded keys and structured-clone bytes. STORES yields
 * name and schema metadata. Record key byte order must match IndexedDB order.
 * Store/database names use a lossless, order-preserving encoding of UTF-16.
 * Backend code neither interprets cloned values nor calls application script. */
typedef AsterStatus (*AsterIdbRow)(void *, AsterIdbBytes key, AsterIdbBytes value);
typedef AsterStatus (*AsterIdbDatabaseRow)(void *,AsterIdbBytes name,uint64_t version);
typedef struct {
    void *context;
    /* origin is the normalized network origin or mounted application path.
     * A missing database is NOT_FOUND unless opening an upgrade transaction.
     * BUSY is retryable by a scheduler; begin never waits for another writer.
     * A new database has version 0 until VERSION is committed. */
    AsterStatus (*begin)(void *,bool mounted,AsterIdbBytes origin,AsterIdbBytes name,
                        AsterIdbMode,AsterIdbTxn **,uint64_t *old_version);
    /* INVALID on a duplicate store/add key; NOT_FOUND on a missing store.
     * Schema changes require UPGRADE. All mutations require a write transaction.
     * Failed operations do not silently commit or roll back preceding requests. */
    AsterStatus (*perform)(AsterIdbTxn *,const AsterIdbRequest *,AsterIdbRow,void *);
    /* Consumes the transaction, even on commit failure. */
    AsterStatus (*finish)(AsterIdbTxn *,bool commit);
    /* Enumerate committed names/versions, including during an open upgrade.
     * The callback borrows each row for the duration of the call. */
    AsterStatus (*databases)(void *,bool mounted,AsterIdbBytes origin,AsterIdbDatabaseRow,void *);
} AsterIdbProvider;
#endif
