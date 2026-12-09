#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

namespace memguard::symbol {

enum class SymbolizationStatus { unresolved, resolved, invalid };

struct SymbolizationResult {
    SymbolizationStatus status = SymbolizationStatus::unresolved;
    std::string function;
    std::string file;
    std::uint64_t line = 0;
};

SymbolizationResult symbolize_image(const std::filesystem::path& image,
                                     std::uint64_t module_base, std::uint64_t address) noexcept;

} // namespace memguard::symbol
