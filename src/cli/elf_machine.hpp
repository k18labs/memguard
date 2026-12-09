#pragma once

#include <cstdint>
#include <elf.h>

namespace memguard::cli::detail {

[[nodiscard]] constexpr bool supports_elf_machine(const std::uint16_t machine) noexcept {
    return machine == EM_X86_64 || machine == EM_AARCH64;
}

} // namespace memguard::cli::detail
