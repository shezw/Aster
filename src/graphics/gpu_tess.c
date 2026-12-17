/*
 * Aster | A S T E R
 * Pure C11 2D Path Tessellator & Analytical Shape Detector for ASTER_GPU | 2026-12-13
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#include "gpu_internal.h"
#include "internal.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static inline void xform_pt(AsterTransform m, float x, float y, float *ox, float *oy)
{
    *ox = m.a * x + m.c * y + m.e;
    *oy = m.b * x + m.d * y + m.f;
}

void aster_gpu_mesh_reset(AsterGpuMeshBuilder *mb)
{
    if (!mb) return;
    mb->vert_count = 0u;
    mb->index_count = 0u;
}

void aster_gpu_mesh_free(Aster *owner, AsterGpuMeshBuilder *mb)
{
    if (!mb) return;
    if (owner) {
        aster_free(owner, mb->verts);
        aster_free(owner, mb->indices);
    } else {
        free(mb->verts);
        free(mb->indices);
    }
    memset(mb, 0, sizeof(*mb));
}

static AsterStatus mb_reserve(Aster *owner, AsterGpuMeshBuilder *mb, uint32_t add_v, uint32_t add_i)
{
    if (mb->vert_count + add_v > 65000u) return ASTER_LIMIT;
    if (mb->vert_count + add_v > mb->vert_cap) {
        uint32_t ncap = mb->vert_cap ? mb->vert_cap * 2u : 256u;
        while (ncap < mb->vert_count + add_v) ncap *= 2u;
        if (ncap > 65535u) ncap = 65535u;
        AsterGpuVertex *nv = owner
            ? (AsterGpuVertex *)aster_reallocate(owner, mb->verts, (size_t)ncap * sizeof(*nv))
            : (AsterGpuVertex *)realloc(mb->verts, (size_t)ncap * sizeof(*nv));
        if (!nv) return ASTER_NOMEM;
        mb->verts = nv;
        mb->vert_cap = ncap;
    }
    if (mb->index_count + add_i > mb->index_cap) {
        uint32_t ncap = mb->index_cap ? mb->index_cap * 2u : 512u;
        while (ncap < mb->index_count + add_i) ncap *= 2u;
        uint16_t *ni = owner
            ? (uint16_t *)aster_reallocate(owner, mb->indices, (size_t)ncap * sizeof(*ni))
            : (uint16_t *)realloc(mb->indices, (size_t)ncap * sizeof(*ni));
        if (!ni) return ASTER_NOMEM;
        mb->indices = ni;
        mb->index_cap = ncap;
    }
    return ASTER_OK;
}

static inline uint16_t mb_push_v(AsterGpuMeshBuilder *mb, float x, float y, float u, float v, uint32_t col)
{
    uint16_t idx = (uint16_t)mb->vert_count++;
    mb->verts[idx] = (AsterGpuVertex){ x, y, u, v, col };
    return idx;
}

static inline void mb_push_tri(AsterGpuMeshBuilder *mb, uint16_t a, uint16_t b, uint16_t c)
{
    mb->indices[mb->index_count++] = a;
    mb->indices[mb->index_count++] = b;
    mb->indices[mb->index_count++] = c;
}

/* =========================================================================
 * Fast Analytical Shape Detector (Axis-Aligned Rect & Rounded Rect)
 * ========================================================================= */

bool aster_gpu_detect_fast_shape(const AsterPath *path, AsterGpuFastShape *out)
{
    if (!path || !out || path->count < 4u) return false;
    memset(out, 0, sizeof(*out));

    /* Case 1: Axis-aligned rectangle: MOVE + 3..4 LINEs + optional CLOSE */
    if (path->count <= 6u && path->commands[0].op == ASTER_MOVE) {
        float pts[6][2];
        size_t n = 0u;
        bool ok = true;
        pts[n][0] = path->commands[0].p[0];
        pts[n][1] = path->commands[0].p[1];
        ++n;
        for (size_t i = 1u; i < path->count; ++i) {
            AsterPathOp op = path->commands[i].op;
            if (op == ASTER_LINE) {
                if (n >= 6u) { ok = false; break; }
                pts[n][0] = path->commands[i].p[0];
                pts[n][1] = path->commands[i].p[1];
                ++n;
            } else if (op == ASTER_CLOSE) {
                if (i + 1u != path->count) { ok = false; break; }
            } else {
                ok = false; break;
            }
        }
        if (ok && n == 5u && fabsf(pts[4][0] - pts[0][0]) < 1e-3f && fabsf(pts[4][1] - pts[0][1]) < 1e-3f) {
            n = 4u;
        }
        if (ok && n == 4u) {
            float minx = pts[0][0], maxx = pts[0][0], miny = pts[0][1], maxy = pts[0][1];
            for (size_t i = 1u; i < 4u; ++i) {
                if (pts[i][0] < minx) minx = pts[i][0];
                if (pts[i][0] > maxx) maxx = pts[i][0];
                if (pts[i][1] < miny) miny = pts[i][1];
                if (pts[i][1] > maxy) maxy = pts[i][1];
            }
            bool axis_ok = true;
            for (size_t i = 0u; i < 4u; ++i) {
                float dx = fabsf(pts[(i + 1u) & 3u][0] - pts[i][0]);
                float dy = fabsf(pts[(i + 1u) & 3u][1] - pts[i][1]);
                if (!((dx < 1e-3f && dy > 1e-4f) || (dy < 1e-3f && dx > 1e-4f))) {
                    axis_ok = false; break;
                }
            }
            if (axis_ok && maxx > minx && maxy > miny) {
                out->x = minx; out->y = miny;
                out->w = maxx - minx; out->h = maxy - miny;
                out->is_rect = true;
                return true;
            }
        }
    }

    /* Case 2: Rounded rect built by aster_path_round_rect / CSS border-radius:
     * MOVE + (LINE/CUBIC)*8..9 + CLOSE with exactly 4 cubic corner arcs on the bounding box. */
    if (path->count >= 9u && path->count <= 11u && path->commands[0].op == ASTER_MOVE) {
        size_t cubics = 0u;
        float minx = 1e30f, miny = 1e30f, maxx = -1e30f, maxy = -1e30f;
        float cx = path->commands[0].p[0], cy = path->commands[0].p[1];
        minx = maxx = cx; miny = maxy = cy;
        float c_start[4][2], c_end[4][2], c_p1[4][2], c_p2[4][2];
        bool ok = true;
        for (size_t i = 1u; i < path->count; ++i) {
            const AsterPathCommand *cmd = &path->commands[i];
            if (cmd->op == ASTER_LINE) {
                float nx = cmd->p[0], ny = cmd->p[1];
                if (fabsf(nx - cx) > 1e-2f && fabsf(ny - cy) > 1e-2f) { ok = false; break; }
                cx = nx; cy = ny;
                if (cx < minx) minx = cx;
                if (cx > maxx) maxx = cx;
                if (cy < miny) miny = cy;
                if (cy > maxy) maxy = cy;
            } else if (cmd->op == ASTER_CUBIC) {
                if (cubics >= 4u) { ok = false; break; }
                c_start[cubics][0] = cx; c_start[cubics][1] = cy;
                c_p1[cubics][0] = cmd->p[0]; c_p1[cubics][1] = cmd->p[1];
                c_p2[cubics][0] = cmd->p[2]; c_p2[cubics][1] = cmd->p[3];
                cx = cmd->p[4]; cy = cmd->p[5];
                c_end[cubics][0] = cx; c_end[cubics][1] = cy;
                ++cubics;
                if (cx < minx) minx = cx;
                if (cx > maxx) maxx = cx;
                if (cy < miny) miny = cy;
                if (cy > maxy) maxy = cy;
            } else if (cmd->op == ASTER_CLOSE) {
                if (i + 1u != path->count) { ok = false; break; }
            } else {
                ok = false; break;
            }
        }
        if (ok && cubics == 4u && maxx > minx && maxy > miny) {
            float radii[4] = {0};
            bool corners_ok = true;
            for (size_t c = 0u; c < 4u; ++c) {
                float dx = fabsf(c_end[c][0] - c_start[c][0]);
                float dy = fabsf(c_end[c][1] - c_start[c][1]);
                /* Circular corner: dx ~= dy and control points lie on corner bounding lines */
                if (fabsf(dx - dy) > fmaxf(0.5f, dx * 0.05f)) { corners_ok = false; break; }
                float mx = 0.5f * (c_start[c][0] + c_end[c][0]);
                float my = 0.5f * (c_start[c][1] + c_end[c][1]);
                bool left = (mx < 0.5f * (minx + maxx));
                bool top  = (my < 0.5f * (miny + maxy));
                /* Verify cubic control points approximate quarter-circle kappa (~0.55228) */
                float corner_x = left ? minx : maxx;
                float corner_y = top  ? miny : maxy;
                float d1 = fminf(fabsf(c_p1[c][0] - corner_x), fabsf(c_p1[c][1] - corner_y));
                float d2 = fminf(fabsf(c_p2[c][0] - corner_x), fabsf(c_p2[c][1] - corner_y));
                if (d1 > 0.5f || d2 > 0.5f) { corners_ok = false; break; }
                size_t ci = top ? (left ? 0u : 1u) : (left ? 3u : 2u);
                radii[ci] = 0.5f * (dx + dy);
            }
            if (corners_ok) {
                out->x = minx; out->y = miny;
                out->w = maxx - minx; out->h = maxy - miny;
                memcpy(out->r, radii, sizeof(radii));
                out->is_round_rect = true;
                return true;
            }
        }
    }
    return false;
}

/* =========================================================================
 * Subpath Flattening (Adaptive Cubic Bezier -> Polylines)
 * ========================================================================= */

typedef struct {
    float x, y;
} Pt2;

typedef struct {
    Pt2     *pts;
    uint32_t count;
    uint32_t cap;
    uint32_t *starts;
    uint32_t *lens;
    bool     *closed;
    uint32_t subpath_count;
    uint32_t subpath_cap;
} PolySet;

static void polyset_free(Aster *owner, PolySet *ps)
{
    if (owner) {
        aster_free(owner, ps->pts);
        aster_free(owner, ps->starts);
        aster_free(owner, ps->lens);
        aster_free(owner, ps->closed);
    } else {
        free(ps->pts);
        free(ps->starts);
        free(ps->lens);
        free(ps->closed);
    }
    memset(ps, 0, sizeof(*ps));
}

static AsterStatus polyset_push_pt(Aster *owner, PolySet *ps, float x, float y)
{
    if (ps->subpath_count > 0u) {
        uint32_t st = ps->starts[ps->subpath_count - 1u];
        uint32_t ln = ps->lens[ps->subpath_count - 1u];
        if (ln > 0u) {
            Pt2 last = ps->pts[st + ln - 1u];
            if (fabsf(last.x - x) < 1e-4f && fabsf(last.y - y) < 1e-4f) return ASTER_OK;
        }
    }
    if (ps->count >= ps->cap) {
        uint32_t ncap = ps->cap ? ps->cap * 2u : 128u;
        Pt2 *np = owner
            ? (Pt2 *)aster_reallocate(owner, ps->pts, (size_t)ncap * sizeof(Pt2))
            : (Pt2 *)realloc(ps->pts, (size_t)ncap * sizeof(Pt2));
        if (!np) return ASTER_NOMEM;
        ps->pts = np;
        ps->cap = ncap;
    }
    ps->pts[ps->count++] = (Pt2){ x, y };
    if (ps->subpath_count > 0u) ++ps->lens[ps->subpath_count - 1u];
    return ASTER_OK;
}

static AsterStatus polyset_begin_subpath(Aster *owner, PolySet *ps)
{
    if (ps->subpath_count >= ps->subpath_cap) {
        uint32_t ncap = ps->subpath_cap ? ps->subpath_cap * 2u : 8u;
        uint32_t *ns = owner
            ? (uint32_t *)aster_reallocate(owner, ps->starts, (size_t)ncap * sizeof(uint32_t))
            : (uint32_t *)realloc(ps->starts, (size_t)ncap * sizeof(uint32_t));
        uint32_t *nl = owner
            ? (uint32_t *)aster_reallocate(owner, ps->lens, (size_t)ncap * sizeof(uint32_t))
            : (uint32_t *)realloc(ps->lens, (size_t)ncap * sizeof(uint32_t));
        bool *nc = owner
            ? (bool *)aster_reallocate(owner, ps->closed, (size_t)ncap * sizeof(bool))
            : (bool *)realloc(ps->closed, (size_t)ncap * sizeof(bool));
        if (!ns || !nl || !nc) {
            if (ns) ps->starts = ns;
            if (nl) ps->lens = nl;
            if (nc) ps->closed = nc;
            return ASTER_NOMEM;
        }
        ps->starts = ns;
        ps->lens = nl;
        ps->closed = nc;
        ps->subpath_cap = ncap;
    }
    uint32_t idx = ps->subpath_count++;
    ps->starts[idx] = ps->count;
    ps->lens[idx] = 0u;
    ps->closed[idx] = false;
    return ASTER_OK;
}

static AsterStatus flatten_cubic(Aster *owner, PolySet *ps,
                                 float x0, float y0, float x1, float y1,
                                 float x2, float y2, float x3, float y3, int depth)
{
    float dx = x3 - x0, dy = y3 - y0;
    float d2 = fabsf((x1 - x3) * dy - (y1 - y3) * dx);
    float d3 = fabsf((x2 - x3) * dy - (y2 - y3) * dx);
    float len2 = dx * dx + dy * dy;
    /* 0.35 px flatness tolerance */
    if (depth >= 8 || (d2 + d3) * (d2 + d3) <= 0.12f * (len2 + 1.0f)) {
        return polyset_push_pt(owner, ps, x3, y3);
    }
    float x01 = 0.5f * (x0 + x1), y01 = 0.5f * (y0 + y1);
    float x12 = 0.5f * (x1 + x2), y12 = 0.5f * (y1 + y2);
    float x23 = 0.5f * (x2 + x3), y23 = 0.5f * (y2 + y3);
    float x012 = 0.5f * (x01 + x12), y012 = 0.5f * (y01 + y12);
    float x123 = 0.5f * (x12 + x23), y123 = 0.5f * (y12 + y23);
    float x0123 = 0.5f * (x012 + x123), y0123 = 0.5f * (y012 + y123);
    AsterStatus st = flatten_cubic(owner, ps, x0, y0, x01, y01, x012, y012, x0123, y0123, depth + 1);
    if (st == ASTER_OK) st = flatten_cubic(owner, ps, x0123, y0123, x123, y123, x23, y23, x3, y3, depth + 1);
    return st;
}

static AsterStatus flatten_path(Aster *owner, const AsterPath *path, AsterTransform xform, PolySet *ps)
{
    memset(ps, 0, sizeof(*ps));
    float cx = 0.0f, cy = 0.0f;
    bool in_sub = false;
    for (size_t i = 0u; i < path->count; ++i) {
        const AsterPathCommand *c = &path->commands[i];
        AsterStatus st = ASTER_OK;
        switch (c->op) {
        case ASTER_MOVE: {
            float tx, ty;
            xform_pt(xform, c->p[0], c->p[1], &tx, &ty);
            st = polyset_begin_subpath(owner, ps);
            if (st == ASTER_OK) st = polyset_push_pt(owner, ps, tx, ty);
            cx = tx; cy = ty; in_sub = true;
            break;
        }
        case ASTER_LINE: {
            if (!in_sub) {
                st = polyset_begin_subpath(owner, ps);
                if (st == ASTER_OK) st = polyset_push_pt(owner, ps, cx, cy);
                in_sub = true;
            }
            float tx, ty;
            xform_pt(xform, c->p[0], c->p[1], &tx, &ty);
            if (st == ASTER_OK) st = polyset_push_pt(owner, ps, tx, ty);
            cx = tx; cy = ty;
            break;
        }
        case ASTER_CUBIC: {
            if (!in_sub) {
                st = polyset_begin_subpath(owner, ps);
                if (st == ASTER_OK) st = polyset_push_pt(owner, ps, cx, cy);
                in_sub = true;
            }
            float x1, y1, x2, y2, x3, y3;
            xform_pt(xform, c->p[0], c->p[1], &x1, &y1);
            xform_pt(xform, c->p[2], c->p[3], &x2, &y2);
            xform_pt(xform, c->p[4], c->p[5], &x3, &y3);
            if (st == ASTER_OK) st = flatten_cubic(owner, ps, cx, cy, x1, y1, x2, y2, x3, y3, 0);
            cx = x3; cy = y3;
            break;
        }
        case ASTER_CLOSE:
            if (in_sub && ps->subpath_count > 0u) {
                ps->closed[ps->subpath_count - 1u] = true;
                uint32_t sidx = ps->starts[ps->subpath_count - 1u];
                if (ps->lens[ps->subpath_count - 1u] > 0u) {
                    cx = ps->pts[sidx].x;
                    cy = ps->pts[sidx].y;
                }
            }
            in_sub = false;
            break;
        }
        if (st != ASTER_OK) { polyset_free(owner, ps); return st; }
    }
    return ASTER_OK;
}

/* =========================================================================
 * Ear-Clipping Triangulator for Filled Polygons
 * ========================================================================= */

static inline float cross2(Pt2 a, Pt2 b, Pt2 c)
{
    return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
}

static bool point_in_tri(Pt2 p, Pt2 a, Pt2 b, Pt2 c, float sign)
{
    float c1 = cross2(a, b, p) * sign;
    float c2 = cross2(b, c, p) * sign;
    float c3 = cross2(c, a, p) * sign;
    return c1 >= -1e-5f && c2 >= -1e-5f && c3 >= -1e-5f;
}

static bool point_in_poly(Pt2 p, const Pt2 *poly, uint32_t n)
{
    bool inside = false;
    for (uint32_t i = 0u, j = n - 1u; i < n; j = i++) {
        float yi = poly[i].y, yj = poly[j].y;
        if (((yi > p.y) != (yj > p.y)) &&
            (p.x < (poly[j].x - poly[i].x) * (p.y - yi) / (yj - yi) + poly[i].x)) {
            inside = !inside;
        }
    }
    return inside;
}

static double signed_area2(const Pt2 *poly, uint32_t n)
{
    double area2 = 0.0;
    for (uint32_t i = 0u; i < n; ++i) {
        Pt2 a = poly[i], b = poly[(i + 1u) % n];
        area2 += (double)a.x * (double)b.y - (double)b.x * (double)a.y;
    }
    return area2;
}

static AsterStatus earclip_polygon(Aster *owner, const Pt2 *poly, uint32_t n,
                                   uint32_t premul_color, AsterGpuMeshBuilder *out)
{
    if (n < 3u) return ASTER_OK;
    double area2 = signed_area2(poly, n);
    if (fabs(area2) < 1e-6) return ASTER_OK;
    float sign = area2 > 0.0 ? 1.0f : -1.0f;

    AsterStatus st = mb_reserve(owner, out, n, (n - 2u) * 3u);
    if (st != ASTER_OK) return st;

    uint16_t base_v = (uint16_t)out->vert_count;
    for (uint32_t i = 0u; i < n; ++i) {
        (void)mb_push_v(out, poly[i].x, poly[i].y, poly[i].x, poly[i].y, premul_color);
    }
    if (n == 3u) {
        mb_push_tri(out, base_v, (uint16_t)(base_v + 1u), (uint16_t)(base_v + 2u));
        return ASTER_OK;
    }

    uint32_t *ring = owner
        ? (uint32_t *)aster_allocate(owner, (size_t)n * sizeof(uint32_t))
        : (uint32_t *)malloc((size_t)n * sizeof(uint32_t));
    if (!ring) return ASTER_NOMEM;
    for (uint32_t i = 0u; i < n; ++i) ring[i] = i;

    uint32_t rem = n;
    uint32_t stalled = 0u;
    uint32_t i = 0u;
    while (rem > 3u && stalled < rem) {
        uint32_t ip = (i + rem - 1u) % rem;
        uint32_t in = (i + 1u) % rem;
        Pt2 a = poly[ring[ip]], b = poly[ring[i]], c = poly[ring[in]];
        if (cross2(a, b, c) * sign > 1e-6f) {
            bool ear = true;
            for (uint32_t k = 0u; k < rem; ++k) {
                if (k == ip || k == i || k == in) continue;
                Pt2 pk = poly[ring[k]];
                /* Skip duplicate bridge endpoints that coincide with triangle vertices */
                if ((fabsf(pk.x - a.x) < 1e-5f && fabsf(pk.y - a.y) < 1e-5f) ||
                    (fabsf(pk.x - b.x) < 1e-5f && fabsf(pk.y - b.y) < 1e-5f) ||
                    (fabsf(pk.x - c.x) < 1e-5f && fabsf(pk.y - c.y) < 1e-5f)) {
                    continue;
                }
                if (point_in_tri(pk, a, b, c, sign)) { ear = false; break; }
            }
            if (ear) {
                mb_push_tri(out, (uint16_t)(base_v + ring[ip]),
                            (uint16_t)(base_v + ring[i]),
                            (uint16_t)(base_v + ring[in]));
                memmove(ring + i, ring + i + 1u, (size_t)(rem - 1u - i) * sizeof(uint32_t));
                --rem;
                stalled = 0u;
                if (i >= rem) i = 0u;
                continue;
            }
        }
        ++stalled;
        i = (i + 1u) % rem;
        if (stalled >= rem && rem > 3u) {
            /* Collapse degenerate zero-area collinear/backtracking spikes introduced by
             * shared-edge hole bridges before falling back to a fan. */
            bool removed = false;
            for (uint32_t k = 0u; k < rem; ++k) {
                uint32_t kp = (k + rem - 1u) % rem;
                uint32_t kn = (k + 1u) % rem;
                if (fabsf(cross2(poly[ring[kp]], poly[ring[k]], poly[ring[kn]])) <= 1e-6f) {
                    memmove(ring + k, ring + k + 1u, (size_t)(rem - 1u - k) * sizeof(uint32_t));
                    --rem;
                    stalled = 0u;
                    i = (k < rem) ? k : 0u;
                    removed = true;
                    break;
                }
            }
            if (!removed) break;
        }
    }
    if (rem >= 3u) {
        for (uint32_t k = 1u; k + 1u < rem; ++k) {
            mb_push_tri(out, (uint16_t)(base_v + ring[0]),
                        (uint16_t)(base_v + ring[k]),
                        (uint16_t)(base_v + ring[k + 1u]));
        }
    }
    if (owner) aster_free(owner, ring); else free(ring);
    return ASTER_OK;
}

/* Bridge a hole contour into an outer contour via Eberly's mutually-visible +X ray bridge. */
static AsterStatus splice_hole(Aster *owner, Pt2 **outer_io, uint32_t *outer_n_io, float outer_sign,
                               const Pt2 *hole, uint32_t hole_n)
{
    Pt2 *outer = *outer_io;
    uint32_t on = *outer_n_io;
    if (on < 3u || hole_n < 3u) return ASTER_OK;

    /* 1. Rightmost vertex M of hole */
    uint32_t m_idx = 0u;
    for (uint32_t i = 1u; i < hole_n; ++i) {
        if (hole[i].x > hole[m_idx].x) m_idx = i;
    }
    Pt2 M = hole[m_idx];

    /* 2. Closest +X horizontal ray intersection with outer edges */
    float best_ix = 1e30f;
    uint32_t p_idx = 0u;
    bool found = false;
    for (uint32_t i = 0u; i < on; ++i) {
        Pt2 a = outer[i], b = outer[(i + 1u) % on];
        if ((a.y <= M.y && b.y >= M.y) || (b.y <= M.y && a.y >= M.y)) {
            if (fabsf(b.y - a.y) < 1e-6f) {
                float mx = fmaxf(a.x, b.x);
                if (mx >= M.x - 1e-4f && mx < best_ix) {
                    best_ix = mx;
                    p_idx = (a.x >= b.x) ? i : ((i + 1u) % on);
                    found = true;
                }
            } else {
                float t = (M.y - a.y) / (b.y - a.y);
                float ix = a.x + t * (b.x - a.x);
                if (ix >= M.x - 1e-4f && ix < best_ix) {
                    best_ix = ix;
                    p_idx = (a.x >= b.x) ? i : ((i + 1u) % on);
                    found = true;
                }
            }
        }
    }
    if (!found) {
        /* Nearest vertex fallback */
        float best_d2 = 1e30f;
        for (uint32_t i = 0u; i < on; ++i) {
            float dx = outer[i].x - M.x, dy = outer[i].y - M.y;
            float d2 = dx * dx + dy * dy;
            if (d2 < best_d2) { best_d2 = d2; p_idx = i; }
        }
    } else {
        /* Refine P if any outer vertex lies strictly inside triangle (M, I, P) */
        Pt2 I = { best_ix, M.y };
        Pt2 P = outer[p_idx];
        float tri_sign = cross2(M, I, P) >= 0.0f ? 1.0f : -1.0f;
        float best_tan = 1e30f;
        for (uint32_t i = 0u; i < on; ++i) {
            if (i == p_idx) continue;
            Pt2 v = outer[i];
            if (v.x < M.x - 1e-4f) continue;
            if (fabsf(cross2(M, I, P)) > 1e-5f && point_in_tri(v, M, I, P, tri_sign)) {
                float dx = v.x - M.x;
                float ang = fabsf(v.y - M.y) / (dx > 1e-5f ? dx : 1e-5f);
                if (ang < best_tan) { best_tan = ang; p_idx = i; }
            }
        }
    }

    /* Ensure hole winds opposite to outer */
    double h_area = signed_area2(hole, hole_n);
    bool reverse_hole = (h_area * (double)outer_sign > 0.0);

    uint32_t new_n = on + hole_n + 2u;
    Pt2 *merged = owner
        ? (Pt2 *)aster_allocate(owner, (size_t)new_n * sizeof(Pt2))
        : (Pt2 *)malloc((size_t)new_n * sizeof(Pt2));
    if (!merged) return ASTER_NOMEM;

    uint32_t w = 0u;
    for (uint32_t i = 0u; i <= p_idx; ++i) merged[w++] = outer[i];
    for (uint32_t k = 0u; k < hole_n; ++k) {
        uint32_t idx = reverse_hole
            ? (m_idx + hole_n - k) % hole_n
            : (m_idx + k) % hole_n;
        merged[w++] = hole[idx];
    }
    merged[w++] = hole[m_idx]; /* close hole back to M */
    merged[w++] = outer[p_idx]; /* return bridge to P */
    for (uint32_t i = p_idx + 1u; i < on; ++i) merged[w++] = outer[i];

    if (owner) aster_free(owner, outer); else free(outer);
    *outer_io = merged;
    *outer_n_io = w;
    return ASTER_OK;
}

typedef struct {
    const Pt2 *pts;
    uint32_t   n;
    double     area2;
    float      max_x;
    int32_t    parent;
    uint32_t   depth;
    bool       is_hole;
} SubPolyInfo;

static bool contour_inside_contour(const Pt2 *inner, uint32_t in_n,
                                   const Pt2 *outer, uint32_t out_n)
{
    if (point_in_poly(inner[0], outer, out_n)) return true;
    /* If inner[0] lies on outer's boundary (e.g. inset shadow or border sharing an edge),
     * test remaining vertices and the average centroid. */
    double cx = 0.0, cy = 0.0;
    for (uint32_t k = 0u; k < in_n; ++k) {
        cx += (double)inner[k].x;
        cy += (double)inner[k].y;
        if (k > 0u && point_in_poly(inner[k], outer, out_n)) return true;
    }
    Pt2 mid = { (float)(cx / (double)in_n), (float)(cy / (double)in_n) };
    return point_in_poly(mid, outer, out_n);
}

static bool parse_axis_rect_subpath(const AsterPathCommand *cmds, size_t start, size_t end,
                                    float bounds[4], double *out_area2)
{
    if (end <= start || cmds[start].op != ASTER_MOVE) return false;
    Pt2 pts[8];
    uint32_t n = 0u;
    pts[n++] = (Pt2){ cmds[start].p[0], cmds[start].p[1] };
    for (size_t i = start + 1u; i < end; ++i) {
        AsterPathOp op = cmds[i].op;
        Pt2 prev = pts[n - 1u];
        if (op == ASTER_LINE) {
            float lx = cmds[i].p[0], ly = cmds[i].p[1];
            if (fabsf(lx - prev.x) < 1e-4f && fabsf(ly - prev.y) < 1e-4f) continue;
            if (n >= 8u) return false;
            pts[n++] = (Pt2){ lx, ly };
        } else if (op == ASTER_CUBIC) {
            /* view_round_rect() emits zero-length cubic corners even when border-radius is 0. */
            if (fabsf(cmds[i].p[0] - prev.x) < 1e-4f && fabsf(cmds[i].p[1] - prev.y) < 1e-4f &&
                fabsf(cmds[i].p[2] - prev.x) < 1e-4f && fabsf(cmds[i].p[3] - prev.y) < 1e-4f &&
                fabsf(cmds[i].p[4] - prev.x) < 1e-4f && fabsf(cmds[i].p[5] - prev.y) < 1e-4f) {
                continue;
            }
            return false;
        } else if (op == ASTER_CLOSE) {
            if (i + 1u != end) return false;
        } else {
            return false;
        }
    }
    while (n > 1u && fabsf(pts[n - 1u].x - pts[0].x) < 1e-4f && fabsf(pts[n - 1u].y - pts[0].y) < 1e-4f) {
        --n;
    }
    if (n < 2u || n > 4u) return false;
    float minx = pts[0].x, maxx = pts[0].x, miny = pts[0].y, maxy = pts[0].y;
    for (uint32_t i = 1u; i < n; ++i) {
        if (pts[i].x < minx) minx = pts[i].x;
        if (pts[i].x > maxx) maxx = pts[i].x;
        if (pts[i].y < miny) miny = pts[i].y;
        if (pts[i].y > maxy) maxy = pts[i].y;
    }
    for (uint32_t i = 0u; i < n; ++i) {
        Pt2 a = pts[i], b = pts[(i + 1u) % n];
        if (fabsf(b.x - a.x) > 1e-3f && fabsf(b.y - a.y) > 1e-3f) return false;
        bool on_x = (fabsf(a.x - minx) < 1e-3f || fabsf(a.x - maxx) < 1e-3f);
        bool on_y = (fabsf(a.y - miny) < 1e-3f || fabsf(a.y - maxy) < 1e-3f);
        if (!on_x || !on_y) return false;
    }
    bounds[0] = minx; bounds[1] = miny; bounds[2] = maxx; bounds[3] = maxy;
    *out_area2 = (n >= 3u) ? signed_area2(pts, n) : 0.0;
    return true;
}

static AsterStatus emit_xform_quad(Aster *owner, AsterGpuMeshBuilder *out, AsterTransform xf,
                                   float x0, float y0, float x1, float y1, uint32_t col)
{
    if (x1 <= x0 + 1e-5f || y1 <= y0 + 1e-5f) return ASTER_OK;
    AsterStatus st = mb_reserve(owner, out, 4u, 6u);
    if (st != ASTER_OK) return st;
    float px0, py0, px1, py1, px2, py2, px3, py3;
    xform_pt(xf, x0, y0, &px0, &py0);
    xform_pt(xf, x1, y0, &px1, &py1);
    xform_pt(xf, x1, y1, &px2, &py2);
    xform_pt(xf, x0, y1, &px3, &py3);
    uint16_t v0 = mb_push_v(out, px0, py0, px0, py0, col);
    uint16_t v1 = mb_push_v(out, px1, py1, px1, py1, col);
    uint16_t v2 = mb_push_v(out, px2, py2, px2, py2, col);
    uint16_t v3 = mb_push_v(out, px3, py3, px3, py3, col);
    mb_push_tri(out, v0, v1, v2);
    mb_push_tri(out, v0, v2, v3);
    return ASTER_OK;
}

/* Exact analytical decomposition for 2-contour axis-aligned rect-minus-rect paths in local
 * coordinates (handles 1/2/3/4-side CSS borders and sharp inset frames under ANY affine
 * transform, including rotated 2-side border chevrons, without hole-bridge degeneracy). */
static AsterStatus try_tessellate_rect_ring(Aster *owner, const AsterPath *path,
                                            AsterFillRule rule, AsterTransform xform,
                                            uint32_t premul_color, AsterGpuMeshBuilder *out,
                                            bool *handled)
{
    *handled = false;
    if (!path || path->count < 8u || path->count > 24u || path->commands[0].op != ASTER_MOVE) {
        return ASTER_OK;
    }
    size_t sp_start[3];
    uint32_t sp_count = 0u;
    for (size_t i = 0u; i < path->count; ++i) {
        if (path->commands[i].op == ASTER_MOVE) {
            if (sp_count >= 2u) return ASTER_OK;
            sp_start[sp_count++] = i;
        }
    }
    if (sp_count != 2u) return ASTER_OK;
    sp_start[2] = path->count;

    float r0[4], r1[4];
    double a0 = 0.0, a1 = 0.0;
    if (!parse_axis_rect_subpath(path->commands, sp_start[0], sp_start[1], r0, &a0)) return ASTER_OK;
    if (!parse_axis_rect_subpath(path->commands, sp_start[1], sp_start[2], r1, &a1)) return ASTER_OK;

    float outer[4], inner[4];
    double oa = a0, ia = a1;
    double area0 = (double)(r0[2] - r0[0]) * (double)(r0[3] - r0[1]);
    double area1 = (double)(r1[2] - r1[0]) * (double)(r1[3] - r1[1]);
    if (area0 >= area1) {
        memcpy(outer, r0, sizeof(outer));
        memcpy(inner, r1, sizeof(inner));
    } else {
        memcpy(outer, r1, sizeof(outer));
        memcpy(inner, r0, sizeof(inner));
        oa = a1; ia = a0;
    }
    if (outer[2] <= outer[0] + 1e-5f || outer[3] <= outer[1] + 1e-5f) {
        *handled = true;
        return ASTER_OK;
    }
    /* Require inner rect to lie within outer rect (shared edges allowed) */
    if (inner[0] < outer[0] - 1e-3f || inner[1] < outer[1] - 1e-3f ||
        inner[2] > outer[2] + 1e-3f || inner[3] > outer[3] + 1e-3f) {
        return ASTER_OK;
    }
    bool subtract = (rule == ASTER_FILL_EVENODD) || (ia * oa < 0.0);
    *handled = true;

    if (!subtract || inner[2] <= inner[0] + 1e-5f || inner[3] <= inner[1] + 1e-5f) {
        return emit_xform_quad(owner, out, xform, outer[0], outer[1], outer[2], outer[3], premul_color);
    }

    float ix0 = inner[0] < outer[0] ? outer[0] : inner[0];
    float iy0 = inner[1] < outer[1] ? outer[1] : inner[1];
    float ix1 = inner[2] > outer[2] ? outer[2] : inner[2];
    float iy1 = inner[3] > outer[3] ? outer[3] : inner[3];

    AsterStatus st = emit_xform_quad(owner, out, xform, outer[0], outer[1], outer[2], iy0, premul_color);
    if (st == ASTER_OK) st = emit_xform_quad(owner, out, xform, outer[0], iy1, outer[2], outer[3], premul_color);
    if (st == ASTER_OK) st = emit_xform_quad(owner, out, xform, outer[0], iy0, ix0, iy1, premul_color);
    if (st == ASTER_OK) st = emit_xform_quad(owner, out, xform, ix1, iy0, outer[2], iy1, premul_color);
    return st;
}

AsterStatus aster_gpu_tessellate_fill(Aster *owner, const AsterPath *path,
                                      AsterFillRule rule, AsterTransform xform,
                                      uint32_t premul_color, AsterGpuMeshBuilder *out)
{
    if (!path || !out) return ASTER_INVALID;
    bool rect_ring_handled = false;
    AsterStatus st = try_tessellate_rect_ring(owner, path, rule, xform, premul_color, out, &rect_ring_handled);
    if (rect_ring_handled || st != ASTER_OK) return st;

    PolySet ps;
    st = flatten_path(owner, path, xform, &ps);
    if (st != ASTER_OK) return st;

    if (ps.subpath_count == 0u) { polyset_free(owner, &ps); return ASTER_OK; }

    /* Fast path for single-contour shapes (no hole classification needed) */
    if (ps.subpath_count == 1u) {
        uint32_t n = ps.lens[0];
        const Pt2 *poly = ps.pts + ps.starts[0];
        while (n > 2u && fabsf(poly[n - 1u].x - poly[0].x) < 1e-4f && fabsf(poly[n - 1u].y - poly[0].y) < 1e-4f) {
            --n;
        }
        st = earclip_polygon(owner, poly, n, premul_color, out);
        polyset_free(owner, &ps);
        return st;
    }

    /* Multi-contour compound path: classify outer shells vs inner holes (CSS borders, rings, SVG glyphs) */
    SubPolyInfo *infos = owner
        ? (SubPolyInfo *)aster_allocate(owner, (size_t)ps.subpath_count * sizeof(SubPolyInfo))
        : (SubPolyInfo *)malloc((size_t)ps.subpath_count * sizeof(SubPolyInfo));
    if (!infos) { polyset_free(owner, &ps); return ASTER_NOMEM; }

    uint32_t valid_count = 0u;
    for (uint32_t sp = 0u; sp < ps.subpath_count; ++sp) {
        uint32_t n = ps.lens[sp];
        const Pt2 *poly = ps.pts + ps.starts[sp];
        while (n > 2u && fabsf(poly[n - 1u].x - poly[0].x) < 1e-4f && fabsf(poly[n - 1u].y - poly[0].y) < 1e-4f) {
            --n;
        }
        if (n < 3u) continue;
        double a2 = signed_area2(poly, n);
        if (fabs(a2) < 1e-6) continue;
        float mx = poly[0].x;
        for (uint32_t i = 1u; i < n; ++i) if (poly[i].x > mx) mx = poly[i].x;
        infos[valid_count++] = (SubPolyInfo){
            .pts = poly, .n = n, .area2 = a2, .max_x = mx,
            .parent = -1, .depth = 0u, .is_hole = false
        };
    }

    /* Determine containment parent (smallest enclosing contour by |area|) */
    for (uint32_t i = 0u; i < valid_count; ++i) {
        double best_area = 1e30;
        for (uint32_t j = 0u; j < valid_count; ++j) {
            if (i == j) continue;
            if (fabs(infos[j].area2) <= fabs(infos[i].area2)) continue;
            if (contour_inside_contour(infos[i].pts, infos[i].n, infos[j].pts, infos[j].n)) {
                infos[i].depth++;
                if (fabs(infos[j].area2) < best_area) {
                    best_area = fabs(infos[j].area2);
                    infos[i].parent = (int32_t)j;
                }
            }
        }
    }
    for (uint32_t i = 0u; i < valid_count; ++i) {
        if (infos[i].parent < 0) continue;
        if (rule == ASTER_FILL_EVENODD) {
            infos[i].is_hole = ((infos[i].depth & 1u) != 0u);
        } else {
            double pa = infos[infos[i].parent].area2;
            infos[i].is_hole = (infos[i].area2 * pa < 0.0);
        }
    }

    /* For each outer shell, bridge its direct holes in descending max_x order and ear-clip */
    uint32_t *hole_idx = owner
        ? (uint32_t *)aster_allocate(owner, (size_t)valid_count * sizeof(uint32_t))
        : (uint32_t *)malloc((size_t)valid_count * sizeof(uint32_t));
    if (!hole_idx) {
        if (owner) aster_free(owner, infos); else free(infos);
        polyset_free(owner, &ps);
        return ASTER_NOMEM;
    }

    for (uint32_t i = 0u; i < valid_count && st == ASTER_OK; ++i) {
        if (infos[i].is_hole) continue;
        uint32_t hc = 0u;
        for (uint32_t j = 0u; j < valid_count; ++j) {
            if (infos[j].is_hole && infos[j].parent == (int32_t)i) {
                hole_idx[hc++] = j;
            }
        }
        if (hc == 0u) {
            st = earclip_polygon(owner, infos[i].pts, infos[i].n, premul_color, out);
            continue;
        }
        /* Insertion-sort holes by max_x descending */
        for (uint32_t a = 1u; a < hc; ++a) {
            uint32_t key = hole_idx[a];
            uint32_t b = a;
            while (b > 0u && infos[hole_idx[b - 1u]].max_x < infos[key].max_x) {
                hole_idx[b] = hole_idx[b - 1u];
                --b;
            }
            hole_idx[b] = key;
        }
        Pt2 *work = owner
            ? (Pt2 *)aster_allocate(owner, (size_t)infos[i].n * sizeof(Pt2))
            : (Pt2 *)malloc((size_t)infos[i].n * sizeof(Pt2));
        if (!work) { st = ASTER_NOMEM; break; }
        memcpy(work, infos[i].pts, (size_t)infos[i].n * sizeof(Pt2));
        uint32_t work_n = infos[i].n;
        float osign = infos[i].area2 > 0.0 ? 1.0f : -1.0f;

        for (uint32_t h = 0u; h < hc && st == ASTER_OK; ++h) {
            uint32_t hj = hole_idx[h];
            st = splice_hole(owner, &work, &work_n, osign, infos[hj].pts, infos[hj].n);
        }
        if (st == ASTER_OK) {
            st = earclip_polygon(owner, work, work_n, premul_color, out);
        }
        if (owner) aster_free(owner, work); else free(work);
    }

    if (owner) aster_free(owner, hole_idx); else free(hole_idx);
    if (owner) aster_free(owner, infos); else free(infos);
    polyset_free(owner, &ps);
    return st;
}

/* =========================================================================
 * Stroke Expansion (Butt/Round/Square Caps, Miter/Round/Bevel Joins, Dashes)
 * ========================================================================= */

static AsterStatus add_round_fan(Aster *owner, AsterGpuMeshBuilder *out,
                                 float cx, float cy, float r, float a0, float sweep,
                                 uint32_t col)
{
    int segs = (int)ceilf(fabsf(sweep) * fmaxf(r, 2.0f) * 0.45f);
    if (segs < 4) segs = 4;
    if (segs > 24) segs = 24;
    AsterStatus st = mb_reserve(owner, out, (uint32_t)(segs + 2), (uint32_t)(segs * 3));
    if (st != ASTER_OK) return st;
    uint16_t cidx = mb_push_v(out, cx, cy, cx, cy, col);
    uint16_t prev = 0u;
    for (int i = 0; i <= segs; ++i) {
        float a = a0 + sweep * ((float)i / (float)segs);
        float px = cx + cosf(a) * r;
        float py = cy + sinf(a) * r;
        uint16_t cur = mb_push_v(out, px, py, px, py, col);
        if (i > 0) mb_push_tri(out, cidx, prev, cur);
        prev = cur;
    }
    return ASTER_OK;
}

static AsterStatus emit_stroke_segment(Aster *owner, AsterGpuMeshBuilder *out,
                                       Pt2 a, Pt2 b, float hw,
                                       AsterLineCap cap_start, AsterLineCap cap_end,
                                       uint32_t col)
{
    float dx = b.x - a.x, dy = b.y - a.y;
    float len = hypotf(dx, dy);
    if (len < 1e-5f) {
        if (cap_start == ASTER_CAP_ROUND || cap_end == ASTER_CAP_ROUND) {
            return add_round_fan(owner, out, a.x, a.y, hw, 0.0f, (float)(2.0 * M_PI), col);
        }
        return ASTER_OK;
    }
    float tx = dx / len, ty = dy / len;
    float nx = -ty * hw, ny = tx * hw;

    Pt2 p0 = a, p1 = b;
    if (cap_start == ASTER_CAP_SQUARE) { p0.x -= tx * hw; p0.y -= ty * hw; }
    if (cap_end == ASTER_CAP_SQUARE)   { p1.x += tx * hw; p1.y += ty * hw; }

    AsterStatus st = mb_reserve(owner, out, 4u, 6u);
    if (st != ASTER_OK) return st;
    uint16_t v0 = mb_push_v(out, p0.x + nx, p0.y + ny, p0.x + nx, p0.y + ny, col);
    uint16_t v1 = mb_push_v(out, p0.x - nx, p0.y - ny, p0.x - nx, p0.y - ny, col);
    uint16_t v2 = mb_push_v(out, p1.x - nx, p1.y - ny, p1.x - nx, p1.y - ny, col);
    uint16_t v3 = mb_push_v(out, p1.x + nx, p1.y + ny, p1.x + nx, p1.y + ny, col);
    mb_push_tri(out, v0, v1, v2);
    mb_push_tri(out, v0, v2, v3);

    if (cap_start == ASTER_CAP_ROUND) {
        float ang = atan2f(ny, nx);
        st = add_round_fan(owner, out, a.x, a.y, hw, ang, (float)M_PI, col);
        if (st != ASTER_OK) return st;
    }
    if (cap_end == ASTER_CAP_ROUND) {
        float ang = atan2f(-ny, -nx);
        st = add_round_fan(owner, out, b.x, b.y, hw, ang, (float)M_PI, col);
        if (st != ASTER_OK) return st;
    }
    return ASTER_OK;
}

static AsterStatus emit_stroke_join(Aster *owner, AsterGpuMeshBuilder *out,
                                    Pt2 prev, Pt2 cur, Pt2 next, float hw,
                                    AsterLineJoin join, float miter_limit, uint32_t col)
{
    float dx0 = cur.x - prev.x, dy0 = cur.y - prev.y;
    float dx1 = next.x - cur.x, dy1 = next.y - cur.y;
    float l0 = hypotf(dx0, dy0), l1 = hypotf(dx1, dy1);
    if (l0 < 1e-5f || l1 < 1e-5f) return ASTER_OK;
    dx0 /= l0; dy0 /= l0; dx1 /= l1; dy1 /= l1;
    float cross = dx0 * dy1 - dy0 * dx1;
    if (fabsf(cross) < 1e-4f) return ASTER_OK;

    float s = cross > 0.0f ? -1.0f : 1.0f;
    float n0x = -dy0 * hw * s, n0y = dx0 * hw * s;
    float n1x = -dy1 * hw * s, n1y = dx1 * hw * s;

    if (join == ASTER_JOIN_ROUND) {
        float a0 = atan2f(n0y, n0x);
        float a1 = atan2f(n1y, n1x);
        float sweep = a1 - a0;
        while (sweep > (float)M_PI) sweep -= (float)(2.0 * M_PI);
        while (sweep < -(float)M_PI) sweep += (float)(2.0 * M_PI);
        return add_round_fan(owner, out, cur.x, cur.y, hw, a0, sweep, col);
    }

    if (join == ASTER_JOIN_MITER) {
        float bx = n0x + n1x, by = n0y + n1y;
        float bl2 = bx * bx + by * by;
        if (bl2 > 1e-6f) {
            float dot = (n0x * bx + n0y * by) / bl2;
            float mx = bx * dot, my = by * dot;
            float mlen = hypotf(mx, my);
            if (mlen <= hw * (miter_limit > 1.0f ? miter_limit : 4.0f)) {
                AsterStatus st = mb_reserve(owner, out, 4u, 6u);
                if (st != ASTER_OK) return st;
                uint16_t vc = mb_push_v(out, cur.x, cur.y, cur.x, cur.y, col);
                uint16_t v0 = mb_push_v(out, cur.x + n0x, cur.y + n0y, cur.x + n0x, cur.y + n0y, col);
                uint16_t vm = mb_push_v(out, cur.x + mx, cur.y + my, cur.x + mx, cur.y + my, col);
                uint16_t v1 = mb_push_v(out, cur.x + n1x, cur.y + n1y, cur.x + n1x, cur.y + n1y, col);
                mb_push_tri(out, vc, v0, vm);
                mb_push_tri(out, vc, vm, v1);
                return ASTER_OK;
            }
        }
    }

    /* Bevel fallback */
    AsterStatus st = mb_reserve(owner, out, 3u, 3u);
    if (st != ASTER_OK) return st;
    uint16_t vc = mb_push_v(out, cur.x, cur.y, cur.x, cur.y, col);
    uint16_t v0 = mb_push_v(out, cur.x + n0x, cur.y + n0y, cur.x + n0x, cur.y + n0y, col);
    uint16_t v1 = mb_push_v(out, cur.x + n1x, cur.y + n1y, cur.x + n1x, cur.y + n1y, col);
    mb_push_tri(out, vc, v0, v1);
    return ASTER_OK;
}

AsterStatus aster_gpu_tessellate_stroke(Aster *owner, const AsterPath *path,
                                        const AsterPathStyle *style, AsterTransform xform,
                                        uint32_t premul_color, AsterGpuMeshBuilder *out)
{
    if (!path || !style || !out || style->stroke_width <= 0.0f) return ASTER_OK;
    PolySet ps;
    AsterStatus st = flatten_path(owner, path, xform, &ps);
    if (st != ASTER_OK) return st;

    /* Approximate stroke scale from transform determinant */
    float sx = hypotf(xform.a, xform.b);
    float sy = hypotf(xform.c, xform.d);
    float scale = 0.5f * (sx + sy);
    if (scale <= 1e-4f) scale = 1.0f;
    float hw = 0.5f * style->stroke_width * scale;
    const AsterStrokeDash *dash = (style->dash && style->dash->count > 0u) ? style->dash : NULL;

    for (uint32_t sp = 0u; sp < ps.subpath_count; ++sp) {
        uint32_t n = ps.lens[sp];
        if (n < 2u) continue;
        const Pt2 *pts = ps.pts + ps.starts[sp];
        bool closed = ps.closed[sp];
        uint32_t seg_count = closed ? n : (n - 1u);

        if (!dash) {
            for (uint32_t i = 0u; i < seg_count; ++i) {
                Pt2 a = pts[i];
                Pt2 b = pts[(i + 1u) % n];
                AsterLineCap cs = (!closed && i == 0u) ? style->cap : ASTER_CAP_BUTT;
                AsterLineCap ce = (!closed && i + 1u == seg_count) ? style->cap : ASTER_CAP_BUTT;
                st = emit_stroke_segment(owner, out, a, b, hw, cs, ce, premul_color);
                if (st != ASTER_OK) break;
                if (i + 1u < seg_count || closed) {
                    Pt2 c = pts[(i + 2u) % n];
                    st = emit_stroke_join(owner, out, a, b, c, hw, style->join, style->miter_limit, premul_color);
                    if (st != ASTER_OK) break;
                }
            }
        } else {
            /* Dash traversal */
            size_t d_idx = 0u;
            double d_rem = dash->lengths[0] * (double)scale;
            bool on = true;
            double off = dash->offset * (double)scale;
            while (off > 1e-6) {
                if (off >= d_rem) {
                    off -= d_rem;
                    d_idx = (d_idx + 1u) % dash->count;
                    on = !on;
                    d_rem = dash->lengths[d_idx] * (double)scale;
                } else {
                    d_rem -= off;
                    off = 0.0;
                }
            }
            for (uint32_t i = 0u; i < seg_count && st == ASTER_OK; ++i) {
                Pt2 a = pts[i], b = pts[(i + 1u) % n];
                double slen = hypot((double)(b.x - a.x), (double)(b.y - a.y));
                double pos = 0.0;
                while (pos + 1e-6 < slen && st == ASTER_OK) {
                    double step = (d_rem < (slen - pos)) ? d_rem : (slen - pos);
                    if (on && step > 1e-5) {
                        float t0 = (float)(pos / slen);
                        float t1 = (float)((pos + step) / slen);
                        Pt2 da = { a.x + (b.x - a.x) * t0, a.y + (b.y - a.y) * t0 };
                        Pt2 db = { a.x + (b.x - a.x) * t1, a.y + (b.y - a.y) * t1 };
                        st = emit_stroke_segment(owner, out, da, db, hw, style->cap, style->cap, premul_color);
                    }
                    pos += step;
                    d_rem -= step;
                    if (d_rem <= 1e-6) {
                        d_idx = (d_idx + 1u) % dash->count;
                        on = !on;
                        d_rem = dash->lengths[d_idx] * (double)scale;
                        if (d_rem <= 1e-6) d_rem = 1e-3;
                    }
                }
            }
        }
        if (st != ASTER_OK) break;
    }

    polyset_free(owner, &ps);
    return st;
}
