# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Private CPU compositor regions. Applied only to the pinned runtime vendor.

Keep geometry in device coordinates. Pixel cursors delay pointer formation until
all row/column offsets are known, so no pointer before an allocation is formed.
This is deliberately separate from the upstream renderers and Playground copies.
"""
import re

HELPERS = r'''
// Aster region surfaces retain device coordinates without biased raw pointers.
template<typename T> struct AsterSwCursor {
    T* base;
    ptrdiff_t index;
    AsterSwCursor operator+(ptrdiff_t n) const { return {base, index + n}; }
    AsterSwCursor& operator+=(ptrdiff_t n) { index += n; return *this; }
    AsterSwCursor& operator++() { ++index; return *this; }
    AsterSwCursor operator++(int) { auto old = *this; ++index; return old; }
    T& operator[](ptrdiff_t n) const { assert(index + n >= 0); return base[index + n]; }
    T& operator*() const { return (*this)[0]; }
    operator T*() const { assert(index >= 0); return base + index; }
    bool operator!() const { return !base; }
};
static inline AsterSwCursor<uint32_t> asterPixels32(SwSurface* s)
{ return {s->buf32, -ptrdiff_t(s->asterY) * ptrdiff_t(s->stride) - s->asterX}; }
static inline AsterSwCursor<uint8_t> asterPixels8(SwSurface* s)
{ return {s->buf8, (-ptrdiff_t(s->asterY) * ptrdiff_t(s->stride) - s->asterX) * s->channelSize}; }
// Color-space conversion works in the source image's local coordinates.
static inline uint32_t* asterPixels32(RenderSurface* s) { return s->buf32; }
static inline uint8_t* asterPixels8(RenderSurface* s) { return s->buf8; }
static inline AsterSwCursor<uint8_t> asterMask8(const SwImage& image)
{ return {image.buf8, (ptrdiff_t(image.oy) * ptrdiff_t(image.stride) + image.ox) * image.channelSize}; }
static inline RenderRegion asterSurfaceRegion(const SwSurface* s)
{
    RenderRegion box = {{s->asterX, s->asterY}, {s->asterX + int32_t(s->w), s->asterY + int32_t(s->h)}};
    if (s->compositor && (s->compositor->method == MaskMethod::Alpha || s->compositor->method == MaskMethod::Luma))
        box.intersect(s->compositor->bbox);
    return box;
}
static inline void rasterPixel32(AsterSwCursor<uint32_t> p, uint32_t value, uint32_t offset, int32_t count)
{ if (count > 0) rasterPixel32(static_cast<uint32_t*>(p + offset), value, 0, count); }
static inline void rasterGrayscale8(AsterSwCursor<uint8_t> p, uint8_t value, uint32_t offset, int32_t count)
{ if (count > 0) rasterGrayscale8(static_cast<uint8_t*>(p + offset), value, 0, count); }
// Gradient and scaled-image RLE paths upstream used complete spans, bypassing
// the supplied drawing bounds. Iterate clipped copies without allocating RLEs.
struct AsterSwSpans {
    const SwRle* rle;
    RenderRegion box;
    struct Iterator {
        const SwSpan *position, *end;
        RenderRegion box;
        SwSpan value;
        void seek() {
            while (position < end) {
                int32_t x, len;
                if (position->y >= box.min.y && position->y < box.max.y && position->fetch(box, x, len)) {
                    value = *position; value.x = x; value.len = len; return;
                }
                ++position;
            }
        }
        Iterator& operator++() { ++position; seek(); return *this; }
        const SwSpan& operator*() const { return value; }
        bool operator!=(const Iterator& other) const { return position != other.position; }
    };
    Iterator begin() const {
        const SwSpan* end;
        auto first = rle->fetch(box, &end);
        Iterator it{first, end, box, {}}; it.seek(); return it;
    }
    Iterator end() const {
        const SwSpan* end; rle->fetch(box, &end);
        return {end, end, box, {}};
    }
};
'''

REQUEST = r'''SwSurface* SwRenderer::request(int channelSize, bool square, const RenderRegion* region)
{
    uint32_t w = surface->w, h = surface->h;
    int32_t x = surface->asterX, y = surface->asterY;
    if (region) { w = region->w(); h = region->h(); x = region->x(); y = region->y(); }
    if (square) { w = h = std::max(w, h); x = y = 0; }
    // Small alignment buckets allow reuse across modest resize changes.
    uint32_t stride = (w + 15u) & ~15u, rows = (h + 15u) & ~15u;
    if (!stride || !rows || size_t(stride) > SIZE_MAX / rows / channelSize) throw AsterTvgOutOfMemory{};
    size_t bytes = size_t(stride) * rows * channelSize;
    SwSurface* cmp = nullptr;
    ARRAY_FOREACH(p, compositors) {
        if ((*p)->compositor->valid && (*p)->channelSize == channelSize) { cmp = *p; break; }
    }
    if (!cmp) {
        cmp = new (AsterTvgAllocation{}) SwSurface(surface);
        cmp->compositor = new (AsterTvgAllocation{}) SwCompositor;
        cmp->compositor->image.data = nullptr;
        cmp->compositor->asterCapacity = 0;
        compositors.push(cmp);
    }
    auto p = cmp->compositor;
    // Reuse one available slot per simultaneous nesting level/channel type.
    // Shrink oversized entries instead of retaining historical large targets.
    if (p->asterCapacity / 4 > bytes) {
        // Aster's general realloc retains capacity when shrinking. This free
        // compositor contains no live pixels, so replace its storage explicitly.
        tvg::free(p->image.data);
        p->image.data = nullptr;
        p->asterCapacity = 0;
    }
    if (p->asterCapacity < bytes) {
        p->image.data = tvg::realloc<pixel_t>(p->image.data, bytes);
        p->asterCapacity = bytes;
    }
    cmp->asterX = x; cmp->asterY = y;
    cmp->w = p->image.w = w; cmp->h = p->image.h = h;
    cmp->stride = p->image.stride = stride;
    p->image.ox = -x; p->image.oy = -y;
    p->image.rle = nullptr; p->image.direct = true;
    p->valid = true;
    p->asterUsed = true;
    cmp->channelSize = p->image.channelSize = channelSize;
    cmp->data = p->image.data;
    return cmp;
}
'''

def patch_region(name, text, once):
    if name == 'tvgSwCommon.h':
        text = once(text, '#define _TVG_SW_COMMON_H_', '#define _TVG_SW_COMMON_H_\n#include <cassert>\n#include <cstddef>')
        text = once(text, 'struct SwSurface : RenderSurface\n{', 'struct SwSurface : RenderSurface\n{\n    int32_t asterX = 0, asterY = 0;')
        text = once(text, 'struct SwCompositor : RenderCompositor\n{', 'struct SwCompositor : RenderCompositor\n{\n    size_t asterCapacity = 0;')
        text = once(text, '    RenderRegion bbox;\n    bool valid;\n};', '    RenderRegion bbox;\n    bool valid;\n    bool asterUsed = false;\n};')
        text = once(text, '#endif /* _TVG_SW_COMMON_H_ */', HELPERS + '\n#endif /* _TVG_SW_COMMON_H_ */')
    elif name == 'tvgSwRenderer.h':
        text = once(text, 'SwSurface* request(int channelSize, bool square);', 'SwSurface* request(int channelSize, bool square, const RenderRegion* region = nullptr);')
    elif name == 'tvgSwRenderer.cpp':
        start = text.index('SwSurface* SwRenderer::request(')
        end = text.index('RenderCompositor* SwRenderer::target(', start)
        text = text[:start] + REQUEST + '\n\n' + text[end:]
        text = once(text, 'RenderRegion::intersect(region, {{0, 0}, {int32_t(surface->w), int32_t(surface->h)}})', 'RenderRegion::intersect(region, asterSurfaceRegion(surface))')
        text = once(text, 'request(CHANNEL_SIZE(cs), (flags & CompositionFlag::PostProcessing))', 'request(CHANNEL_SIZE(cs), (flags & CompositionFlag::PostProcessing), &bbox)')
        text = once(text, 'request(sizeof(pixel_t), false)', 'request(sizeof(pixel_t), false, &bbox)')
        text = once(text, 'const RenderRegion& bbox, uint8_t opacity) {\n            if (bbox.invalid() || bbox.x() >= surface->w || bbox.y() >= surface->h) return true;',
                    'const RenderRegion& inputBox, uint8_t opacity) {\n            auto bbox = RenderRegion::intersect(inputBox, asterSurfaceRegion(surface));\n            if (bbox.invalid()) return true;')
        for kind in ('fill', 'stroke'):
            before = f'auto {kind} = [](SwShapeTask* task, SwSurface* surface, const RenderRegion& bbox) {{'
            after = f'auto {kind} = [](SwShapeTask* task, SwSurface* surface, const RenderRegion& inputBox) {{\n            auto bbox = RenderRegion::intersect(inputBox, asterSurfaceRegion(surface));\n            if (bbox.invalid()) return;'
            text = once(text, before, after)
        post_before = '    dirtyRegion.clear();\n    fulldraw = false;\n\n    return true;'
        post_after = '''    auto vp = viewport();
    bool fullViewport = surface && vp.min.x <= 0 && vp.min.y <= 0 &&
                        vp.max.x >= int32_t(surface->w) && vp.max.y >= int32_t(surface->h);
    ARRAY_FOREACH(p, compositors) {
        auto c = (*p)->compositor;
        if (fullViewport && c->valid && !c->asterUsed && c->asterCapacity > 0) {
            tvg::free(c->image.data);
            c->image.data = nullptr;
            c->asterCapacity = 0;
        }
        c->asterUsed = false;
    }
    dirtyRegion.clear();
    fulldraw = false;

    return true;'''
        text = once(text, post_before, post_after)
    elif name == 'tvgScene.h':
        # Offscreen children return invalid {{0,0},{0,0}} regions. Merging them
        # unconditionally dragged pRegion.min to (0,0), expanding right/bottom
        # clipped groups to full-screen intermediates.
        text = once(text,
            '        for (auto paint : paints) {\n            auto region = paint->pImpl->bounds();\n            if (region.min.x < pRegion.min.x) pRegion.min.x = region.min.x;',
            '        for (auto paint : paints) {\n            auto region = paint->pImpl->bounds();\n            if (region.invalid()) continue;\n            if (region.min.x < pRegion.min.x) pRegion.min.x = region.min.x;')
        text = once(text,
            '        vport = RenderRegion::intersect(vport, pRegion);\n        return vport;',
            '        if (pRegion.invalid()) { vport = {}; return vport; }\n        vport = RenderRegion::intersect(vport, pRegion);\n        return vport;')
        text = once(text,
            '        if (!incomposite && impl.cmpFlag) {\n            cmp = renderer->target(bounds(), renderer->colorSpace(), impl.cmpFlag);\n            renderer->beginComposite(cmp, MaskMethod::None, opacity);\n        }',
            '        if (!incomposite && impl.cmpFlag) {\n            cmp = renderer->target(bounds(), renderer->colorSpace(), impl.cmpFlag);\n            if (!cmp) return true;\n            renderer->beginComposite(cmp, MaskMethod::None, opacity);\n        }')
    elif name == 'tvgPaint.cpp':
        before = 'if (MASK_REGION_MERGING(mData->method)) region.add(PAINT(mData->target)->bounds());'
        text = once(text, before, before + '\n            else if (mData->method == MaskMethod::Alpha || mData->method == MaskMethod::Luma) region.intersect(PAINT(mData->target)->bounds());')
        # When the mask intersection lies outside the active compositor surface,
        # target() returns nullptr; do not fall through and draw unmasked content.
        text = once(text,
            '        cmp = renderer->target(region, MASK_TO_COLORSPACE(renderer, maskData->method), CompositionFlag::Masking);\n        if (renderer->beginComposite(cmp, MaskMethod::None, 255)) {',
            '        cmp = renderer->target(region, MASK_TO_COLORSPACE(renderer, maskData->method), CompositionFlag::Masking);\n        if (!cmp) return true;\n        if (renderer->beginComposite(cmp, MaskMethod::None, 255)) {')
    elif name in ('tvgSwRaster.cpp', 'tvgSwRasterC.h', 'tvgSwRasterNeon.h', 'tvgSwRasterAvx.h', 'tvgSwRasterTexmap.h'):
        # More specific mask patterns must precede the general surface pattern.
        text = re.sub(r'((?:ctx\.)?surface->compositor|compositor)->image\.buf8', r'asterMask8(\1->image)', text)
        text = re.sub(r'((?:ctx\.)?surface)->buf(32|8)', r'asterPixels\2(\1)', text)
        if name == 'tvgSwRasterTexmap.h':
            # Edge setup already performs the fractional scanline prestep.
            # Clipping must skip whole scanlines, not add that fraction twice;
            # floor also makes negative coordinates translation invariant.
            text = once(text, 'int yi[3] = {(int)y[0], (int)y[1], (int)y[2]};',
                'int yi[3] = {int(floorf(y[0])), int(floorf(y[1])), int(floorf(y[2]))};')
            for i in (0, 1):
                before = f'off_y = y[{i}] < ctx.bbox.min.y ? (ctx.bbox.min.y - y[{i}]) : 0;'
                assert text.count(before) == 2
                text = text.replace(before, f'off_y = yi[{i}] < ctx.bbox.min.y ? (ctx.bbox.min.y - yi[{i}]) : 0;')
        if name == 'tvgSwRaster.cpp':
            text = text.replace('cbuffer += surface->stride * csize;', 'cbuffer += surface->compositor->image.stride * csize;')
            # The mask and destination may now have different strides.
            before = 'fillMethod()(fill, cbuffer, bbox.min.y + y, bbox.min.x, bbox.w(), maskOp, 255);\n        cbuffer += surface->stride;'
            text = once(text, before, before.replace('cbuffer += surface->stride;', 'cbuffer += cstride;'))
            text = text.replace('rasterPixel32(asterPixels32(surface), val, surface->stride * y, w * h);',
                                'rasterPixel32(asterPixels32(surface), val, surface->stride * y + x, w * h);')
            text = text.replace('rasterGrayscale8(asterPixels8(surface), 0x00, surface->stride * y, w * h);',
                                'rasterGrayscale8(asterPixels8(surface), 0x00, surface->stride * y + x, w * h);')
            start = text.index('/* Rle Gradient')
            end = text.index('void rasterPixel32(', start)
            section = text[start:end]
            section = section.replace('const SwRle* rle, const SwFill* fill', 'const SwRle* rle, const RenderRegion& bbox, const SwFill* fill')
            section = section.replace('    auto span = rle->data();\n', '')
            section = section.replace('for (uint32_t i = 0; i < rle->size(); ++i, ++span) {', 'for (const auto& clipped : AsterSwSpans{rle, bbox}) {\n        auto span = &clipped;')
            section = section.replace('(surface, rle, fill', '(surface, rle, bbox, fill')
            text = text[:start] + section + text[end:]
            text = re.sub(r'(_rasterGradientRle<[^>]+>\(surface, shape->(?:rle|strokeRle)),', r'\1, bbox,', text)
            before = 'ARRAY_FOREACH(span, image.rle->spans) {'
            assert text.count(before) == 4
            text = text.replace(before, 'for (const auto& clipped : AsterSwSpans{image.rle, bbox}) {\n        auto span = &clipped;')
    return text
