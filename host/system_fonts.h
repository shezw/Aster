/* Aster | A S T E R | Optional POSIX Host System Font Provider | 2026-12-12
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 *
 * Host-side example implementing AsterViewConfig.register_host_fonts using
 * POSIX pread() streams. Streams OS font files directly through AsterText's
 * shared LRU page cache without copying whole font files into the app heap. */
#ifndef ASTER_HOST_SYSTEM_FONTS_H
#define ASTER_HOST_SYSTEM_FONTS_H

#include "aster/view.h"
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

typedef struct {
    int fd;
} HostSystemFontFd;

static AsterStatus host_sysfont_read(void *ctx, uint64_t offset, void *buffer,
                                     size_t count, size_t *got)
{
    HostSystemFontFd *h = ctx;
    if (!h || h->fd < 0 || !got) return ASTER_INVALID;
    *got = 0;
    if (!count) return ASTER_OK;
    unsigned char *dst = buffer;
    size_t total = 0;
    while (total < count) {
        ssize_t n = pread(h->fd, dst + total, count - total, (off_t)(offset + total));
        if (n < 0) {
            if (errno == EINTR) continue;
            return ASTER_IO;
        }
        if (n == 0) {
            *got = total;
            return total ? ASTER_OK : ASTER_EOF;
        }
        total += (size_t)n;
    }
    *got = total;
    return ASTER_OK;
}

static void host_sysfont_close(void *ctx)
{
    HostSystemFontFd *h = ctx;
    if (!h) return;
    if (h->fd >= 0) close(h->fd);
    free(h);
}

static bool host_sysfont_try_attach(AsterView *view, const char *path, uint32_t face_index,
                                    const AsterViewFontBinding *bindings, size_t binding_count)
{
    if (!view || !path || !path[0]) return false;
    int fd = open(path, O_RDONLY);
    if (fd < 0) return false;
    struct stat st;
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0) {
        close(fd);
        return false;
    }
    HostSystemFontFd *ctx = malloc(sizeof(*ctx));
    if (!ctx) {
        close(fd);
        return false;
    }
    ctx->fd = fd;
    AsterFontStream stream = {
        .context = ctx,
        .size = (uint64_t)st.st_size,
        .face_index = face_index,
        .read = host_sysfont_read,
        .close = host_sysfont_close
    };
    return aster_view_add_font_stream(view, &stream, NULL, bindings, binding_count) == ASTER_OK;
}

static bool host_sysfont_attach_first(AsterView *view, const char *const *paths, size_t path_count,
                                      const AsterViewFontBinding *bindings, size_t binding_count)
{
    for (size_t i = 0; i < path_count; ++i) {
        if (host_sysfont_try_attach(view, paths[i], 0u, bindings, binding_count)) return true;
    }
    return false;
}

static AsterStatus host_register_system_fonts(void *context, AsterView *view)
{
    (void)context;
    if (!view) return ASTER_INVALID;

    static const char *const sans_paths[] = {
        "/System/Library/Fonts/SFNS.ttf",
        "/System/Library/Fonts/Helvetica.ttc",
        "/System/Library/Fonts/Supplemental/Arial.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/opentype/noto/NotoSans-Regular.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf"
    };
    static const AsterViewFontBinding sans_binds[] = {
        { .family = "sans-serif", .generic = true, .weight = 400 },
        { .family = "system-ui", .generic = true, .weight = 400 },
        { .family = "-apple-system", .generic = false, .weight = 400 },
        { .family = "Helvetica Neue", .generic = false, .weight = 400 },
        { .family = "Arial", .generic = false, .weight = 400 }
    };
    (void)host_sysfont_attach_first(view, sans_paths, sizeof(sans_paths) / sizeof(sans_paths[0]),
                                    sans_binds, sizeof(sans_binds) / sizeof(sans_binds[0]));

    static const char *const mono_paths[] = {
        "/System/Library/Fonts/SFNSMono.ttf",
        "/System/Library/Fonts/Menlo.ttc",
        "/System/Library/Fonts/Courier.ttc",
        "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationMono-Regular.ttf"
    };
    static const AsterViewFontBinding mono_binds[] = {
        { .family = "monospace", .generic = true, .weight = 400 },
        { .family = "ui-monospace", .generic = true, .weight = 400 },
        { .family = "Menlo", .generic = false, .weight = 400 },
        { .family = "Consolas", .generic = false, .weight = 400 }
    };
    (void)host_sysfont_attach_first(view, mono_paths, sizeof(mono_paths) / sizeof(mono_paths[0]),
                                    mono_binds, sizeof(mono_binds) / sizeof(mono_binds[0]));

    static const char *const serif_paths[] = {
        "/System/Library/Fonts/NewYork.ttf",
        "/System/Library/Fonts/Supplemental/Times New Roman.ttf",
        "/System/Library/Fonts/Supplemental/Georgia.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSerif.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSerif-Regular.ttf"
    };
    static const AsterViewFontBinding serif_binds[] = {
        { .family = "serif", .generic = true, .weight = 400 },
        { .family = "Times New Roman", .generic = false, .weight = 400 },
        { .family = "Georgia", .generic = false, .weight = 400 }
    };
    (void)host_sysfont_attach_first(view, serif_paths, sizeof(serif_paths) / sizeof(serif_paths[0]),
                                    serif_binds, sizeof(serif_binds) / sizeof(serif_binds[0]));

    static const char *const cjk_paths[] = {
        "/System/Library/Fonts/Hiragino Sans GB.ttc",
        "/System/Library/Fonts/STHeiti Light.ttc",
        "/System/Library/Fonts/PingFang.ttc",
        "/System/Library/Fonts/Supplemental/Arial Unicode.ttf",
        "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
        "/usr/share/fonts/truetype/noto/NotoSansCJK-Regular.ttc",
        "/usr/share/fonts/truetype/wqy/wqy-zenhei.ttc"
    };
    static const AsterViewFontBinding cjk_binds[] = {
        { .family = "PingFang SC", .generic = false, .weight = 400 },
        { .family = "Hiragino Sans GB", .generic = false, .weight = 400 },
        { .family = "Microsoft YaHei", .generic = false, .weight = 400 },
        { .family = "Noto Sans CJK SC", .generic = false, .weight = 400 },
        { .family = "sans-serif", .generic = true, .weight = 400 },
        { .family = "serif", .generic = true, .weight = 400 }
    };
    (void)host_sysfont_attach_first(view, cjk_paths, sizeof(cjk_paths) / sizeof(cjk_paths[0]),
                                    cjk_binds, sizeof(cjk_binds) / sizeof(cjk_binds[0]));

    return ASTER_OK;
}

#endif /* ASTER_HOST_SYSTEM_FONTS_H */
