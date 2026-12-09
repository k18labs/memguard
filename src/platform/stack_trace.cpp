#include "memguard/platform/stack_trace.hpp"

#include <algorithm>
#include <array>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#elif defined(__linux__)
#include <dlfcn.h>
#include <execinfo.h>
#endif

namespace memguard::platform {

std::uint64_t module_base_for_address(const std::uint64_t address) noexcept {
    if (address == 0) return 0;
#if defined(_WIN32)
    MEMORY_BASIC_INFORMATION information{};
    if (VirtualQuery(reinterpret_cast<const void*>(static_cast<std::uintptr_t>(address)),
                     &information, sizeof(information)) == 0 ||
        information.Type != MEM_IMAGE) {
        return 0;
    }
    const auto base = reinterpret_cast<std::uintptr_t>(information.AllocationBase);
#elif defined(__linux__)
    Dl_info information{};
    if (::dladdr(reinterpret_cast<const void*>(static_cast<std::uintptr_t>(address)),
                 &information) == 0) {
        return 0;
    }
    const auto base = reinterpret_cast<std::uintptr_t>(information.dli_fbase);
#else
    const std::uintptr_t base = 0;
#endif
    return static_cast<std::uint64_t>(base);
}

std::size_t capture_stack_trace(std::uint64_t* const frames,
                                std::uint64_t* const module_bases,
                                const std::size_t capacity) noexcept {
    if (frames == nullptr || capacity == 0) return 0;
#if defined(_WIN32) || defined(__linux__)
    const std::size_t bounded_capacity = std::min(capacity, kMaximumStackTraceFrames);
    std::array<void*, kMaximumStackTraceFrames> addresses{};
#if defined(_WIN32)
    const auto count = static_cast<std::size_t>(CaptureStackBackTrace(
        0, static_cast<DWORD>(bounded_capacity), addresses.data(), nullptr));
#else
    const int captured = ::backtrace(addresses.data(), static_cast<int>(bounded_capacity));
    const auto count = captured > 0 ? static_cast<std::size_t>(captured) : 0;
#endif
    for (std::size_t index = 0; index < count; ++index) {
        frames[index] = static_cast<std::uint64_t>(
            reinterpret_cast<std::uintptr_t>(addresses[index]));
        if (module_bases != nullptr) {
            module_bases[index] = module_base_for_address(frames[index]);
        }
    }
    return count;
#else
    static_cast<void>(module_bases);
    return 0;
#endif
}

std::size_t capture_stack_trace(std::uint64_t* const frames,
                                const std::size_t capacity) noexcept {
    return capture_stack_trace(frames, nullptr, capacity);
}

} // namespace memguard::platform
