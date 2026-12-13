/* Aster | A S T E R | Self-hosted Aster Local DevTools SDL Window | 2026-12-12
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_HOST_DEVTOOLS_WINDOW_H
#define ASTER_HOST_DEVTOOLS_WINDOW_H

#if ASTER_INSPECTOR_ENABLE && !defined(ASTER_MEDITATION_ONLY)

#include "aster/inspector.h"
#include "sdl_host.h"
#include <stdbool.h>
#include <stdint.h>

typedef struct HostDevToolsWindow HostDevToolsWindow;

AsterStatus host_devtools_open(HostDevToolsWindow **out, AsterSDL *app_sdl,
                               AsterView *app_view, AsterInspector *target_ins,
                               AsterBackend backend, const char *app_mount_path);
void host_devtools_close(HostDevToolsWindow *dev, AsterInspector *target_ins);
AsterSDL *host_devtools_sdl(HostDevToolsWindow *dev);
bool host_devtools_wants_close(const HostDevToolsWindow *dev);
AsterStatus host_devtools_tick(HostDevToolsWindow *dev, AsterInspector *target_ins,
                               uint64_t *delay_ns);

/* Present main app SDL window with optional in-window Box/Layers/Damage overlay
 * and optional native top-of-page loading progress bar (zero PNG). */
AsterStatus host_devtools_present_app(AsterSDL *app_sdl, AsterInspector *ins,
                                      const AsterPixelRect *areas, size_t count,
                                      bool *had_overlay, uint32_t **scratch, size_t *scratch_pixels,
                                      double progress, double progress_opacity, bool *had_progress);

#endif /* ASTER_INSPECTOR_ENABLE && !ASTER_MEDITATION_ONLY */
#endif /* ASTER_HOST_DEVTOOLS_WINDOW_H */
