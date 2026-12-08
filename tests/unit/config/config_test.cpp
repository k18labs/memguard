#include "memguard/policy/config.hpp"

#include <iostream>
#include <string_view>

namespace {

int failures = 0;

void expect(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        ++failures;
    }
}

bool rejects(std::string_view input, const char* message) {
    memguard::policy::RuntimeConfig config{};
    memguard::policy::ConfigError error{};
    const bool accepted = memguard::policy::parse_config(input, &config, &error);
    expect(!accepted, message);
    expect(error.message[0] != '\0', "parse failure includes an error message");
    return !accepted;
}

constexpr std::string_view documented_config = R"toml(
schema_version = 1
[runtime]
profile = "balanced"
strict = true
[allocator]
thread_cache = false
metadata_validation = true
[protection]
guard_pages = "sampled"
redzones = true
quarantine = true
secure_clear = false
[quarantine]
max_bytes = 67108864
[diagnostics]
enabled = true
allocation_tracking = true
stack_traces = "sampled"
format = "json"
output = "./memguard-reports"
max_report_bytes = 1048576
[privacy]
include_memory_contents = false
include_environment = false
include_absolute_paths = false
[limits]
max_tracked_bytes = 1073741824
)toml";

void test_documented_configuration() {
    using namespace memguard::policy;
    RuntimeConfig config{};
    ConfigError error{};
    expect(parse_config(documented_config, &config, &error),
           "the DESIGN.md configuration parses");
    expect(config.schema_version == 1 && config.profile == Profile::balanced,
           "schema and profile are retained");
    expect(config.strict && !config.thread_cache && config.metadata_validation,
           "runtime and allocator options are retained");
    expect(config.guard_pages == GuardPageMode::sampled && config.redzones &&
               config.quarantine && !config.secure_clear,
           "protection options are retained");
    expect(config.quarantine_max_bytes == 67108864,
           "quarantine bound is retained");
    expect(config.diagnostics_enabled && config.allocation_tracking &&
               config.stack_traces == StackTraceMode::sampled &&
               config.report_format == ReportFormat::json,
           "diagnostic options are retained");
    expect(config.report_output == "./memguard-reports" &&
               config.max_report_bytes == 1048576 &&
               config.max_tracked_bytes == 1073741824,
           "output path and byte limits are retained");
    expect(!config.include_memory_contents && !config.include_environment &&
               !config.include_absolute_paths,
           "privacy options match the design defaults");
}

void test_profile_defaults() {
    using namespace memguard::policy;
    RuntimeConfig config{};
    ConfigError error{};
    expect(parse_config("schema_version = 1\n", &config, &error),
           "version-only config uses defaults");
    expect(config.profile == Profile::balanced && config.guard_pages == GuardPageMode::sampled &&
               config.quarantine && config.redzones &&
               config.stack_traces == StackTraceMode::sampled,
           "version-only config uses balanced defaults");

    constexpr std::string_view profiles[] = {
        "performance", "balanced", "hardened", "diagnostic"};
    for (const auto profile : profiles) {
        std::string_view input;
        if (profile == "performance") {
            input = "schema_version=1\n[runtime]\nprofile=\"performance\"\n";
        } else if (profile == "balanced") {
            input = "schema_version=1\n[runtime]\nprofile=\"balanced\"\n";
        } else if (profile == "hardened") {
            input = "schema_version=1\n[runtime]\nprofile=\"hardened\"\n";
        } else {
            input = "schema_version=1\n[runtime]\nprofile=\"diagnostic\"\n";
        }
        expect(parse_config(input, &config, &error), "named profile defaults parse");
        if (profile == "performance") {
            expect(config.guard_pages == GuardPageMode::off && !config.redzones &&
                       !config.quarantine && config.stack_traces == StackTraceMode::off,
                   "performance defaults keep optional hardening and tracing off");
        } else if (profile == "hardened") {
            expect(config.guard_pages == GuardPageMode::increased && config.redzones &&
                       config.quarantine,
                   "hardened defaults enable increased guards and quarantine");
        } else if (profile == "diagnostic") {
            expect(config.stack_traces == StackTraceMode::all && config.diagnostics_enabled,
                   "diagnostic defaults enable detailed tracing");
        }
    }
}

void test_comments_and_quoted_output() {
    using namespace memguard::policy;
    RuntimeConfig config{};
    ConfigError error{};
    constexpr std::string_view input = R"toml(schema_version = 1 # version
[diagnostics]
output = "reports/#daily = \"quoted\"" # trailing comment
)toml";
    expect(parse_config(input, &config, &error),
           "comments and escaped strings are accepted");
    expect(config.report_output == "reports/#daily = \"quoted\"",
           "comment markers and equals inside strings are preserved");
}

void test_toml_string_forms() {
    using namespace memguard::policy;
    RuntimeConfig config{};
    ConfigError error{};
    constexpr std::string_view literal =
        "schema_version=1\n[diagnostics]\noutput='reports/#literal' # comment\n";
    expect(parse_config(literal, &config, &error), "literal TOML strings are accepted");
    expect(config.report_output == "reports/#literal",
           "comments inside literal strings are retained");

    constexpr std::string_view unicode = R"toml(schema_version=1
[diagnostics]
output="reports/\u00E9 # path = \"quoted\"" # comment
)toml";
    expect(parse_config(unicode, &config, &error), "valid Unicode escapes are accepted");
    expect(config.report_output == std::string("reports/\xC3\xA9 # path = \"quoted\""),
           "Unicode escapes decode to UTF-8 and escaped quotes are retained");
}

void test_schema_errors() {
    rejects("", "missing version is rejected");
    rejects("schema_version = 2\n", "unsupported schema version is rejected");
    rejects("schema_version = \"1\"\n", "wrong schema version type is rejected");
    rejects("schema_version = 1\nschema_version = 1\n",
            "duplicate root keys are rejected");
    rejects("schema_version = 1\n[runtime]\nprofile=\"balanced\"\n[runtime]\n",
            "duplicate tables are rejected");
    rejects("schema_version = 1\n[runtime]\nstrict=true\nstrict=false\n",
            "duplicate keys are rejected");
    rejects("schema_version = 1\n[runtime]\nunknown=true\n",
            "unknown keys are rejected");
    rejects("schema_version = 1\n[unknown]\nvalue=true\n",
            "unknown tables are rejected");
    rejects("schema_version = 1\n[runtime]\nprofile=\"balanced\n",
            "unterminated strings are rejected");
    rejects("schema_version=1\n[diagnostics]\noutput=\"reports/\"bad\"\"\n",
            "unescaped quotes inside basic strings are rejected");
    rejects("schema_version=1\n[diagnostics]\noutput=\"reports/\\uD800\"\n",
            "invalid Unicode surrogate escapes are rejected");
    rejects("schema_version = 1\n[allocator]\nthread_cache=1\n",
            "wrong boolean type is rejected");
}

void test_bounds_and_incompatible_values() {
    rejects("schema_version = 1\n[limits]\nmax_tracked_bytes=0\n",
            "zero tracked-byte limit is rejected");
    rejects("schema_version = 1\n[limits]\nmax_tracked_bytes=1099511627777\n",
            "tracked-byte limit above one tebibyte is rejected");
    rejects("schema_version = 1\n[diagnostics]\nmax_report_bytes=0\n",
            "zero report-size limit is rejected");
    rejects("schema_version = 1\n[quarantine]\nmax_bytes=0\n",
            "enabled quarantine with no capacity is rejected");
    rejects("schema_version = 1\n[allocator]\nmetadata_validation=false\n",
            "disabled required metadata validation is rejected");
    rejects("schema_version = 1\n[runtime]\nprofile=\"performance\"\n"
            "[protection]\nredzones=true\n",
            "performance profile cannot enable redzones");
    rejects("schema_version = 1\n[diagnostics]\nenabled=false\n",
            "disabled diagnostics cannot retain enabled tracking or traces");
    rejects("schema_version = 1\n[privacy]\ninclude_memory_contents=true\n",
            "unsupported memory-content reporting is rejected");
    rejects("schema_version = 1\n[privacy]\ninclude_environment=true\n",
            "unsupported environment reporting is rejected");
    rejects("schema_version = 1\n[privacy]\ninclude_absolute_paths=true\n",
            "unsupported absolute-path reporting is rejected");
}

void test_output_is_unchanged_on_failure() {
    memguard::policy::RuntimeConfig config{};
    config.report_output = "keep-me";
    memguard::policy::ConfigError error{};
    expect(!memguard::policy::parse_config("schema_version=2", &config, &error),
           "invalid config fails");
    expect(config.report_output == "keep-me",
           "failed parse leaves the result unchanged");
    expect(!memguard::policy::parse_config("schema_version=1", nullptr, &error),
           "null output is rejected");
}

void test_direct_config_validation() {
    using namespace memguard::policy;
    RuntimeConfig config{};
    ConfigError error{};
    expect(validate_config(config, &error), "balanced direct config is valid");
    config.profile = Profile::performance;
    expect(!validate_config(config, &error),
           "direct config rejects values incompatible with its profile");
    expect(error.message[0] != '\0', "direct config failure reports a reason");
    expect(validate_config(RuntimeConfig{}, nullptr),
           "direct config validation accepts a null optional error output");
    config = RuntimeConfig{};
    config.schema_version = 2;
    expect(!validate_config(config, &error), "direct config rejects unsupported schema versions");
    config = RuntimeConfig{};
    config.profile = static_cast<Profile>(255);
    expect(!validate_config(config, &error), "direct config rejects invalid profile values");
    config = RuntimeConfig{};
    config.guard_pages = static_cast<GuardPageMode>(255);
    expect(!validate_config(config, &error), "direct config rejects invalid guard modes");
    config = RuntimeConfig{};
    config.stack_traces = static_cast<StackTraceMode>(255);
    expect(!validate_config(config, &error), "direct config rejects invalid stack modes");
    config = RuntimeConfig{};
    config.report_format = static_cast<ReportFormat>(255);
    expect(!validate_config(config, &error), "direct config rejects invalid report formats");
    config = RuntimeConfig{};
    config.include_memory_contents = true;
    expect(!validate_config(config, &error), "direct config rejects memory-content reporting");
    config = RuntimeConfig{};
    config.include_environment = true;
    expect(!validate_config(config, &error), "direct config rejects environment reporting");
    config = RuntimeConfig{};
    config.include_absolute_paths = true;
    expect(!validate_config(config, &error), "direct config rejects absolute-path reporting");
}

} // namespace

int main() {
    test_documented_configuration();
    test_profile_defaults();
    test_comments_and_quoted_output();
    test_toml_string_forms();
    test_schema_errors();
    test_bounds_and_incompatible_values();
    test_output_is_unchanged_on_failure();
    test_direct_config_validation();
    if (failures != 0) {
        std::cerr << failures << " configuration assertion(s) failed\n";
        return 1;
    }
    std::cout << "configuration tests passed\n";
    return 0;
}
