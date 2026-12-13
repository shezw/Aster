/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_INPUT_H
#define ASTER_INPUT_H
#include "aster.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef enum {
    ASTER_POINTER_DOWN, ASTER_POINTER_MOVE, ASTER_POINTER_UP, ASTER_POINTER_CANCEL,
    ASTER_WHEEL, ASTER_KEY_DOWN, ASTER_KEY_UP, ASTER_TEXT_INPUT,
    /* START captures the focused selection. UPDATE replaces the whole preedit
     * range. END commits its text, or cancels with empty text; do not duplicate
     * the committed text in a following TEXT_INPUT event. */
    ASTER_COMPOSITION_START, ASTER_COMPOSITION_UPDATE, ASTER_COMPOSITION_END,
    ASTER_FOCUS_IN, ASTER_FOCUS_OUT, ASTER_VIEWPORT_RESIZE,
    /* A mouse crossing the host surface, including when the window moves.
     * Provide viewport coordinates; these update boundaries without a move. */
    ASTER_POINTER_ENTER_VIEW, ASTER_POINTER_LEAVE_VIEW,
    /* Host presentation changed, independently of keyboard focus. */
    ASTER_VIEWPORT_HIDDEN, ASTER_VIEWPORT_SHOWN
} AsterInputType;
typedef enum { ASTER_POINTER_MOUSE, ASTER_POINTER_TOUCH } AsterPointerType;
enum { ASTER_MOD_SHIFT=1, ASTER_MOD_CONTROL=2, ASTER_MOD_ALT=4, ASTER_MOD_META=8,
       ASTER_MOD_CAPS_LOCK=16, ASTER_MOD_NUM_LOCK=32 };
typedef struct {
    AsterInputType type;
    uint64_t timestamp_ns, pointer_id; /* aster_now_ns domain; zero stamps at post(). */
    uint32_t modifiers, buttons; /* DOM buttons mask: primary=1, secondary=2, auxiliary=4. */
    AsterPointerType pointer_type;
    int32_t button; /* DOM button: -1 unchanged, 0 primary, 1 auxiliary, 2 secondary. */
    float x, y, delta_x, delta_y, pressure; /* Viewport pixels; wheel deltas in pixels. */
    char key[32], code[32]; /* UI Events key and physical code, UTF-8, NUL terminated. */
    uint32_t key_location;
    bool repeat;
    const char *text; /* Borrowed until post() returns; post copies UTF-8 bytes. */
    size_t text_length;
    uint32_t selection_start, selection_length; /* Composition UTF-8 byte offsets. */
    uint32_t width, height; /* Resize only. */
} AsterInput;
typedef void (*AsterInputHandler)(Aster *instance, const AsterInput *input, void *context);
/* Owner-thread FIFO, at most 512 pending records, each at most 64 KiB text. */
AsterStatus aster_input_handler(Aster *instance, AsterInputHandler handler, void *context);
AsterStatus aster_input_post(Aster *instance, const AsterInput *input);
/* Same as aster_input_post(), but coalesces consecutive ASTER_POINTER_MOVE
 * events for the same pointer and button/modifier state (used by live devices). */
AsterStatus aster_input_post_coalesced(Aster *instance, const AsterInput *input);
/* Portable AIN1 records, little-endian fields, no C structure padding.
 * Encode returns LIMIT and required size when the output buffer is too small.
 * Decode borrows text from the record; consumed supports concatenated records.
 * Replay posts decoded events; host scheduling decides timestamp pacing. */
AsterStatus aster_input_encode(const AsterInput *input, void *buffer, size_t capacity, size_t *size);
AsterStatus aster_input_decode(const void *buffer, size_t size, AsterInput *input, size_t *consumed);

/* Standard platform input device discovery & event source (Linux evdev mouse
 * and multi/single-touch auto-detection; clean empty source where unavailable). */
typedef struct AsterInputSource AsterInputSource;
typedef enum {
    ASTER_INPUT_CAP_MOUSE    = 1u << 0,
    ASTER_INPUT_CAP_TOUCH    = 1u << 1,
    ASTER_INPUT_CAP_KEYBOARD = 1u << 2,
    ASTER_INPUT_CAP_ROTARY   = 1u << 3
} AsterInputCapabilities;
typedef struct {
    const char *device_path; /* Optional explicit device node; NULL auto-detects. */
    uint32_t display_width, display_height;   /* Physical space (0 = viewport). */
    uint32_t viewport_width, viewport_height; /* Target Aster viewport pixels. */
    uint32_t capabilities;   /* Bitmask of AsterInputCapabilities; 0 = mouse|touch. */
} AsterInputSourceConfig;
AsterStatus aster_input_source_open(const AsterInputSourceConfig *config, AsterInputSource **out);
void aster_input_source_close(AsterInputSource *source);
size_t aster_input_source_fds(const AsterInputSource *source, int *fds, size_t max_fds);
AsterStatus aster_input_source_poll(AsterInputSource *source, Aster *instance);
size_t aster_input_source_rescan(AsterInputSource *source);
size_t aster_input_source_count(const AsterInputSource *source);
size_t aster_input_source_describe(const AsterInputSource *source, char *buffer, size_t capacity);
bool aster_input_source_cursor(const AsterInputSource *source, float *x, float *y);
#ifdef __cplusplus
}
#endif
#endif
