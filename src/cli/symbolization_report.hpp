#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace memguard::cli {

inline constexpr std::size_t kMaximumSymbolizationReportBytes = 1024 * 1024;

struct InspectReportSummary {
    std::string profile;
    std::uint64_t dropped = 0;
    std::uint64_t omitted = 0;
    std::size_t event_count = 0;
};

struct ReportedFrame {
    std::uint64_t event_index = 0;
    std::uint64_t frame_index = 0;
    std::uint64_t address = 0;
    std::uint64_t module_base = 0;
};

enum class SymbolizationStatus { unresolved, resolved, invalid };

struct SymbolizedFrame {
    ReportedFrame frame;
    SymbolizationStatus status = SymbolizationStatus::unresolved;
    std::string function;
    std::string file;
    std::uint64_t line = 0;
};

std::optional<std::uint64_t> parse_hex_address(std::string_view text) noexcept;

bool parse_inspect_report(std::string_view input, InspectReportSummary* summary) noexcept;

// No offset exists for an unknown module or a base above the captured address.
std::optional<std::uint64_t> checked_module_offset(const ReportedFrame& frame) noexcept;

bool parse_symbolization_report(std::string_view input, std::vector<ReportedFrame>* frames,
                                 std::string* format) noexcept;

bool build_symbolization_report(std::string_view source_format,
                                 std::span<const SymbolizedFrame> frames,
                                 std::string* output) noexcept;

} // namespace memguard::cli
