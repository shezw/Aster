/* Aster | A S T E R | Self-hosted Aster Local DevTools SDL Window | 2026-12-12
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#if ASTER_INSPECTOR_ENABLE && !defined(ASTER_MEDITATION_ONLY)

#define _POSIX_C_SOURCE 200809L
#include "devtools_window.h"
#include "meditation.h"
#include "posix.h"
#include "system_fonts.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool detect_system_dark_mode(void)
{
    const char *env = getenv("ASTER_COLOR_SCHEME");
    if (env) {
        if (strcmp(env, "dark") == 0) return true;
        if (strcmp(env, "light") == 0) return false;
    }
#ifdef __APPLE__
    FILE *fp = popen("defaults read -g AppleInterfaceStyle 2>/dev/null", "r");
    if (fp) {
        char buf[32] = {0};
        size_t n = fread(buf, 1, sizeof(buf) - 1u, fp);
        (void)pclose(fp);
        if (n >= 4 && strstr(buf, "Dark") != NULL) return true;
    }
    return false;
#else
    const char *gtk = getenv("GTK_THEME");
    if (gtk && (strstr(gtk, ":dark") || strstr(gtk, "-dark") || strstr(gtk, "Dark"))) return true;
    return false;
#endif
}

extern const unsigned char aster_inspector_ui_html[];
extern const size_t aster_inspector_ui_html_len;

enum { DEVTOOLS_LOCAL_CLIENT_ID = 0x7F000001u };

typedef struct DevMsg {
    struct DevMsg *next;
    size_t len;
    char data[];
} DevMsg;

typedef struct {
    DevMsg *head;
    DevMsg *tail;
    size_t count;
} MsgQueue;

struct HostDevToolsWindow {
    AsterSDL sdl;
    Aster *owner;
    AsterDocument *document;
    AsterScript *script;
    AsterView *view;
    MsgQueue outbox; /* DevTools JS -> Target Inspector */
    MsgQueue inbox;  /* Target Inspector -> DevTools JS */
    bool open;
};

static bool mq_push(MsgQueue *q, const char *data, size_t len)
{
    if (!q || !data || q->count >= 512u) return false;
    DevMsg *m = malloc(sizeof(*m) + len + 1u);
    if (!m) return false;
    m->next = NULL;
    m->len = len;
    memcpy(m->data, data, len);
    m->data[len] = '\0';
    if (q->tail) q->tail->next = m;
    else q->head = m;
    q->tail = m;
    ++q->count;
    return true;
}

static DevMsg *mq_pop(MsgQueue *q)
{
    if (!q || !q->head) return NULL;
    DevMsg *m = q->head;
    q->head = m->next;
    if (!q->head) q->tail = NULL;
    --q->count;
    return m;
}

static void mq_clear(MsgQueue *q)
{
    DevMsg *m;
    while ((m = mq_pop(q)) != NULL) free(m);
}

static void on_devtools_outbox(void *ctx, const char *json, size_t len)
{
    HostDevToolsWindow *dev = ctx;
    (void)mq_push(&dev->outbox, json, len);
}

static AsterStatus on_inspector_local_send(void *ctx, const char *json, size_t len)
{
    HostDevToolsWindow *dev = ctx;
    return mq_push(&dev->inbox, json, len) ? ASTER_OK : ASTER_NOMEM;
}

static void devtools_log(void *ctx, bool error, const char *msg, size_t len)
{
    (void)ctx;
    if (error) fprintf(stderr, "[devtools JS] %.*s\n", (int)len, msg);
}

static void devtools_wake(void *ctx)
{
    AsterSDL *sdl = ctx;
    if (sdl && sdl->window) {
        SDL_Event ev = { .type = SDL_USEREVENT };
        SDL_PushEvent(&ev);
    }
}

static AsterStatus devtools_write_clipboard(void *ctx, const char *text, size_t len)
{
    AsterSDL *sdl = ctx;
    if (!sdl || !sdl->window || SDL_GetKeyboardFocus() != sdl->window) return ASTER_DENIED;
    if (memchr(text, 0, len)) return ASTER_UNSUPPORTED;
    return SDL_SetClipboardText(text) == 0 ? ASTER_OK : ASTER_IO;
}

AsterStatus host_devtools_open(HostDevToolsWindow **out, AsterSDL *app_sdl,
                               AsterView *app_view, AsterInspector *target_ins,
                               AsterBackend backend, const char *app_mount_path)
{
    if (!out || !app_view || !target_ins) return ASTER_INVALID;
    *out = NULL;
    HostDevToolsWindow *dev = calloc(1, sizeof(*dev));
    if (!dev) return ASTER_NOMEM;

    int win_x = SDL_WINDOWPOS_CENTERED, win_y = SDL_WINDOWPOS_CENTERED;
    if (app_sdl && app_sdl->window) {
        int ax = 0, ay = 0, aw = 0, ah = 0;
        SDL_GetWindowPosition(app_sdl->window, &ax, &ay);
        SDL_GetWindowSize(app_sdl->window, &aw, &ah);
        win_x = ax + aw + 16;
        win_y = ay;
    }

    AsterStatus st = aster_sdl_open_secondary(&dev->sdl, "Aster DevTools", win_x, win_y, 1020, 680);
    if (st != ASTER_OK) { free(dev); return st; }

    AsterConfig cfg;
    aster_config_init(&cfg);
    cfg.platform = aster_posix_platform();
    cfg.platform.context = &dev->sdl;
    cfg.platform.wake = devtools_wake;
    cfg.platform.clipboard_write_text = devtools_write_clipboard;
    cfg.platform.device_pixel_ratio = dev->sdl.device_pixel_ratio;
    cfg.platform.screen = &dev->sdl.screen;
    cfg.memory_limit = SIZE_MAX; /* DevTools UI never shares app 8/16 MiB budget. */
    cfg.resource_limit_bytes = 16u * 1024u * 1024u;
    cfg.policy.network = false;
    cfg.prefers_dark_color_scheme = detect_system_dark_mode();

    st = aster_create(&cfg, &dev->owner);
    if (st == ASTER_OK) dev->sdl.owner = dev->owner;
    if (st == ASTER_OK) st = aster_view_share_presentation(dev->owner, app_view);
    if (st == ASTER_OK && app_mount_path && app_mount_path[0]) {
        /* Optional mount to reuse Noto/CJK fonts if present; failure is non-fatal. */
        (void)aster_mount(dev->owner, app_mount_path);
    }

    if (st == ASTER_OK) st = aster_document_create(dev->owner, &dev->document);
    if (st == ASTER_OK) {
        AsterScriptConfig jcfg = {
            .context = dev,
            .log = devtools_log,
            .stack_limit = 2u * 1024u * 1024u,
            .execution_limit_ns = UINT64_C(5000000000)
        };
        st = aster_script_create(dev->document, &jcfg, &dev->script);
    }
    if (st == ASTER_OK) {
        st = aster_inspector_bind_devtools_script(dev->script, on_devtools_outbox, dev);
    }
    if (st == ASTER_OK) {
        AsterViewConfig vc;
        aster_view_config_init(&vc);
        vc.backend = backend;
        vc.width = dev->sdl.logical_width;
        vc.height = dev->sdl.logical_height;
        vc.device_pixel_ratio = dev->sdl.device_pixel_ratio;
        const AsterViewFont probe_fonts[] = {
            { .path = "NotoSans-Regular.ttf", .family = "sans-serif", .generic = true },
            { .path = "NotoSansCJKsc-Regular.otf", .family = "CJK" }
        };
        AsterViewFont found[2];
        size_t found_cnt = 0;
        for (size_t i = 0; i < 2; ++i) {
            AsterResource *r = NULL;
            if (aster_resource_open(dev->owner, probe_fonts[i].path, &r) == ASTER_OK) {
                aster_resource_close(r);
                found[found_cnt++] = probe_fonts[i];
            }
        }
        vc.fonts = found_cnt ? found : NULL;
        vc.font_count = found_cnt;
        vc.register_host_fonts = host_register_system_fonts;
        vc.host_fonts_context = NULL;
        st = aster_view_create(dev->document, &vc, &dev->view);
    }
    if (st == ASTER_OK) {
        AsterHTMLParser *parser = NULL;
        AsterHTMLOptions opts = { .scripting = true };
        st = aster_html_parser_create(dev->document, NULL, &opts, &parser);
        if (st == ASTER_OK) {
            st = aster_html_parser_feed(parser, (const char *)aster_inspector_ui_html,
                                        aster_inspector_ui_html_len, true);
            (void)aster_html_parser_destroy(parser);
        }
    }
    if (st != ASTER_OK) {
        host_devtools_close(dev, target_ins);
        return st;
    }

    dev->open = true;
    aster_inspector_set_local_sink(target_ins, DEVTOOLS_LOCAL_CLIENT_ID, on_inspector_local_send, dev);
    *out = dev;
    return ASTER_OK;
}

static bool png_file_write(void *ctx, const void *bytes, size_t count)
{
    return fwrite(bytes, 1, count, (FILE *)ctx) == count;
}

void host_devtools_close(HostDevToolsWindow *dev, AsterInspector *target_ins)
{
    if (!dev) return;
    const char *dump_path = getenv("ASTER_DEVTOOLS_DUMP");
    if (dump_path && dump_path[0] && dev->sdl.pixels && dev->sdl.width && dev->sdl.height) {
        FILE *f = fopen(dump_path, "wb");
        if (f) {
            (void)aster_meditation_png(aster_sdl_target(&dev->sdl), png_file_write, f);
            fclose(f);
        }
    }
    if (target_ins && dev->open) {
        aster_inspector_set_local_sink(target_ins, 0u, NULL, NULL);
    }
    dev->open = false;
    mq_clear(&dev->outbox);
    mq_clear(&dev->inbox);
    if (dev->owner) {
        aster_close(dev->owner);
        aster_destroy(dev->owner);
        dev->owner = NULL;
        dev->view = NULL;
        dev->script = NULL;
        dev->document = NULL;
    }
    aster_sdl_close_secondary(&dev->sdl);
    free(dev);
}

AsterSDL *host_devtools_sdl(HostDevToolsWindow *dev)
{
    return dev ? &dev->sdl : NULL;
}

bool host_devtools_wants_close(const HostDevToolsWindow *dev)
{
    return !dev || dev->sdl.quit;
}

AsterStatus host_devtools_tick(HostDevToolsWindow *dev, AsterInspector *target_ins,
                               uint64_t *delay_ns)
{
    if (!dev || !dev->open || !target_ins) return ASTER_OK;

    /* 1-2. Multi-pass drain so chained in-process RPCs resolve within a single frame! */
    for (unsigned pass = 0; pass < 4u; ++pass) {
        bool progress = false;
        for (unsigned i = 0; i < 32u; ++i) {
            DevMsg *m = mq_pop(&dev->outbox);
            if (!m) break;
            progress = true;
            (void)aster_inspector_on_message(target_ins, DEVTOOLS_LOCAL_CLIENT_ID, m->data, m->len);
            free(m);
        }
        for (unsigned i = 0; i < 32u; ++i) {
            DevMsg *m = mq_pop(&dev->inbox);
            if (!m) break;
            progress = true;
            (void)aster_inspector_deliver_devtools_script(dev->script, m->data, m->len);
            free(m);
        }
        if (!progress) break;
    }

    /* 3. Pump DevTools Aster runtime and render DevTools SDL window */
    AsterDrawTarget target = aster_sdl_target(&dev->sdl);
    AsterStatus st = aster_view_set_display(dev->view, dev->sdl.logical_width,
                                            dev->sdl.logical_height, dev->sdl.device_pixel_ratio);
    uint64_t dev_delay = UINT64_MAX;
    if (st == ASTER_OK) st = aster_pump_for(dev->owner, 128, 8000000u, &dev_delay);
    if (st == ASTER_OK) {
        AsterPixelRect reg = {0};
        st = aster_view_render_changes(dev->view, target, dev->sdl.exposed, &reg);
        dev->sdl.exposed = false;
    }
    if (st == ASTER_OK) {
        AsterRect caret;
        AsterStatus q = aster_view_caret_rect(dev->view, &caret);
        if (q == ASTER_OK) aster_sdl_ime_rect(&dev->sdl, (int)caret.x, (int)caret.y, 1, (int)caret.height);
        const AsterPixelRect *areas = NULL;
        size_t cnt = aster_view_present_regions(dev->view, &areas);
        if (cnt) st = aster_sdl_present_regions(&dev->sdl, areas, cnt);
        aster_view_presented(dev->view);
    }
    if (delay_ns) {
        if (dev->outbox.count || dev->inbox.count) *delay_ns = 0;
        else if (dev_delay < *delay_ns) *delay_ns = dev_delay;
    }
    return st;
}

AsterStatus host_devtools_present_app(AsterSDL *app_sdl, AsterInspector *ins,
                                      const AsterPixelRect *areas, size_t count,
                                      bool *had_overlay, uint32_t **scratch, size_t *scratch_pixels)
{
    if (!app_sdl) return ASTER_INVALID;
    bool ov = ins && aster_inspector_overlay_active(ins);
    if (ov) {
        size_t need = (size_t)app_sdl->width * (size_t)app_sdl->height;
        if (need > *scratch_pixels) {
            uint32_t *nb = realloc(*scratch, need * sizeof(uint32_t));
            if (!nb) return ASTER_NOMEM;
            *scratch = nb;
            *scratch_pixels = need;
        }
        memcpy(*scratch, app_sdl->pixels, need * sizeof(uint32_t));
        AsterDrawTarget ot = { *scratch, app_sdl->width, app_sdl->height, app_sdl->width };
        aster_inspector_draw_overlay(ins, ot);
        *had_overlay = true;
        return aster_sdl_present_buffer(app_sdl, *scratch);
    }
    if (*had_overlay) {
        *had_overlay = false;
        return aster_sdl_present(app_sdl);
    }
    return count ? aster_sdl_present_regions(app_sdl, areas, count) : ASTER_OK;
}

#endif /* ASTER_INSPECTOR_ENABLE && !ASTER_MEDITATION_ONLY */
