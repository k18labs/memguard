#include "memguard/platform/virtual_memory.hpp"

#include "memguard/core/checked_math.hpp"

#include <cstdint>
#include <utility>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#elif defined(__linux__)
#include <sys/mman.h>
#include <unistd.h>
#else
#error "memguard virtual memory is currently implemented for Windows and Linux only"
#endif

namespace memguard::platform {
namespace {

bool round_up_to_page(const std::size_t bytes, std::size_t* const rounded) noexcept {
    const std::size_t page_size = memory_capabilities().page_size;
    if (page_size == 0 || rounded == nullptr) {
        return false;
    }
    const std::size_t remainder = bytes % page_size;
    if (remainder == 0) {
        *rounded = bytes;
        return true;
    }
    return core::checked_add(bytes, page_size - remainder, rounded);
}

bool valid_range(const VirtualRegion& region,
                 const std::size_t offset,
                 const std::size_t bytes) noexcept {
    const std::size_t page_size = memory_capabilities().page_size;
    return region.data() != nullptr && region.size() != 0 && bytes != 0 && page_size != 0 &&
           offset % page_size == 0 && bytes % page_size == 0 && offset <= region.size() &&
           bytes <= region.size() - offset;
}

void* address_at(const VirtualRegion& region, const std::size_t offset) noexcept {
    return static_cast<void*>(static_cast<std::byte*>(region.data()) + offset);
}

} // namespace

VirtualRegion::VirtualRegion(VirtualRegion&& other) noexcept
    : base_(std::exchange(other.base_, nullptr)),
      size_(std::exchange(other.size_, 0)) {}

VirtualRegion::~VirtualRegion() noexcept {
    if (base_ != nullptr) {
        static_cast<void>(release(this));
    }
}

MemoryCapabilities memory_capabilities() noexcept {
#if defined(_WIN32)
    SYSTEM_INFO info{};
    GetSystemInfo(&info);
    return MemoryCapabilities{static_cast<std::size_t>(info.dwPageSize),
                              static_cast<std::size_t>(info.dwAllocationGranularity), true};
#else
    const long page_size = sysconf(_SC_PAGESIZE);
    if (page_size <= 0) {
        return MemoryCapabilities{0, 0, false};
    }
    const auto size = static_cast<std::size_t>(page_size);
    return MemoryCapabilities{size, size, true};
#endif
}

bool reserve(const std::size_t bytes, VirtualRegion* const region) noexcept {
    if (region == nullptr) {
        return false;
    }
    if (region->base_ != nullptr || region->size_ != 0) {
        return false;
    }

    std::size_t rounded = 0;
    if (bytes == 0 || !round_up_to_page(bytes, &rounded)) {
        return false;
    }

#if defined(_WIN32)
    void* const base = VirtualAlloc(nullptr, rounded, MEM_RESERVE, PAGE_NOACCESS);
#else
    void* const base = mmap(nullptr, rounded, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (base == MAP_FAILED) {
        return false;
    }
    if (base == nullptr) {
        static_cast<void>(munmap(base, rounded));
        return false;
    }
#endif
    if (base == nullptr) {
        return false;
    }

    region->base_ = base;
    region->size_ = rounded;
    return true;
}

bool commit(const VirtualRegion& region,
            const std::size_t offset,
            const std::size_t bytes) noexcept {
    if (!valid_range(region, offset, bytes)) {
        return false;
    }
#if defined(_WIN32)
    return VirtualAlloc(address_at(region, offset), bytes, MEM_COMMIT, PAGE_READWRITE) != nullptr;
#else
    return mprotect(address_at(region, offset), bytes, PROT_READ | PROT_WRITE) == 0;
#endif
}

bool protect(const VirtualRegion& region,
             const std::size_t offset,
             const std::size_t bytes,
             const PageAccess access) noexcept {
    if (!valid_range(region, offset, bytes)) {
        return false;
    }
#if defined(_WIN32)
    DWORD protection = PAGE_NOACCESS;
    switch (access) {
    case PageAccess::no_access:
        protection = PAGE_NOACCESS;
        break;
    case PageAccess::read_only:
        protection = PAGE_READONLY;
        break;
    case PageAccess::read_write:
        protection = PAGE_READWRITE;
        break;
    default:
        return false;
    }
    DWORD previous = 0;
    return VirtualProtect(address_at(region, offset), bytes, protection, &previous) != 0;
#else
    int protection = PROT_NONE;
    switch (access) {
    case PageAccess::no_access:
        protection = PROT_NONE;
        break;
    case PageAccess::read_only:
        protection = PROT_READ;
        break;
    case PageAccess::read_write:
        protection = PROT_READ | PROT_WRITE;
        break;
    default:
        return false;
    }
    return mprotect(address_at(region, offset), bytes, protection) == 0;
#endif
}

bool release(VirtualRegion* const region) noexcept {
    if (region == nullptr || region->base_ == nullptr || region->size_ == 0) {
        return false;
    }
#if defined(_WIN32)
    const bool released = VirtualFree(region->base_, 0, MEM_RELEASE) != 0;
#else
    const bool released = munmap(region->base_, region->size_) == 0;
#endif
    if (released) {
        region->base_ = nullptr;
        region->size_ = 0;
    }
    return released;
}

} // namespace memguard::platform
