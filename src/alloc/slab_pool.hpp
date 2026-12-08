#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "memguard/platform/virtual_memory.hpp"

namespace memguard::alloc {

struct AllocationToken {
    std::uint16_t slab_index{0};
    std::uint32_t block_offset{0};
    std::uint16_t capacity{0};
    std::uint32_t generation{0};
};

// Fixed-capacity pool for small allocations. Callers serialize access to each pool.
// Its block allocation metadata lives in this object, outside the application payloads.
// Slabs are committed once and remain read-write while in use; they are never page-protected.
class SlabPool final {
public:
    static constexpr std::size_t kSlabBytes = 64 * 1024;
    static constexpr std::size_t kMaximumSlabsPerClass = 8;
    static constexpr std::size_t kClassCount = 6;
    static constexpr std::size_t kMaximumSlabs = kMaximumSlabsPerClass * kClassCount;
    static constexpr std::array<std::uint16_t, kClassCount> kClassStrides{
        64, 128, 256, 512, 1024, 2048};

    SlabPool() = default;
    ~SlabPool();
    SlabPool(const SlabPool&) = delete;
    SlabPool& operator=(const SlabPool&) = delete;

    // Allocates the smallest size-class block that holds required_bytes.
    // Returns nullptr and clears token for invalid requests or bounded exhaustion.
    [[nodiscard]] void* allocate(std::size_t required_bytes,
                                 AllocationToken* token) noexcept;

    // Releases a previously issued token; stale, malformed, or duplicate tokens fail.
    [[nodiscard]] bool release(const AllocationToken& token) noexcept;
    [[nodiscard]] bool clear() noexcept;

    [[nodiscard]] std::size_t slab_count() const noexcept;
    [[nodiscard]] std::size_t active_block_count() const noexcept;

private:
    static constexpr std::size_t kMaximumBlocksPerSlab = kSlabBytes / kClassStrides[0];
    static constexpr std::size_t kBitmapWords = kMaximumBlocksPerSlab / 64;

    struct SlabDescriptor {
        bool in_use{false};
        std::uint16_t stride{0};
        std::uint16_t block_count{0};
        std::uint16_t next_block{0};
        std::size_t active_blocks{0};
        platform::VirtualRegion region{};
        std::array<std::uint64_t, kBitmapWords> allocated{};
        std::array<std::uint64_t, kBitmapWords> retired{};
        std::array<std::uint32_t, kMaximumBlocksPerSlab> generations{};
    };

    [[nodiscard]] std::size_t class_index(std::size_t required_bytes) const noexcept;
    [[nodiscard]] void* allocate_from_slab(std::size_t slab_index,
                                           AllocationToken* token) noexcept;
    [[nodiscard]] bool create_slab(std::size_t slab_index,
                                   std::size_t class_index) noexcept;

    std::array<SlabDescriptor, kMaximumSlabs> slabs_{};
};

} // namespace memguard::alloc
