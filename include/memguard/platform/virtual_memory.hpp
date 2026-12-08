#pragma once

#include <cstddef>

namespace memguard::platform {

struct MemoryCapabilities {
    std::size_t page_size;
    std::size_t allocation_granularity;
    bool non_executable_pages;
};

struct VirtualRegion {
    void* base;
    std::size_t size;
};

enum class PageAccess {
    no_access,
    read_only,
    read_write,
};

[[nodiscard]] MemoryCapabilities memory_capabilities() noexcept;

// Reserves a page-rounded, non-accessible region. The output is cleared on failure.
[[nodiscard]] bool reserve(std::size_t bytes, VirtualRegion* region) noexcept;

// Commits page-aligned bytes as read-write memory inside a reserved region.
[[nodiscard]] bool commit(const VirtualRegion& region,
                          std::size_t offset,
                          std::size_t bytes) noexcept;

// Changes access on committed, page-aligned bytes. Execute access is intentionally unavailable.
[[nodiscard]] bool protect(const VirtualRegion& region,
                           std::size_t offset,
                           std::size_t bytes,
                           PageAccess access) noexcept;

[[nodiscard]] bool release(VirtualRegion* region) noexcept;

} // namespace memguard::platform
