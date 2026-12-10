#include "allocator_backend.hpp"

#include <bit>
#include <cstdio>

#if defined(MEMGUARD_BENCH_HAS_MIMALLOC) || defined(MEMGUARD_BENCH_HAS_JEMALLOC)
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <dlfcn.h>
#endif
#endif

#if defined(MEMGUARD_BENCH_HAS_MIMALLOC)
#include <mimalloc.h>
#if MI_MALLOC_VERSION >= 300
#include <mimalloc-stats.h>
#define MEMGUARD_BENCH_MIMALLOC_STATS_V3 1
#endif
#endif

#if defined(MEMGUARD_BENCH_HAS_JEMALLOC)
#include <jemalloc/jemalloc.h>
#endif

namespace memguard::benchmark {
namespace {

#if defined(MEMGUARD_BENCH_HAS_MIMALLOC) || defined(MEMGUARD_BENCH_HAS_JEMALLOC)
void* open_library(const char* const path) noexcept {
#if defined(_WIN32)
    return reinterpret_cast<void*>(LoadLibraryA(path));
#else
    return dlopen(path, RTLD_NOW | RTLD_LOCAL);
#endif
}

void* find_symbol(void* const library, const char* const name) noexcept {
#if defined(_WIN32)
    return reinterpret_cast<void*>(GetProcAddress(reinterpret_cast<HMODULE>(library), name));
#else
    return dlsym(library, name);
#endif
}

void close_library(void* const library) noexcept {
    if (library == nullptr) return;
#if defined(_WIN32)
    FreeLibrary(reinterpret_cast<HMODULE>(library));
#else
    dlclose(library);
#endif
}
#endif

#if defined(MEMGUARD_BENCH_HAS_MIMALLOC)
using MiMallocAligned = void* (*)(std::size_t, std::size_t);
using MiReallocAligned = void* (*)(void*, std::size_t, std::size_t);
using MiFree = void (*)(void*);
using MiUsableSize = std::size_t (*)(const void*);
#if defined(MEMGUARD_BENCH_MIMALLOC_STATS_V3)
using MiStatsGet = bool (*)(mi_stats_t*);
using MiTheapGetDefault = mi_theap_t* (*)();
using MiTheapStatsGet = bool (*)(mi_theap_t*, mi_stats_t*);
#endif
struct MimallocApi {
    void* library{};
    MiMallocAligned malloc_aligned{};
    MiReallocAligned realloc_aligned{};
    MiFree free{};
    MiUsableSize usable_size{};
#if defined(MEMGUARD_BENCH_MIMALLOC_STATS_V3)
    MiStatsGet stats_get{};
    MiTheapGetDefault theap_get_default{};
    MiTheapStatsGet theap_stats_get{};
#endif
};
MimallocApi g_mimalloc;

const char* mimalloc_version() noexcept {
    static const auto text = [] {
        static char version[32]{};
        const int value = MI_MALLOC_VERSION;
        std::snprintf(version, sizeof(version), "%d.%d.%d", value / 1000, (value / 100) % 10, value % 100);
        return version;
    }();
    return text;
}

bool mimalloc_initialize() noexcept {
    if (g_mimalloc.library != nullptr) return true;
    g_mimalloc.library = open_library(MEMGUARD_BENCH_MIMALLOC_LIBRARY_PATH);
    if (g_mimalloc.library == nullptr) return false;
    g_mimalloc.malloc_aligned = reinterpret_cast<MiMallocAligned>(find_symbol(g_mimalloc.library, "mi_malloc_aligned"));
    g_mimalloc.realloc_aligned = reinterpret_cast<MiReallocAligned>(find_symbol(g_mimalloc.library, "mi_realloc_aligned"));
    g_mimalloc.free = reinterpret_cast<MiFree>(find_symbol(g_mimalloc.library, "mi_free"));
    g_mimalloc.usable_size = reinterpret_cast<MiUsableSize>(find_symbol(g_mimalloc.library, "mi_usable_size"));
#if defined(MEMGUARD_BENCH_MIMALLOC_STATS_V3)
    g_mimalloc.stats_get = reinterpret_cast<MiStatsGet>(find_symbol(g_mimalloc.library, "mi_stats_get"));
    g_mimalloc.theap_get_default = reinterpret_cast<MiTheapGetDefault>(find_symbol(g_mimalloc.library, "mi_theap_get_default"));
    g_mimalloc.theap_stats_get = reinterpret_cast<MiTheapStatsGet>(find_symbol(g_mimalloc.library, "mi_theap_stats_get"));
#endif
    if (g_mimalloc.malloc_aligned != nullptr && g_mimalloc.realloc_aligned != nullptr &&
        g_mimalloc.free != nullptr) return true;
    close_library(g_mimalloc.library);
    g_mimalloc = {};
    return false;
}

void* mimalloc_allocate(const std::size_t size, const std::size_t alignment) noexcept {
    if (!std::has_single_bit(alignment) || g_mimalloc.malloc_aligned == nullptr) return nullptr;
    return g_mimalloc.malloc_aligned(size, alignment);
}

bool mimalloc_deallocate(void* const pointer, std::size_t, std::size_t) noexcept {
    if (g_mimalloc.free == nullptr) return false;
    g_mimalloc.free(pointer);
    return true;
}

void* mimalloc_reallocate(void* const pointer, std::size_t, const std::size_t new_size,
                          const std::size_t alignment) noexcept {
    if (g_mimalloc.realloc_aligned == nullptr) return nullptr;
    if (pointer == nullptr) return g_mimalloc.malloc_aligned(new_size, alignment);
    if (new_size == 0) {
        g_mimalloc.free(pointer);
        return nullptr;
    }
    return g_mimalloc.realloc_aligned(pointer, new_size, alignment);
}

bool mimalloc_shutdown(AllocatorMemoryStats* const statistics) noexcept {
    close_library(g_mimalloc.library);
    g_mimalloc = {};
    if (statistics != nullptr) *statistics = {};
    return true;
}

bool mimalloc_native_snapshot(AllocatorNativeStats* const output) noexcept {
#if defined(MEMGUARD_BENCH_MIMALLOC_STATS_V3)
    if (output == nullptr) return false;
    AllocatorNativeStats unavailable{};
    unavailable.backend = AllocatorNativeBackend::mimalloc;
    *output = unavailable;
    // v3 keeps allocation counters in a per-thread heap. Prefer that query so
    // the worker's live allocations are measured without merging global state.
    // If the required v3 symbols are unavailable, leave the snapshot null.
    if (g_mimalloc.theap_get_default == nullptr || g_mimalloc.theap_stats_get == nullptr) return true;
    mi_theap_t* const theap = g_mimalloc.theap_get_default();
    if (theap == nullptr) return true;
    mi_stats_t stats{};
    mi_stats_init(&stats);
    if (!g_mimalloc.theap_stats_get(theap, &stats) || stats.version != MI_STAT_VERSION || stats.size != sizeof(stats)) return true;
    AllocatorNativeStats result{};
    result.backend = AllocatorNativeBackend::mimalloc;
    if (stats.malloc_normal.current >= 0 && stats.malloc_normal.count >= 0) {
        result.available_fields |= AllocatorNativeStats::malloc_normal_available;
        result.value0 = static_cast<std::uint64_t>(stats.malloc_normal.current);
    }
    if (stats.malloc_huge.current >= 0 && stats.malloc_huge.count >= 0) {
        result.available_fields |= AllocatorNativeStats::malloc_huge_available;
        result.value1 = static_cast<std::uint64_t>(stats.malloc_huge.current);
    }
    if (stats.reserved.current >= 0 && stats.reserved.count >= 0) {
        result.available_fields |= AllocatorNativeStats::reserved_available;
        result.value2 = static_cast<std::uint64_t>(stats.reserved.current);
    }
    if (stats.committed.current >= 0 && stats.committed.count >= 0) {
        result.available_fields |= AllocatorNativeStats::committed_available;
        result.value3 = static_cast<std::uint64_t>(stats.committed.current);
    }
    *output = result;
    return true;
#else
    if (output != nullptr) *output = {};
    return true;
#endif
}
bool mimalloc_usable_payload_capacity(void* const pointer, std::size_t,
                                      std::size_t* const capacity) noexcept {
    if (pointer == nullptr || capacity == nullptr || g_mimalloc.usable_size == nullptr) return false;
    *capacity = g_mimalloc.usable_size(pointer);
    return *capacity != 0;
}
#endif

#if defined(MEMGUARD_BENCH_HAS_JEMALLOC)
using JemallocMallocx = void* (*)(std::size_t, int);
using JemallocDallocx = void (*)(void*, int);
using JemallocRallocx = void* (*)(void*, std::size_t, int);
using JemallocSallocx = std::size_t (*)(const void*, int);
struct JemallocApi {
    void* library{};
    JemallocMallocx mallocx{};
    JemallocDallocx dallocx{};
    JemallocRallocx rallocx{};
    JemallocSallocx sallocx{};
    bool initialized{};
};
JemallocApi g_jemalloc;

const char* jemalloc_version() noexcept { return JEMALLOC_VERSION; }

bool jemalloc_initialize() noexcept {
    if (g_jemalloc.initialized) return true;
#if defined(_WIN32)
    g_jemalloc.library = open_library(MEMGUARD_BENCH_JEMALLOC_LIBRARY_PATH);
    if (g_jemalloc.library == nullptr) return false;
    g_jemalloc.mallocx = reinterpret_cast<JemallocMallocx>(find_symbol(g_jemalloc.library, "mallocx"));
    g_jemalloc.dallocx = reinterpret_cast<JemallocDallocx>(find_symbol(g_jemalloc.library, "dallocx"));
#else
    // Linux jemalloc uses initial-exec TLS and cannot safely be dlopen'd after process startup.
    // The parent preloads it into this selected worker before the loader starts the process.
    g_jemalloc.mallocx = reinterpret_cast<JemallocMallocx>(find_symbol(nullptr, "mallocx"));
    g_jemalloc.dallocx = reinterpret_cast<JemallocDallocx>(find_symbol(nullptr, "dallocx"));
#endif
    if (g_jemalloc.mallocx == nullptr) {
        g_jemalloc.mallocx = reinterpret_cast<JemallocMallocx>(find_symbol(g_jemalloc.library, "je_mallocx"));
    }
    if (g_jemalloc.dallocx == nullptr) {
        g_jemalloc.dallocx = reinterpret_cast<JemallocDallocx>(find_symbol(g_jemalloc.library, "je_dallocx"));
    }
    g_jemalloc.rallocx = reinterpret_cast<JemallocRallocx>(find_symbol(nullptr, "rallocx"));
    if (g_jemalloc.rallocx == nullptr) {
        g_jemalloc.rallocx = reinterpret_cast<JemallocRallocx>(find_symbol(g_jemalloc.library, "je_rallocx"));
    }
    g_jemalloc.sallocx = reinterpret_cast<JemallocSallocx>(find_symbol(nullptr, "sallocx"));
    if (g_jemalloc.sallocx == nullptr) {
        g_jemalloc.sallocx = reinterpret_cast<JemallocSallocx>(find_symbol(g_jemalloc.library, "je_sallocx"));
    }
    if (g_jemalloc.mallocx != nullptr && g_jemalloc.dallocx != nullptr && g_jemalloc.rallocx != nullptr) {
        constexpr std::size_t alignments[]{16, 64, 256};
        for (const auto alignment : alignments) {
            void* const allocation = g_jemalloc.mallocx(127, MALLOCX_ALIGN(alignment));
            const bool aligned = allocation != nullptr &&
                reinterpret_cast<std::uintptr_t>(allocation) % alignment == 0;
            if (allocation != nullptr) g_jemalloc.dallocx(allocation, 0);
            if (!aligned) {
                close_library(g_jemalloc.library);
                g_jemalloc = {};
                return false;
            }
        }
        g_jemalloc.initialized = true;
        return true;
    }
    close_library(g_jemalloc.library);
    g_jemalloc = {};
    return false;
}

void* jemalloc_allocate(const std::size_t size, const std::size_t alignment) noexcept {
    if (!std::has_single_bit(alignment) || g_jemalloc.mallocx == nullptr) return nullptr;
    return g_jemalloc.mallocx(size, MALLOCX_ALIGN(alignment));
}

bool jemalloc_deallocate(void* const pointer, std::size_t, std::size_t) noexcept {
    if (g_jemalloc.dallocx == nullptr) return false;
    g_jemalloc.dallocx(pointer, 0);
    return true;
}

void* jemalloc_reallocate(void* const pointer, std::size_t, const std::size_t new_size,
                          const std::size_t alignment) noexcept {
    if (!std::has_single_bit(alignment) || g_jemalloc.rallocx == nullptr) return nullptr;
    const int flags = MALLOCX_ALIGN(alignment);
    if (pointer == nullptr) return g_jemalloc.mallocx(new_size, flags);
    if (new_size == 0) {
        g_jemalloc.dallocx(pointer, 0);
        return nullptr;
    }
    return g_jemalloc.rallocx(pointer, new_size, flags);
}

bool jemalloc_shutdown(AllocatorMemoryStats* const statistics) noexcept {
    close_library(g_jemalloc.library);
    g_jemalloc = {};
    if (statistics != nullptr) *statistics = {};
    return true;
}

bool jemalloc_native_snapshot(AllocatorNativeStats* const output) noexcept {
    if (output == nullptr) return false;
    using Mallctl = int (*)(const char*, void*, std::size_t*, void*, std::size_t);
    const auto mallctl = reinterpret_cast<Mallctl>(find_symbol(g_jemalloc.library, "mallctl"));
    if (mallctl == nullptr) return true;
    std::uint64_t epoch = 1;
    std::size_t epoch_size = sizeof(epoch);
    const bool epoch_available = mallctl("epoch", &epoch, &epoch_size, &epoch, sizeof(epoch)) == 0 &&
        epoch_size == sizeof(epoch);
    if (!epoch_available) return true;
    AllocatorNativeStats result{};
    result.backend = AllocatorNativeBackend::jemalloc;
    struct Query { const char* name; std::uint32_t bit; std::uint64_t* value; };
    const Query queries[]{{"stats.allocated", AllocatorNativeStats::allocated_available, &result.value0},
                          {"stats.active", AllocatorNativeStats::active_available, &result.value1},
                          {"stats.resident", AllocatorNativeStats::resident_available, &result.value2},
                          {"stats.mapped", AllocatorNativeStats::mapped_available, &result.value3},
                          {"stats.retained", AllocatorNativeStats::retained_available, &result.value4}};
    for (const auto& query : queries) {
        std::size_t value = 0;
        std::size_t value_size = sizeof(value);
        if (mallctl(query.name, &value, &value_size, nullptr, 0) == 0 && value_size == sizeof(value)) {
            *query.value = static_cast<std::uint64_t>(value);
            result.available_fields |= query.bit;
        }
    }
    *output = result;
    return true;
}
bool jemalloc_usable_payload_capacity(void* const pointer, std::size_t,
                                      std::size_t* const capacity) noexcept {
    if (pointer == nullptr || capacity == nullptr || g_jemalloc.sallocx == nullptr) return false;
    *capacity = g_jemalloc.sallocx(pointer, 0);
    return *capacity != 0;
}
#endif

#if defined(MEMGUARD_BENCH_HAS_MIMALLOC) && defined(MEMGUARD_BENCH_HAS_JEMALLOC)
constexpr AllocatorAdapter kOptionalAdapters[]{
    {"mimalloc", mimalloc_version, mimalloc_initialize, mimalloc_allocate, mimalloc_deallocate, mimalloc_shutdown,
     nullptr, mimalloc_reallocate, {}, mimalloc_usable_payload_capacity, mimalloc_native_snapshot},
    {"jemalloc", jemalloc_version, jemalloc_initialize, jemalloc_allocate, jemalloc_deallocate, jemalloc_shutdown,
     nullptr, jemalloc_reallocate, {}, jemalloc_usable_payload_capacity, jemalloc_native_snapshot},
};
#elif defined(MEMGUARD_BENCH_HAS_MIMALLOC)
constexpr AllocatorAdapter kOptionalAdapters[]{
    {"mimalloc", mimalloc_version, mimalloc_initialize, mimalloc_allocate, mimalloc_deallocate, mimalloc_shutdown,
     nullptr, mimalloc_reallocate, {}, mimalloc_usable_payload_capacity, mimalloc_native_snapshot},
};
#elif defined(MEMGUARD_BENCH_HAS_JEMALLOC)
constexpr AllocatorAdapter kOptionalAdapters[]{
    {"jemalloc", jemalloc_version, jemalloc_initialize, jemalloc_allocate, jemalloc_deallocate, jemalloc_shutdown,
     nullptr, jemalloc_reallocate, {}, jemalloc_usable_payload_capacity, jemalloc_native_snapshot},
};
#endif

} // namespace

std::span<const AllocatorAdapter> optional_allocator_adapters() noexcept {
#if defined(MEMGUARD_BENCH_HAS_MIMALLOC) || defined(MEMGUARD_BENCH_HAS_JEMALLOC)
    return kOptionalAdapters;
#else
    return {};
#endif
}

const char* allocator_worker_library_path(const std::string_view id) noexcept {
#if defined(MEMGUARD_BENCH_HAS_MIMALLOC)
    if (id == "mimalloc") return MEMGUARD_BENCH_MIMALLOC_LIBRARY_PATH;
#endif
#if defined(MEMGUARD_BENCH_HAS_JEMALLOC)
    if (id == "jemalloc") return MEMGUARD_BENCH_JEMALLOC_LIBRARY_PATH;
#endif
    static_cast<void>(id);
    return nullptr;
}

} // namespace memguard::benchmark
