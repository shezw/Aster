/* Aster | POSIX IndexedDB profile | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_POSIX_INDEXED_DB_H
#define ASTER_POSIX_INDEXED_DB_H
#include "aster/indexed_db.h"
/* path is a dedicated profile file. NULL creates a private in-memory profile. */
AsterStatus aster_posix_idb_open(const char *path,AsterIdbProvider *);
void aster_posix_idb_close(AsterIdbProvider *);
#endif
