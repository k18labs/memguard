#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "memguard/platform/virtual_memory.hpp"

namespace memguard::alloc {

struct SpanToken {
    std::uint32_t arena_index{0};
    std::uint32_t lease_index{0};
    std::uint32_t offset{0};
    std::uint32_t reserved_length{0};
    std::uint32_t generation{0};
};

struct SpanPoolStatistics {
    std::size_t free_bytes{0};
    std::size_t largest_free_range_bytes{0};
};

// Fixed-capacity first-fit pool for medium allocations. Callers serialize access.
// Arena and lease metadata stay outside application payloads. Arenas remain read-write;
// individual spans are never page-protected.
class SpanPool final {
public:
    static constexpr std::size_t kArenaBytes = 1024 * 1024;
    static constexpr std::size_t kMaximumArenas = 8;
    static constexpr std::size_t kMaximumLeases = 16'384;

    SpanPool() = default;
    ~SpanPool();
    SpanPool(const SpanPool&) = delete;
    SpanPool& operator=(const SpanPool&) = delete;

    [[nodiscard]] void* allocate(std::size_t required_bytes,
                                 SpanToken* token) noexcept;
    [[nodiscard]] bool release(const SpanToken& token) noexcept;
    [[nodiscard]] bool clear() noexcept;
    [[nodiscard]] std::size_t active_count() const noexcept { return active_count_; }
    [[nodiscard]] std::size_t arena_count() const noexcept;
    [[nodiscard]] bool statistics(SpanPoolStatistics* result) const noexcept;

private:
    struct FreeRange {
        std::uint32_t offset{0};
        std::uint32_t length{0};
    };

    struct Arena {
        bool in_use{false};
        bool usable{false};
        platform::VirtualRegion region{};
        std::array<FreeRange, kMaximumLeases + 1> ranges{};
        std::size_t range_count{0};
        std::size_t active_count{0};
    };

    struct Lease {
        bool active{false};
        bool retired{false};
        std::uint32_t arena_index{0};
        std::uint32_t offset{0};
        std::uint32_t length{0};
        std::uint32_t generation{0};
    };

    [[nodiscard]] bool create_arena(std::size_t index) noexcept;
    [[nodiscard]] std::size_t find_free_lease() noexcept;
    [[nodiscard]] bool insert_free_range(Arena& arena,
                                         std::uint32_t offset,
                                         std::uint32_t length) noexcept;

    std::array<Arena, kMaximumArenas> arenas_{};
    std::array<Lease, kMaximumLeases> leases_{};
    std::size_t active_count_{0};
};

} // namespace memguard::alloc
