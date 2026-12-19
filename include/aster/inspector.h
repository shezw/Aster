/* Aster | A S T E R | Remote Inspector protocol contract | 2026-12-12
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_INSPECTOR_H
#define ASTER_INSPECTOR_H

#include "aster/aster.h"
#include "aster/graphics.h"
#include "aster/script.h"
#include "aster/view.h"

#ifdef __cplusplus
extern "C" {
#endif

#if ASTER_INSPECTOR_ENABLE

typedef struct AsterInspector AsterInspector;

typedef void (*AsterInspectorFileVisitor)(void *visitor_ctx, const char *rel_path,
                                          uint64_t size, bool is_dir);

/* Transport-agnostic output and host-control callbacks.
 * All inspector calls are strictly owner-thread calls. */
typedef struct {
    void *context;
    /* Emit one complete UTF-8 JSON message (without trailing newline). */
    AsterStatus (*send_message)(void *context, uint32_t client_id,
                                const char *json, size_t length);
    /* Optional: resize Meditation/host backing target when Page.resize is called. */
    AsterStatus (*resize_target)(void *context, uint32_t width, uint32_t height, double dpr);
    /* Optional: list files inside a mounted directory (for directory-backed apps). */
    AsterStatus (*list_files)(void *context, const char *root_dir,
                              AsterInspectorFileVisitor visitor, void *visitor_ctx);
    /* Optional: persist file-level hot-reload updates into a mounted directory. */
    AsterStatus (*write_file)(void *context, const char *root_dir,
                              const char *rel_path, const void *data, size_t size);
    AsterStatus (*delete_file)(void *context, const char *root_dir,
                               const char *rel_path);
} AsterInspectorTransport;

typedef struct {
    AsterView *view;               /* Required: active view (owns document/styles/compositor). */
    AsterScript *script;           /* Optional: enables Runtime.evaluate & JS hotpath stats. */
    const AsterDrawTarget *target; /* Optional: Meditation/host pixel buffer for Page.capture. */
    const char *video_driver;      /* Diagnostic label, e.g. "meditation", "sdl", "fbdev". */
    AsterInspectorTransport transport;
    bool start_paused;             /* Wait for Runtime.resume before advancing first frame. */
    size_t max_message_bytes;      /* Inbound message cap; 0 selects 256 KiB. */
} AsterInspectorConfig;

AsterStatus aster_inspector_create(const AsterInspectorConfig *config, AsterInspector **out);
void aster_inspector_destroy(AsterInspector *ins);

/* Update active view/script/target after top-level document navigation. */
void aster_inspector_rebind(AsterInspector *ins, AsterView *view, AsterScript *script,
                            const AsterDrawTarget *target);

/* Notify transport lifecycle and feed one complete inbound JSON-RPC message. */
void aster_inspector_client_connected(AsterInspector *ins, uint32_t client_id);
void aster_inspector_client_disconnected(AsterInspector *ins, uint32_t client_id);
AsterStatus aster_inspector_on_message(AsterInspector *ins, uint32_t client_id,
                                       const char *json, size_t length);

/* Called by host after frame presentation to flush Profiler.frame events & pressure checks. */
void aster_inspector_on_frame(AsterInspector *ins);

/* Forward page console logs to clients subscribed to Runtime.console. */
void aster_inspector_on_console(AsterInspector *ins, bool error, const char *text, size_t length);

/* Query pause/quit state and inspector's own host-heap overhead (outside instance 8 MiB budget). */
bool aster_inspector_paused(const AsterInspector *ins);
bool aster_inspector_quit_requested(const AsterInspector *ins);
size_t aster_inspector_overhead_bytes(const AsterInspector *ins);

/* Optional in-process local DevTools sink (coexists with remote POSIX transport, zero sockets/PNG). */
typedef AsterStatus (*AsterInspectorLocalSend)(void *context, const char *json, size_t length);
void aster_inspector_set_local_sink(AsterInspector *ins, uint32_t local_client_id,
                                    AsterInspectorLocalSend send_fn, void *context);

/* Native in-window overlay & Pick Element (drawn directly onto the desktop app framebuffer). */
bool aster_inspector_pick_mode(const AsterInspector *ins);
void aster_inspector_set_pick_mode(AsterInspector *ins, bool enabled);
bool aster_inspector_pick_hover(AsterInspector *ins, double css_x, double css_y);
bool aster_inspector_pick_click(AsterInspector *ins, double css_x, double css_y);
bool aster_inspector_overlay_active(const AsterInspector *ins);
void aster_inspector_draw_overlay(AsterInspector *ins, AsterDrawTarget target);

/* Direct QuickJS host bridge for an Aster-hosted local DevTools window (no WebSocket required). */
typedef void (*AsterDevToolsOutboxFn)(void *context, const char *json, size_t length);
AsterStatus aster_inspector_bind_devtools_script(AsterScript *devtools_script,
                                                 AsterDevToolsOutboxFn on_send, void *context);
AsterStatus aster_inspector_deliver_devtools_script(AsterScript *devtools_script,
                                                    const char *json, size_t length);

#endif /* ASTER_INSPECTOR_ENABLE */

#ifdef __cplusplus
}
#endif

#endif /* ASTER_INSPECTOR_H */
