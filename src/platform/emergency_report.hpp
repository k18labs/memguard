#pragma once

#include <string_view>

namespace memguard::platform {

// Writes a short, preformatted message to stderr without allocation or locks.
void emergency_report(std::string_view message) noexcept;
[[noreturn]] void emergency_terminate(int exit_code) noexcept;

} // namespace memguard::platform
