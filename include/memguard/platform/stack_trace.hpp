#pragma once

#include <cstddef>
#include <cstdint>

namespace memguard::platform {

inline constexpr std::size_t kMaximumStackTraceFrames = 8;

// Captures return addresses only. It does not allocate report strings or symbolize frames.
[[nodiscard]] std::size_t capture_stack_trace(
    std::uint64_t* frames, std::size_t capacity) noexcept;

} // namespace memguard::platform
