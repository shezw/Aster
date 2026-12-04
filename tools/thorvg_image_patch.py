# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Pixel-center sampling for the pinned CPU renderer (runtime only)."""

def affine_rle(source):
    """Specialize ThorVG's RLE image loops at their coordinate input only."""
    start = source.index("static bool _rasterScaledMattedRleImage(")
    end = source.index("template<bool Rle>", start)
    kernels = source[start:end].replace("_rasterScaled", "_rasterAffine")
    kernels = kernels.replace("auto scaleMethod = _scaleMethod(image);",
        "auto scaleMethod = image.filter == FilterMethod::Nearest ? _interpNoScaler : _interpUpScaler;")
    kernels = kernels.replace("auto sampleSize = _sampleSize(image.scale);", "int32_t sampleSize = 0;")
    kernels = kernels.replace("SCALED_IMAGE_RANGE_Y(span->y)", "const float centerY = span->y + .5f;")
    kernels = kernels.replace("SCALED_IMAGE_RANGE_X", """const float centerX = x + .5f;
                const auto sx = std::max(0.f, std::min(float(image.w-1),
                    centerX * itransform->e11 + centerY * itransform->e12 + itransform->e13 - .5f));
                const auto sy = std::max(0.f, std::min(float(image.h-1),
                    centerX * itransform->e21 + centerY * itransform->e22 + itransform->e23 - .5f));""")
    # For a simultaneous blend and matte use the native RLE blend loop with
    # the same mask accessor as the native matted loop.
    start = kernels.index("static bool _rasterAffineBlendingRleImage(")
    end = kernels.index("static bool _rasterAffineRleImage(", start)
    blend = kernels[start:end]
    blend = blend.replace("if (alpha == 255) {", "if (alpha == 255 && !_compositing(surface)) {")
    blend = blend.replace("MULTIPLY(alpha, A(src))", """MULTIPLY(_compositing(surface) ?
                    MULTIPLY(alpha, surface->alpha(surface->compositor->method)(
                        &asterMask8(surface->compositor->image)[(span->y*surface->compositor->image.stride+x)*surface->compositor->image.channelSize])) :
                    alpha, A(src))""")
    kernels = kernels[:start] + blend + kernels[end:]
    return kernels + """
bool rasterAffineRleImage(SwSurface* surface, const SwImage& image, const Matrix& transform, const RenderRegion& bbox, uint8_t opacity)
{
    Matrix inverseMatrix;
    if (!inverse(&transform, &inverseMatrix)) return true;
    if (_compositing(surface) && !_matting(surface)) return false;
    if (_blending(surface)) return _rasterAffineBlendingRleImage(surface, image, &inverseMatrix, bbox, opacity);
    if (_compositing(surface)) return _rasterAffineMattedRleImage(surface, image, &inverseMatrix, bbox, opacity);
    return _rasterAffineRleImage(surface, image, &inverseMatrix, bbox, opacity);
}
"""


def patch_image(name, text, replace_once):
    if name == 'tvgSwRaster.cpp':
        # The scale loop already subtracts half a source pixel. Nearest must
        # round these center coordinates, not truncate towards the preceding
        # pixel. Its range checks ensure sx/sy + .5 are inside the source.
        text = replace_once(text,
            'return img[uint32_t(sx) + uint32_t(sy) * stride];',
            'return img[uint32_t(sx + 0.5f) + uint32_t(sy + 0.5f) * stride];')
        marker='bool rasterScaledImage(SwSurface* surface, const SwImage& image, const Matrix& transform, const RenderRegion& bbox, uint8_t opacity)'
        text = replace_once(text, marker, affine_rle(text)+'\n'+marker)
    elif name == 'tvgSwCommon.h':
        marker='bool rasterScaledRleImage(SwSurface* surface, const SwImage& image, const Matrix& transform, const RenderRegion& bbox, uint8_t opacity);'
        text = replace_once(text, marker, marker+'\nbool rasterAffineRleImage(SwSurface*, const SwImage&, const Matrix&, const RenderRegion&, uint8_t);')
    elif name == 'tvgSwRenderer.cpp':
        text = replace_once(text,
            'if (clips.count > 0) {\n                if (!imageGenRle(image, curBox, renderer->mpool, tid, false)) goto err;',
            'if (clips.count > 0 || (!image.direct && !image.scaled)) {\n                if (!imageGenRle(image, curBox, renderer->mpool, tid, !image.direct && !image.scaled)) goto err;')
        first=text.index('                    //create a intermediate buffer for rle clipping')
        end=text.index('\n                }',first)
        text=text[:first]+'                    return rasterAffineRleImage(surface, image, transform, bbox, opacity);'+text[end:]
    return text
