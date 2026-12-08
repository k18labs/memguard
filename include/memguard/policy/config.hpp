#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace memguard::policy {

enum class Profile : std::uint8_t {
    performance,
    balanced,
    hardened,
    diagnostic,
};

enum class GuardPageMode : std::uint8_t {
    off,
    sampled,
    increased,
    all,
};

enum class StackTraceMode : std::uint8_t {
    off,
    sampled,
    all,
};

enum class ReportFormat : std::uint8_t {
    json,
    sarif,
};

struct RuntimeConfig {
    std::uint32_t schema_version{1};
    Profile profile{Profile::balanced};
    bool strict{true};
    bool thread_cache{false};
    bool metadata_validation{true};
    GuardPageMode guard_pages{GuardPageMode::sampled};
    bool redzones{true};
    bool quarantine{true};
    bool secure_clear{false};
    std::uint64_t quarantine_max_bytes{67'108'864};
    bool diagnostics_enabled{true};
    bool allocation_tracking{true};
    StackTraceMode stack_traces{StackTraceMode::sampled};
    ReportFormat report_format{ReportFormat::json};
    std::string report_output{"./memguard-reports"};
    std::uint64_t max_report_bytes{1'048'576};
    bool include_memory_contents{false};
    bool include_environment{false};
    bool include_absolute_paths{false};
    std::uint64_t max_tracked_bytes{1'073'741'824};
};

struct ConfigError {
    std::size_t line{0};
    std::array<char, 160> message{};
};

// Parses the supported schema-version-1 TOML subset. The output changes only on success.
[[nodiscard]] bool parse_config(std::string_view toml,
                                RuntimeConfig* result,
                                ConfigError* error) noexcept;

[[nodiscard]] bool validate_config(const RuntimeConfig& config,
                                   ConfigError* error) noexcept;

} // namespace memguard::policy
