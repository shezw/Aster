/* Aster | A S T E R | Standard platform input source (Linux evdev) | 2026-11-28
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#define _POSIX_C_SOURCE 200809L
#include "aster/input.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__linux__)
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <pthread.h>
#include <sys/eventfd.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>

enum {
    MAX_INPUT_DEVICES = 16,
    MAX_TOUCH_SLOTS = 10,
    MOUSE_POINTER_ID = 1,
    TOUCH_POINTER_BASE = 100
};

typedef enum {
    DEV_KIND_MOUSE,
    DEV_KIND_TOUCH_MT,
    DEV_KIND_TOUCH_ST,
    DEV_KIND_KEYPAD,
    DEV_KIND_ROTARY
} InputDevKind;

typedef struct {
    int32_t tracking_id;
    int32_t raw_x, raw_y;
    bool active, dirty, down_pending, up_pending;
} TouchSlot;

typedef struct {
    int fd;
    dev_t rdev;
    InputDevKind kind;
    char path[64];
    char name[64];
    /* Touch calibration ranges from EVIOCGABS. */
    int32_t min_x, max_x, min_y, max_y;
    unsigned cur_slot;
    TouchSlot slots[MAX_TOUCH_SLOTS];
    /* Single-touch fallback state. */
    bool st_touching, st_prev_touching, st_dirty;
    int32_t st_x, st_y;
} InputDev;

struct AsterInputSource {
    AsterInputSourceConfig config;
    InputDev devices[MAX_INPUT_DEVICES];
    size_t count;
    int cursor_x, cursor_y;
    unsigned buttons;
    uint32_t key_modifiers;
    bool has_mouse;
    bool explicit_device;
    /* Asynchronous background probe state (auto-detect & hot-plug).
     * Device opening runs off-thread so startup and frames never stall on
     * slow kernel input driver initialization; ready devices are handed off
     * to the owner thread and dispatched synchronously into Aster. */
    pthread_mutex_t lock;
    pthread_t probe_thread;
    bool probe_started;
    bool probe_running;
    bool closing;
    int wake_fd;
    InputDev staged[MAX_INPUT_DEVICES];
    size_t staged_count;
    /* Snapshot of already-open devices read by the active probe worker. */
    dev_t known_rdevs[MAX_INPUT_DEVICES];
    char known_paths[MAX_INPUT_DEVICES][64];
    size_t known_count;
};

static bool test_bit(const unsigned long *bits, unsigned bit)
{
    const unsigned bits_per_long = (unsigned)(sizeof(unsigned long) * 8);
    return (bits[bit / bits_per_long] & (1UL << (bit % bits_per_long))) != 0;
}

static int clamp_int(int64_t v, uint32_t end)
{
    if (v < 0) return 0;
    if ((uint64_t)v >= end) return (int)(end - 1);
    return (int)v;
}

static float scale_axis(int32_t raw, int32_t lo, int32_t hi, uint32_t size)
{
    if (hi <= lo) return (float)clamp_int(raw, size);
    double norm = (double)(raw - lo) / (double)(hi - lo);
    if (norm < 0.0) norm = 0.0;
    if (norm > 1.0) norm = 1.0;
    return (float)(norm * (double)(size > 1 ? size - 1 : 0));
}

static void refresh_mouse_flag(AsterInputSource *src)
{
    src->has_mouse = false;
    for (size_t i = 0; i < src->count; ++i) {
        if (src->devices[i].kind == DEV_KIND_MOUSE) {
            src->has_mouse = true;
            return;
        }
    }
}

static bool already_open(const AsterInputSource *src, dev_t rdev, const char *path)
{
    for (size_t i = 0; i < src->count; ++i) {
        if ((rdev && src->devices[i].rdev == rdev) || !strcmp(src->devices[i].path, path))
            return true;
    }
    return false;
}

static bool has_nav_or_typing_keys(const unsigned long *key_bits)
{
    return test_bit(key_bits, KEY_UP) || test_bit(key_bits, KEY_DOWN) ||
        test_bit(key_bits, KEY_LEFT) || test_bit(key_bits, KEY_RIGHT) ||
        test_bit(key_bits, KEY_ENTER) || test_bit(key_bits, KEY_KPENTER) ||
        test_bit(key_bits, KEY_OK) || test_bit(key_bits, KEY_SELECT) ||
        test_bit(key_bits, KEY_BACK) || test_bit(key_bits, KEY_TAB) ||
        test_bit(key_bits, KEY_A);
}

static bool probe_device(int fd, uint32_t want_caps, bool force_open, InputDev *out)
{
    unsigned long ev_bits[4] = {0};
    unsigned long rel_bits[4] = {0};
    unsigned long abs_bits[4] = {0};
    unsigned long key_bits[32] = {0};
    bool have_ev = ioctl(fd, EVIOCGBIT(0, sizeof(ev_bits)), ev_bits) >= 0;
    if (!have_ev) {
        if (!force_open) return false;
        out->kind = DEV_KIND_MOUSE;
        snprintf(out->name, sizeof(out->name), "evdev");
        return true;
    }
    (void)ioctl(fd, EVIOCGBIT(EV_REL, sizeof(rel_bits)), rel_bits);
    (void)ioctl(fd, EVIOCGBIT(EV_ABS, sizeof(abs_bits)), abs_bits);
    (void)ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(key_bits)), key_bits);

    bool is_mouse = test_bit(ev_bits, EV_REL) &&
        test_bit(rel_bits, REL_X) && test_bit(rel_bits, REL_Y) &&
        test_bit(ev_bits, EV_KEY) && test_bit(key_bits, BTN_LEFT);
    bool is_mt = test_bit(ev_bits, EV_ABS) &&
        test_bit(abs_bits, ABS_MT_POSITION_X) && test_bit(abs_bits, ABS_MT_POSITION_Y);
    bool is_st = !is_mt && test_bit(ev_bits, EV_ABS) &&
        test_bit(abs_bits, ABS_X) && test_bit(abs_bits, ABS_Y) &&
        test_bit(ev_bits, EV_KEY) && test_bit(key_bits, BTN_TOUCH);
    bool is_rotary = !is_mouse && test_bit(ev_bits, EV_REL) &&
        (test_bit(rel_bits, REL_DIAL) ||
         (test_bit(rel_bits, REL_WHEEL) && !test_bit(rel_bits, REL_X) && !test_bit(rel_bits, REL_Y)));
    bool is_keypad = !is_mouse && !is_mt && !is_st && test_bit(ev_bits, EV_KEY) &&
        has_nav_or_typing_keys(key_bits);

    if (is_mt && (want_caps & ASTER_INPUT_CAP_TOUCH)) {
        struct input_absinfo ax = {0}, ay = {0};
        (void)ioctl(fd, EVIOCGABS(ABS_MT_POSITION_X), &ax);
        (void)ioctl(fd, EVIOCGABS(ABS_MT_POSITION_Y), &ay);
        out->kind = DEV_KIND_TOUCH_MT;
        out->min_x = ax.minimum; out->max_x = ax.maximum;
        out->min_y = ay.minimum; out->max_y = ay.maximum;
    } else if (is_st && (want_caps & ASTER_INPUT_CAP_TOUCH)) {
        struct input_absinfo ax = {0}, ay = {0};
        (void)ioctl(fd, EVIOCGABS(ABS_X), &ax);
        (void)ioctl(fd, EVIOCGABS(ABS_Y), &ay);
        out->kind = DEV_KIND_TOUCH_ST;
        out->min_x = ax.minimum; out->max_x = ax.maximum;
        out->min_y = ay.minimum; out->max_y = ay.maximum;
    } else if (is_rotary && (want_caps & ASTER_INPUT_CAP_ROTARY)) {
        out->kind = DEV_KIND_ROTARY;
    } else if (is_keypad && (want_caps & ASTER_INPUT_CAP_KEYBOARD)) {
        out->kind = DEV_KIND_KEYPAD;
    } else if ((is_mouse && (want_caps & ASTER_INPUT_CAP_MOUSE)) || force_open) {
        out->kind = DEV_KIND_MOUSE;
    } else {
        return false;
    }

    char name[64] = {0};
    if (ioctl(fd, EVIOCGNAME(sizeof(name) - 1), name) > 0 && name[0]) {
        snprintf(out->name, sizeof(out->name), "%s", name);
    } else {
        const char *fallback = out->kind == DEV_KIND_MOUSE ? "mouse"
            : out->kind == DEV_KIND_ROTARY ? "rotary"
            : out->kind == DEV_KIND_KEYPAD ? "keypad" : "touch";
        snprintf(out->name, sizeof(out->name), "%s", fallback);
    }
    for (unsigned s = 0; s < MAX_TOUCH_SLOTS; ++s) out->slots[s].tracking_id = -1;
    return true;
}

static uint32_t default_caps(const AsterInputSource *src)
{
    return src->config.capabilities ? src->config.capabilities
        : (ASTER_INPUT_CAP_MOUSE | ASTER_INPUT_CAP_TOUCH | ASTER_INPUT_CAP_KEYBOARD | ASTER_INPUT_CAP_ROTARY);
}

static bool try_attach_direct(AsterInputSource *src, const char *path, bool force_open)
{
    if (src->count >= MAX_INPUT_DEVICES) return false;
    struct stat st;
    dev_t rdev = (stat(path, &st) == 0) ? st.st_rdev : 0;
    if (already_open(src, rdev, path)) return false;
    int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return false;
    InputDev dev = {0};
    dev.fd = fd;
    dev.rdev = rdev;
    snprintf(dev.path, sizeof(dev.path), "%s", path);
    uint32_t caps = default_caps(src);
    if (!probe_device(fd, caps, force_open, &dev)) {
        close(fd);
        return false;
    }
    src->devices[src->count++] = dev;
    refresh_mouse_flag(src);
    return true;
}

static bool read_sysfs_bitmask(const char *path, unsigned long *bits, size_t nwords)
{
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return false;
    char buf[512];
    ssize_t n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n <= 0) return false;
    buf[n] = '\0';
    unsigned long words[32];
    size_t count = 0;
    const char *p = buf;
    while (*p && count < 32) {
        while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') ++p;
        if (!*p) break;
        char *end = NULL;
        unsigned long v = strtoul(p, &end, 16);
        if (end == p) break;
        words[count++] = v;
        p = end;
    }
    if (!count) return false;
    memset(bits, 0, nwords * sizeof(*bits));
    /* Linux sysfs exports capability bitmasks MSB-word first. */
    for (size_t i = 0; i < count && i < nwords; ++i) {
        bits[i] = words[count - 1 - i];
    }
    return true;
}

static bool sysfs_might_match(int idx, uint32_t want_caps)
{
    char path[96];
    unsigned long ev_bits[4] = {0};
    snprintf(path, sizeof(path), "/sys/class/input/event%d/device/capabilities/ev", idx);
    if (!read_sysfs_bitmask(path, ev_bits, 4)) return true;

    unsigned long rel_bits[4] = {0};
    unsigned long abs_bits[4] = {0};
    unsigned long key_bits[32] = {0};
    if (test_bit(ev_bits, EV_REL)) {
        snprintf(path, sizeof(path), "/sys/class/input/event%d/device/capabilities/rel", idx);
        (void)read_sysfs_bitmask(path, rel_bits, 4);
    }
    if (test_bit(ev_bits, EV_ABS)) {
        snprintf(path, sizeof(path), "/sys/class/input/event%d/device/capabilities/abs", idx);
        (void)read_sysfs_bitmask(path, abs_bits, 4);
    }
    if (test_bit(ev_bits, EV_KEY)) {
        snprintf(path, sizeof(path), "/sys/class/input/event%d/device/capabilities/key", idx);
        (void)read_sysfs_bitmask(path, key_bits, 32);
    }

    bool is_mouse = test_bit(ev_bits, EV_REL) &&
        test_bit(rel_bits, REL_X) && test_bit(rel_bits, REL_Y) &&
        test_bit(ev_bits, EV_KEY) && test_bit(key_bits, BTN_LEFT);
    bool is_mt = test_bit(ev_bits, EV_ABS) &&
        test_bit(abs_bits, ABS_MT_POSITION_X) && test_bit(abs_bits, ABS_MT_POSITION_Y);
    bool is_st = !is_mt && test_bit(ev_bits, EV_ABS) &&
        test_bit(abs_bits, ABS_X) && test_bit(abs_bits, ABS_Y) &&
        test_bit(ev_bits, EV_KEY) && test_bit(key_bits, BTN_TOUCH);

    bool is_rotary = !is_mouse && test_bit(ev_bits, EV_REL) &&
        (test_bit(rel_bits, REL_DIAL) ||
         (test_bit(rel_bits, REL_WHEEL) && !test_bit(rel_bits, REL_X) && !test_bit(rel_bits, REL_Y)));
    bool is_keypad = !is_mouse && !is_mt && !is_st && test_bit(ev_bits, EV_KEY) &&
        has_nav_or_typing_keys(key_bits);

    if ((is_mt || is_st) && (want_caps & ASTER_INPUT_CAP_TOUCH)) return true;
    if (is_rotary && (want_caps & ASTER_INPUT_CAP_ROTARY)) return true;
    if (is_keypad && (want_caps & ASTER_INPUT_CAP_KEYBOARD)) return true;
    if (is_mouse && (want_caps & ASTER_INPUT_CAP_MOUSE)) return true;
    return false;
}

static int compare_ints(const void *a, const void *b)
{
    int ia = *(const int *)a, ib = *(const int *)b;
    return (ia > ib) - (ia < ib);
}

static bool known_contains(const AsterInputSource *src, dev_t rdev, const char *path)
{
    for (size_t i = 0; i < src->known_count; ++i) {
        if ((rdev && src->known_rdevs[i] == rdev) || !strcmp(src->known_paths[i], path))
            return true;
    }
    return false;
}

static bool probe_is_closing(AsterInputSource *src)
{
    pthread_mutex_lock(&src->lock);
    bool closing = src->closing;
    pthread_mutex_unlock(&src->lock);
    return closing;
}

static void *probe_thread_main(void *arg)
{
    AsterInputSource *src = arg;
    uint32_t caps = default_caps(src);
    InputDev found[MAX_INPUT_DEVICES];
    size_t found_count = 0;

    DIR *dir = opendir("/dev/input");
    if (dir) {
        int indices[64];
        size_t n = 0;
        struct dirent *ent;
        while ((ent = readdir(dir)) != NULL && n < 64) {
            if (strncmp(ent->d_name, "event", 5) != 0) continue;
            char *end = NULL;
            long idx = strtol(ent->d_name + 5, &end, 10);
            if (!end || *end != '\0' || idx < 0 || idx > 1024) continue;
            indices[n++] = (int)idx;
        }
        closedir(dir);
        if (n > 1) qsort(indices, n, sizeof(indices[0]), compare_ints);

        for (size_t i = 0; i < n && found_count < MAX_INPUT_DEVICES; ++i) {
            if (probe_is_closing(src)) break;
            if (!sysfs_might_match(indices[i], caps)) continue;
            char path[64];
            snprintf(path, sizeof(path), "/dev/input/event%d", indices[i]);
            struct stat st;
            dev_t rdev = (stat(path, &st) == 0) ? st.st_rdev : 0;
            if (known_contains(src, rdev, path)) continue;
            int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
            if (fd < 0) continue;
            if (probe_is_closing(src)) {
                close(fd);
                break;
            }
            InputDev dev = {0};
            dev.fd = fd;
            dev.rdev = rdev;
            snprintf(dev.path, sizeof(dev.path), "%s", path);
            if (!probe_device(fd, caps, false, &dev)) {
                close(fd);
                continue;
            }
            found[found_count++] = dev;
        }
    }

    pthread_mutex_lock(&src->lock);
    if (src->closing) {
        for (size_t i = 0; i < found_count; ++i) close(found[i].fd);
    } else {
        for (size_t i = 0; i < found_count; ++i) {
            if (src->staged_count < MAX_INPUT_DEVICES) {
                src->staged[src->staged_count++] = found[i];
            } else {
                close(found[i].fd);
            }
        }
    }
    src->probe_running = false;
    int wake_fd = src->wake_fd;
    pthread_mutex_unlock(&src->lock);

    if (wake_fd >= 0) {
        uint64_t one = 1;
        ssize_t written = write(wake_fd, &one, sizeof(one));
        (void)written;
    }
    return NULL;
}

static size_t scan_evdev_sync(AsterInputSource *src)
{
    if (src->explicit_device) return src->count;
    uint32_t caps = default_caps(src);
    DIR *dir = opendir("/dev/input");
    if (!dir) return src->count;
    int indices[64];
    size_t n = 0;
    struct dirent *ent;
    while ((ent = readdir(dir)) != NULL && n < 64) {
        if (strncmp(ent->d_name, "event", 5) != 0) continue;
        char *end = NULL;
        long idx = strtol(ent->d_name + 5, &end, 10);
        if (!end || *end != '\0' || idx < 0 || idx > 1024) continue;
        indices[n++] = (int)idx;
    }
    closedir(dir);
    if (n > 1) qsort(indices, n, sizeof(indices[0]), compare_ints);
    for (size_t i = 0; i < n && src->count < MAX_INPUT_DEVICES; ++i) {
        if (!sysfs_might_match(indices[i], caps)) continue;
        char path[64];
        snprintf(path, sizeof(path), "/dev/input/event%d", indices[i]);
        (void)try_attach_direct(src, path, false);
    }
    return src->count;
}

static void adopt_staged(AsterInputSource *src)
{
    if (!src || src->explicit_device) return;
    InputDev ready[MAX_INPUT_DEVICES];
    size_t ready_count = 0;
    bool need_join = false;

    pthread_mutex_lock(&src->lock);
    if (src->staged_count > 0) {
        ready_count = src->staged_count;
        memcpy(ready, src->staged, ready_count * sizeof(ready[0]));
        src->staged_count = 0;
    }
    if (src->probe_started && !src->probe_running) {
        need_join = true;
    }
    pthread_mutex_unlock(&src->lock);

    if (need_join) {
        (void)pthread_join(src->probe_thread, NULL);
        src->probe_started = false;
        if (src->wake_fd >= 0) {
            uint64_t val = 0;
            ssize_t n = read(src->wake_fd, &val, sizeof(val));
            (void)n;
        }
    }

    if (ready_count > 0) {
        for (size_t i = 0; i < ready_count; ++i) {
            if (src->count < MAX_INPUT_DEVICES && !already_open(src, ready[i].rdev, ready[i].path)) {
                src->devices[src->count++] = ready[i];
            } else {
                close(ready[i].fd);
            }
        }
        refresh_mouse_flag(src);
    }
}

static void start_async_probe(AsterInputSource *src)
{
    if (src->explicit_device || src->count >= MAX_INPUT_DEVICES) return;
    adopt_staged(src);
    pthread_mutex_lock(&src->lock);
    if (src->probe_running || src->probe_started) {
        pthread_mutex_unlock(&src->lock);
        return;
    }
    src->known_count = src->count;
    for (size_t i = 0; i < src->count; ++i) {
        src->known_rdevs[i] = src->devices[i].rdev;
        snprintf(src->known_paths[i], sizeof(src->known_paths[i]), "%s", src->devices[i].path);
    }
    src->probe_running = true;
    pthread_mutex_unlock(&src->lock);

    if (pthread_create(&src->probe_thread, NULL, probe_thread_main, src) == 0) {
        src->probe_started = true;
        return;
    }
    pthread_mutex_lock(&src->lock);
    src->probe_running = false;
    pthread_mutex_unlock(&src->lock);
    (void)scan_evdev_sync(src);
}

static AsterStatus post_mouse(AsterInputSource *src, Aster *a, AsterInputType type, int button, int wheel)
{
    float vx = (float)((double)src->cursor_x * src->config.viewport_width / src->config.display_width);
    float vy = (float)((double)src->cursor_y * src->config.viewport_height / src->config.display_height);
    AsterInput input = {
        .type = type,
        .pointer_type = ASTER_POINTER_MOUSE,
        .pointer_id = MOUSE_POINTER_ID,
        .x = vx,
        .y = vy,
        .button = button,
        .buttons = src->buttons,
        .delta_y = (float)(-wheel) * 72.0f
    };
    return aster_input_post_coalesced(a, &input);
}

static AsterStatus poll_mouse(AsterInputSource *src, InputDev *dev, Aster *a, bool *disconnected)
{
    struct input_event events[64];
    bool moved = false;
    for (;;) {
        ssize_t bytes = read(dev->fd, events, sizeof(events));
        if (bytes < 0) {
            if (errno == EAGAIN || errno == EINTR) break;
            *disconnected = true;
            break;
        }
        if (bytes == 0 || bytes % (ssize_t)sizeof(events[0]) != 0) {
            *disconnected = true;
            break;
        }
        size_t count = (size_t)bytes / sizeof(events[0]);
        for (size_t i = 0; i < count; ++i) {
            const struct input_event *ev = &events[i];
            if (ev->type == EV_REL && (ev->code == REL_X || ev->code == REL_Y)) {
                if (ev->code == REL_X)
                    src->cursor_x = clamp_int((int64_t)src->cursor_x + ev->value, src->config.display_width);
                else
                    src->cursor_y = clamp_int((int64_t)src->cursor_y + ev->value, src->config.display_height);
                moved = true;
            } else if (ev->type == EV_KEY && (ev->value == 0 || ev->value == 1)) {
                int b = ev->code == BTN_LEFT ? 0 : ev->code == BTN_MIDDLE ? 1 : ev->code == BTN_RIGHT ? 2 : -1;
                if (b >= 0) {
                    if (moved) {
                        AsterStatus s = post_mouse(src, a, ASTER_POINTER_MOVE, -1, 0);
                        moved = false;
                        if (s != ASTER_OK) return s;
                    }
                    unsigned mask = b == 0 ? 1u : b == 1 ? 4u : 2u;
                    if (ev->value) src->buttons |= mask;
                    else src->buttons &= ~mask;
                    AsterStatus s = post_mouse(src, a, ev->value ? ASTER_POINTER_DOWN : ASTER_POINTER_UP, b, 0);
                    if (s != ASTER_OK) return s;
                }
            } else if (ev->type == EV_REL && ev->code == REL_WHEEL && ev->value != 0) {
                if (moved) {
                    AsterStatus s = post_mouse(src, a, ASTER_POINTER_MOVE, -1, 0);
                    moved = false;
                    if (s != ASTER_OK) return s;
                }
                AsterStatus s = post_mouse(src, a, ASTER_WHEEL, -1, ev->value);
                if (s != ASTER_OK) return s;
            }
        }
    }
    if (moved) return post_mouse(src, a, ASTER_POINTER_MOVE, -1, 0);
    return ASTER_OK;
}

static AsterStatus flush_mt_slots(AsterInputSource *src, InputDev *dev, Aster *a, bool emit_moves)
{
    for (unsigned i = 0; i < MAX_TOUCH_SLOTS; ++i) {
        TouchSlot *slot = &dev->slots[i];
        if (!slot->down_pending && !slot->up_pending && (!emit_moves || !slot->dirty)) continue;
        float vx = scale_axis(slot->raw_x, dev->min_x, dev->max_x, src->config.viewport_width);
        float vy = scale_axis(slot->raw_y, dev->min_y, dev->max_y, src->config.viewport_height);
        uint64_t pid = TOUCH_POINTER_BASE + i;
        if (slot->down_pending) {
            AsterInput e = {
                .type = ASTER_POINTER_DOWN, .pointer_type = ASTER_POINTER_TOUCH,
                .pointer_id = pid, .x = vx, .y = vy, .button = 0, .buttons = 1, .pressure = 0.5f
            };
            slot->down_pending = false;
            slot->dirty = false;
            AsterStatus s = aster_input_post_coalesced(a, &e);
            if (s != ASTER_OK) return s;
        }
        if (slot->up_pending) {
            AsterInput e = {
                .type = ASTER_POINTER_UP, .pointer_type = ASTER_POINTER_TOUCH,
                .pointer_id = pid, .x = vx, .y = vy, .button = 0, .buttons = 0, .pressure = 0.0f
            };
            slot->up_pending = false;
            slot->dirty = false;
            AsterStatus s = aster_input_post_coalesced(a, &e);
            if (s != ASTER_OK) return s;
        } else if (emit_moves && slot->active && slot->dirty) {
            AsterInput e = {
                .type = ASTER_POINTER_MOVE, .pointer_type = ASTER_POINTER_TOUCH,
                .pointer_id = pid, .x = vx, .y = vy, .button = -1, .buttons = 1, .pressure = 0.5f
            };
            slot->dirty = false;
            AsterStatus s = aster_input_post_coalesced(a, &e);
            if (s != ASTER_OK) return s;
        }
    }
    return ASTER_OK;
}

static AsterStatus poll_touch_mt(AsterInputSource *src, InputDev *dev, Aster *a, bool *disconnected)
{
    struct input_event events[64];
    for (;;) {
        ssize_t bytes = read(dev->fd, events, sizeof(events));
        if (bytes < 0) {
            if (errno == EAGAIN || errno == EINTR) break;
            *disconnected = true;
            break;
        }
        if (bytes == 0 || bytes % (ssize_t)sizeof(events[0]) != 0) {
            *disconnected = true;
            break;
        }
        size_t count = (size_t)bytes / sizeof(events[0]);
        for (size_t i = 0; i < count; ++i) {
            const struct input_event *ev = &events[i];
            if (ev->type == EV_ABS) {
                if (ev->code == ABS_MT_SLOT) {
                    dev->cur_slot = (ev->value >= 0 && ev->value < MAX_TOUCH_SLOTS) ? (unsigned)ev->value : 0;
                } else if (ev->code == ABS_MT_TRACKING_ID) {
                    TouchSlot *slot = &dev->slots[dev->cur_slot];
                    if (ev->value >= 0) {
                        slot->tracking_id = ev->value;
                        if (!slot->active) { slot->active = true; slot->down_pending = true; }
                    } else if (slot->active) {
                        slot->tracking_id = -1;
                        slot->active = false;
                        slot->up_pending = true;
                    }
                } else if (ev->code == ABS_MT_POSITION_X) {
                    TouchSlot *slot = &dev->slots[dev->cur_slot];
                    slot->raw_x = ev->value;
                    slot->dirty = true;
                } else if (ev->code == ABS_MT_POSITION_Y) {
                    TouchSlot *slot = &dev->slots[dev->cur_slot];
                    slot->raw_y = ev->value;
                    slot->dirty = true;
                }
            } else if (ev->type == EV_SYN && ev->code == SYN_REPORT) {
                /* Flush touch down/up transitions immediately; coalesce moves until drain completes. */
                AsterStatus s = flush_mt_slots(src, dev, a, false);
                if (s != ASTER_OK) return s;
            }
        }
    }
    return flush_mt_slots(src, dev, a, true);
}

static AsterStatus poll_touch_st(AsterInputSource *src, InputDev *dev, Aster *a, bool *disconnected)
{
    struct input_event events[64];
    for (;;) {
        ssize_t bytes = read(dev->fd, events, sizeof(events));
        if (bytes < 0) {
            if (errno == EAGAIN || errno == EINTR) break;
            *disconnected = true;
            break;
        }
        if (bytes == 0 || bytes % (ssize_t)sizeof(events[0]) != 0) {
            *disconnected = true;
            break;
        }
        size_t count = (size_t)bytes / sizeof(events[0]);
        for (size_t i = 0; i < count; ++i) {
            const struct input_event *ev = &events[i];
            if (ev->type == EV_ABS && ev->code == ABS_X) { dev->st_x = ev->value; dev->st_dirty = true; }
            else if (ev->type == EV_ABS && ev->code == ABS_Y) { dev->st_y = ev->value; dev->st_dirty = true; }
            else if (ev->type == EV_KEY && ev->code == BTN_TOUCH) { dev->st_touching = ev->value != 0; }
            else if (ev->type == EV_SYN && ev->code == SYN_REPORT) {
                float vx = scale_axis(dev->st_x, dev->min_x, dev->max_x, src->config.viewport_width);
                float vy = scale_axis(dev->st_y, dev->min_y, dev->max_y, src->config.viewport_height);
                if (dev->st_touching && !dev->st_prev_touching) {
                    dev->st_prev_touching = true;
                    dev->st_dirty = false;
                    AsterInput e = {
                        .type = ASTER_POINTER_DOWN, .pointer_type = ASTER_POINTER_TOUCH,
                        .pointer_id = TOUCH_POINTER_BASE, .x = vx, .y = vy, .button = 0, .buttons = 1, .pressure = 0.5f
                    };
                    AsterStatus s = aster_input_post_coalesced(a, &e);
                    if (s != ASTER_OK) return s;
                } else if (!dev->st_touching && dev->st_prev_touching) {
                    dev->st_prev_touching = false;
                    dev->st_dirty = false;
                    AsterInput e = {
                        .type = ASTER_POINTER_UP, .pointer_type = ASTER_POINTER_TOUCH,
                        .pointer_id = TOUCH_POINTER_BASE, .x = vx, .y = vy, .button = 0, .buttons = 0, .pressure = 0.0f
                    };
                    AsterStatus s = aster_input_post_coalesced(a, &e);
                    if (s != ASTER_OK) return s;
                }
            }
        }
    }
    if (dev->st_prev_touching && dev->st_dirty) {
        dev->st_dirty = false;
        float vx = scale_axis(dev->st_x, dev->min_x, dev->max_x, src->config.viewport_width);
        float vy = scale_axis(dev->st_y, dev->min_y, dev->max_y, src->config.viewport_height);
        AsterInput e = {
            .type = ASTER_POINTER_MOVE, .pointer_type = ASTER_POINTER_TOUCH,
            .pointer_id = TOUCH_POINTER_BASE, .x = vx, .y = vy, .button = -1, .buttons = 1, .pressure = 0.5f
        };
        return aster_input_post_coalesced(a, &e);
    }
    return ASTER_OK;
}

static bool evdev_key_to_dom(uint16_t code, bool shift, char key[32], char dom_code[32], char *text_char)
{
    *text_char = 0;
    static const struct { uint16_t ev; const char *key; const char *code; } special[] = {
        {KEY_UP, "ArrowUp", "ArrowUp"}, {KEY_DOWN, "ArrowDown", "ArrowDown"},
        {KEY_LEFT, "ArrowLeft", "ArrowLeft"}, {KEY_RIGHT, "ArrowRight", "ArrowRight"},
        {KEY_ENTER, "Enter", "Enter"}, {KEY_KPENTER, "Enter", "NumpadEnter"},
        {KEY_OK, "Select", "Select"}, {KEY_SELECT, "Select", "Select"},
        {KEY_ESC, "Escape", "Escape"}, {KEY_BACK, "GoBack", "BrowserBack"},
        {KEY_EXIT, "GoBack", "BrowserBack"}, {KEY_TAB, "Tab", "Tab"},
        {KEY_SPACE, " ", "Space"}, {KEY_BACKSPACE, "Backspace", "Backspace"},
        {KEY_DELETE, "Delete", "Delete"}, {KEY_HOME, "Home", "Home"},
        {KEY_END, "End", "End"}, {KEY_PAGEUP, "PageUp", "PageUp"},
        {KEY_PAGEDOWN, "PageDown", "PageDown"},
        {KEY_NEXT, "NavigateNext", "NavigateNext"}, {KEY_PREVIOUS, "NavigatePrevious", "NavigatePrevious"},
        {KEY_LEFTSHIFT, "Shift", "ShiftLeft"}, {KEY_RIGHTSHIFT, "Shift", "ShiftRight"},
        {KEY_LEFTCTRL, "Control", "ControlLeft"}, {KEY_RIGHTCTRL, "Control", "ControlRight"},
        {KEY_LEFTALT, "Alt", "AltLeft"}, {KEY_RIGHTALT, "Alt", "AltRight"},
        {KEY_LEFTMETA, "Meta", "MetaLeft"}, {KEY_RIGHTMETA, "Meta", "MetaRight"}
    };
    for (size_t i = 0; i < sizeof(special) / sizeof(special[0]); ++i) {
        if (special[i].ev == code) {
            snprintf(key, 32, "%s", special[i].key);
            snprintf(dom_code, 32, "%s", special[i].code);
            if (code == KEY_SPACE) *text_char = ' ';
            return true;
        }
    }
    static const struct { uint16_t ev; char normal, shifted; const char *code; } ascii[] = {
        {KEY_1,'1','!',"Digit1"},{KEY_2,'2','@',"Digit2"},{KEY_3,'3','#',"Digit3"},{KEY_4,'4','$',"Digit4"},
        {KEY_5,'5','%',"Digit5"},{KEY_6,'6','^',"Digit6"},{KEY_7,'7','&',"Digit7"},{KEY_8,'8','*',"Digit8"},
        {KEY_9,'9','(',"Digit9"},{KEY_0,'0',')',"Digit0"},{KEY_MINUS,'-','_',"Minus"},{KEY_EQUAL,'=','+',"Equal"},
        {KEY_Q,'q','Q',"KeyQ"},{KEY_W,'w','W',"KeyW"},{KEY_E,'e','E',"KeyE"},{KEY_R,'r','R',"KeyR"},
        {KEY_T,'t','T',"KeyT"},{KEY_Y,'y','Y',"KeyY"},{KEY_U,'u','U',"KeyU"},{KEY_I,'i','I',"KeyI"},
        {KEY_O,'o','O',"KeyO"},{KEY_P,'p','P',"KeyP"},{KEY_A,'a','A',"KeyA"},{KEY_S,'s','S',"KeyS"},
        {KEY_D,'d','D',"KeyD"},{KEY_F,'f','F',"KeyF"},{KEY_G,'g','G',"KeyG"},{KEY_H,'h','H',"KeyH"},
        {KEY_J,'j','J',"KeyJ"},{KEY_K,'k','K',"KeyK"},{KEY_L,'l','L',"KeyL"},{KEY_Z,'z','Z',"KeyZ"},
        {KEY_X,'x','X',"KeyX"},{KEY_C,'c','C',"KeyC"},{KEY_V,'v','V',"KeyV"},{KEY_B,'b','B',"KeyB"},
        {KEY_N,'n','N',"KeyN"},{KEY_M,'m','M',"KeyM"},{KEY_COMMA,',','<',"Comma"},{KEY_DOT,'.','>',"Period"},
        {KEY_SLASH,'/','?',"Slash"},{KEY_SEMICOLON,';',':',"Semicolon"},{KEY_APOSTROPHE,'\'','"',"Quote"}
    };
    for (size_t i = 0; i < sizeof(ascii) / sizeof(ascii[0]); ++i) {
        if (ascii[i].ev == code) {
            char ch = shift ? ascii[i].shifted : ascii[i].normal;
            key[0] = ch; key[1] = '\0';
            snprintf(dom_code, 32, "%s", ascii[i].code);
            *text_char = ch;
            return true;
        }
    }
    return false;
}

static AsterStatus post_rotary_steps(AsterInputSource *src, Aster *a, int steps)
{
    if (!steps) return ASTER_OK;
    bool forward = steps > 0;
    int count = steps > 0 ? steps : -steps;
    if (count > 16) count = 16;
    for (int k = 0; k < count; ++k) {
        AsterInput down = {.type = ASTER_KEY_DOWN, .modifiers = src->key_modifiers, .button = -1};
        snprintf(down.key, sizeof(down.key), "%s", forward ? "NavigateNext" : "NavigatePrevious");
        snprintf(down.code, sizeof(down.code), "%s", down.key);
        AsterStatus s = aster_input_post(a, &down);
        if (s != ASTER_OK) return s;
        AsterInput up = down;
        up.type = ASTER_KEY_UP;
        s = aster_input_post(a, &up);
        if (s != ASTER_OK) return s;
    }
    return ASTER_OK;
}

static AsterStatus poll_keypad_or_rotary(AsterInputSource *src, InputDev *dev, Aster *a, bool *disconnected)
{
    struct input_event events[64];
    for (;;) {
        ssize_t bytes = read(dev->fd, events, sizeof(events));
        if (bytes < 0) {
            if (errno == EAGAIN || errno == EINTR) break;
            *disconnected = true;
            break;
        }
        if (bytes == 0 || bytes % (ssize_t)sizeof(events[0]) != 0) {
            *disconnected = true;
            break;
        }
        size_t count = (size_t)bytes / sizeof(events[0]);
        for (size_t i = 0; i < count; ++i) {
            const struct input_event *ev = &events[i];
            if (ev->type == EV_REL && (ev->code == REL_DIAL || ev->code == REL_WHEEL) && ev->value != 0) {
                AsterStatus s = post_rotary_steps(src, a, ev->value);
                if (s != ASTER_OK) return s;
            } else if (ev->type == EV_KEY && (ev->value == 0 || ev->value == 1 || ev->value == 2)) {
                uint32_t mod = 0;
                if (ev->code == KEY_LEFTSHIFT || ev->code == KEY_RIGHTSHIFT) mod = ASTER_MOD_SHIFT;
                else if (ev->code == KEY_LEFTCTRL || ev->code == KEY_RIGHTCTRL) mod = ASTER_MOD_CONTROL;
                else if (ev->code == KEY_LEFTALT || ev->code == KEY_RIGHTALT) mod = ASTER_MOD_ALT;
                else if (ev->code == KEY_LEFTMETA || ev->code == KEY_RIGHTMETA) mod = ASTER_MOD_META;
                if (mod) {
                    if (ev->value) src->key_modifiers |= mod;
                    else src->key_modifiers &= ~mod;
                }
                AsterInput inp = {
                    .type = ev->value ? ASTER_KEY_DOWN : ASTER_KEY_UP,
                    .modifiers = src->key_modifiers,
                    .button = -1,
                    .repeat = ev->value == 2
                };
                char ch = 0;
                if (!evdev_key_to_dom(ev->code, (src->key_modifiers & ASTER_MOD_SHIFT) != 0,
                                      inp.key, inp.code, &ch))
                    continue;
                AsterStatus s = aster_input_post(a, &inp);
                if (s != ASTER_OK) return s;
                if (ev->value && ch && !(src->key_modifiers & (ASTER_MOD_CONTROL | ASTER_MOD_ALT | ASTER_MOD_META))) {
                    char buf[2] = {ch, '\0'};
                    AsterInput txt = {.type = ASTER_TEXT_INPUT, .modifiers = src->key_modifiers,
                                      .button = -1, .text = buf, .text_length = 1};
                    s = aster_input_post(a, &txt);
                    if (s != ASTER_OK) return s;
                }
            }
        }
    }
    return ASTER_OK;
}

AsterStatus aster_input_source_open(const AsterInputSourceConfig *config, AsterInputSource **out)
{
    if (!config || !out || !config->viewport_width || !config->viewport_height) return ASTER_INVALID;
    *out = NULL;
    AsterInputSource *src = calloc(1, sizeof(*src));
    if (!src) return ASTER_NOMEM;
    src->config = *config;
    if (!src->config.display_width) src->config.display_width = src->config.viewport_width;
    if (!src->config.display_height) src->config.display_height = src->config.viewport_height;
    src->cursor_x = (int)(src->config.display_width / 2);
    src->cursor_y = (int)(src->config.display_height / 2);
    src->wake_fd = -1;
    if (pthread_mutex_init(&src->lock, NULL) != 0) {
        free(src);
        return ASTER_NOMEM;
    }
    if (config->device_path && config->device_path[0]) {
        src->explicit_device = true;
        if (!try_attach_direct(src, config->device_path, true)) {
            pthread_mutex_destroy(&src->lock);
            free(src);
            return ASTER_IO;
        }
    } else {
        src->wake_fd = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
        start_async_probe(src);
    }
    *out = src;
    return ASTER_OK;
}

void aster_input_source_close(AsterInputSource *source)
{
    if (!source) return;
    pthread_mutex_lock(&source->lock);
    source->closing = true;
    pthread_mutex_unlock(&source->lock);
    if (source->probe_started) {
        (void)pthread_join(source->probe_thread, NULL);
        source->probe_started = false;
    }
    for (size_t i = 0; i < source->staged_count; ++i) {
        if (source->staged[i].fd >= 0) close(source->staged[i].fd);
    }
    for (size_t i = 0; i < source->count; ++i) {
        if (source->devices[i].fd >= 0) close(source->devices[i].fd);
    }
    if (source->wake_fd >= 0) close(source->wake_fd);
    pthread_mutex_destroy(&source->lock);
    free(source);
}

size_t aster_input_source_fds(const AsterInputSource *source, int *fds, size_t max_fds)
{
    if (!source || !fds || !max_fds) return 0;
    AsterInputSource *mut = (AsterInputSource *)source;
    adopt_staged(mut);
    size_t n = mut->count < max_fds ? mut->count : max_fds;
    for (size_t i = 0; i < n; ++i) fds[i] = mut->devices[i].fd;
    pthread_mutex_lock(&mut->lock);
    bool running = mut->probe_running;
    pthread_mutex_unlock(&mut->lock);
    if (running && mut->wake_fd >= 0 && n < max_fds) {
        fds[n++] = mut->wake_fd;
    }
    return n;
}

AsterStatus aster_input_source_poll(AsterInputSource *source, Aster *instance)
{
    if (!source || !instance) return ASTER_INVALID;
    adopt_staged(source);
    for (size_t i = 0; i < source->count;) {
        InputDev *dev = &source->devices[i];
        bool disconnected = false;
        AsterStatus s = ASTER_OK;
        if (dev->kind == DEV_KIND_MOUSE) s = poll_mouse(source, dev, instance, &disconnected);
        else if (dev->kind == DEV_KIND_TOUCH_MT) s = poll_touch_mt(source, dev, instance, &disconnected);
        else if (dev->kind == DEV_KIND_TOUCH_ST) s = poll_touch_st(source, dev, instance, &disconnected);
        else s = poll_keypad_or_rotary(source, dev, instance, &disconnected);
        if (disconnected) {
            close(dev->fd);
            source->devices[i] = source->devices[--source->count];
            refresh_mouse_flag(source);
            continue;
        }
        if (s != ASTER_OK) return s;
        ++i;
    }
    return ASTER_OK;
}

size_t aster_input_source_rescan(AsterInputSource *source)
{
    if (!source) return 0;
    start_async_probe(source);
    return source->count;
}

size_t aster_input_source_count(const AsterInputSource *source)
{
    if (!source) return 0;
    AsterInputSource *mut = (AsterInputSource *)source;
    adopt_staged(mut);
    return mut->count;
}

size_t aster_input_source_describe(const AsterInputSource *source, char *buffer, size_t capacity)
{
    if (!buffer || !capacity) return 0;
    if (!source) return (size_t)snprintf(buffer, capacity, "none");
    AsterInputSource *mut = (AsterInputSource *)source;
    adopt_staged(mut);
    if (!mut->count) {
        pthread_mutex_lock(&mut->lock);
        bool running = mut->probe_running;
        pthread_mutex_unlock(&mut->lock);
        return (size_t)snprintf(buffer, capacity, "%s", running ? "probing" : "none");
    }
    size_t off = 0;
    for (size_t i = 0; i < mut->count && off + 1 < capacity; ++i) {
        const InputDev *d = &mut->devices[i];
        const char *base = strrchr(d->path, '/');
        base = base ? base + 1 : d->path;
        int n = snprintf(buffer + off, capacity - off, "%s%s(%s)", i ? "," : "", base, d->name);
        if (n < 0) break;
        off += (size_t)n < capacity - off ? (size_t)n : capacity - off - 1;
    }
    return off;
}

bool aster_input_source_cursor(const AsterInputSource *source, float *x, float *y)
{
    if (!source) return false;
    AsterInputSource *mut = (AsterInputSource *)source;
    adopt_staged(mut);
    if (!mut->has_mouse) return false;
    if (x) *x = (float)((double)mut->cursor_x * mut->config.viewport_width / mut->config.display_width);
    if (y) *y = (float)((double)mut->cursor_y * mut->config.viewport_height / mut->config.display_height);
    return true;
}

#else

struct AsterInputSource {
    AsterInputSourceConfig config;
};

AsterStatus aster_input_source_open(const AsterInputSourceConfig *config, AsterInputSource **out)
{
    if (!config || !out || !config->viewport_width || !config->viewport_height) return ASTER_INVALID;
    *out = NULL;
    if (config->device_path && config->device_path[0]) return ASTER_UNSUPPORTED;
    AsterInputSource *src = calloc(1, sizeof(*src));
    if (!src) return ASTER_NOMEM;
    src->config = *config;
    *out = src;
    return ASTER_OK;
}

void aster_input_source_close(AsterInputSource *source) { free(source); }
size_t aster_input_source_fds(const AsterInputSource *source, int *fds, size_t max_fds)
{ (void)source; (void)fds; (void)max_fds; return 0; }
AsterStatus aster_input_source_poll(AsterInputSource *source, Aster *instance)
{ return (!source || !instance) ? ASTER_INVALID : ASTER_OK; }
size_t aster_input_source_rescan(AsterInputSource *source) { (void)source; return 0; }
size_t aster_input_source_count(const AsterInputSource *source) { (void)source; return 0; }
size_t aster_input_source_describe(const AsterInputSource *source, char *buffer, size_t capacity)
{ (void)source; return (!buffer || !capacity) ? 0 : (size_t)snprintf(buffer, capacity, "none"); }
bool aster_input_source_cursor(const AsterInputSource *source, float *x, float *y)
{ (void)source; (void)x; (void)y; return false; }

#endif
