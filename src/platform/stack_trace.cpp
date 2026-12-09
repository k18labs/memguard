#include "memguard/platform/stack_trace.hpp"

#include <algorithm>
#include <array>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#elif defined(__linux__)
#include <execinfo.h>
#endif

namespace memguard::platform {

std::size_t capture_stack_trace(std::uint64_t* const frames,
                                const std::size_t capacity) noexcept {
    if (frames == nullptr || capacity == 0) return 0;
    const std::size_t bounded_capacity = std::min(capacity, kMaximumStackTraceFrames);
#if defined(_WIN32)
    std::array<void*, kMaximumStackTraceFrames> addresses{};
    const USHORT count = CaptureStackBackTrace(
        0, static_cast<DWORD>(bounded_capacity), addresses.data(), nullptr);
    for (std::size_t index = 0; index < count; ++index) {
        frames[index] = static_cast<std::uint64_t>(
            reinterpret_cast<std::uintptr_t>(addresses[index]));
    }
    return static_cast<std::size_t>(count);
#elif defined(__linux__)
    std::array<void*, kMaximumStackTraceFrames> addresses{};
    const int count = ::backtrace(addresses.data(), static_cast<int>(bounded_capacity));
    if (count <= 0) return 0;
    for (int index = 0; index < count; ++index) {
        frames[static_cast<std::size_t>(index)] = static_cast<std::uint64_t>(
            reinterpret_cast<std::uintptr_t>(addresses[static_cast<std::size_t>(index)]));
    }
    return static_cast<std::size_t>(count);
#else
    return 0;
#endif
}

} // namespace memguard::platform
