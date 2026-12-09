#pragma once

#include <cstddef>
#include <cstdint>

namespace memguard::platform {

inline constexpr std::size_t kFaultRegionRegistryCapacity = 16'384;

enum class FaultRegionKind : std::uintptr_t {
    none = 0,
    guarded = 1,
    quarantined = 2,
};

enum class FaultClassification : std::uint8_t {
    suspected,
    guard_page_access,
    quarantined_mapping_access,
};

// Writers are serialized independently of allocator shards. A handler-side read either observes
// one complete registry version or returns suspected; it never retries or waits for a writer.
[[nodiscard]] bool publish_fault_region(std::size_t owner_index,
                                        std::uintptr_t mapping_begin,
                                        std::uintptr_t mapping_end,
                                        std::uintptr_t accessible_begin,
                                        std::uintptr_t accessible_end,
                                        FaultRegionKind kind) noexcept;
[[nodiscard]] bool clear_fault_region(std::size_t owner_index) noexcept;
[[nodiscard]] FaultClassification classify_fault_address(std::uintptr_t address) noexcept;

} // namespace memguard::platform
