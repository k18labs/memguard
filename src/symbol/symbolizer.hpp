#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

namespace memguard::symbol {

enum class SymbolizationStatus { unresolved, resolved, invalid };

struct SymbolizationResult {
    SymbolizationStatus status = SymbolizationStatus::unresolved;
    std::string function;
    std::string file;
    std::uint64_t line = 0;
};

// Some demangled names embed a source location. Only admit a slash as
// part of the division operators.
inline bool is_path_free_function_name(const std::string_view name) noexcept {
    const auto separator = name.find_first_of("/\\");
    if (separator == std::string_view::npos) return true;

    const auto prefix = name.substr(0, separator);
    const auto suffix = name.substr(separator);
    return (prefix == "operator" || prefix.ends_with("::operator")) &&
           (suffix == "/" || suffix == "/=");
}

SymbolizationResult symbolize_image(const std::filesystem::path& image,
                                     std::uint64_t module_base, std::uint64_t address) noexcept;

} // namespace memguard::symbol
