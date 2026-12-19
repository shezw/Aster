# Aster | A S T E R | 2026-11-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Prepare private runtime vendors. Never modifies the Playground source copies."""
import argparse
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tarfile
import urllib.request
import venv
from thorvg_radial_patch import patch_radial
from thorvg_region_patch import patch_region
from thorvg_image_patch import patch_image
from thorvg_raster_patch import patch_raster
from graphics_dash_patch import cairo_dash, thorvg_dash

ROOT = Path(__file__).resolve().parents[1]
TVG_COMMIT = "b004a778f53a5df61f06be45748761ae42c52dda"
TVG_SHA = "975920be9ca4539498358e9bc744d4df291ab7024421e9a48267e8b62c93102f"


def replace_once(text, before, after):
    if text.count(before) != 1:
        raise RuntimeError("Upstream patch precondition changed: " + before[:90])
    return text.replace(before, after)


def copy_fresh(source, destination):
    if destination.exists():
        shutil.rmtree(destination)
    shutil.copytree(source, destination)


def thorvg(build, radial_source):
    base = build / "deps"
    base.mkdir(parents=True, exist_ok=True)
    archive = base / "thorvg-1.1.2.tar.gz"
    if not archive.exists():
        partial = archive.with_suffix(".part")
        urllib.request.urlretrieve("https://codeload.github.com/thorvg/thorvg/tar.gz/" + TVG_COMMIT, partial)
        if hashlib.sha256(partial.read_bytes()).hexdigest() != TVG_SHA:
            raise RuntimeError("ThorVG checksum mismatch")
        partial.replace(archive)
    if hashlib.sha256(archive.read_bytes()).hexdigest() != TVG_SHA:
        raise RuntimeError("ThorVG checksum mismatch")
    source = base / ("thorvg-" + TVG_COMMIT)
    if not source.exists():
        with tarfile.open(archive) as package:
            for member in package.getmembers():
                target = (base / member.name).resolve()
                if base not in target.parents or not (member.isfile() or member.isdir()):
                    raise RuntimeError("Unsafe archive member")
            package.extractall(base)
    dest = base / "thorvg-aster"
    stamp = hashlib.sha256(Path(__file__).read_bytes() + (ROOT / "tools/thorvg_radial_patch.py").read_bytes() + (ROOT / "tools/thorvg_region_patch.py").read_bytes() + (ROOT / "tools/thorvg_image_patch.py").read_bytes() + (ROOT / "tools/graphics_dash_patch.py").read_bytes() + (ROOT / "tools/thorvg_raster_patch.py").read_bytes()).hexdigest()
    if (dest / ".aster-patch").exists() and (dest / ".aster-patch").read_text() == stamp:
        return
    copy_fresh(source, dest)
    radial = radial_source.read_text()
    helpers = radial[radial.index("static inline double\nfdot ("):radial.index("static uint32_t *", radial.index("static void\nradial_write_color ("))]
    (dest / "src/renderer/cpu_engine/pixman_radial.inc").write_text(radial[:radial.index("#ifdef HAVE_CONFIG_H")] + helpers)
    directories = ["src/common", "src/renderer", "src/renderer/cpu_engine", "src/loaders/raw", "src/bindings/capi", "inc"]
    counts = {"object_new": 0, "array_new": 0, "delete": 0, "array_delete": 0}
    for directory in directories:
        for path in (dest / directory).iterdir():
            if path.suffix not in (".h", ".cpp"):
                continue
            text = path.read_text()
            if path.name == "tvgInitializer.cpp":
                text = text[:text.index("void* operator new(std::size_t size)")]
                text += '\nextern "C" void aster_tvg_forget_initializer() { tvg::engineInit = 0; }\n'
            if path.name == "tvgCommon.h":
                text = replace_once(text, "void* operator new(std::size_t size);\nvoid operator delete(void* ptr) noexcept;", '#include "thorvg_alloc.hpp"')
            if path.name == "tvgInlist.h":
                text = text.replace("#include <cstdint>", '#include <cstdint>\n#include "thorvg_alloc.hpp"')
            if path.name == "thorvg.h":
                text = text.replace("#include <list>", '#include "thorvg_alloc.hpp"')
            # Transform code only; preserve upstream comments, literals and licenses.
            tokens = re.split(r'(/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\')', text, flags=re.S)
            for k in range(0, len(tokens), 2):
                code = re.sub(r"\bnoexcept\b", "", tokens[k])
                code = re.sub(r"\b(?:std::)?list\s*<", "aster_tvg_list<", code)
                code, n = re.subn(r"\bnew\s+([\w:]+(?:<[^;\n]+?>)?)\s*\[([^\]\n]+)\]", r"aster_tvg_array<\1>(\2)", code)
                counts["array_new"] += n
                code, n = re.subn(r"\bnew\s+(?=[A-Za-z_])", "new (AsterTvgAllocation{}) ", code)
                counts["object_new"] += n
                code, n = re.subn(r"\bdelete\[\]\s*(\([^;]*?\)|[\w.>\-]+)\s*;", r"aster_tvg_delete_array(\1);", code)
                counts["array_delete"] += n
                code, n = re.subn(r"\bdelete\s*\(([^;]*?)\)\s*;", r"aster_tvg_delete(\1);", code)
                counts["delete"] += n
                code, n = re.subn(r"\bdelete\s+([A-Za-z_][\w.>\-]*)\s*;", r"aster_tvg_delete(\1);", code)
                counts["delete"] += n
                tokens[k] = code
            text = "".join(tokens)
            if path.name == "tvgAllocator.h":
                text = text.replace("#include <cstddef>", '#include <cstddef>\n#include "thorvg_alloc.hpp"')
                text = replace_once(text, "std::malloc(size)", "aster_tvg_alloc(size)")
                text = replace_once(text, "return static_cast<T*>(std::calloc(nmem, size));", "auto p = aster_vendor_calloc(nmem, size);\n        if (!p) throw AsterTvgOutOfMemory{};\n        return static_cast<T*>(p);")
                text = replace_once(text, "return static_cast<T*>(std::realloc(ptr, size));", "auto p = aster_vendor_realloc(ptr, size);\n        if (!p && size) throw AsterTvgOutOfMemory{};\n        return static_cast<T*>(p);")
                text = replace_once(text, "std::free(ptr)", "aster_vendor_free(ptr)")
            if path.name == "tvgLock.h":
                # Route ThorVG Key/StrictKey locks through Aster's platform-delegated
                # vendor_lock when parallel_for is active, avoiding no-op races on
                # RenderDirtyRegion/SwMpool/RenderSurface and avoiding std::mutex on bare-metal.
                text = replace_once(text,
                    """#else //THORVG_THREAD_SUPPORT
    struct Key {};

    struct StrictKey : Key
    {
#ifdef __STDCPP_THREADS__
        std::mutex mtx;
#endif

        void lock()
        {
#ifdef __STDCPP_THREADS__
            mtx.lock();
#endif
        }

        void unlock()
        {
#ifdef __STDCPP_THREADS__
            mtx.unlock();
#endif
        }
    };

    struct ScopedLock
    {
        StrictKey* key = nullptr;

        ScopedLock(Key& k) {}

        ScopedLock(StrictKey& k)
        {
            k.lock();
            key = &k;
        }

        ~ScopedLock()
        {
            if (key) key->unlock();
        }
    };
#endif //THORVG_THREAD_SUPPORT""",
                    """#else //THORVG_THREAD_SUPPORT
    extern "C" {
        void* aster_vendor_lock_acquire(void);
        void  aster_vendor_lock_release(void* token);
    }

    struct Key {};

    struct StrictKey : Key
    {
        void* token = nullptr;

        void lock()
        {
            token = aster_vendor_lock_acquire();
        }

        void unlock()
        {
            void* t = token;
            token = nullptr;
            aster_vendor_lock_release(t);
        }
    };

    struct ScopedLock
    {
        void* token = nullptr;

        ScopedLock(Key&)
        {
            token = aster_vendor_lock_acquire();
        }

        ScopedLock(StrictKey&)
        {
            token = aster_vendor_lock_acquire();
        }

        ~ScopedLock()
        {
            aster_vendor_lock_release(token);
        }
    };
#endif //THORVG_THREAD_SUPPORT""")
            if path.name == "tvgTaskScheduler.h":
                text = replace_once(text,
                    "    virtual ~Task() = default;\n    void done() {}\n\nprotected:\n    virtual void run(unsigned tid) = 0;\n\nprivate:\n    friend struct TaskSchedulerImpl;",
                    "    virtual ~Task() = default;\n    void done();\n\nprotected:\n    virtual void run(unsigned tid) = 0;\n\nprivate:\n    bool pending = false;\n    friend struct TaskSchedulerImpl;\n    friend void aster_tvg_run_batch_slice(void*, uint32_t, uint32_t, uint32_t);")
            if path.name == "tvgTaskScheduler.cpp":
                text = replace_once(text,
                    '#include "tvgTaskScheduler.h"',
                    '#include "tvgTaskScheduler.h"\n#include "thorvg_alloc.hpp"\n#include <atomic>\nextern "C" void aster_parallel_for(Aster*, uint32_t, uint32_t, void (*)(void*, uint32_t, uint32_t, uint32_t), void*);')
                text = replace_once(text,
                    """struct TaskSchedulerImpl
{
    TaskSchedulerImpl(TVG_UNUSED uint32_t threadCnt) {}
    void request(Task* task) { task->run(0); }
    uint32_t threadCnt() { return 0; }
};""",
                    """struct AsterTvgBatchCtx {
    Task** tasks;
    Aster* owner;
    void* tag;
    uint32_t maxTid;
    std::atomic<int> errKind;
    std::atomic<int> rasterStatus;
};

void aster_tvg_run_batch_slice(void* user, uint32_t begin, uint32_t end, uint32_t workerId)
{
    auto* ctx = static_cast<AsterTvgBatchCtx*>(user);
    unsigned tid = workerId <= ctx->maxTid ? workerId : 0u;
    AsterVendorScope wscope = { ctx->owner, ctx->tag, false };
    AsterVendorScope* prev = nullptr;
    if (workerId > 0u) prev = aster_vendor_enter(&wscope);
    try {
        for (uint32_t i = begin; i < end; ++i) {
            if (ctx->errKind.load(std::memory_order_relaxed) != 0) break;
            ctx->tasks[i]->run(tid);
        }
    } catch (const AsterTvgOutOfMemory&) {
        ctx->errKind.store(1, std::memory_order_relaxed);
    } catch (const std::bad_alloc&) {
        ctx->errKind.store(1, std::memory_order_relaxed);
    } catch (const AsterTvgRasterError& e) {
        ctx->rasterStatus.store(static_cast<int>(e.status), std::memory_order_relaxed);
        ctx->errKind.store(2, std::memory_order_relaxed);
    } catch (...) {
        ctx->errKind.store(3, std::memory_order_relaxed);
    }
    if (workerId > 0u) {
        aster_vendor_leave(prev);
        if (wscope.failed) ctx->errKind.store(1, std::memory_order_relaxed);
    }
}

extern "C" void aster_tvg_batch_trampoline(void* user, uint32_t begin, uint32_t end, uint32_t workerId)
{
    aster_tvg_run_batch_slice(user, begin, end, workerId);
}

struct TaskSchedulerImpl
{
    static constexpr uint32_t MAX_BATCH = 128;
    Task* batch[MAX_BATCH];
    uint32_t batchCnt = 0;
    uint32_t threads = 0;
    bool flushing = false;
    Aster* owner = nullptr;
    void* tag = nullptr;
    uint32_t workers = 1;

    TaskSchedulerImpl(uint32_t threadCnt) : threads(threadCnt) {}

    void setParallel(Aster* o, void* t, uint32_t w)
    {
        owner = o;
        tag = t;
        uint32_t cap = threads + 1u;
        if (w > cap) w = cap;
        if (w < 1u) w = 1u;
        workers = w;
    }

    void discardPending()
    {
        for (uint32_t i = 0; i < batchCnt; ++i) batch[i]->pending = false;
        batchCnt = 0;
        flushing = false;
    }

    void flush()
    {
        if (batchCnt == 0u || flushing) return;
        Task* local[MAX_BATCH];
        uint32_t count = batchCnt;
        for (uint32_t i = 0; i < count; ++i) {
            local[i] = batch[i];
            local[i]->pending = false;
        }
        batchCnt = 0u;
        flushing = true;
        if (count == 1u || workers <= 1u || !owner) {
            try {
                for (uint32_t i = 0; i < count; ++i) local[i]->run(0u);
            } catch (...) {
                flushing = false;
                throw;
            }
            flushing = false;
            return;
        }
        AsterTvgBatchCtx ctx{local, owner, tag, threads, {0}, {0}};
        aster_parallel_for(owner, count, 1u, aster_tvg_batch_trampoline, &ctx);
        flushing = false;
        int err = ctx.errKind.load(std::memory_order_relaxed);
        if (err == 1) throw AsterTvgOutOfMemory{};
        if (err == 2) throw AsterTvgRasterError{static_cast<AsterStatus>(ctx.rasterStatus.load(std::memory_order_relaxed))};
        if (err != 0) throw AsterTvgRasterError{ASTER_INVALID};
    }

    void request(Task* task)
    {
        if (workers <= 1u || !owner || flushing) {
            task->run(0u);
            return;
        }
        if (batchCnt >= MAX_BATCH) flush();
        task->pending = true;
        batch[batchCnt++] = task;
    }

    uint32_t threadCnt() { return threads; }
};""")
                text += '''
#ifndef THORVG_THREAD_SUPPORT
void Task::done()
{
    if (!pending) return;
    if (_inst) _inst->flush();
}
#endif
extern "C" void aster_tvg_set_parallel(void* owner, void* tag, uint32_t workers)
{
#ifndef THORVG_THREAD_SUPPORT
    if (_inst) _inst->setParallel(static_cast<Aster*>(owner), tag, workers);
#else
    (void)owner; (void)tag; (void)workers;
#endif
}
extern "C" void aster_tvg_flush_tasks()
{
#ifndef THORVG_THREAD_SUPPORT
    if (_inst) _inst->flush();
#endif
}
extern "C" void aster_tvg_discard_tasks()
{
#ifndef THORVG_THREAD_SUPPORT
    if (_inst) _inst->discardPending();
#endif
}
extern "C" Aster* aster_tvg_parallel_owner(uint32_t* out_workers)
{
#ifndef THORVG_THREAD_SUPPORT
    if (_inst && _inst->owner && _inst->workers > 1u && !_inst->flushing) {
        if (out_workers) *out_workers = _inst->workers;
        return _inst->owner;
    }
#endif
    if (out_workers) *out_workers = 1u;
    return nullptr;
}
extern "C" void aster_tvg_forget_scheduler() { _inst = nullptr; _tid = {}; }
'''
            if path.name == "tvgPicture.h":
                # Upstream PictureImpl::load frees the previous loader without
                # clearing bitmap, leaving a dangling pointer to freed surface.
                text = replace_once(text,
                    "        } else if (this->loader) {\n            LoaderMgr::retrieve(this->loader);\n        }",
                    "        } else if (this->loader) {\n            LoaderMgr::retrieve(this->loader);\n            bitmap = nullptr;\n        }")
            if path.name == "tvgLoaderMgr.cpp":
                text += '\nextern "C" void aster_tvg_forget_loaders() { _activeLoaders.head = _activeLoaders.tail = nullptr; _activeLoaders.count = 0; }\n'
            if path.name == "tvgSwMemPool.cpp":
                text += '\nextern "C" void aster_tvg_forget_pool() { _pool = nullptr; _pools.data = nullptr; _pools.count = _pools.reserved = 0; _threads = 0; }\n'
            if path.name == "tvgSwImage.cpp":
                # Upstream's pure-translation fast path rounds offsets even
                # when bilinear filtering was requested. Keep it for integral
                # offsets; fractional glyph/image positions need interpolation.
                before = "image.direct = tvg::equal(transform.e11, 1.0f) && tvg::equal(transform.e22, 1.0f) && tvg::zero(transform.e12) && tvg::zero(transform.e21);"
                after = before[:-1] + " && transform.e13 == nearbyint(transform.e13) && transform.e23 == nearbyint(transform.e23);"
                text = replace_once(text, before, after)
            if path.name == "tvgSwRaster.cpp":
                # Destination pixel centers map through the inverse transform;
                # source pixel centers are at integer sample coordinates.
                for axis, coordinate, diagonal in (("13", "x", "11"), ("23", "y", "22")):
                    before = "(" + coordinate + ") * itransform->e" + diagonal + " + itransform->e" + axis + " - 0.49f;"
                    after = "(" + coordinate + " + 0.5f) * itransform->e" + diagonal + " + itransform->e" + axis + " - 0.5f;"
                    text = replace_once(text, before, after)
            if path.name == "tvgSwRasterTexmap.h":
                # This scan converter presteps to integer+1. Shift destination
                # geometry by half a pixel and source UV by minus half a pixel,
                # making affine sampling use the same pixel centers as scaling.
                text = replace_once(text, "vertices[i].pt *= transform;",
                    "vertices[i].pt *= transform;\n        vertices[i].pt.x += 0.5f; vertices[i].pt.y += 0.5f;\n        vertices[i].uv.x -= 0.5f; vertices[i].uv.y -= 0.5f;")
                # A rejected texel still consumes a destination pixel. Otherwise
                # the remaining scanline repeatedly samples the same bad UV.
                before = "if ((uint32_t)uu >= ctx.image.w || (uint32_t)vv >= ctx.image.h) continue;"
                assert text.count(before) == 3
                common = "u += _dudx; v += _dvdx; ++buf;"
                text = text.replace(before, "if ((uint32_t)uu >= ctx.image.w || (uint32_t)vv >= ctx.image.h) { " + common + " continue; }", 1)
                text = text.replace(before, "if ((uint32_t)uu >= ctx.image.w || (uint32_t)vv >= ctx.image.h) { " + common + " if (matting) cmp += csize; continue; }", 1)
                text = text.replace(before, "if ((uint32_t)uu >= ctx.image.w || (uint32_t)vv >= ctx.image.h) { " + common + " continue; }", 1)
            if path.name == "tvgSwRenderer.cpp":
                text = replace_once(text,
                    """    if (task) task->done();
    else {
        task = new (AsterTvgAllocation{}) SwImageTask;
        task->source = surface;
    }""",
                    """    if (task) task->done();
    else {
        task = new (AsterTvgAllocation{}) SwImageTask;
    }
    task->source = surface;""")
                text += '\nextern "C" void aster_tvg_forget_renderer() { _rendererCnt = -1; }\n'
            if path.name == "tvgSwFill.cpp":
                text = patch_radial(text, replace_once)
            if path.name == "tvgSwRle.cpp":
                # Reserve at most one span per visible scanline initially. Detailed
                # outlines grow through Array::push and retain capacity across frames.
                text = replace_once(text, "rw.rle->spans.reserve(256);",
                                    "rw.rle->spans.reserve(std::min<uint32_t>(256, bbox.h()));")
                text = replace_once(text, "rle->spans.next() = {x, y,  aCount + xOver, (uint8_t)coverage};",
                                    "rle->spans.push(SwSpan{x, y, aCount + xOver, (uint8_t)coverage});")
            if path.name == "tvgInitializer.cpp":
                text = replace_once(text, '"%d%02d%02d", majorVal, minorVal, microVal',
                                    '"%u%02u%02u", unsigned(majorVal), unsigned(minorVal), unsigned(microVal)')
            text = patch_region(path.name, text, replace_once)
            text = patch_image(path.name, text, replace_once)
            text = patch_raster(path.name, text, replace_once)
            text = thorvg_dash(path.name, text, replace_once)
            if path.name == "tvgSwRaster.cpp":
                text = replace_once(text, '#include "tvgSwCommon.h"', '''#include "tvgSwCommon.h"
#include <atomic>
struct Aster;
extern "C" Aster* aster_tvg_parallel_owner(uint32_t* out_workers);
extern "C" void aster_parallel_for(Aster*, uint32_t, uint32_t, void (*)(void*, uint32_t, uint32_t, uint32_t), void*);

template<typename Fn>
static bool _asterParallelBands(const RenderRegion& bbox, uint32_t min_h, uint64_t min_area, Fn&& fn)
{
    uint32_t w = bbox.w(), h = bbox.h();
    uint32_t workers = 1;
    Aster* owner = aster_tvg_parallel_owner(&workers);
    if (!owner || workers <= 1u || h < min_h || (uint64_t)w * (uint64_t)h < min_area) {
        return fn(bbox);
    }
    struct BandCtx { const RenderRegion& bbox; Fn& fn; std::atomic<bool> ok; };
    BandCtx ctx{bbox, fn, {true}};
    aster_parallel_for(owner, h, 16u, [](void* u, uint32_t begin, uint32_t end, uint32_t) {
        auto* c = static_cast<BandCtx*>(u);
        RenderRegion sub = c->bbox;
        sub.min.y = c->bbox.min.y + static_cast<int32_t>(begin);
        sub.max.y = c->bbox.min.y + static_cast<int32_t>(end);
        if (!c->fn(sub)) c->ok.store(false, std::memory_order_relaxed);
    }, &ctx);
    return ctx.ok.load(std::memory_order_relaxed);
}''')
                text = replace_once(text,
                    """bool rasterClear(SwSurface* surface, uint32_t x, uint32_t y, uint32_t w, uint32_t h)
{
    if (!surface || !asterPixels32(surface) || surface->stride == 0 || surface->w == 0 || surface->h == 0) return false;""",
                    """bool rasterClear(SwSurface* surface, uint32_t x, uint32_t y, uint32_t w, uint32_t h)
{
    if (!surface || !asterPixels32(surface) || surface->stride == 0 || surface->w == 0 || surface->h == 0) return false;
    if (h >= 32u && (uint64_t)w * (uint64_t)h >= 8192u) {
        uint32_t workers = 1;
        if (Aster* owner = aster_tvg_parallel_owner(&workers)) {
            if (workers > 1u) {
                struct ClrCtx { SwSurface* surface; uint32_t x, y, w; };
                ClrCtx ctx{surface, x, y, w};
                aster_parallel_for(owner, h, 16u, [](void* u, uint32_t begin, uint32_t end, uint32_t) {
                    auto* c = static_cast<ClrCtx*>(u);
                    uint32_t rows = end - begin;
                    uint32_t y0 = c->y + begin;
                    if (c->surface->channelSize == sizeof(uint32_t)) {
                        if (c->w == c->surface->stride) rasterPixel32(asterPixels32(c->surface), 0u, c->surface->stride * y0 + c->x, c->w * rows);
                        else for (uint32_t i = 0; i < rows; ++i) rasterPixel32(asterPixels32(c->surface), 0u, c->surface->stride * (y0 + i) + c->x, c->w);
                    } else if (c->surface->channelSize == sizeof(uint8_t)) {
                        if (c->w == c->surface->stride) rasterGrayscale8(asterPixels8(c->surface), 0x00, c->surface->stride * y0 + c->x, c->w * rows);
                        else for (uint32_t i = 0; i < rows; ++i) rasterGrayscale8(asterPixels8(c->surface), 0x00, c->surface->stride * (y0 + i) + c->x, c->w);
                    }
                }, &ctx);
                return true;
            }
        }
    }""")
                text = replace_once(text,
                    """bool rasterAffineRleImage(SwSurface* surface, const SwImage& image, const Matrix& transform, const RenderRegion& bbox, uint8_t opacity)
{
    Matrix inverseMatrix;
    if (!inverse(&transform, &inverseMatrix)) return true;
    if (_compositing(surface) && !_matting(surface)) return false;
    if (_blending(surface)) return _rasterAffineBlendingRleImage(surface, image, &inverseMatrix, bbox, opacity);
    if (_compositing(surface)) return _rasterAffineMattedRleImage(surface, image, &inverseMatrix, bbox, opacity);
    return _rasterAffineRleImage(surface, image, &inverseMatrix, bbox, opacity);
}

bool rasterScaledImage(SwSurface* surface, const SwImage& image, const Matrix& transform, const RenderRegion& bbox, uint8_t opacity)
{
    return _rasterScaledImageDispatch<false>(surface, image, transform, bbox, opacity);
}

bool rasterScaledRleImage(SwSurface* surface, const SwImage& image, const Matrix& transform, const RenderRegion& bbox, uint8_t opacity)
{
    return _rasterScaledImageDispatch<true>(surface, image, transform, bbox, opacity);
}

bool rasterDirectImage(SwSurface* surface, const SwImage& image, const RenderRegion& bbox, uint8_t opacity)
{
    //calculate an actual drawing image size
    auto w = std::min(bbox.max.x - bbox.min.x, int32_t(image.w) - (bbox.min.x + image.ox));
    auto h = std::min(bbox.max.y - bbox.min.y, int32_t(image.h) - (bbox.min.y + image.oy));

    if (_compositing(surface)) {
        if (_matting(surface)) {
            if (_blending(surface)) return _rasterDirectMattedBlendingImage(surface, image, surface->compositor, bbox, w, h, opacity);
            return _rasterDirectMattedImage(surface, image, bbox, w, h, opacity);
        }
        return _rasterDirectMaskedImage(surface, image, bbox, w, h, opacity);
    }
    if (_blending(surface)) return _rasterDirectBlendingImage(surface, image, bbox, w, h, opacity);
    return _rasterDirectImage(surface, image, bbox, w, h, opacity);
}

bool rasterDirectRleImage(SwSurface* surface, const SwImage& image, const RenderRegion& bbox, uint8_t opacity)
{
    if (surface->channelSize == sizeof(uint8_t)) {
        TVGERR("SW_ENGINE", "Not supported grayscale rle image!");
        return false;
    }

    if (_compositing(surface)) {
        if (_matting(surface)) return _rasterDirectMattedRleImage(surface, image, bbox, opacity);
        return _rasterDirectMaskedRleImage(surface, image, bbox, opacity);
    }
    if (_blending(surface)) return _rasterDirectBlendingRleImage(surface, image, bbox, opacity);
    return _rasterDirectRleImage(surface, image, bbox, opacity);
}""",
                    """bool rasterAffineRleImage(SwSurface* surface, const SwImage& image, const Matrix& transform, const RenderRegion& bbox, uint8_t opacity)
{
    Matrix inverseMatrix;
    if (!inverse(&transform, &inverseMatrix)) return true;
    if (_compositing(surface) && !_matting(surface)) return false;
    return _asterParallelBands(bbox, 32u, 8192u, [&](const RenderRegion& sub) {
        if (_blending(surface)) return _rasterAffineBlendingRleImage(surface, image, &inverseMatrix, sub, opacity);
        if (_compositing(surface)) return _rasterAffineMattedRleImage(surface, image, &inverseMatrix, sub, opacity);
        return _rasterAffineRleImage(surface, image, &inverseMatrix, sub, opacity);
    });
}

bool rasterScaledImage(SwSurface* surface, const SwImage& image, const Matrix& transform, const RenderRegion& bbox, uint8_t opacity)
{
    return _asterParallelBands(bbox, 32u, 8192u, [&](const RenderRegion& sub) {
        return _rasterScaledImageDispatch<false>(surface, image, transform, sub, opacity);
    });
}

bool rasterScaledRleImage(SwSurface* surface, const SwImage& image, const Matrix& transform, const RenderRegion& bbox, uint8_t opacity)
{
    return _asterParallelBands(bbox, 32u, 8192u, [&](const RenderRegion& sub) {
        return _rasterScaledImageDispatch<true>(surface, image, transform, sub, opacity);
    });
}

bool rasterDirectImage(SwSurface* surface, const SwImage& image, const RenderRegion& bbox, uint8_t opacity)
{
    //calculate an actual drawing image size
    auto w = std::min(bbox.max.x - bbox.min.x, int32_t(image.w) - (bbox.min.x + image.ox));
    auto h = std::min(bbox.max.y - bbox.min.y, int32_t(image.h) - (bbox.min.y + image.oy));
    if (w <= 0 || h <= 0) return true;
    RenderRegion eff{{bbox.min.x, bbox.min.y}, {bbox.min.x + w, bbox.min.y + h}};
    return _asterParallelBands(eff, 32u, 8192u, [&](const RenderRegion& sub) {
        int32_t sh = sub.max.y - sub.min.y;
        if (_compositing(surface)) {
            if (_matting(surface)) {
                if (_blending(surface)) return _rasterDirectMattedBlendingImage(surface, image, surface->compositor, sub, w, sh, opacity);
                return _rasterDirectMattedImage(surface, image, sub, w, sh, opacity);
            }
            return _rasterDirectMaskedImage(surface, image, sub, w, sh, opacity);
        }
        if (_blending(surface)) return _rasterDirectBlendingImage(surface, image, sub, w, sh, opacity);
        return _rasterDirectImage(surface, image, sub, w, sh, opacity);
    });
}

bool rasterDirectRleImage(SwSurface* surface, const SwImage& image, const RenderRegion& bbox, uint8_t opacity)
{
    if (surface->channelSize == sizeof(uint8_t)) {
        TVGERR("SW_ENGINE", "Not supported grayscale rle image!");
        return false;
    }
    return _asterParallelBands(bbox, 32u, 8192u, [&](const RenderRegion& sub) {
        if (_compositing(surface)) {
            if (_matting(surface)) return _rasterDirectMattedRleImage(surface, image, sub, opacity);
            return _rasterDirectMaskedRleImage(surface, image, sub, opacity);
        }
        if (_blending(surface)) return _rasterDirectBlendingRleImage(surface, image, sub, opacity);
        return _rasterDirectRleImage(surface, image, sub, opacity);
    });
}""")
                text = replace_once(text,
                    """    auto type = fdata->type();
    if (shape->fastTrack) {
        if (type == Type::LinearGradient) return _rasterGradientRect<FillLinear>(surface, bbox, shape->fill);
        else if (type == Type::RadialGradient) return _rasterGradientRect<FillRadial>(surface, bbox, shape->fill);
    } else if (shape->rle && shape->rle->valid()) {
        if (type == Type::LinearGradient) return _rasterGradientRle<FillLinear>(surface, shape->rle, bbox, shape->fill);
        else if (type == Type::RadialGradient) return _rasterGradientRle<FillRadial>(surface, shape->rle, bbox, shape->fill);
    } return false;
}

bool rasterGradientStroke(SwSurface* surface, SwShape* shape, const RenderRegion& bbox, const Fill* fdata, uint8_t opacity)
{
    if (!shape->stroke || !shape->stroke->fill || !shape->strokeRle || shape->strokeRle->invalid()) return false;

    if (auto color = fillFetchSolid(shape->stroke->fill, fdata)) {
        RenderColor c = {color->r, color->g, color->b, color->a};
        c.a = MULTIPLY(c.a, opacity);
        return c.a > 0 ? rasterStroke(surface, shape, bbox, c) : true;
    }

    auto type = fdata->type();
    if (type == Type::LinearGradient) return _rasterGradientRle<FillLinear>(surface, shape->strokeRle, bbox, shape->stroke->fill);
    else if (type == Type::RadialGradient) return _rasterGradientRle<FillRadial>(surface, shape->strokeRle, bbox, shape->stroke->fill);
    return false;
}

bool rasterShape(SwSurface* surface, SwShape* shape, const RenderRegion& bbox, RenderColor& c)
{
    if (c.a < 255) {
        c.r = MULTIPLY(c.r, c.a);
        c.g = MULTIPLY(c.g, c.a);
        c.b = MULTIPLY(c.b, c.a);
    }
    if (shape->fastTrack) return _rasterRect(surface, bbox, c);
    else return _rasterRle(surface, shape->rle, bbox, c);
}

bool rasterStroke(SwSurface* surface, SwShape* shape, const RenderRegion& bbox, RenderColor& c)
{
    if (c.a < 255) {
        c.r = MULTIPLY(c.r, c.a);
        c.g = MULTIPLY(c.g, c.a);
        c.b = MULTIPLY(c.b, c.a);
    }

    return _rasterRle(surface, shape->strokeRle, bbox, c);
}""",
                    """    auto type = fdata->type();
    if (shape->fastTrack) {
        if (type == Type::LinearGradient) return _asterParallelBands(bbox, 32u, 8192u, [&](const RenderRegion& sub) { return _rasterGradientRect<FillLinear>(surface, sub, shape->fill); });
        else if (type == Type::RadialGradient) return _asterParallelBands(bbox, 32u, 8192u, [&](const RenderRegion& sub) { return _rasterGradientRect<FillRadial>(surface, sub, shape->fill); });
    } else if (shape->rle && shape->rle->valid()) {
        if (type == Type::LinearGradient) return _asterParallelBands(bbox, 32u, 8192u, [&](const RenderRegion& sub) { return _rasterGradientRle<FillLinear>(surface, shape->rle, sub, shape->fill); });
        else if (type == Type::RadialGradient) return _asterParallelBands(bbox, 32u, 8192u, [&](const RenderRegion& sub) { return _rasterGradientRle<FillRadial>(surface, shape->rle, sub, shape->fill); });
    } return false;
}

bool rasterGradientStroke(SwSurface* surface, SwShape* shape, const RenderRegion& bbox, const Fill* fdata, uint8_t opacity)
{
    if (!shape->stroke || !shape->stroke->fill || !shape->strokeRle || shape->strokeRle->invalid()) return false;

    if (auto color = fillFetchSolid(shape->stroke->fill, fdata)) {
        RenderColor c = {color->r, color->g, color->b, color->a};
        c.a = MULTIPLY(c.a, opacity);
        return c.a > 0 ? rasterStroke(surface, shape, bbox, c) : true;
    }

    auto type = fdata->type();
    if (type == Type::LinearGradient) return _asterParallelBands(bbox, 32u, 8192u, [&](const RenderRegion& sub) { return _rasterGradientRle<FillLinear>(surface, shape->strokeRle, sub, shape->stroke->fill); });
    else if (type == Type::RadialGradient) return _asterParallelBands(bbox, 32u, 8192u, [&](const RenderRegion& sub) { return _rasterGradientRle<FillRadial>(surface, shape->strokeRle, sub, shape->stroke->fill); });
    return false;
}

bool rasterShape(SwSurface* surface, SwShape* shape, const RenderRegion& bbox, RenderColor& c)
{
    if (c.a < 255) {
        c.r = MULTIPLY(c.r, c.a);
        c.g = MULTIPLY(c.g, c.a);
        c.b = MULTIPLY(c.b, c.a);
    }
    RenderColor premul = c;
    if (shape->fastTrack) return _asterParallelBands(bbox, 32u, 8192u, [&](const RenderRegion& sub) { return _rasterRect(surface, sub, premul); });
    else return _asterParallelBands(bbox, 32u, 8192u, [&](const RenderRegion& sub) { return _rasterRle(surface, shape->rle, sub, premul); });
}

bool rasterStroke(SwSurface* surface, SwShape* shape, const RenderRegion& bbox, RenderColor& c)
{
    if (c.a < 255) {
        c.r = MULTIPLY(c.r, c.a);
        c.g = MULTIPLY(c.g, c.a);
        c.b = MULTIPLY(c.b, c.a);
    }
    RenderColor premul = c;
    return _asterParallelBands(bbox, 32u, 8192u, [&](const RenderRegion& sub) { return _rasterRle(surface, shape->strokeRle, sub, premul); });
}""")
            path.write_text(text)
    (dest / ".aster-patch").write_text(stamp)
    (dest / "aster-patch.json").write_text(json.dumps({"commit": TVG_COMMIT, "sha256": TVG_SHA,
        "patch_script_sha256": stamp, "rewrites": counts,
        "scope": "CPU/raw only; fractional translation and affine images sample pixel centers; no global new/delete replacement; exceptions caught inside adapter; entire private allocation domain discarded after OOM"}, indent=2) + "\n")


def patch_pixman(pixman):
    # Pixman packs the clamped alpha into the high byte. Shift unsigned
    # to preserve its bit pattern without overflowing C's signed int.
    for file in ["pixman-fast-path.c", "pixman-bits-image.c"]:
        source = pixman / file
        text = replace_once(source.read_text(), "(satot << 24)", "((uint32_t)satot << 24)")
        for axis in ("x", "y"):
            coordinate = "v" + axis if file == "pixman-fast-path.c" else axis
            shift = axis + "_phase_shift"
            text = replace_once(text, f"(({coordinate} >> {shift}) << {shift})",
                                f"({coordinate} & ~((1 << {shift}) - 1))")
        source.write_text(text)
    p = pixman / "pixman.c"
    text = p.read_text()
    start, end = text.index("#ifdef TOOLCHAIN_SUPPORTS_ATTRIBUTE_CONSTRUCTOR"), text.index("typedef struct operator_info_t")
    text = text[:start] + '''/* Aster: explicit lifetime, inside the instance allocator scope. */
TLS pixman_implementation_t *aster_pixman_override;
extern void aster_pixman_clear_cache(void);
void *aster_pixman_create_dispatch(void) { return _pixman_choose_implementation(); }
void *aster_pixman_use_dispatch(void *p) {
    void *previous = aster_pixman_override;
    if (p != previous) { aster_pixman_clear_cache(); aster_pixman_override = p; }
    return previous;
}
void aster_pixman_free_dispatch(void *p) {
    pixman_implementation_t *imp = p;
    while (imp) { pixman_implementation_t *next = imp->fallback; free(imp); imp = next; }
}
int aster_pixman_init(void) {
    global_implementation = _pixman_choose_implementation();
    return global_implementation != NULL;
}
void aster_pixman_term(void) {
    aster_pixman_free_dispatch(global_implementation);
    global_implementation = NULL;
}
''' + text[end:]
    p.write_text(text)
    # Register alongside the scalar paths so Pixman still validates clipping,
    # accessors, transforms and mask flags before calling the platform kernel.
    p = pixman / "pixman-fast-path.c"
    table = "static const pixman_fast_path_t c_fast_paths[] =\n{"
    p.write_text(replace_once(p.read_text(), table, '''#ifdef ASTER_XTENSA_ROWS
#include "platform/xtensa/pixman_over.h"
#endif
''' + table + '''
#ifdef ASTER_XTENSA_ROWS
    PIXMAN_STD_FAST_PATH (OVER, solid, null, a8r8g8b8, xtensa_solid_over),
    PIXMAN_STD_FAST_PATH (OVER, solid, a8, a8r8g8b8, xtensa_solid_over),
#endif'''))
    # These three factories dereference the allocation without checking it upstream.
    for name in ["general", "fast-path", "noop"]:
        p = pixman / ("pixman-" + name + ".c")
        text = p.read_text()
        pattern = r"(pixman_implementation_t \*imp =\s*_pixman_implementation_create\s*\([^;]+;)"
        text, count = re.subn(pattern, r"\1\n    if (!imp) return NULL;", text)
        if count != 1:
            raise RuntimeError("Pixman factory precondition: " + name)
        p.write_text(text)
    p = pixman / "pixman-implementation.c"
    text = p.read_text()
    start = text.index("    imp = _pixman_implementation_create_general();", text.index("_pixman_choose_implementation (void)"))
    end = text.index('    if (_pixman_disabled ("wholeops"))', start)
    text = text[:start] + '''    /* Aster's scalar build has exactly general -> fast -> noop. */
    imp = _pixman_implementation_create_general();
    if (!imp) return NULL;
    pixman_implementation_t *next = _pixman_implementation_create_fast_path(imp);
    if (next) {
        imp = next;
        next = _pixman_implementation_create_noop(imp);
        if (next) return next;
    }
    while (imp) { next = imp->fallback; free(imp); imp = next; }
    return NULL;
''' + text[end:]
    text += '\nvoid aster_pixman_clear_cache(void) { memset(PIXMAN_GET_THREAD_LOCAL(fast_path_cache), 0, sizeof(cache_t)); }\n'
    p.write_text(text)
    private = pixman / "pixman-private.h"
    text = replace_once(private.read_text(), "extern pixman_implementation_t *global_implementation;",
                        "extern pixman_implementation_t *global_implementation;\nextern TLS pixman_implementation_t *aster_pixman_override;")
    private.write_text(replace_once(text, "get_implementation (void)\n{",
                                   "get_implementation (void)\n{\n    if (aster_pixman_override) return aster_pixman_override;"))


def standalone_pixman(build, source):
    dest = build / "deps/pixman-aster"
    stamp = hashlib.sha256(Path(__file__).read_bytes()).hexdigest()
    if not (dest / ".aster-patch").exists() or (dest / ".aster-patch").read_text() != stamp:
        copy_fresh(source / "pixman", dest)
        patch_pixman(dest)
        # Xtensa newlib spells int32_t as long. Match the pointed-to type of
        # Pixman's fixed-width scanline API instead of relying on an int alias.
        inlines = dest / "pixman-inlines.h"
        text = inlines.read_text()
        for i in (1, 2):
            decl = f"int width{i} = *width, left_pad{i}, right_pad{i};"
            text = replace_once(text, decl, decl.replace("int ", "int32_t ", 1))
        # repeat() also accepts an int*, while the nearest-neighbor path
        # passes fixed coordinates. Copy through its actual argument type.
        insert = text.index("\n}", text.index("repeat (pixman_repeat_t repeat, int *c, int size)")) + 2
        text = text[:insert] + """
static force_inline void
repeat_fixed (pixman_fixed_t *v, pixman_fixed_t size)
{
    int coordinate = *v;
    repeat (PIXMAN_REPEAT_NORMAL, &coordinate, size);
    *v = coordinate;
}
""" + text[insert:]
        for var, count in (("vx", 4), ("vy", 2)):
            old = "repeat (PIXMAN_REPEAT_NORMAL, &" + var + ","
            if text.count(old) != count:
                raise RuntimeError("Unexpected Pixman fixed-point repeat sites")
            text = text.replace(old, "repeat_fixed (&" + var + ",")
        inlines.write_text(text)
        region = dest / "pixman-region32.c"
        region.write_text(replace_once(region.read_text(), '#define PRINT_SPECIFIER "%d"',
                                       '#include <inttypes.h>\n#define PRINT_SPECIFIER "%" PRId32'))
        (dest / ".aster-patch").write_text(stamp)


def cairo(build, system_tools, sanitize, cross_file=None, xtensa_rows=False):
    spec = importlib.util.spec_from_file_location("aster_cairo_baseline", ROOT / "Playground/Cairo/tools/prepare_cairo.py")
    baseline = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(baseline)
    base = build / "deps/cairo"
    base.mkdir(parents=True, exist_ok=True)
    cairo_src, pixman_src = [baseline.extract(base, s) for s in baseline.SOURCES]
    src, dest = base / "aster-source", base / "aster-build"
    stamp = hashlib.sha256(Path(__file__).read_bytes() + (ROOT / "tools/graphics_dash_patch.py").read_bytes()).hexdigest()
    if not (src / ".aster-patch").exists() or (src / ".aster-patch").read_text() != stamp:
        copy_fresh(cairo_src, src)
        shutil.copytree(pixman_src, src / "subprojects/pixman")
        (src / "subprojects/pixman.wrap").unlink(missing_ok=True)
        for name in ('cairo-gstate.c', 'cairo-path-stroke-traps.c', 'cairo-path-stroke-boxes.c', 'cairo-path-stroke.c'):
            path = src / 'src' / name
            path.write_text(cairo_dash(name, path.read_text(), replace_once))
        # cairo_clip_create returns NULL on OOM. Several copy/intersection
        # callers upstream dereference it without propagating the empty clip.
        p = src / "src/cairo-clip.c"
        text = p.read_text()
        text, count = re.subn(r"(    copy = _cairo_clip_create \(\);\n)(?!    if \(copy == NULL\))",
                             r"\1    if (copy == NULL) return _cairo_clip_set_all_clipped(NULL);\n", text)
        if count != 4:
            raise RuntimeError("Cairo clip copy patch precondition")
        start = text.index("_cairo_clip_transform (")
        prefix, transform = text[:start], text[start:]
        transform = transform.replace("if (copy == NULL) return _cairo_clip_set_all_clipped(NULL);",
                                      "if (copy == NULL) return _cairo_clip_set_all_clipped(clip);", 1)
        text = prefix + transform
        p.write_text(text)
        p = src / "src/cairo-clip-boxes.c"
        text = p.read_text()
        text = replace_once(text, "    if (clip == NULL)\n\tclip = _cairo_clip_create ();\n",
                            "    if (clip == NULL) {\n\tclip = _cairo_clip_create ();\n        if (clip == NULL) return _cairo_clip_set_all_clipped(NULL);\n    }\n")
        # The boolean copy helper destroyed its output on allocation failure.
        # intersect_boxes then destroyed it again; from_boxes returned the
        # freed address. Keep destruction with the two owning callers.
        text = replace_once(text,
            "    if (unlikely (clip->boxes == NULL))\n    {\n\t_cairo_clip_set_all_clipped (clip);\n\treturn FALSE;\n    }",
            "    if (unlikely (clip->boxes == NULL))\n\treturn FALSE;")
        text = replace_once(text,
            "    if (unlikely (! _cairo_boxes_copy_to_clip (boxes, clip)))\n\treturn clip;",
            "    if (unlikely (! _cairo_boxes_copy_to_clip (boxes, clip)))\n\treturn _cairo_clip_set_all_clipped (clip);")
        text = replace_once(text,
            " * @returns      Zero if the allocation failed (the clip will be set to\n *               all-clipped), otherwise non-zero.",
            " * @returns      Zero if allocation failed; the caller must destroy the\n *               partial clip. Otherwise non-zero.")
        p.write_text(text)
        p = src / "src/cairo-spans-compositor.c"
        text = p.read_text()
        text, count = re.subn(r"(static cairo_int_status_t\s+clip_and_composite_polygon\s*\([^)]*\)\s*\{)",
                             r"\1\n    if (_cairo_clip_is_all_clipped(extents->clip)) return CAIRO_INT_STATUS_SUCCESS;", text)
        if count != 1:
            raise RuntimeError("Cairo polygon clip patch precondition")
        text, count = re.subn(r"(\s*)status = (_cairo_(?:tor22|mono|tor)_scan_converter_add_polygon \(converter, polygon\));",
                             r"\1status = converter->status;\1if (status == CAIRO_INT_STATUS_SUCCESS) status = \2;", text)
        if count != 3:
            raise RuntimeError("Cairo scan converter status patch precondition")
        p.write_text(text)
        p = src / "src/cairo-image-compositor.c"
        text = p.read_text()
        start, end = text.index("inplace_renderer_init ("), text.index("span_renderer_init (", text.index("inplace_renderer_init ("))
        section = text[start:end]
        if section.count("pixman_image_unref (r->src);") != 2:
            raise RuntimeError("Cairo partial renderer cleanup patch precondition")
        section = section.replace("pixman_image_unref (r->src);", "pixman_image_unref (r->src); r->src = NULL;")
        p.write_text(text[:start] + section + text[end:])
        # A failed scratch clip mask returned the previous SUCCESS status,
        # leaving a NULL output for traps_get_clip_surface's caller to use.
        p = src / "src/cairo-traps-compositor.c"
        text = replace_once(p.read_text(),
            "    if (unlikely (mask->status)) {\n\t_cairo_traps_fini (&traps);\n\treturn status;\n    }",
            "    if (unlikely (mask->status)) {\n        status = mask->status;\n\t_cairo_traps_fini (&traps);\n        cairo_surface_destroy (mask);\n\treturn status;\n    }")
        p.write_text(text)
        # The intersection sweep ignored an edge-array allocation failure and
        # returned a truncated, unbalanced polygon as success. Reject invalid
        # inputs and propagate output status before scan conversion can run.
        p = src / "src/cairo-polygon-intersect.c"
        text = p.read_text()
        text = replace_once(text, "    /* XXX lazy */\n",
            "    if (a->status) return a->status;\n    if (b->status) return b->status;\n\n    /* XXX lazy */\n")
        text = replace_once(text, "    status = intersection_sweep (event_ptrs, num_events, a);",
            "    status = intersection_sweep (event_ptrs, num_events, a);\n    if (status == CAIRO_STATUS_SUCCESS) status = a->status;")
        p.write_text(text)
        # Signed winding coverage can be negative at a clipped/rotated edge.
        # blit_a8/a1 pass int16_t values; multiplication by 16 stays in int32_t
        # and preserves the intended arithmetic without left-shifting a negative.
        p = src / "src/cairo-tor-scan-converter.c"
        text = replace_once(p.read_text(),
            "#  define  GRID_AREA_TO_ALPHA(c)  (((c) + ((c)<<4) + 256) >> 9)",
            "#  define  GRID_AREA_TO_ALPHA(c)  (((c) + ((c)*16) + 256) >> 9)")
        p.write_text(text)
        pixman = src / "subprojects/pixman/pixman"
        patch_pixman(pixman)
        redirect = ["-include", str(ROOT / "src/graphics/allocator_redirect.h"),
                    "-I" + str(ROOT / "src/graphics"), "-I" + str(ROOT / "include")]
        for p in [src / "src/meson.build", pixman / "meson.build"]:
            p.write_text("add_project_arguments(" + repr(redirect) + ", language: 'c')\n" + p.read_text())
        (src / ".aster-patch").write_text(stamp)
    env = os.environ.copy()
    tools = build / "cairo-tools"
    if not system_tools:
        if not (tools / "bin/python").exists():
            venv.EnvBuilder(with_pip=True).create(tools)
        if not (tools / "bin/meson").exists() or not (tools / "bin/ninja").exists():
            baseline.run([tools / "bin/python", "-m", "pip", "install", "meson==1.10.0", "ninja==1.13.0"])
        env["PATH"] = str(tools / "bin") + os.pathsep + env.get("PATH", "")
    meson, ninja = shutil.which("meson", path=env["PATH"]), shutil.which("ninja", path=env["PATH"])
    if not meson or not ninja:
        raise RuntimeError("Meson and Ninja are required")
    flags = ["-O3", "-fno-math-errno", "-ffunction-sections", "-fdata-sections", "-DCAIRO_NO_MUTEX=1"]
    if xtensa_rows:
        flags.append("-DASTER_XTENSA_ROWS=1")
    if sanitize:
        flags += ["-fsanitize=address,undefined", "-fno-sanitize-recover=undefined", "-fno-omit-frame-pointer", "-g"]
    options = ["--buildtype=release", "--default-library=static", "--wrap-mode=nodownload",
               "--force-fallback-for=pixman-1", "-Dauto_features=disabled", "-Dgtk_doc=false", "-Dpixman:tls=enabled", "-Dc_args=" + json.dumps(flags)]
    machine_stamp = dest / ".aster-machine"
    machine = hashlib.sha256(cross_file.read_bytes()).hexdigest() if cross_file else "native"
    if cross_file:
        options += ["--cross-file", str(cross_file.resolve(strict=True))]
    setup = [meson, "setup"]
    if (dest / "build.ninja").exists():
        previous = machine_stamp.read_text() if machine_stamp.exists() else "native"
        setup.append("--reconfigure" if previous == machine else "--wipe")
    baseline.run(setup + [dest, src] + options, env=env)
    machine_stamp.write_text(machine)
    baseline.run([ninja, "-C", dest, "-j", "6", "src/libcairo.a", "subprojects/pixman/pixman/libpixman-1.a"], env=env)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("build", type=Path)
    parser.add_argument("--cairo", action="store_true")
    parser.add_argument("--xtensa-rows", action="store_true")
    parser.add_argument("--meson-cross-file", type=Path)
    parser.add_argument("--pixman-source", type=Path)
    parser.add_argument("--thorvg", action="store_true")
    parser.add_argument("--system-tools", action="store_true")
    parser.add_argument("--sanitize", action="store_true")
    parser.add_argument("--radial-source", type=Path)
    args = parser.parse_args()
    build = args.build.resolve()
    if args.pixman_source:
        standalone_pixman(build, args.pixman_source)
    if args.thorvg:
        thorvg(build, args.radial_source)
    if args.cairo:
        cairo(build, args.system_tools, args.sanitize, args.meson_cross_file, args.xtensa_rows)
