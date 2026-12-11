#include "allocator_backend.hpp"

#include "memguard/alloc/allocator.hpp"
#include "memguard_usable_size.hpp"

#include <algorithm>
#include <bit>
#include <cstring>
#include <cstdlib>
#include <iterator>
#ifndef _WIN32
#if defined(__linux__)
#include <malloc.h>
#endif
#else
#include <malloc.h>
#endif

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <malloc.h>
#endif

namespace memguard::benchmark {
namespace {

thread_local alloc::Error g_last_memguard_error = alloc::Error::none;

const char* memguard_last_error() noexcept {
    switch (g_last_memguard_error) {
    case alloc::Error::none: return "none";
    case alloc::Error::invalid_argument: return "invalid_argument";
    case alloc::Error::not_initialized: return "not_initialized";
    case alloc::Error::already_initialized: return "already_initialized";
    case alloc::Error::out_of_memory: return "out_of_memory";
    case alloc::Error::limit_exceeded: return "limit_exceeded";
    case alloc::Error::invalid_pointer: return "invalid_pointer";
    case alloc::Error::double_free: return "double_free";
    case alloc::Error::redzone_corruption: return "redzone_corruption";
    case alloc::Error::metadata_corruption: return "metadata_corruption";
    case alloc::Error::resource_failure: return "resource_failure";
    case alloc::Error::busy: return "busy";
    }
    return "unknown";
}

#ifdef _WIN32
// The Windows heap guarantee is stronger than alignof(std::max_align_t) on MSVC x64.
constexpr std::size_t kNativeMallocAlignment = MEMORY_ALLOCATION_ALIGNMENT;
#else
constexpr std::size_t kNativeMallocAlignment = alignof(std::max_align_t);
#endif

const char* system_version() noexcept { return nullptr; }
const char* memguard_version() noexcept { return MEMGUARD_VERSION; }

bool system_initialize() noexcept { return true; }

void* system_allocate(const std::size_t size, const std::size_t alignment) noexcept {
    if (!std::has_single_bit(alignment)) return nullptr;
    if (alignment <= kNativeMallocAlignment) return std::malloc(size);
#ifdef _WIN32
    return _aligned_malloc(size, alignment);
#else
    void* result = nullptr;
    return posix_memalign(&result, alignment, size) == 0 ? result : nullptr;
#endif
}

bool system_deallocate(void* const pointer, std::size_t, const std::size_t alignment) noexcept {
#ifdef _WIN32
    if (alignment > kNativeMallocAlignment) {
        _aligned_free(pointer);
        return true;
    }
#else
    static_cast<void>(alignment);
#endif
    std::free(pointer);
    return true;
}

bool system_usable_payload_capacity(void* const pointer, const std::size_t alignment,
                                    std::size_t* const capacity) noexcept {
    if (pointer == nullptr || capacity == nullptr) return false;
#ifdef _WIN32
    const auto usable = alignment > kNativeMallocAlignment
        ? _aligned_msize(pointer, alignment, 0) : _msize(pointer);
    if (usable == static_cast<std::size_t>(-1)) return false;
    *capacity = usable;
    return true;
#elif defined(__linux__)
    *capacity = malloc_usable_size(pointer);
    return *capacity != 0;
#else
    static_cast<void>(alignment);
    return false;
#endif
}

bool memguard_usable_payload_capacity(void* const pointer, std::size_t,
                                      std::size_t* const capacity) noexcept {
    return alloc::benchmark_internal::usable_payload_capacity(pointer, capacity);
}

void* system_reallocate(void* const pointer, const std::size_t old_size, const std::size_t new_size,
                        const std::size_t alignment) noexcept {
    if (pointer == nullptr) return system_allocate(new_size, alignment);
    if (new_size == 0) {
        system_deallocate(pointer, 0, alignment);
        return nullptr;
    }
    if (!std::has_single_bit(alignment)) return nullptr;
    if (alignment <= kNativeMallocAlignment) return std::realloc(pointer, new_size);
#ifdef _WIN32
    return _aligned_realloc(pointer, new_size, alignment);
#else
    void* const replacement = system_allocate(new_size, alignment);
    if (replacement == nullptr) return nullptr;
    std::memcpy(replacement, pointer, std::min(old_size, new_size));
    std::free(pointer);
    return replacement;
#endif
}

bool system_shutdown(AllocatorMemoryStats* const statistics) noexcept {
    if (statistics != nullptr) *statistics = {};
    return true;
}

bool initialize_memguard(const policy::Profile profile, const bool thread_cache) noexcept {
    constexpr std::string_view performance_config =
        "schema_version = 1\n[runtime]\nprofile = \"performance\"\n"
        "[diagnostics]\nenabled = false\nallocation_tracking = false\n";
    constexpr std::string_view balanced_config =
        "schema_version = 1\n[runtime]\nprofile = \"balanced\"\n"
        "[diagnostics]\nenabled = false\nallocation_tracking = false\nstack_traces = \"off\"\n";
    const auto benchmark_config = profile == policy::Profile::performance
        ? performance_config : balanced_config;
    policy::RuntimeConfig config{};
    if (!policy::parse_config(benchmark_config, &config, nullptr)) return false;
    config.thread_cache = thread_cache;
    return alloc::initialize(config);
}

bool memguard_initialize() noexcept { return initialize_memguard(policy::Profile::performance, false); }
bool memguard_thread_cache_initialize() noexcept { return initialize_memguard(policy::Profile::performance, true); }
bool memguard_balanced_initialize() noexcept { return initialize_memguard(policy::Profile::balanced, false); }

bool memguard_snapshot(AllocatorMemoryStats* const statistics) noexcept {
    if (statistics == nullptr) return false;
    alloc::Statistics stats{};
    const bool measured = alloc::get_statistics(&stats);
    if (measured) {
        *statistics = {
            .available = 1,
            .peak_live_bytes = stats.peak_live_bytes,
            .live_allocations = stats.live_allocations,
            .live_bytes = stats.live_bytes,
            .quarantined_bytes = stats.quarantined_bytes,
            .span_free_bytes = stats.span_free_bytes,
            .span_largest_free_range_bytes = stats.span_largest_free_range_bytes,
            .span_fragmented_free_bytes = stats.span_fragmented_free_bytes,
            .reserved_virtual_bytes = stats.reserved_virtual_bytes,
            .reserved_overhead_and_free_estimate_bytes = stats.reserved_overhead_and_free_estimate_bytes,
        };
    } else {
        *statistics = {};
    }
    return measured;
}

void* memguard_allocate(const std::size_t size, const std::size_t alignment) noexcept {
    return alloc::allocate(size, alignment, false, &g_last_memguard_error);
}

bool memguard_deallocate(void* const pointer, std::size_t, std::size_t) noexcept {
    return alloc::deallocate(pointer, &g_last_memguard_error);
}

void* memguard_reallocate(void* const pointer, std::size_t, const std::size_t new_size,
                          std::size_t) noexcept {
    return alloc::reallocate(pointer, new_size, &g_last_memguard_error);
}

bool memguard_shutdown(AllocatorMemoryStats* const statistics) noexcept {
    AllocatorMemoryStats snapshot{};
    const bool measured = statistics == nullptr || memguard_snapshot(&snapshot);
    if (statistics != nullptr) *statistics = snapshot;
    const bool shutdown_ok = alloc::shutdown(&g_last_memguard_error);
    return shutdown_ok && measured;
}

constexpr AllocatorAdapter kAdapters[]{
    {"system_malloc", system_version, system_initialize, system_allocate, system_deallocate, system_shutdown, nullptr, system_reallocate, {}, system_usable_payload_capacity, nullptr},
    {"memguard", memguard_version, memguard_initialize, memguard_allocate, memguard_deallocate, memguard_shutdown, memguard_snapshot, memguard_reallocate, "performance", memguard_usable_payload_capacity, nullptr},
    {"memguard_thread_cache", memguard_version, memguard_thread_cache_initialize, memguard_allocate, memguard_deallocate, memguard_shutdown, memguard_snapshot, memguard_reallocate, "performance", memguard_usable_payload_capacity, nullptr},
    {"memguard_balanced", memguard_version, memguard_balanced_initialize, memguard_allocate, memguard_deallocate, memguard_shutdown, memguard_snapshot, memguard_reallocate, "balanced", memguard_usable_payload_capacity, nullptr, memguard_last_error},
};
#if defined(__linux__)
// These worker-only adapter records call malloc/free after the selected replacement is preloaded.
constexpr AllocatorAdapter kScudoAdapter{
    "scudo", system_version, system_initialize, system_allocate, system_deallocate, system_shutdown,
    nullptr, system_reallocate, {}, nullptr, nullptr};
constexpr AllocatorAdapter kHardenedMallocAdapter{
    "hardened_malloc", system_version, system_initialize, system_allocate, system_deallocate, system_shutdown,
    nullptr, system_reallocate, {}, nullptr, nullptr};
#endif

} // namespace

std::span<const AllocatorAdapter> allocator_adapters() noexcept { return kAdapters; }

const AllocatorAdapter* find_allocator_adapter(const std::string_view id) noexcept {
#if defined(__linux__)
    if (id == "scudo") return &kScudoAdapter;
    if (id == "hardened_malloc") return &kHardenedMallocAdapter;
#endif
    const auto match = std::find_if(std::begin(kAdapters), std::end(kAdapters),
        [id](const AllocatorAdapter& adapter) { return adapter.id == id; });
    if (match != std::end(kAdapters)) return match;
    const auto optional = optional_allocator_adapters();
    const auto optional_match = std::find_if(optional.begin(), optional.end(),
        [id](const AllocatorAdapter& adapter) { return adapter.id == id; });
    return optional_match == optional.end() ? nullptr : &*optional_match;
}

bool is_known_allocator_name(const std::string_view id) noexcept {
    return id == "system_malloc" || id == "memguard" || id == "memguard_thread_cache" ||
        id == "memguard_balanced" ||
        id == "mimalloc" || id == "jemalloc" ||
        id == "scudo" || id == "hardened_malloc";
}

} // namespace memguard::benchmark
