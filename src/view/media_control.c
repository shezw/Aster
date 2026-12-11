/* Aster | A S T E R | 2026-12-09
 * Native Porcelain & Celadon <audio controls> and <video controls> player UI
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "control.h"
#include "ui_theme.h"
#include "media_internal.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct ViewMediaState {
    struct ViewMediaState *next;
    AsterNode *node;
    double position, duration, buffered, volume, rate;
    uint8_t drag_kind; /* 0 = none, 1 = scrub, 2 = volume */
    bool playing, muted, buffering, has_backend, initialized;
} ViewMediaState;

static void sync_view_state(AsterView *v, AsterNode *n, ViewMediaState *st_m)
{
    if (!v || !n || !st_m) return;
    AsterMediaControlState live;
    if (aster_media_control_query(v->owner, n, &live) && live.has_backend) {
        st_m->playing = live.playing;
        st_m->position = live.position_sec;
        st_m->duration = live.duration_sec;
        st_m->buffered = live.buffered_sec;
        st_m->volume = live.volume;
        st_m->muted = live.muted;
        st_m->buffering = live.buffering;
        st_m->rate = live.playback_rate > 0.0 ? live.playback_rate : 1.0;
        st_m->has_backend = true;
    } else {
        st_m->buffering = false;
        st_m->has_backend = false;
    }
}

static bool has_controls(const AsterNode *n)
{
    bool present = false;
    (void)view_control_attr(n, "controls", &present);
    return present;
}
bool view_media_audio(const AsterNode *n)
{
    return n && dom_is(n, "audio") && has_controls(n);
}
bool view_media_video_controls(const AsterNode *n)
{
    return n && dom_is(n, "video") && has_controls(n);
}
static double attr_seconds(const AsterNode *n, const char *name, double fallback)
{
    bool present = false;
    AsterStringView s = view_control_attr(n, name, &present);
    if (!present || !s.length || s.length >= 32) return fallback;
    char buf[32];
    memcpy(buf, s.data, s.length);
    buf[s.length] = '\0';
    char *end = NULL;
    double v = strtod(buf, &end);
    return (end && end != buf && isfinite(v) && v >= 0) ? v : fallback;
}
static ViewMediaState *media_state(AsterView *v, AsterNode *n, bool create)
{
    for (ViewMediaState *s = v->media_states; s; s = s->next) {
        if (s->node == n) return s;
    }
    if (!create) return NULL;
    ViewMediaState *s = aster_allocate(v->owner, sizeof(*s));
    if (!s) return NULL;
    bool muted = false;
    (void)view_control_attr(n, "muted", &muted);
    *s = (ViewMediaState){
        .next = v->media_states,
        .position = attr_seconds(n, "data-position", 0.0),
        .duration = attr_seconds(n, "data-duration", 0.0),
        .volume = 0.75,
        .rate = 1.0,
        .playing = n->media_playing,
        .muted = muted,
        .initialized = true,
    };
    view_node_assign(&s->node, n);
    v->media_states = s;
    return s;
}
void view_media_detach(AsterView *v, AsterNode *root)
{
    ViewMediaState **p = &v->media_states;
    while (*p) {
        ViewMediaState *s = *p;
        if (!root || view_ancestor(root, s->node)) {
            *p = s->next;
            view_node_assign(&s->node, NULL);
            aster_free(v->owner, s);
        } else p = &s->next;
    }
}

static AsterStatus fill_rr(AsterView *v, AsterDrawNode *parent, AsterRect r, float rad, AsterColor c)
{
    if (r.width <= 0 || r.height <= 0) return ASTER_OK;
    AsterPath *p = NULL; AsterDrawNode *draw = NULL;
    AsterStatus st = aster_path_create(v->graphics, &p);
    if (st == ASTER_OK) st = aster_path_round_rect(p, (float)r.x, (float)r.y, (float)r.width, (float)r.height, rad);
    AsterPathStyle style = {.fill = {.kind = ASTER_BRUSH_SOLID, .color = c}};
    if (st == ASTER_OK) st = aster_draw_path(v->graphics, p, &style, &draw);
    if (st == ASTER_OK) st = aster_draw_append(parent, draw);
    return st;
}
static AsterStatus stroke_rr(AsterView *v, AsterDrawNode *parent, AsterRect r, float rad, float w, AsterColor c)
{
    if (r.width <= 0 || r.height <= 0) return ASTER_OK;
    AsterPath *p = NULL; AsterDrawNode *draw = NULL;
    AsterStatus st = aster_path_create(v->graphics, &p);
    if (st == ASTER_OK) st = aster_path_round_rect(p, (float)r.x, (float)r.y, (float)r.width, (float)r.height, rad);
    AsterPathStyle style = {.stroke = {.kind = ASTER_BRUSH_SOLID, .color = c}, .stroke_width = w};
    if (st == ASTER_OK) st = aster_draw_path(v->graphics, p, &style, &draw);
    if (st == ASTER_OK) st = aster_draw_append(parent, draw);
    return st;
}
static AsterStatus draw_cmds(AsterView *v, AsterDrawNode *parent, const AsterPathCommand *cmds, size_t n, bool fill, float sw, AsterColor c)
{
    AsterPath *p = NULL; AsterDrawNode *draw = NULL;
    AsterPathStyle style = fill
        ? (AsterPathStyle){.fill = {.kind = ASTER_BRUSH_SOLID, .color = c}}
        : (AsterPathStyle){.stroke = {.kind = ASTER_BRUSH_SOLID, .color = c}, .stroke_width = sw, .cap = ASTER_CAP_ROUND, .join = ASTER_JOIN_ROUND};
    AsterStatus st = aster_path_create(v->graphics, &p);
    if (st == ASTER_OK) st = aster_path_set(p, cmds, n);
    if (st == ASTER_OK) st = aster_draw_path(v->graphics, p, &style, &draw);
    if (st == ASTER_OK) st = aster_draw_append(parent, draw);
    return st;
}
static AsterStatus draw_play_pause(AsterView *v, AsterDrawNode *parent, double cx, double cy, double sz, bool playing, AsterColor ink)
{
    if (playing) {
        double bw = fmax(2.0, sz * .26), bh = sz * .96, gap = fmax(2.0, sz * .26);
        AsterStatus st = fill_rr(v, parent, (AsterRect){cx - gap * .5 - bw, cy - bh * .5, bw, bh}, 1.f, ink);
        if (st == ASTER_OK) st = fill_rr(v, parent, (AsterRect){cx + gap * .5, cy - bh * .5, bw, bh}, 1.f, ink);
        return st;
    }
    double r = sz * .52;
    AsterPathCommand tri[] = {
        {.op = ASTER_MOVE, .p = {(float)(cx - r * .65), (float)(cy - r)}},
        {.op = ASTER_LINE, .p = {(float)(cx + r * 1.05), (float)cy}},
        {.op = ASTER_LINE, .p = {(float)(cx - r * .65), (float)(cy + r)}},
        {.op = ASTER_CLOSE},
    };
    return draw_cmds(v, parent, tri, 4, true, 0, ink);
}
static AsterStatus draw_speaker(AsterView *v, AsterDrawNode *parent, double cx, double cy, bool muted, AsterColor ink)
{
    AsterPathCommand cone[] = {
        {.op = ASTER_MOVE, .p = {(float)(cx - 5.5), (float)(cy - 2.2)}},
        {.op = ASTER_LINE, .p = {(float)(cx - 2.6), (float)(cy - 2.2)}},
        {.op = ASTER_LINE, .p = {(float)(cx + 0.6), (float)(cy - 5.0)}},
        {.op = ASTER_LINE, .p = {(float)(cx + 0.6), (float)(cy + 5.0)}},
        {.op = ASTER_LINE, .p = {(float)(cx - 2.6), (float)(cy + 2.2)}},
        {.op = ASTER_LINE, .p = {(float)(cx - 5.5), (float)(cy + 2.2)}},
        {.op = ASTER_CLOSE},
    };
    AsterStatus st = draw_cmds(v, parent, cone, 7, true, 0, ink);
    if (st != ASTER_OK) return st;
    if (muted) {
        AsterPathCommand x[] = {
            {.op = ASTER_MOVE, .p = {(float)(cx + 2.6), (float)(cy - 2.6)}},
            {.op = ASTER_LINE, .p = {(float)(cx + 6.8), (float)(cy + 2.6)}},
            {.op = ASTER_MOVE, .p = {(float)(cx + 6.8), (float)(cy - 2.6)}},
            {.op = ASTER_LINE, .p = {(float)(cx + 2.6), (float)(cy + 2.6)}},
        };
        return draw_cmds(v, parent, x, 4, false, 1.4f, ink);
    }
    AsterPathCommand wave1[] = {
        {.op = ASTER_MOVE, .p = {(float)(cx + 2.8), (float)(cy - 2.4)}},
        {.op = ASTER_LINE, .p = {(float)(cx + 4.1), (float)cy}},
        {.op = ASTER_LINE, .p = {(float)(cx + 2.8), (float)(cy + 2.4)}},
    };
    AsterPathCommand wave2[] = {
        {.op = ASTER_MOVE, .p = {(float)(cx + 5.0), (float)(cy - 4.2)}},
        {.op = ASTER_LINE, .p = {(float)(cx + 6.6), (float)cy}},
        {.op = ASTER_LINE, .p = {(float)(cx + 5.0), (float)(cy + 4.2)}},
    };
    st = draw_cmds(v, parent, wave1, 3, false, 1.3f, ink);
    if (st == ASTER_OK) st = draw_cmds(v, parent, wave2, 3, false, 1.3f, ink);
    return st;
}
static AsterStatus draw_spinner(AsterView *v, AsterDrawNode *parent, double cx, double cy, double badge_d, const AsterUiTheme *t)
{
    (void)t;
    double br = badge_d * 0.5;
    AsterRect outer = {cx - br, cy - br, badge_d, badge_d};
    AsterStatus st = fill_rr(v, parent, outer, (float)br, (AsterColor){20, 23, 22, 208});
    if (st == ASTER_OK) st = stroke_rr(v, parent, outer, (float)br, 1.f, (AsterColor){242, 245, 243, 48});
    double r = badge_d * 0.255;
    if (st == ASTER_OK) {
        st = stroke_rr(v, parent, (AsterRect){cx - r, cy - r, r * 2.0, r * 2.0},
                       (float)r, 2.4f, (AsterColor){242, 245, 243, 52});
    }
    if (st == ASTER_OK) {
        enum { NSEG = 16 };
        double ms = (double)(aster_now_ns(v->owner) / UINT64_C(1000000));
        double a0 = fmod(ms * 0.0058, 6.283185307179586);
        double sweep = 1.92; /* ~110 deg spinning arc */
        AsterPathCommand arc[NSEG + 1];
        for (int i = 0; i <= NSEG; ++i) {
            double a = a0 + sweep * ((double)i / (double)NSEG);
            arc[i] = (AsterPathCommand){
                .op = (i == 0) ? ASTER_MOVE : ASTER_LINE,
                .p = {(float)(cx + cos(a) * r), (float)(cy + sin(a) * r)}
            };
        }
        st = draw_cmds(v, parent, arc, NSEG + 1, false, 2.6f, (AsterColor){244, 247, 245, 255});
    }
    return st;
}

static AsterStatus draw_fullscreen_icon(AsterView *v, AsterDrawNode *parent, double cx, double cy, bool active, AsterColor ink)
{
    double r = 4.6, leg = 2.6;
    if (active) {
        /* Exit fullscreen: four inward-pointing corner brackets */
        double ir = 1.6;
        AsterPathCommand brackets[] = {
            {.op = ASTER_MOVE, .p = {(float)(cx - r), (float)(cy - ir)}}, {.op = ASTER_LINE, .p = {(float)(cx - ir), (float)(cy - ir)}}, {.op = ASTER_LINE, .p = {(float)(cx - ir), (float)(cy - r)}},
            {.op = ASTER_MOVE, .p = {(float)(cx + ir), (float)(cy - r)}}, {.op = ASTER_LINE, .p = {(float)(cx + ir), (float)(cy - ir)}}, {.op = ASTER_LINE, .p = {(float)(cx + r), (float)(cy - ir)}},
            {.op = ASTER_MOVE, .p = {(float)(cx + r), (float)(cy + ir)}}, {.op = ASTER_LINE, .p = {(float)(cx + ir), (float)(cy + ir)}}, {.op = ASTER_LINE, .p = {(float)(cx + ir), (float)(cy + r)}},
            {.op = ASTER_MOVE, .p = {(float)(cx - ir), (float)(cy + r)}}, {.op = ASTER_LINE, .p = {(float)(cx - ir), (float)(cy + ir)}}, {.op = ASTER_LINE, .p = {(float)(cx - r), (float)(cy + ir)}},
        };
        AsterStatus st = ASTER_OK;
        for (size_t i = 0; i < 4 && st == ASTER_OK; ++i)
            st = draw_cmds(v, parent, brackets + i * 3, 3, false, 1.3f, ink);
        return st;
    }
    AsterPathCommand brackets[] = {
        {.op = ASTER_MOVE, .p = {(float)(cx - r), (float)(cy - r + leg)}}, {.op = ASTER_LINE, .p = {(float)(cx - r), (float)(cy - r)}}, {.op = ASTER_LINE, .p = {(float)(cx - r + leg), (float)(cy - r)}},
        {.op = ASTER_MOVE, .p = {(float)(cx + r - leg), (float)(cy - r)}}, {.op = ASTER_LINE, .p = {(float)(cx + r), (float)(cy - r)}}, {.op = ASTER_LINE, .p = {(float)(cx + r), (float)(cy - r + leg)}},
        {.op = ASTER_MOVE, .p = {(float)(cx + r), (float)(cy + r - leg)}}, {.op = ASTER_LINE, .p = {(float)(cx + r), (float)(cy + r)}}, {.op = ASTER_LINE, .p = {(float)(cx + r - leg), (float)(cy + r)}},
        {.op = ASTER_MOVE, .p = {(float)(cx - r + leg), (float)(cy + r)}}, {.op = ASTER_LINE, .p = {(float)(cx - r), (float)(cy + r)}}, {.op = ASTER_LINE, .p = {(float)(cx - r), (float)(cy + r - leg)}},
    };
    AsterStatus st = ASTER_OK;
    for (size_t i = 0; i < 4 && st == ASTER_OK; ++i)
        st = draw_cmds(v, parent, brackets + i * 3, 3, false, 1.3f, ink);
    return st;
}
static AsterStatus draw_text(AsterView *v, ViewNode *n, AsterDrawNode *parent, AsterRect box, const char *str, float size, AsterColor ink, AsterTextAlign align)
{
    size_t len = strlen(str);
    if (!len || box.width <= 0 || box.height <= 0) return ASTER_OK;
    uint32_t ids[32];
    AsterTextStyle style;
    AsterStatus st = view_fonts_require_metrics(v->fonts, n->style);
    if (st == ASTER_OK) st = view_fonts_style(v->fonts, n->style, NULL, ids, 32, &style);
    if (st != ASTER_OK) return st;
    style.size = size;
    style.line_height = size * 1.25f;
    style.line_height_set = true;
    style.nowrap = true;
    style.pixel_metrics = true;
    style.max_width = (float)box.width;
    style.align = align;
    AsterTextLayout *layout = NULL;
    st = view_fonts_layout(v->fonts, n->style, str, len, &style, &layout);
    if (st == ASTER_OK) {
        double th = aster_text_metrics(layout).height;
        double ty = box.y + fmax(0.0, (box.height - th) * .5);
        st = view_paint_label(v, (uint32_t)(n - v->nodes), parent, layout, false, ink, false,
                              (AsterRect){0, 0, box.width, box.height}, box.x, ty);
    }
    aster_text_layout_destroy(layout);
    return st;
}
static void fmt_time(double sec, char out[12])
{
    if (!isfinite(sec) || sec < 0) sec = 0;
    unsigned total = (unsigned)llround(sec);
    snprintf(out, 12, "%02u:%02u", (total / 60u) % 100u, total % 60u);
}
static AsterStatus draw_scrub(AsterView *v, AsterDrawNode *parent, const AsterUiTheme *t, bool dark, AsterRect track, double fraction, double buffered, bool thumb)
{
    if (track.width <= 4) return ASTER_OK;
    double h = 6.0;
    double y = track.y + (track.height - h) * .5;
    float r = 3.f;
    AsterColor base = dark ? t->outline : t->surface_recessed;
    AsterStatus st = fill_rr(v, parent, (AsterRect){track.x, y, track.width, h}, r, base);
    if (st == ASTER_OK && buffered > 0.01) {
        double bw = track.width * fmin(1.0, buffered);
        st = fill_rr(v, parent, (AsterRect){track.x, y, bw, h}, r, t->outline_strong);
    }
    double fw = track.width * fmin(1.0, fmax(0.0, fraction));
    if (st == ASTER_OK && fw > 0.5)
        st = fill_rr(v, parent, (AsterRect){track.x, y, fw, h}, r, t->primary);
    if (st == ASTER_OK && thumb) {
        double td = 13.0;
        double cx = track.x + fmin(track.width - td * .5, fmax(td * .5, fw));
        double cy = track.y + track.height * .5;
        st = fill_rr(v, parent, (AsterRect){cx - td * .5, cy - td * .5 + 1, td, td}, (float)(td * .5),
                     dark ? (AsterColor){0, 0, 0, 90} : (AsterColor){30, 35, 33, 30});
        if (st == ASTER_OK) st = fill_rr(v, parent, (AsterRect){cx - td * .5, cy - td * .5, td, td}, (float)(td * .5),
                                         dark ? t->on_surface : t->surface);
        if (st == ASTER_OK) st = stroke_rr(v, parent, (AsterRect){cx - td * .5 + .5, cy - td * .5 + .5, td - 1, td - 1},
                                           (float)((td - 1) * .5), 1.f, t->outline_strong);
    }
    return st;
}

typedef struct {
    AsterRect frame, play, center_play, scrub, mute, vol, rate, time_box, full;
} MediaLayout;

static MediaLayout audio_layout(const ViewNode *n)
{
    double x = n->x + n->box.border[VIEW_LEFT] + n->box.padding[VIEW_LEFT];
    double y = n->y + n->box.border[VIEW_TOP] + n->box.padding[VIEW_TOP];
    double w = n->box.content_width, h = n->box.content_height;
    MediaLayout l = {.frame = {x, y, w, h}};
    double cy = y + h * .5;
    double ps = fmin(30.0, fmax(20.0, h - 12.0));
    l.play = (AsterRect){x + 8, cy - ps * .5, ps, ps};
    bool wide = w >= 280;
    double tx = l.play.x + l.play.width + 8;
    double tw = wide ? 72.0 : 0.0;
    if (wide) l.time_box = (AsterRect){tx, y, tw, h};
    double right = x + w - 8;
    if (w >= 210) {
        l.rate = (AsterRect){right - 34, cy - 12, 34, 24};
        right = l.rate.x - 4;
    }
    if (w >= 140) {
        l.mute = (AsterRect){right - 26, cy - 13, 26, 26};
        right = l.mute.x - 8;
    }
    double sx = tx + (wide ? tw + 8 : 2);
    if (right > sx + 24) l.scrub = (AsterRect){sx, cy - 8, right - sx, 16};
    return l;
}

static MediaLayout video_layout(const ViewNode *n)
{
    double x = n->x + n->box.border[VIEW_LEFT] + n->box.padding[VIEW_LEFT];
    double y = n->y + n->box.border[VIEW_TOP] + n->box.padding[VIEW_TOP];
    double w = n->box.content_width, h = n->box.content_height;
    MediaLayout l = {.frame = {x, y, w, h}};
    double bar_h = fmin(52.0, fmax(34.0, h * .34));
    double vp_h = fmax(0.0, h - bar_h);
    if (vp_h >= 54) {
        double cs = fmin(46.0, vp_h * .42);
        l.center_play = (AsterRect){x + (w - cs) * .5, y + (vp_h - cs) * .5, cs, cs};
    }
    double by = y + vp_h;
    l.scrub = (AsterRect){x + 12, by + 1, fmax(0.0, w - 24), 20};
    double ry = by + 20, rh = fmax(16.0, bar_h - 22);
    double rcy = ry + rh * .5;
    l.play = (AsterRect){x + 8, rcy - 13, 26, 26};
    l.mute = (AsterRect){l.play.x + 28, rcy - 13, 26, 26};
    double left = l.mute.x + 28;
    if (w >= 320) {
        l.vol = (AsterRect){left + 2, rcy - 7, 52, 14};
        left = l.vol.x + l.vol.width + 10;
    }
    if (w >= 230) l.time_box = (AsterRect){left, ry, 76, rh};
    double right = x + w - 6;
    if (w >= 200) {
        l.full = (AsterRect){right - 32, rcy - 14, 32, 28};
        right = l.full.x - 4;
    }
    if (w >= 260) {
        l.rate = (AsterRect){right - 34, rcy - 12, 34, 24};
    }
    return l;
}

AsterStatus view_media_audio_paint(AsterView *v, ViewNode *n, AsterDrawNode *parent)
{
    const AsterUiTheme *t = aster_ui_theme_for_node(v, n);
    bool dark = aster_ui_style_is_dark(v, n->style);
    ViewMediaState *st_m = media_state(v, n->node, true);
    sync_view_state(v, n->node, st_m);
    MediaLayout l = audio_layout(n);
    if (l.frame.width <= 2 || l.frame.height <= 2) return ASTER_OK;

    AsterColor bg = dark ? t->surface_recessed : t->background;
    AsterStatus st = fill_rr(v, parent, l.frame, 8.f, bg);
    if (st == ASTER_OK) st = stroke_rr(v, parent, (AsterRect){l.frame.x + .5, l.frame.y + .5, l.frame.width - 1, l.frame.height - 1}, 8.f, 1.f, t->outline);
    /* Play / Pause circle */
    if (st == ASTER_OK && l.play.width > 0) {
        float pr = (float)(l.play.width * .5);
        st = fill_rr(v, parent, l.play, pr, t->primary);
        if (st == ASTER_OK) st = draw_play_pause(v, parent, l.play.x + l.play.width * .5, l.play.y + l.play.height * .5,
                                                 l.play.width * .38, st_m && st_m->playing, t->on_primary);
    }
    /* Timestamp */
    if (st == ASTER_OK && l.time_box.width > 0) {
        char a[12], b[12], txt[28];
        fmt_time(st_m ? st_m->position : 0, a);
        fmt_time(st_m ? st_m->duration : 0, b);
        snprintf(txt, sizeof(txt), "%s / %s", a, b);
        st = draw_text(v, n, parent, l.time_box, txt, 11.f, t->on_surface, ASTER_TEXT_LEFT);
    }
    /* Scrub track */
    if (st == ASTER_OK && l.scrub.width > 0) {
        double frac = (st_m && st_m->duration > 0) ? st_m->position / st_m->duration : 0.0;
        double buf = (st_m && st_m->duration > 0 && st_m->buffered > 0) ? st_m->buffered / st_m->duration : 0.0;
        st = draw_scrub(v, parent, t, dark, l.scrub, frac, buf, true);
    }
    /* Speaker / Mute */
    if (st == ASTER_OK && l.mute.width > 0)
        st = draw_speaker(v, parent, l.mute.x + l.mute.width * .5, l.mute.y + l.mute.height * .5,
                          st_m && st_m->muted, t->on_surface_muted);
    /* Playback rate */
    if (st == ASTER_OK && l.rate.width > 0) {
        char rtxt[12];
        double r = st_m ? st_m->rate : 1.0;
        snprintf(rtxt, sizeof(rtxt), "%.2gx", r);
        if (!strchr(rtxt, '.')) snprintf(rtxt, sizeof(rtxt), "%.1fx", r);
        st = draw_text(v, n, parent, l.rate, rtxt, 11.f, t->on_surface_muted, ASTER_TEXT_CENTER);
    }
    return st;
}

bool view_media_video_bar_only_rect(AsterView *v, uint32_t index, AsterRect *out_rect)
{
    if (!v || index >= v->count || !out_rect) return false;
    const ViewNode *n = &v->nodes[index];
    if (!n->node || !n->laid_out || !view_media_video_controls(n->node)) return false;
    ViewMediaState *st_m = media_state(v, n->node, false);
    if (!st_m || !st_m->playing || !n->node->media_playing) return false;
    AsterMediaControlState live;
    bool live_buf = (aster_media_control_query(v->owner, n->node, &live) && live.has_backend) ? live.buffering : false;
    if (st_m->buffering || live_buf) return false;
    double x = n->x + n->box.border[VIEW_LEFT] + n->box.padding[VIEW_LEFT];
    double y = n->y + n->box.border[VIEW_TOP] + n->box.padding[VIEW_TOP];
    double w = n->box.content_width, h = n->box.content_height;
    if (w <= 4.0 || h <= 4.0) return false;
    double bar_h = fmin(52.0, fmax(34.0, h * .34));
    double vp_h = fmax(0.0, h - bar_h);
    *out_rect = (AsterRect){x - 1.0, y + vp_h - 1.0, w + 2.0, bar_h + 2.0};
    return true;
}

AsterStatus view_media_video_controls_paint(AsterView *v, ViewNode *n, AsterDrawNode *parent, bool attached)
{
    const AsterUiTheme *t = aster_ui_theme_for_node(v, n);
    bool dark = aster_ui_style_is_dark(v, n->style);
    ViewMediaState *st_m = media_state(v, n->node, true);
    sync_view_state(v, n->node, st_m);
    MediaLayout l = video_layout(n);
    if (l.frame.width <= 4 || l.frame.height <= 4) return ASTER_OK;

    bool is_fs = dom_fullscreen(n->node);
    double radii[4][2]; view_corner_radii(n, radii);
    double css_r = fmin(radii[0][0], radii[0][1]);
    float card_r = is_fs ? 0.f : ((css_r > 0.5) ? (float)css_r : 10.f);

    double bar_h = fmin(52.0, fmax(34.0, l.frame.height * .34));
    double vp_h = fmax(0.0, l.frame.height - bar_h);
    AsterDrawNode *grp = NULL; AsterPath *clip = NULL;
    AsterStatus st = aster_draw_group(v->graphics, &grp);
    if (st == ASTER_OK) st = aster_draw_append(parent, grp);
    if (st == ASTER_OK) st = aster_path_create(v->graphics, &clip);
    if (st == ASTER_OK) st = aster_path_round_rect(clip, (float)l.frame.x, (float)l.frame.y, (float)l.frame.width, (float)l.frame.height, card_r);
    if (st == ASTER_OK) st = aster_draw_clip(grp, clip, ASTER_FILL_NONZERO);
    /* Calibration / idle viewport when no video surface is attached */
    if (st == ASTER_OK && !attached && vp_h > 0) {
        st = fill_rr(v, grp, (AsterRect){l.frame.x, l.frame.y, l.frame.width, vp_h}, 0.f, (AsterColor){15, 18, 17, 255});
        if (st == ASTER_OK && l.center_play.width > 0) {
            float cr = (float)(l.center_play.width * .5);
            AsterColor cbg = (st_m && st_m->playing) ? t->primary : (AsterColor){253, 253, 252, 245};
            AsterColor cfg = (st_m && st_m->playing) ? t->on_primary : (AsterColor){30, 35, 33, 255};
            st = fill_rr(v, grp, l.center_play, cr, cbg);
            if (st == ASTER_OK) st = stroke_rr(v, grp, l.center_play, cr, 1.f, (AsterColor){215, 220, 216, 200});
            if (st == ASTER_OK) st = draw_play_pause(v, grp, l.center_play.x + cr, l.center_play.y + cr,
                                                     l.center_play.width * .36, st_m && st_m->playing, cfg);
        }
        bool has_title = false;
        AsterStringView title = view_control_attr(n->node, "title", &has_title);
        if (st == ASTER_OK && has_title && title.length && vp_h >= 64) {
            char badge[64];
            size_t len = title.length < 63 ? title.length : 63;
            memcpy(badge, title.data, len);
            badge[len] = '\0';
            AsterRect b = {l.frame.x + 12, l.frame.y + 12, fmin(l.frame.width - 24, 150), 22};
            st = fill_rr(v, grp, b, 6.f, (AsterColor){29, 34, 32, 230});
            if (st == ASTER_OK) st = stroke_rr(v, grp, b, 6.f, 1.f, (AsterColor){47, 54, 51, 255});
            if (st == ASTER_OK) st = draw_text(v, n, grp, (AsterRect){b.x + 8, b.y, b.width - 16, b.height},
                                               badge, 11.f, (AsterColor){238, 241, 239, 255}, ASTER_TEXT_LEFT);
        }
    } else if (st == ASTER_OK && attached && vp_h > 36 && st_m && st_m->buffering) {
        /* Classic translucent circle + inner spinning ring while buffering */
        double bd = fmin(46.0, fmax(34.0, vp_h * 0.36));
        st = draw_spinner(v, grp, l.frame.x + l.frame.width * .5, l.frame.y + vp_h * .5, bd, t);
    } else if (st == ASTER_OK && attached && vp_h > 0 && st_m && !st_m->playing && l.center_play.width > 0) {
        /* Live attached video paused: draw translucent center play button over the punched hole. */
        float cr = (float)(l.center_play.width * .5);
        st = fill_rr(v, grp, l.center_play, cr, (AsterColor){253, 253, 252, 224});
        if (st == ASTER_OK) st = stroke_rr(v, grp, l.center_play, cr, 1.f, (AsterColor){215, 220, 216, 200});
        if (st == ASTER_OK) st = draw_play_pause(v, grp, l.center_play.x + cr, l.center_play.y + cr,
                                                 l.center_play.width * .36, false, (AsterColor){30, 35, 33, 255});
    }
    /* Bottom Porcelain Control Bar */
    if (st == ASTER_OK) {
        AsterRect bar = {l.frame.x, l.frame.y + vp_h, l.frame.width, bar_h};
        st = fill_rr(v, grp, bar, 0.f, t->surface);
        if (st == ASTER_OK) st = fill_rr(v, grp, (AsterRect){bar.x, bar.y, bar.width, 1}, 0.f, t->outline);
    }
    if (st == ASTER_OK && l.scrub.width > 0) {
        double frac = (st_m && st_m->duration > 0) ? st_m->position / st_m->duration : 0.0;
        double buf = 0.0;
        if (st_m && st_m->duration > 0) {
            buf = st_m->has_backend ? (st_m->buffered / st_m->duration) : fmin(1.0, frac + 0.24);
        }
        st = draw_scrub(v, grp, t, dark, l.scrub, frac, buf, true);
    }
    if (st == ASTER_OK && l.play.width > 0)
        st = draw_play_pause(v, grp, l.play.x + l.play.width * .5, l.play.y + l.play.height * .5,
                             12.0, st_m && st_m->playing, t->on_surface);
    if (st == ASTER_OK && l.mute.width > 0)
        st = draw_speaker(v, grp, l.mute.x + l.mute.width * .5, l.mute.y + l.mute.height * .5,
                          st_m && st_m->muted, t->on_surface_muted);
    if (st == ASTER_OK && l.vol.width > 0)
        st = draw_scrub(v, grp, t, dark, l.vol, (st_m && !st_m->muted) ? st_m->volume : 0.0, 0.0, false);
    if (st == ASTER_OK && l.time_box.width > 0) {
        char a[12], b[12], txt[28];
        fmt_time(st_m ? st_m->position : 0, a);
        fmt_time(st_m ? st_m->duration : 0, b);
        snprintf(txt, sizeof(txt), "%s / %s", a, b);
        st = draw_text(v, n, grp, l.time_box, txt, 11.f, t->on_surface_muted, ASTER_TEXT_LEFT);
    }
    if (st == ASTER_OK && l.rate.width > 0) {
        char rtxt[12];
        double r = st_m ? st_m->rate : 1.0;
        snprintf(rtxt, sizeof(rtxt), "%.2gx", r);
        if (!strchr(rtxt, '.')) snprintf(rtxt, sizeof(rtxt), "%.1fx", r);
        st = draw_text(v, n, grp, l.rate, rtxt, 11.f, t->on_surface_muted, ASTER_TEXT_CENTER);
    }
    if (st == ASTER_OK && l.full.width > 0)
        st = draw_fullscreen_icon(v, grp, l.full.x + l.full.width * .5, l.full.y + l.full.height * .5, is_fs, t->on_surface_muted);
    if (st == ASTER_OK && !is_fs)
        st = stroke_rr(v, parent, (AsterRect){l.frame.x + .5, l.frame.y + .5, l.frame.width - 1, l.frame.height - 1}, card_r, 1.f, t->outline);
    return st;
}

static bool hit_rect(AsterRect r, double x, double y)
{
    return r.width > 0 && r.height > 0 && x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height;
}

static AsterStatus apply_slider_drag(AsterView *v, AsterNode *node, ViewMediaState *st_m,
                                     const MediaLayout *l, double x)
{
    const char *ev_name = NULL;
    bool dispatched = false;
    if (st_m->drag_kind == 1 && l->scrub.width > 0) {
        double p = fmin(1.0, fmax(0.0, (x - l->scrub.x) / l->scrub.width));
        double dur = st_m->duration > 0 ? st_m->duration : 100.0;
        double pos = p * dur;
        dispatched = aster_media_control_dispatch(v->owner, node, ASTER_MEDIA_ACT_SEEK, pos);
        if (dispatched) {
            sync_view_state(v, node, st_m);
        } else {
            if (st_m->duration <= 0) st_m->duration = 100.0;
            st_m->position = pos;
            ev_name = "timeupdate";
        }
    } else if (st_m->drag_kind == 2 && l->vol.width > 0) {
        double vol = fmin(1.0, fmax(0.0, (x - l->vol.x) / l->vol.width));
        dispatched = aster_media_control_dispatch(v->owner, node, ASTER_MEDIA_ACT_SET_VOLUME, vol);
        if (dispatched) {
            sync_view_state(v, node, st_m);
        } else {
            st_m->volume = vol;
            st_m->muted = st_m->volume <= 0.01;
            ev_name = "volumechange";
        }
    } else {
        return ASTER_OK;
    }
    view_damage_node(v, node);
    v->paint_dirty = true;
    if (!dispatched && ev_name) {
        const DomUIEvent ev = {.kind = DOM_UI_EVENT, .bubbles = false, .composed = false};
        return view_ui_event(v, node, ev_name, &ev, NULL);
    }
    return ASTER_OK;
}

bool view_media_control_drag_start(AsterView *v, AsterNode *node, const AsterInput *e)
{
    bool is_audio = view_media_audio(node);
    bool is_video = view_media_video_controls(node);
    if (!is_audio && !is_video) return false;
    if (!node->view_slot || node->view_slot > v->count) return false;
    uint32_t idx = node->view_slot - 1;
    ViewNode *n = &v->nodes[idx];
    double x = e->x, y = e->y;
    if (!view_local_point(v, idx, &x, &y)) return false;
    MediaLayout l = is_audio ? audio_layout(n) : video_layout(n);
    uint8_t kind = 0;
    if (hit_rect(l.scrub, x, y)) kind = 1;
    else if (hit_rect(l.vol, x, y)) kind = 2;
    if (!kind) return false;
    ViewMediaState *st_m = media_state(v, node, true);
    if (!st_m) return false;
    sync_view_state(v, node, st_m);
    st_m->drag_kind = kind;
    (void)apply_slider_drag(v, node, st_m, &l, x);
    return true;
}

AsterStatus view_media_control_drag_move(AsterView *v, AsterNode *node, const AsterInput *e)
{
    bool is_audio = view_media_audio(node);
    bool is_video = view_media_video_controls(node);
    if (!is_audio && !is_video) return ASTER_OK;
    if (!node->view_slot || node->view_slot > v->count) return ASTER_OK;
    ViewMediaState *st_m = media_state(v, node, false);
    if (!st_m || !st_m->drag_kind) return ASTER_OK;
    uint32_t idx = node->view_slot - 1;
    ViewNode *n = &v->nodes[idx];
    double x = e->x, y = e->y;
    if (!view_local_point(v, idx, &x, &y)) return ASTER_OK;
    MediaLayout l = is_audio ? audio_layout(n) : video_layout(n);
    return apply_slider_drag(v, node, st_m, &l, x);
}

void view_media_control_drag_end(AsterView *v, AsterNode *node)
{
    ViewMediaState *st_m = media_state(v, node, false);
    if (st_m) st_m->drag_kind = 0;
}

AsterStatus view_media_control_click(AsterView *v, AsterNode *node, const AsterInput *e)
{
    bool is_audio = view_media_audio(node);
    bool is_video = view_media_video_controls(node);
    if (!is_audio && !is_video) return ASTER_OK;
    if (!node->view_slot || node->view_slot > v->count) return ASTER_OK;
    uint32_t idx = node->view_slot - 1;
    ViewNode *n = &v->nodes[idx];
    double x = e->x, y = e->y;
    if (!view_local_point(v, idx, &x, &y)) return ASTER_OK;
    ViewMediaState *st_m = media_state(v, node, true);
    if (!st_m) return ASTER_NOMEM;
    sync_view_state(v, node, st_m);
    MediaLayout l = is_audio ? audio_layout(n) : video_layout(n);
    const char *ev_name = NULL;
    bool dispatched = false;
    double bar_h = is_video ? fmin(52.0, fmax(34.0, l.frame.height * .34)) : 0.0;
    double bar_y = l.frame.y + fmax(0.0, l.frame.height - bar_h);
    bool hit_vp = is_video && (y >= l.frame.y && y < bar_y && x >= l.frame.x && x < l.frame.x + l.frame.width);
    if (hit_rect(l.play, x, y) || hit_rect(l.center_play, x, y) || hit_vp) {
        dispatched = aster_media_control_dispatch(v->owner, node, ASTER_MEDIA_ACT_TOGGLE_PLAY, 0.0);
        if (dispatched) {
            sync_view_state(v, node, st_m);
        } else {
            st_m->playing = !st_m->playing;
            node->media_playing = st_m->playing;
            ev_name = st_m->playing ? "play" : "pause";
        }
    } else if (hit_rect(l.scrub, x, y)) {
        double p = fmin(1.0, fmax(0.0, (x - l.scrub.x) / l.scrub.width));
        double dur = st_m->duration > 0 ? st_m->duration : 100.0;
        double pos = p * dur;
        dispatched = aster_media_control_dispatch(v->owner, node, ASTER_MEDIA_ACT_SEEK, pos);
        if (dispatched) {
            sync_view_state(v, node, st_m);
        } else {
            if (st_m->duration <= 0) st_m->duration = 100.0;
            st_m->position = pos;
            ev_name = "timeupdate";
        }
    } else if (hit_rect(l.mute, x, y)) {
        bool next_muted = !st_m->muted;
        dispatched = aster_media_control_dispatch(v->owner, node, ASTER_MEDIA_ACT_SET_MUTED, next_muted ? 1.0 : 0.0);
        if (dispatched) {
            sync_view_state(v, node, st_m);
        } else {
            st_m->muted = next_muted;
            ev_name = "volumechange";
        }
    } else if (hit_rect(l.vol, x, y)) {
        double vol = fmin(1.0, fmax(0.0, (x - l.vol.x) / l.vol.width));
        dispatched = aster_media_control_dispatch(v->owner, node, ASTER_MEDIA_ACT_SET_VOLUME, vol);
        if (dispatched) {
            sync_view_state(v, node, st_m);
        } else {
            st_m->volume = vol;
            st_m->muted = st_m->volume <= 0.01;
            ev_name = "volumechange";
        }
    } else if (hit_rect(l.rate, x, y)) {
        static const double rates[4] = {1.0, 1.5, 2.0, 0.75};
        size_t next = 0;
        for (size_t i = 0; i < 4; ++i)
            if (fabs(st_m->rate - rates[i]) < 0.05) { next = (i + 1) % 4; break; }
        double next_rate = rates[next];
        dispatched = aster_media_control_dispatch(v->owner, node, ASTER_MEDIA_ACT_SET_RATE, next_rate);
        if (dispatched) {
            sync_view_state(v, node, st_m);
        } else {
            st_m->rate = next_rate;
            ev_name = "ratechange";
        }
    } else if (is_video && hit_rect(l.full, x, y)) {
        bool entering = !dom_fullscreen(node);
        dom_fullscreen_set(v->document, entering ? node : NULL);
        v->damage_all = true;
        v->paint_dirty = true;
        const DomUIEvent ev = {.kind = DOM_UI_EVENT, .bubbles = true, .composed = true};
        return view_ui_event(v, node, "fullscreenchange", &ev, NULL);
    } else return ASTER_OK;
    view_damage_node(v, node);
    v->paint_dirty = true;
    if (!dispatched && ev_name) {
        const DomUIEvent ev = {.kind = DOM_UI_EVENT, .bubbles = false, .composed = false};
        return view_ui_event(v, node, ev_name, &ev, NULL);
    }
    return ASTER_OK;
}
