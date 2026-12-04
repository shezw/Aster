/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_THORVG_ALLOC_HPP
#define ASTER_THORVG_ALLOC_HPP
#include "vendor_memory.h"
#include <new>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <list>

/* Only the private ThorVG source copy uses this allocation tag. The process
 * default new/delete operators remain untouched. Failure unwinds into the
 * adapter; its complete vendor domain is then discarded and rebuilt. */
struct AsterTvgOutOfMemory {};
struct AsterTvgRasterError { AsterStatus status; };
struct AsterTvgAllocation {};
inline void *aster_tvg_alloc(std::size_t bytes)
{
    void *p = aster_vendor_malloc(bytes);
    if (!p) throw AsterTvgOutOfMemory{};
    return p;
}
inline void *operator new(std::size_t bytes, AsterTvgAllocation)
{ return aster_tvg_alloc(bytes); }
inline void operator delete(void *p, AsterTvgAllocation) noexcept
{ aster_vendor_free(p); }
template<typename T> inline void aster_tvg_delete(T *p)
{
    if (p) { p->~T(); aster_vendor_free(p); }
}
template<typename T> struct AsterTvgAllocator {
    using value_type = T;
    AsterTvgAllocator() noexcept = default;
    template<typename U> AsterTvgAllocator(const AsterTvgAllocator<U>&) noexcept {}
    T *allocate(std::size_t n) {
        if (n > SIZE_MAX / sizeof(T)) throw AsterTvgOutOfMemory{};
        return static_cast<T *>(aster_tvg_alloc(n * sizeof(T)));
    }
    void deallocate(T *p, std::size_t) noexcept { aster_vendor_free(p); }
    template<typename U> bool operator==(const AsterTvgAllocator<U>&) const noexcept { return true; }
    template<typename U> bool operator!=(const AsterTvgAllocator<U>&) const noexcept { return false; }
};
template<typename T> using aster_tvg_list = std::list<T, AsterTvgAllocator<T>>;
union AsterTvgArrayHeader { std::max_align_t align; std::size_t count; };
template<typename T> T *aster_tvg_array(std::size_t count)
{
    static_assert(alignof(T) <= alignof(AsterTvgArrayHeader), "unsupported over-aligned ThorVG type");
    if (count > (SIZE_MAX - sizeof(AsterTvgArrayHeader)) / sizeof(T)) throw AsterTvgOutOfMemory{};
    auto header = static_cast<AsterTvgArrayHeader *>(aster_tvg_alloc(sizeof(AsterTvgArrayHeader) + count * sizeof(T)));
    header->count = count;
    T *p = reinterpret_cast<T *>(header + 1);
    std::size_t made = 0;
    try { for (; made < count; ++made) ::new (static_cast<void *>(p + made)) T; }
    catch (...) {
        while (made) p[--made].~T();
        aster_vendor_free(header);
        throw;
    }
    return p;
}
template<typename T> void aster_tvg_delete_array(T *p)
{
    if (!p) return;
    auto h = reinterpret_cast<AsterTvgArrayHeader *>(p) - 1;
    for (std::size_t n = h->count; n; --n) p[n-1].~T();
    aster_vendor_free(h);
}
#endif
