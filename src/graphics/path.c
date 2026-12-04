/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "gfx_internal.h"
#include <math.h>
#include <string.h>
AsterStatus aster_path_create(AsterGraphics *g, AsterPath **out)
{
    if (!g || !out) return ASTER_INVALID;
    *out = aster_allocate(g->owner, sizeof(**out));
    if (!*out) return ASTER_NOMEM;
    **out = (AsterPath){.graphics = g, .revision = 1, .next = g->paths};
    g->paths = *out;
    return ASTER_OK;
}
AsterStatus aster_path_set(AsterPath *p, const AsterPathCommand *commands, size_t count)
{
    if (!p || (!commands && count)) return ASTER_INVALID;
    if (count > SIZE_MAX / sizeof(*commands) || count > UINT32_MAX) return ASTER_LIMIT;
    if (count && commands[0].op != ASTER_MOVE) return ASTER_INVALID;
    for (size_t i = 0; i < count; ++i) {
        if ((unsigned)commands[i].op > ASTER_CLOSE) return ASTER_INVALID;
        size_t coordinates = commands[i].op == ASTER_CUBIC ? 6 : commands[i].op == ASTER_CLOSE ? 0 : 2;
        for (size_t j = 0; j < coordinates; ++j) if (!isfinite(commands[i].p[j])) return ASTER_INVALID;
    }
    AsterPathCommand *copy = count ? aster_allocate(p->graphics->owner, count * sizeof(*copy)) : NULL;
    if (count && !copy) return ASTER_NOMEM;
    if (count) memcpy(copy, commands, count * sizeof(*copy));
    aster_free(p->graphics->owner, p->commands);
    p->commands = copy;
    p->count = count;
    p->revision++;
    p->graphics->path_epoch++;
    return ASTER_OK;
}
AsterStatus aster_path_round_rect(AsterPath *p, float x, float y, float w, float h, float r)
{
    if (!isfinite(x) || !isfinite(y) || !isfinite(w) || !isfinite(h) || !isfinite(r) || w < 0 || h < 0 || r < 0) return ASTER_INVALID;
    r = fminf(r, fminf(w, h) / 2);
    float k = r * 0.5522847498f;
    AsterPathCommand c[] = {
        {ASTER_MOVE, {x+r,y}}, {ASTER_LINE, {x+w-r,y}},
        {ASTER_CUBIC, {x+w-r+k,y,x+w,y+r-k,x+w,y+r}},
        {ASTER_LINE, {x+w,y+h-r}}, {ASTER_CUBIC, {x+w,y+h-r+k,x+w-r+k,y+h,x+w-r,y+h}},
        {ASTER_LINE, {x+r,y+h}}, {ASTER_CUBIC, {x+r-k,y+h,x,y+h-r+k,x,y+h-r}},
        {ASTER_LINE, {x,y+r}}, {ASTER_CUBIC, {x,y+r-k,x+r-k,y,x+r,y}}, {ASTER_CLOSE, {0}}
    };
    return aster_path_set(p, c, sizeof(c)/sizeof(c[0]));
}
AsterStatus aster_path_destroy(AsterPath *p)
{
    if (!p) return ASTER_OK;
    if (p->users) return ASTER_BUSY;
    AsterPath **link = &p->graphics->paths;
    while (*link != p) link = &(*link)->next;
    *link = p->next;
    aster_free(p->graphics->owner, p->commands);
    aster_free(p->graphics->owner, p);
    return ASTER_OK;
}
