#pragma once

#include <cstddef>
#include <utility>

namespace memguard::platform {

struct MemoryCapabilities {
    std::size_t page_size;
    std::size_t allocation_granularity;
    bool non_executable_pages;
};

enum class PageAccess {
    no_access,
    read_only,
    read_write,
};

class VirtualRegion final {
public:
    VirtualRegion() noexcept = default;
    VirtualRegion(const VirtualRegion&) = delete;
    VirtualRegion& operator=(const VirtualRegion&) = delete;
    VirtualRegion(VirtualRegion&& other) noexcept;
    VirtualRegion& operator=(VirtualRegion&&) = delete;
    ~VirtualRegion() noexcept;

    [[nodiscard]] void* data() const noexcept { return base_; }
    [[nodiscard]] std::size_t size() const noexcept { return size_; }
    [[nodiscard]] explicit operator bool() const noexcept { return base_ != nullptr; }

private:
    void* base_{nullptr};
    std::size_t size_{0};

    friend bool reserve(std::size_t bytes, VirtualRegion* region) noexcept;
    friend bool commit(const VirtualRegion& region,
                       std::size_t offset,
                       std::size_t bytes) noexcept;
    friend bool protect(const VirtualRegion& region,
                        std::size_t offset,
                        std::size_t bytes,
                        PageAccess access) noexcept;
    friend bool release(VirtualRegion* region) noexcept;
};

[[nodiscard]] MemoryCapabilities memory_capabilities() noexcept;

// Reserves a page-rounded, non-accessible region in an empty handle. The output remains empty
// when reservation fails; passing a handle that already owns a region is rejected.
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
