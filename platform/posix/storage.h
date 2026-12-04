/* Aster | POSIX desktop storage profile | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_POSIX_STORAGE_H
#define ASTER_POSIX_STORAGE_H
#include "aster/storage.h"
#ifdef ASTER_INDEXED_DB
#include "indexed_db.h"
typedef struct {const AsterStorageProvider *web;AsterIdbProvider database;} AsterPosixIdbProfile;
AsterStatus aster_posix_idb_acquire(void *profile,const AsterIdbProvider **out);
#endif
AsterStatus aster_posix_storage_open(const char *path,AsterStorageProvider *);
AsterStatus aster_posix_storage_default(AsterStorageProvider *);
void aster_posix_storage_close(AsterStorageProvider *);
#endif
