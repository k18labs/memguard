#pragma once

#include <cstdint>
#include <windows.h>
#include <winnt.h>

namespace memguard::cli::detail {

[[nodiscard]] constexpr bool supports_pe_machine(const std::uint16_t machine) noexcept {
    return machine == IMAGE_FILE_MACHINE_AMD64 || machine == IMAGE_FILE_MACHINE_ARM64;
}

} // namespace memguard::cli::detail
