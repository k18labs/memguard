#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace memguard::benchmark {

struct AllocatorMemoryStats {
    std::uint64_t available{0};
    std::uint64_t peak_live_bytes{0};
    std::uint64_t live_allocations{0};
    std::uint64_t live_bytes{0};
    std::uint64_t quarantined_bytes{0};
    std::uint64_t span_free_bytes{0};
    std::uint64_t span_largest_free_range_bytes{0};
    std::uint64_t span_fragmented_free_bytes{0};
    std::uint64_t reserved_virtual_bytes{0};
    std::uint64_t reserved_overhead_and_free_estimate_bytes{0};
};

enum class AllocatorNativeBackend : std::uint32_t { none = 0, mimalloc = 1, jemalloc = 2 };

struct AllocatorNativeStats {
    static constexpr std::uint32_t malloc_normal_available = 1U << 0U;
    static constexpr std::uint32_t malloc_huge_available = 1U << 1U;
    static constexpr std::uint32_t reserved_available = 1U << 2U;
    static constexpr std::uint32_t committed_available = 1U << 3U;
    static constexpr std::uint32_t allocated_available = 1U << 0U;
    static constexpr std::uint32_t active_available = 1U << 1U;
    static constexpr std::uint32_t resident_available = 1U << 2U;
    static constexpr std::uint32_t mapped_available = 1U << 3U;
    static constexpr std::uint32_t retained_available = 1U << 4U;
    static constexpr std::uint32_t field_count = 4U;
    AllocatorNativeBackend backend{AllocatorNativeBackend::none};
    std::uint32_t available_fields{0};
    std::uint64_t value0{0}, value1{0}, value2{0}, value3{0}, value4{0};
};

struct AllocatorAdapter {
    std::string_view id;
    const char* (*version)() noexcept;
    bool (*initialize)() noexcept;
    void* (*allocate)(std::size_t size, std::size_t alignment) noexcept;
    bool (*deallocate)(void* pointer, std::size_t size, std::size_t alignment) noexcept;
    bool (*shutdown)(AllocatorMemoryStats*) noexcept;
    bool (*snapshot)(AllocatorMemoryStats*) noexcept{};
    // Optional native reallocation. When absent, library adapters may use an
    // allocate-copy-free fallback; the benchmark reports that wrapper cost.
    void* (*reallocate)(void* pointer, std::size_t old_size, std::size_t new_size,
                        std::size_t alignment) noexcept{};
    // Named profile used for this backend, or empty for platform allocators.
    std::string_view protection_profile{};
    // Usable payload capacity for a live allocation, when the backend exposes it.
    // This query is sampled outside timed workload sections.
    bool (*usable_payload_capacity)(void* pointer, std::size_t alignment,
                                    std::size_t* capacity) noexcept{};
    // Optional backend-native counters; sampled only by the fragmentation study.
    bool (*native_snapshot)(AllocatorNativeStats*) noexcept{};
    const char* (*last_error)() noexcept{};
};

[[nodiscard]] std::span<const AllocatorAdapter> allocator_adapters() noexcept;
[[nodiscard]] std::span<const AllocatorAdapter> optional_allocator_adapters() noexcept;
[[nodiscard]] const AllocatorAdapter* find_allocator_adapter(std::string_view id) noexcept;
[[nodiscard]] bool is_known_allocator_name(std::string_view id) noexcept;
[[nodiscard]] const char* allocator_worker_library_path(std::string_view id) noexcept;

} // namespace memguard::benchmark
