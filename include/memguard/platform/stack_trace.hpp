#pragma once

#include <cstddef>
#include <cstdint>

namespace memguard::platform {

inline constexpr std::size_t kMaximumStackTraceFrames = 8;

// Captures return addresses only. It does not allocate report strings or symbolize frames.
[[nodiscard]] std::size_t capture_stack_trace(
    std::uint64_t* frames, std::size_t capacity) noexcept;

// Writes one base per captured frame when module_bases is supplied.
[[nodiscard]] std::size_t capture_stack_trace(
    std::uint64_t* frames, std::uint64_t* module_bases, std::size_t capacity) noexcept;

// Returns zero when the address does not belong to a loaded image.
[[nodiscard]] std::uint64_t module_base_for_address(std::uint64_t address) noexcept;

} // namespace memguard::platform
