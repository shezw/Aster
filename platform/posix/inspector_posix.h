/* Aster | A S T E R | POSIX Remote Inspector transport | 2026-12-12
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_INSPECTOR_POSIX_H
#define ASTER_INSPECTOR_POSIX_H

#include "aster/inspector.h"

#ifdef __cplusplus
extern "C" {
#endif

#if ASTER_INSPECTOR_ENABLE

typedef struct AsterInspectorPosix AsterInspectorPosix;

/* Open transport for endpoint:
 *   - "tcp://HOST:PORT" (or bare "PORT" -> 127.0.0.1:PORT; PORT=0 picks ephemeral port)
 *   - "unix:///path/to.sock"
 *   - "stdio" (stdin/stdout NDJSON framing)
 * Populates transport callbacks on AsterInspector internally. */
AsterStatus aster_inspector_posix_open(const char *endpoint,
                                       const AsterInspectorConfig *base_config,
                                       AsterInspectorPosix **out);
void aster_inspector_posix_close(AsterInspectorPosix *host);

AsterInspector *aster_inspector_posix_core(AsterInspectorPosix *host);
const char *aster_inspector_posix_address(const AsterInspectorPosix *host);
bool aster_inspector_posix_is_stdio(const AsterInspectorPosix *host);

/* Poll transport I/O up to timeout_ms (0 = non-blocking).
 * Sets *quit = true when Runtime.quit was requested or stdio hit EOF. */
AsterStatus aster_inspector_posix_poll(AsterInspectorPosix *host, int timeout_ms, bool *quit);

/* Reusable POSIX directory helpers for remote and standalone local DevTools. */
AsterStatus aster_inspector_posix_list_files(void *ctx, const char *root_dir,
                                             AsterInspectorFileVisitor visitor, void *vctx);
AsterStatus aster_inspector_posix_write_file(void *ctx, const char *root_dir,
                                             const char *rel_path, const void *data, size_t size);
AsterStatus aster_inspector_posix_delete_file(void *ctx, const char *root_dir,
                                              const char *rel_path);

#endif /* ASTER_INSPECTOR_ENABLE */

#ifdef __cplusplus
}
#endif

#endif /* ASTER_INSPECTOR_POSIX_H */
