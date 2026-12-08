#include "memguard/policy/config.hpp"

#include <array>
#include <charconv>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace memguard::policy {
namespace {

constexpr std::size_t kMaximumConfigBytes = 64 * 1024;
constexpr std::size_t kMaximumLineBytes = 4096;
constexpr std::size_t kMaximumLines = 512;
constexpr std::size_t kMaximumPathBytes = 4096;
constexpr std::uint64_t kMaximumTrackedBytes = std::uint64_t{1} << 40;
constexpr std::uint64_t kMaximumQuarantineBytes = std::uint64_t{1} << 40;
constexpr std::uint64_t kMaximumReportBytes = std::uint64_t{1} << 30;

enum class Section : std::uint8_t {
    root,
    runtime,
    allocator,
    protection,
    quarantine,
    diagnostics,
    privacy,
    limits,
    count,
};

enum class Field : std::uint8_t {
    schema_version,
    profile,
    strict,
    thread_cache,
    metadata_validation,
    guard_pages,
    redzones,
    quarantine_enabled,
    secure_clear,
    quarantine_max_bytes,
    diagnostics_enabled,
    allocation_tracking,
    stack_traces,
    report_format,
    report_output,
    max_report_bytes,
    include_memory_contents,
    include_environment,
    include_absolute_paths,
    max_tracked_bytes,
    count,
};

struct KeyDescriptor {
    std::string_view section;
    std::string_view name;
    Field field;
};

constexpr std::array<KeyDescriptor, static_cast<std::size_t>(Field::count)> kKeys{{
    {"", "schema_version", Field::schema_version},
    {"runtime", "profile", Field::profile},
    {"runtime", "strict", Field::strict},
    {"allocator", "thread_cache", Field::thread_cache},
    {"allocator", "metadata_validation", Field::metadata_validation},
    {"protection", "guard_pages", Field::guard_pages},
    {"protection", "redzones", Field::redzones},
    {"protection", "quarantine", Field::quarantine_enabled},
    {"protection", "secure_clear", Field::secure_clear},
    {"quarantine", "max_bytes", Field::quarantine_max_bytes},
    {"diagnostics", "enabled", Field::diagnostics_enabled},
    {"diagnostics", "allocation_tracking", Field::allocation_tracking},
    {"diagnostics", "stack_traces", Field::stack_traces},
    {"diagnostics", "format", Field::report_format},
    {"diagnostics", "output", Field::report_output},
    {"diagnostics", "max_report_bytes", Field::max_report_bytes},
    {"privacy", "include_memory_contents", Field::include_memory_contents},
    {"privacy", "include_environment", Field::include_environment},
    {"privacy", "include_absolute_paths", Field::include_absolute_paths},
    {"limits", "max_tracked_bytes", Field::max_tracked_bytes},
}};

struct Overrides {
    std::optional<std::uint32_t> schema_version;
    std::optional<Profile> profile;
    std::optional<bool> strict;
    std::optional<bool> thread_cache;
    std::optional<bool> metadata_validation;
    std::optional<GuardPageMode> guard_pages;
    std::optional<bool> redzones;
    std::optional<bool> quarantine;
    std::optional<bool> secure_clear;
    std::optional<std::uint64_t> quarantine_max_bytes;
    std::optional<bool> diagnostics_enabled;
    std::optional<bool> allocation_tracking;
    std::optional<StackTraceMode> stack_traces;
    std::optional<ReportFormat> report_format;
    std::optional<std::string> report_output;
    std::optional<std::uint64_t> max_report_bytes;
    std::optional<bool> include_memory_contents;
    std::optional<bool> include_environment;
    std::optional<bool> include_absolute_paths;
    std::optional<std::uint64_t> max_tracked_bytes;
};

void set_error(ConfigError* const error,
               const std::size_t line,
               const char* const message) noexcept {
    if (error == nullptr) {
        return;
    }
    error->line = line;
    std::snprintf(error->message.data(), error->message.size(), "%s", message);
}

void clear_error(ConfigError* const error) noexcept {
    if (error != nullptr) {
        *error = ConfigError{};
    }
}

std::string_view trim(std::string_view text) noexcept {
    constexpr std::string_view whitespace = " \t\r\n";
    const auto first = text.find_first_not_of(whitespace);
    if (first == std::string_view::npos) {
        return {};
    }
    const auto last = text.find_last_not_of(whitespace);
    return text.substr(first, last - first + 1);
}

std::string_view without_comment(std::string_view line) noexcept {
    bool in_basic_string = false;
    bool in_literal_string = false;
    bool escaped = false;
    for (std::size_t i = 0; i < line.size(); ++i) {
        const char character = line[i];
        if (in_basic_string) {
            if (escaped) {
                escaped = false;
            } else if (character == '\\') {
                escaped = true;
            } else if (character == '"') {
                in_basic_string = false;
            }
        } else if (in_literal_string) {
            if (character == '\'') {
                in_literal_string = false;
            }
        } else if (character == '"') {
            in_basic_string = true;
        } else if (character == '\'') {
            in_literal_string = true;
        } else if (character == '#') {
            return line.substr(0, i);
        }
    }
    return line;
}

bool parse_boolean(const std::string_view text, bool* const value) noexcept {
    if (text == "true") {
        *value = true;
        return true;
    }
    if (text == "false") {
        *value = false;
        return true;
    }
    return false;
}

bool parse_unsigned(const std::string_view text, std::uint64_t* const value) {
    if (text.empty() || value == nullptr) {
        return false;
    }
    std::size_t index = text[0] == '+' ? 1 : 0;
    if (index == text.size()) {
        return false;
    }
    std::string digits;
    digits.reserve(text.size());
    bool previous_was_digit = false;
    for (; index < text.size(); ++index) {
        const char character = text[index];
        if (character == '_') {
            if (!previous_was_digit || index + 1 == text.size() ||
                text[index + 1] < '0' || text[index + 1] > '9') {
                return false;
            }
            previous_was_digit = false;
            continue;
        }
        if (character < '0' || character > '9') {
            return false;
        }
        digits.push_back(character);
        previous_was_digit = true;
    }
    if (digits.empty()) {
        return false;
    }
    const auto parsed = std::from_chars(digits.data(), digits.data() + digits.size(), *value, 10);
    return parsed.ec == std::errc{} && parsed.ptr == digits.data() + digits.size();
}

void append_utf8(std::string& output, const std::uint32_t codepoint) {
    if (codepoint <= 0x7f) {
        output.push_back(static_cast<char>(codepoint));
    } else if (codepoint <= 0x7ff) {
        output.push_back(static_cast<char>(0xc0 | (codepoint >> 6)));
        output.push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
    } else if (codepoint <= 0xffff) {
        output.push_back(static_cast<char>(0xe0 | (codepoint >> 12)));
        output.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3f)));
        output.push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
    } else {
        output.push_back(static_cast<char>(0xf0 | (codepoint >> 18)));
        output.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3f)));
        output.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3f)));
        output.push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
    }
}

bool parse_hex_codepoint(const std::string_view text,
                         const std::size_t digits,
                         std::uint32_t* const value) noexcept {
    if (text.size() < digits || value == nullptr) {
        return false;
    }
    std::uint32_t result = 0;
    for (std::size_t i = 0; i < digits; ++i) {
        const char character = text[i];
        std::uint32_t nibble = 0;
        if (character >= '0' && character <= '9') {
            nibble = static_cast<std::uint32_t>(character - '0');
        } else if (character >= 'a' && character <= 'f') {
            nibble = static_cast<std::uint32_t>(character - 'a' + 10);
        } else if (character >= 'A' && character <= 'F') {
            nibble = static_cast<std::uint32_t>(character - 'A' + 10);
        } else {
            return false;
        }
        result = (result << 4) | nibble;
    }
    *value = result;
    return true;
}

bool valid_utf8(const std::string_view text) noexcept {
    for (std::size_t i = 0; i < text.size();) {
        const auto first = static_cast<unsigned char>(text[i]);
        if (first <= 0x7f) {
            ++i;
            continue;
        }
        std::size_t count = 0;
        std::uint32_t value = 0;
        if (first >= 0xc2 && first <= 0xdf) {
            count = 2;
            value = first & 0x1f;
        } else if (first >= 0xe0 && first <= 0xef) {
            count = 3;
            value = first & 0x0f;
        } else if (first >= 0xf0 && first <= 0xf4) {
            count = 4;
            value = first & 0x07;
        } else {
            return false;
        }
        if (i + count > text.size()) {
            return false;
        }
        for (std::size_t offset = 1; offset < count; ++offset) {
            const auto next = static_cast<unsigned char>(text[i + offset]);
            if ((next & 0xc0) != 0x80) {
                return false;
            }
            value = (value << 6) | (next & 0x3f);
        }
        if ((count == 3 && value < 0x800) || (count == 4 && value < 0x10000) ||
            value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff)) {
            return false;
        }
        i += count;
    }
    return true;
}

bool parse_string(const std::string_view text, std::string* const value) {
    if (value == nullptr || text.size() < 2) {
        return false;
    }
    const char quote = text.front();
    if ((quote != '"' && quote != '\'') || text.back() != quote) {
        return false;
    }
    value->clear();
    const auto body = text.substr(1, text.size() - 2);
    if (quote == '\'') {
        for (const unsigned char character : body) {
            if ((character < 0x20 && character != '\t') || character == '\'') {
                return false;
            }
        }
        value->assign(body);
        return valid_utf8(*value);
    }

    for (std::size_t i = 0; i < body.size(); ++i) {
        const unsigned char character = static_cast<unsigned char>(body[i]);
        if ((character < 0x20 && character != '\t') || character == '"') {
            return false;
        }
        if (character != '\\') {
            value->push_back(static_cast<char>(character));
            continue;
        }
        if (++i == body.size()) {
            return false;
        }
        switch (body[i]) {
        case '"': value->push_back('"'); break;
        case '\\': value->push_back('\\'); break;
        case 'b': value->push_back('\b'); break;
        case 't': value->push_back('\t'); break;
        case 'n': value->push_back('\n'); break;
        case 'f': value->push_back('\f'); break;
        case 'r': value->push_back('\r'); break;
        case 'u':
        case 'U': {
            const std::size_t digits = body[i] == 'u' ? 4 : 8;
            std::uint32_t codepoint = 0;
            if (!parse_hex_codepoint(body.substr(i + 1), digits, &codepoint) ||
                codepoint > 0x10ffff || (codepoint >= 0xd800 && codepoint <= 0xdfff)) {
                return false;
            }
            append_utf8(*value, codepoint);
            i += digits;
            break;
        }
        default: return false;
        }
    }
    return valid_utf8(*value);
}

bool parse_profile(const std::string_view text, Profile* const profile) noexcept {
    if (text == "performance") *profile = Profile::performance;
    else if (text == "balanced") *profile = Profile::balanced;
    else if (text == "hardened") *profile = Profile::hardened;
    else if (text == "diagnostic") *profile = Profile::diagnostic;
    else return false;
    return true;
}

bool parse_guard_pages(const std::string_view text, GuardPageMode* const mode) noexcept {
    if (text == "off") *mode = GuardPageMode::off;
    else if (text == "sampled") *mode = GuardPageMode::sampled;
    else if (text == "increased") *mode = GuardPageMode::increased;
    else if (text == "all") *mode = GuardPageMode::all;
    else return false;
    return true;
}

bool parse_stack_traces(const std::string_view text,
                        StackTraceMode* const mode) noexcept {
    if (text == "off") *mode = StackTraceMode::off;
    else if (text == "sampled") *mode = StackTraceMode::sampled;
    else if (text == "all") *mode = StackTraceMode::all;
    else return false;
    return true;
}

bool parse_format(const std::string_view text, ReportFormat* const format) noexcept {
    if (text == "json") *format = ReportFormat::json;
    else if (text == "sarif") *format = ReportFormat::sarif;
    else return false;
    return true;
}

bool parse_section(const std::string_view name, Section* const section) noexcept {
    if (name == "runtime") *section = Section::runtime;
    else if (name == "allocator") *section = Section::allocator;
    else if (name == "protection") *section = Section::protection;
    else if (name == "quarantine") *section = Section::quarantine;
    else if (name == "diagnostics") *section = Section::diagnostics;
    else if (name == "privacy") *section = Section::privacy;
    else if (name == "limits") *section = Section::limits;
    else return false;
    return true;
}

bool find_field(const Section section,
                const std::string_view key,
                Field* const field) noexcept {
    const std::string_view section_name = [&] {
        switch (section) {
        case Section::root: return std::string_view{};
        case Section::runtime: return std::string_view{"runtime"};
        case Section::allocator: return std::string_view{"allocator"};
        case Section::protection: return std::string_view{"protection"};
        case Section::quarantine: return std::string_view{"quarantine"};
        case Section::diagnostics: return std::string_view{"diagnostics"};
        case Section::privacy: return std::string_view{"privacy"};
        case Section::limits: return std::string_view{"limits"};
        case Section::count: return std::string_view{};
        }
        return std::string_view{};
    }();
    for (const auto& descriptor : kKeys) {
        if (descriptor.section == section_name && descriptor.name == key) {
            *field = descriptor.field;
            return true;
        }
    }
    return false;
}

RuntimeConfig defaults_for(const Profile profile) {
    RuntimeConfig config{};
    config.profile = profile;
    switch (profile) {
    case Profile::performance:
        config.guard_pages = GuardPageMode::off;
        config.redzones = false;
        config.quarantine = false;
        config.quarantine_max_bytes = 0;
        config.stack_traces = StackTraceMode::off;
        break;
    case Profile::balanced:
        break;
    case Profile::hardened:
        config.guard_pages = GuardPageMode::increased;
        break;
    case Profile::diagnostic:
        config.guard_pages = GuardPageMode::increased;
        config.stack_traces = StackTraceMode::all;
        break;
    }
    return config;
}

void apply_overrides(const Overrides& overrides, RuntimeConfig* const config) {
    config->schema_version = *overrides.schema_version;
    config->profile = overrides.profile.value_or(Profile::balanced);
    config->strict = overrides.strict.value_or(config->strict);
    config->thread_cache = overrides.thread_cache.value_or(config->thread_cache);
    config->metadata_validation = overrides.metadata_validation.value_or(config->metadata_validation);
    config->guard_pages = overrides.guard_pages.value_or(config->guard_pages);
    config->redzones = overrides.redzones.value_or(config->redzones);
    config->quarantine = overrides.quarantine.value_or(config->quarantine);
    config->secure_clear = overrides.secure_clear.value_or(config->secure_clear);
    config->quarantine_max_bytes = overrides.quarantine_max_bytes.value_or(config->quarantine_max_bytes);
    config->diagnostics_enabled = overrides.diagnostics_enabled.value_or(config->diagnostics_enabled);
    config->allocation_tracking = overrides.allocation_tracking.value_or(config->allocation_tracking);
    config->stack_traces = overrides.stack_traces.value_or(config->stack_traces);
    config->report_format = overrides.report_format.value_or(config->report_format);
    config->report_output = overrides.report_output.value_or(config->report_output);
    config->max_report_bytes = overrides.max_report_bytes.value_or(config->max_report_bytes);
    config->include_memory_contents = overrides.include_memory_contents.value_or(config->include_memory_contents);
    config->include_environment = overrides.include_environment.value_or(config->include_environment);
    config->include_absolute_paths = overrides.include_absolute_paths.value_or(config->include_absolute_paths);
    config->max_tracked_bytes = overrides.max_tracked_bytes.value_or(config->max_tracked_bytes);
}

bool compatible(const RuntimeConfig& config) noexcept {
    const bool valid_profile = config.profile == Profile::performance ||
        config.profile == Profile::balanced || config.profile == Profile::hardened ||
        config.profile == Profile::diagnostic;
    const bool valid_guard_mode = config.guard_pages == GuardPageMode::off ||
        config.guard_pages == GuardPageMode::sampled ||
        config.guard_pages == GuardPageMode::increased || config.guard_pages == GuardPageMode::all;
    const bool valid_stack_mode = config.stack_traces == StackTraceMode::off ||
        config.stack_traces == StackTraceMode::sampled || config.stack_traces == StackTraceMode::all;
    const bool valid_report_format = config.report_format == ReportFormat::json ||
        config.report_format == ReportFormat::sarif;
    if (config.schema_version != 1 || !valid_profile || !valid_guard_mode ||
        !valid_stack_mode || !valid_report_format || !config.metadata_validation ||
        config.include_memory_contents || config.include_environment ||
        config.include_absolute_paths ||
        config.max_tracked_bytes == 0 ||
        config.max_tracked_bytes > kMaximumTrackedBytes ||
        config.quarantine_max_bytes > kMaximumQuarantineBytes ||
        config.max_report_bytes == 0 || config.max_report_bytes > kMaximumReportBytes ||
        config.report_output.empty() || config.report_output.size() > kMaximumPathBytes ||
        config.report_output.find('\0') != std::string::npos) {
        return false;
    }
    if (config.quarantine != (config.quarantine_max_bytes != 0)) {
        return false;
    }
    if (!config.diagnostics_enabled &&
        (config.allocation_tracking || config.stack_traces != StackTraceMode::off)) {
        return false;
    }
    switch (config.profile) {
    case Profile::performance:
        return config.guard_pages == GuardPageMode::off && !config.redzones &&
               !config.quarantine && config.stack_traces == StackTraceMode::off;
    case Profile::balanced:
        return config.guard_pages != GuardPageMode::off && config.redzones && config.quarantine;
    case Profile::hardened:
        return (config.guard_pages == GuardPageMode::increased ||
                config.guard_pages == GuardPageMode::all) &&
               config.redzones && config.quarantine;
    case Profile::diagnostic:
        return (config.guard_pages == GuardPageMode::increased ||
                config.guard_pages == GuardPageMode::all) &&
               config.redzones && config.quarantine && config.diagnostics_enabled &&
               config.stack_traces == StackTraceMode::all;
    }
    return false;
}

bool parse_impl(const std::string_view toml_input,
                RuntimeConfig* const output,
                ConfigError* const error,
                std::size_t* const current_line) {
    if (toml_input.size() > kMaximumConfigBytes) {
        set_error(error, 0, "configuration exceeds 64 KiB limit");
        return false;
    }
    if (output == nullptr) {
        set_error(error, 0, "configuration output pointer is null");
        return false;
    }

    auto toml = toml_input;
    if (toml.size() >= 3 && static_cast<unsigned char>(toml[0]) == 0xef &&
        static_cast<unsigned char>(toml[1]) == 0xbb &&
        static_cast<unsigned char>(toml[2]) == 0xbf) {
        toml.remove_prefix(3);
    }

    Overrides overrides{};
    std::array<bool, static_cast<std::size_t>(Field::count)> seen_fields{};
    std::array<bool, static_cast<std::size_t>(Section::count)> seen_sections{};
    Section section = Section::root;
    std::size_t line_number = 0;
    std::size_t offset = 0;
    while (offset < toml.size()) {
        ++line_number;
        if (line_number > kMaximumLines) {
            set_error(error, line_number, "configuration exceeds 512 lines");
            return false;
        }
        const auto newline = toml.find('\n', offset);
        const auto end = newline == std::string_view::npos ? toml.size() : newline;
        auto line = toml.substr(offset, end - offset);
        offset = newline == std::string_view::npos ? toml.size() : newline + 1;
        *current_line = line_number;
        if (line.size() > kMaximumLineBytes) {
            set_error(error, line_number, "configuration line exceeds 4096 bytes");
            return false;
        }
        line = trim(without_comment(line));
        if (line.empty()) {
            continue;
        }

        if (line.front() == '[') {
            if (line.size() < 3 || line.back() != ']' ||
                line[1] == '[' || line[line.size() - 2] == ']') {
                set_error(error, line_number, "invalid table header");
                return false;
            }
            const auto name = trim(line.substr(1, line.size() - 2));
            Section parsed_section{};
            if (!parse_section(name, &parsed_section)) {
                set_error(error, line_number, "unknown configuration table");
                return false;
            }
            auto& seen = seen_sections[static_cast<std::size_t>(parsed_section)];
            if (seen) {
                set_error(error, line_number, "duplicate configuration table");
                return false;
            }
            seen = true;
            section = parsed_section;
            continue;
        }

        const auto equals = line.find('=');
        if (equals == std::string_view::npos) {
            set_error(error, line_number, "expected key = value");
            return false;
        }
        const auto key = trim(line.substr(0, equals));
        const auto value = trim(line.substr(equals + 1));
        Field field{};
        if (key.empty() || value.empty() || !find_field(section, key, &field)) {
            set_error(error, line_number, "unknown key or missing value");
            return false;
        }
        if (field == Field::schema_version && section != Section::root) {
            set_error(error, line_number, "schema_version must be a root key");
            return false;
        }
        auto& seen = seen_fields[static_cast<std::size_t>(field)];
        if (seen) {
            set_error(error, line_number, "duplicate configuration key");
            return false;
        }
        seen = true;

        std::uint64_t integer = 0;
        bool boolean = false;
        std::string string_value;
        switch (field) {
        case Field::schema_version:
            if (!parse_unsigned(value, &integer) || integer != 1) {
                set_error(error, line_number, "unsupported or invalid schema_version (expected 1)");
                return false;
            }
            overrides.schema_version = 1;
            break;
        case Field::profile: {
            Profile parsed{};
            if (!parse_string(value, &string_value) || !parse_profile(string_value, &parsed)) {
                set_error(error, line_number, "invalid profile string");
                return false;
            }
            overrides.profile = parsed;
            break;
        }
        case Field::strict:
            if (!parse_boolean(value, &boolean)) goto bad_boolean;
            overrides.strict = boolean;
            break;
        case Field::thread_cache:
            if (!parse_boolean(value, &boolean)) goto bad_boolean;
            overrides.thread_cache = boolean;
            break;
        case Field::metadata_validation:
            if (!parse_boolean(value, &boolean)) goto bad_boolean;
            overrides.metadata_validation = boolean;
            break;
        case Field::guard_pages: {
            GuardPageMode parsed{};
            if (!parse_string(value, &string_value) || !parse_guard_pages(string_value, &parsed)) {
                set_error(error, line_number, "invalid guard_pages value");
                return false;
            }
            overrides.guard_pages = parsed;
            break;
        }
        case Field::redzones:
            if (!parse_boolean(value, &boolean)) goto bad_boolean;
            overrides.redzones = boolean;
            break;
        case Field::quarantine_enabled:
            if (!parse_boolean(value, &boolean)) goto bad_boolean;
            overrides.quarantine = boolean;
            break;
        case Field::secure_clear:
            if (!parse_boolean(value, &boolean)) goto bad_boolean;
            overrides.secure_clear = boolean;
            break;
        case Field::quarantine_max_bytes:
            if (!parse_unsigned(value, &integer)) goto bad_integer;
            overrides.quarantine_max_bytes = integer;
            break;
        case Field::diagnostics_enabled:
            if (!parse_boolean(value, &boolean)) goto bad_boolean;
            overrides.diagnostics_enabled = boolean;
            break;
        case Field::allocation_tracking:
            if (!parse_boolean(value, &boolean)) goto bad_boolean;
            overrides.allocation_tracking = boolean;
            break;
        case Field::stack_traces: {
            StackTraceMode parsed{};
            if (!parse_string(value, &string_value) || !parse_stack_traces(string_value, &parsed)) {
                set_error(error, line_number, "invalid stack_traces value");
                return false;
            }
            overrides.stack_traces = parsed;
            break;
        }
        case Field::report_format: {
            ReportFormat parsed{};
            if (!parse_string(value, &string_value) || !parse_format(string_value, &parsed)) {
                set_error(error, line_number, "invalid diagnostics format");
                return false;
            }
            overrides.report_format = parsed;
            break;
        }
        case Field::report_output:
            if (!parse_string(value, &string_value) || string_value.empty() ||
                string_value.size() > kMaximumPathBytes ||
                string_value.find('\0') != std::string::npos) {
                set_error(error, line_number, "invalid diagnostics output path");
                return false;
            }
            overrides.report_output = std::move(string_value);
            break;
        case Field::max_report_bytes:
            if (!parse_unsigned(value, &integer)) goto bad_integer;
            overrides.max_report_bytes = integer;
            break;
        case Field::include_memory_contents:
            if (!parse_boolean(value, &boolean)) goto bad_boolean;
            overrides.include_memory_contents = boolean;
            break;
        case Field::include_environment:
            if (!parse_boolean(value, &boolean)) goto bad_boolean;
            overrides.include_environment = boolean;
            break;
        case Field::include_absolute_paths:
            if (!parse_boolean(value, &boolean)) goto bad_boolean;
            overrides.include_absolute_paths = boolean;
            break;
        case Field::max_tracked_bytes:
            if (!parse_unsigned(value, &integer)) goto bad_integer;
            overrides.max_tracked_bytes = integer;
            break;
        case Field::count:
            set_error(error, line_number, "invalid configuration key");
            return false;
        }
        continue;

    bad_boolean:
        set_error(error, line_number, "expected a boolean value");
        return false;
    bad_integer:
        set_error(error, line_number, "expected a non-negative decimal integer");
        return false;
    }

    *current_line = line_number;
    if (!overrides.schema_version.has_value()) {
        set_error(error, 0, "schema_version is required");
        return false;
    }

    RuntimeConfig config = defaults_for(overrides.profile.value_or(Profile::balanced));
    apply_overrides(overrides, &config);
    if (!compatible(config)) {
        set_error(error, line_number, "configuration has incompatible values or exceeds a limit");
        return false;
    }
    *output = std::move(config);
    return true;
}

} // namespace

bool parse_config(const std::string_view toml,
                  RuntimeConfig* const result,
                  ConfigError* const error) noexcept {
    clear_error(error);
    std::size_t current_line = 0;
    try {
        return parse_impl(toml, result, error, &current_line);
    } catch (...) {
        set_error(error, current_line, "configuration parsing failed due to insufficient resources");
        return false;
    }
}

bool validate_config(const RuntimeConfig& config, ConfigError* const error) noexcept {
    clear_error(error);
    try {
        if (compatible(config)) {
            return true;
        }
        set_error(error, 0, "configuration has incompatible values or exceeds a limit");
        return false;
    } catch (...) {
        set_error(error, 0, "configuration validation failed");
        return false;
    }
}

} // namespace memguard::policy
