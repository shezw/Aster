/* Aster | A S T E R | External system Pixman lifecycle stubs | 2026-11-28
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 *
 * When linking an external/prebuilt system libpixman-1.so (e.g. RK3506 RGA-backed
 * pixman), the shared library owns its own implementation dispatch table and
 * fast-path cache. Provide no-op domain hooks so backend_cairo.c and
 * pixman_pixels.c link cleanly without private pixman patches. */
#include <stddef.h>

static int aster_external_pixman_sentinel;

int aster_pixman_init(void) { return 1; }
void aster_pixman_term(void) {}
void aster_pixman_clear_cache(void) {}
void *aster_pixman_create_dispatch(void) { return &aster_external_pixman_sentinel; }
void *aster_pixman_use_dispatch(void *p) { (void)p; return NULL; }
void aster_pixman_free_dispatch(void *p) { (void)p; }
