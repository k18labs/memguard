#include "memguard/platform/virtual_memory.hpp"
#include "memguard/policy/config.hpp"
#include "memguard/alloc/allocator.hpp"
#include "memguard/report/json_report.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#ifndef MEMGUARD_VERSION
#define MEMGUARD_VERSION "0.1.0"
#endif

namespace {

constexpr std::size_t kMaximumConfigBytes = 64 * 1024;
constexpr std::size_t kMaximumReportBytes = 1024 * 1024;
constexpr std::size_t kDefaultBenchmarkIterations = 5000;
constexpr std::size_t kMaximumBenchmarkIterations = 1'000'000;

const char* platform_name() noexcept;
const char* architecture_name() noexcept;

void print_usage(std::ostream& output) {
    output << "Usage:\n"
              "  memguard help\n"
              "  memguard version\n"
              "  memguard capabilities\n"
              "  memguard doctor\n"
              "  memguard config validate FILE\n"
              "  memguard inspect REPORT.json\n"
              "  memguard report --format json|sarif\n"
              "  memguard benchmark [--iterations COUNT]\n";
}

bool json_unsigned_field(const std::string_view json,
                         const std::string_view key,
                         std::uint64_t* const value) {
    if (value == nullptr) return false;
    std::string key_token;
    key_token.reserve(key.size() + 2);
    key_token.push_back('"');
    key_token.append(key);
    key_token.push_back('"');
    const auto key_position = json.find(key_token);
    if (key_position == std::string_view::npos) return false;
    auto position = json.find(':', key_position + key_token.size());
    if (position == std::string_view::npos) return false;
    ++position;
    while (position < json.size() && std::isspace(static_cast<unsigned char>(json[position]))) {
        ++position;
    }
    const auto parsed = std::from_chars(json.data() + position,
                                        json.data() + json.size(), *value);
    if (parsed.ec != std::errc{} || parsed.ptr == json.data() + position) return false;
    auto end = parsed.ptr;
    while (end < json.data() + json.size() &&
           std::isspace(static_cast<unsigned char>(*end))) {
        ++end;
    }
    return end == json.data() + json.size() || *end == ',' || *end == '}' || *end == ']';
}

bool json_string_field(const std::string_view json,
                       const std::string_view key,
                       std::string* const value) {
    if (value == nullptr) return false;
    std::string key_token;
    key_token.reserve(key.size() + 2);
    key_token.push_back('"');
    key_token.append(key);
    key_token.push_back('"');
    const auto key_position = json.find(key_token);
    if (key_position == std::string_view::npos) return false;
    auto position = json.find(':', key_position + key_token.size());
    if (position == std::string_view::npos) return false;
    ++position;
    while (position < json.size() && std::isspace(static_cast<unsigned char>(json[position]))) {
        ++position;
    }
    if (position >= json.size() || json[position++] != '"') return false;

    std::string result;
    while (position < json.size()) {
        const char character = json[position++];
        if (character == '"') {
            *value = std::move(result);
            return true;
        }
        if (character != '\\') {
            if (static_cast<unsigned char>(character) < 0x20) return false;
            result.push_back(character);
            continue;
        }
        if (position >= json.size()) return false;
        const char escaped = json[position++];
        switch (escaped) {
        case '"': result.push_back('"'); break;
        case '\\': result.push_back('\\'); break;
        case '/': result.push_back('/'); break;
        case 'b': result.push_back('?'); break;
        case 'f': result.push_back('?'); break;
        case 'n': result.push_back('?'); break;
        case 'r': result.push_back('?'); break;
        case 't': result.push_back('?'); break;
        case 'u':
            if (position + 4 > json.size()) return false;
            for (std::size_t digit = 0; digit < 4; ++digit) {
                const char hex = json[position++];
                if (!((hex >= '0' && hex <= '9') || (hex >= 'a' && hex <= 'f') ||
                      (hex >= 'A' && hex <= 'F'))) return false;
            }
            result.push_back('?');
            break;
        default: return false;
        }
    }
    return false;
}

bool count_json_array_objects(const std::string_view json,
                              const std::string_view key,
                              std::size_t* const count) {
    if (count == nullptr) return false;
    const auto key_position = json.find(std::string("\"") + std::string(key) + "\"");
    if (key_position == std::string_view::npos) return false;
    auto position = json.find(':', key_position + key.size() + 2);
    if (position == std::string_view::npos) return false;
    ++position;
    while (position < json.size() && std::isspace(static_cast<unsigned char>(json[position]))) {
        ++position;
    }
    if (position >= json.size() || json[position++] != '[') return false;
    std::size_t objects = 0;
    bool need_object = false;
    for (;;) {
        while (position < json.size() && std::isspace(static_cast<unsigned char>(json[position]))) {
            ++position;
        }
        if (position >= json.size()) return false;
        if (json[position] == ']') {
            if (need_object) return false;
            *count = objects;
            return true;
        }
        if (json[position] == ',') {
            if (need_object || objects == 0) return false;
            need_object = true;
            ++position;
            continue;
        }
        if (json[position] != '{' || (need_object == false && objects != 0)) return false;

        std::size_t object_depth = 0;
        bool in_string = false;
        bool escaped = false;
        for (; position < json.size(); ++position) {
            const char character = json[position];
            if (in_string) {
                if (escaped) escaped = false;
                else if (character == '\\') escaped = true;
                else if (character == '"') in_string = false;
                continue;
            }
            if (character == '"') in_string = true;
            else if (character == '{') ++object_depth;
            else if (character == '}') {
                if (object_depth == 0) return false;
                if (--object_depth == 0) {
                    ++position;
                    ++objects;
                    need_object = false;
                    break;
                }
            }
        }
        if (object_depth != 0 || in_string) return false;
    }
}

int inspect_report(const char* const path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        std::cerr << "inspect: cannot open report\n";
        return 1;
    }
    std::string buffer(kMaximumReportBytes + 1, '\0');
    file.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
    const auto bytes_read = file.gcount();
    if (bytes_read < 0 || static_cast<std::size_t>(bytes_read) > kMaximumReportBytes ||
        file.bad() || (file.fail() && !file.eof())) {
        std::cerr << "inspect: report exceeds 1 MiB or could not be read\n";
        return 1;
    }
    std::string_view json(buffer.data(), static_cast<std::size_t>(bytes_read));
    while (!json.empty() && std::isspace(static_cast<unsigned char>(json.front()))) {
        json.remove_prefix(1);
    }
    while (!json.empty() && std::isspace(static_cast<unsigned char>(json.back()))) {
        json.remove_suffix(1);
    }
    if (json.size() < 2 || json.front() != '{' || json.back() != '}') {
        std::cerr << "inspect: invalid schema-v1 JSON report\n";
        return 1;
    }

    std::uint64_t schema_version = 0;
    std::uint64_t dropped = 0;
    std::uint64_t omitted = 0;
    std::string profile;
    std::size_t event_count = 0;
    if (!json_unsigned_field(json, "schema_version", &schema_version) || schema_version != 1 ||
        !json_string_field(json, "profile", &profile) ||
        !json_unsigned_field(json, "dropped", &dropped) ||
        !json_unsigned_field(json, "omitted", &omitted) ||
        !count_json_array_objects(json, "events", &event_count)) {
        std::cerr << "inspect: invalid schema-v1 JSON report\n";
        return 1;
    }
    bool safe_profile = !profile.empty();
    for (const unsigned char character : profile) {
        safe_profile = safe_profile &&
            ((character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') ||
             (character >= '0' && character <= '9') || character == '_' || character == '-' ||
             character == '.');
    }
    std::cout << "memguard report (schema 1)\n"
              << "profile: " << (safe_profile ? profile : "custom") << '\n'
              << "events: " << event_count << '\n'
              << "dropped events: " << dropped << '\n'
              << "omitted events: " << omitted << '\n';
    return 0;
}

const char* compiler_name() noexcept {
#if defined(__clang__)
    return "Clang " __clang_version__;
#elif defined(_MSC_VER)
    return "MSVC";
#elif defined(__GNUC__)
    return "GCC " __VERSION__;
#else
    return "unknown";
#endif
}

const char* build_type() noexcept {
#ifdef NDEBUG
    return "release";
#else
    return "debug";
#endif
}

bool measure_system_allocator(const std::size_t iterations, std::uint64_t* const elapsed_ns) {
    const auto start = std::chrono::steady_clock::now();
    for (std::size_t index = 0; index < iterations; ++index) {
        const std::size_t size = 16 + (index % 8) * 16;
        void* const allocation = std::malloc(size);
        if (allocation == nullptr) return false;
        auto* const memory = static_cast<volatile unsigned char*>(allocation);
        memory[0] = static_cast<unsigned char>(index);
        memory[size - 1] = static_cast<unsigned char>(index >> 8);
        std::free(allocation);
    }
    const auto finish = std::chrono::steady_clock::now();
    *elapsed_ns = static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(finish - start).count());
    return true;
}

bool measure_memguard_allocator(const std::size_t iterations,
                                std::uint64_t* const elapsed_ns) {
    memguard::policy::RuntimeConfig config{};
    memguard::policy::ConfigError config_error{};
    constexpr std::string_view benchmark_config =
        "schema_version = 1\n[runtime]\nprofile = \"performance\"\n"
        "[diagnostics]\nenabled = false\nallocation_tracking = false\n";
    if (!memguard::policy::parse_config(benchmark_config, &config, &config_error)) {
        return false;
    }
    memguard::alloc::Error error{};
    if (!memguard::alloc::initialize(config, &error)) {
        return false;
    }

    bool succeeded = true;
    const auto start = std::chrono::steady_clock::now();
    for (std::size_t index = 0; index < iterations; ++index) {
        const std::size_t size = 16 + (index % 8) * 16;
        void* const allocation = memguard::alloc::allocate(size, 16, false, &error);
        if (allocation == nullptr) {
            succeeded = false;
            break;
        }
        auto* const memory = static_cast<volatile unsigned char*>(allocation);
        memory[0] = static_cast<unsigned char>(index);
        memory[size - 1] = static_cast<unsigned char>(index >> 8);
        if (!memguard::alloc::deallocate(allocation, &error)) {
            succeeded = false;
            break;
        }
    }
    const auto finish = std::chrono::steady_clock::now();
    *elapsed_ns = static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(finish - start).count());
    const bool shutdown_succeeded = memguard::alloc::shutdown(&error);
    return succeeded && shutdown_succeeded;
}

int run_benchmark(const std::size_t iterations) {
    std::uint64_t system_ns = 0;
    std::uint64_t memguard_ns = 0;
    if (!measure_system_allocator(iterations, &system_ns) ||
        !measure_memguard_allocator(iterations, &memguard_ns)) {
        std::cerr << "benchmark: an allocation or runtime operation failed\n";
        return 1;
    }
    const double system_rate = static_cast<double>(iterations) * 1'000'000'000.0 /
        static_cast<double>(std::max<std::uint64_t>(system_ns, 1));
    const double memguard_rate = static_cast<double>(iterations) * 1'000'000'000.0 /
        static_cast<double>(std::max<std::uint64_t>(memguard_ns, 1));
    std::cout << std::fixed << std::setprecision(2)
              << "{\"schema_version\":1,\"profile\":\"performance\","
              << "\"platform\":\"" << platform_name() << "\","
              << "\"architecture\":\"" << architecture_name() << "\","
              << "\"compiler\":\"" << compiler_name() << "\","
              << "\"build_type\":\"" << build_type() << "\","
              << "\"workload\":{\"iterations\":" << iterations
              << ",\"sizes_bytes\":[16,32,48,64,80,96,112,128],"
              << "\"operation\":\"allocate-write-free\"},\"results\":["
              << "{\"allocator\":\"system_malloc\",\"elapsed_ns\":" << system_ns
              << ",\"allocation_free_pairs_per_second\":" << system_rate << "},"
              << "{\"allocator\":\"memguard\",\"elapsed_ns\":" << memguard_ns
              << ",\"allocation_free_pairs_per_second\":" << memguard_rate << "}]}\n";
    return 0;
}

int benchmark_command(const int argc, char** const argv) {
    if (argc == 2) return run_benchmark(kDefaultBenchmarkIterations);
    if (argc != 4 || std::string_view(argv[2]) != "--iterations") {
        std::cerr << "benchmark: usage: memguard benchmark [--iterations COUNT]\n";
        return 2;
    }
    std::size_t iterations = 0;
    const std::string_view count(argv[3]);
    const auto parsed = std::from_chars(count.data(), count.data() + count.size(), iterations);
    if (parsed.ec != std::errc{} || parsed.ptr != count.data() + count.size() ||
        iterations == 0 || iterations > kMaximumBenchmarkIterations) {
        std::cerr << "benchmark: iterations must be between 1 and "
                  << kMaximumBenchmarkIterations << '\n';
        return 2;
    }
    return run_benchmark(iterations);
}

const char* platform_name() noexcept {
#if defined(_WIN32)
    return "Windows";
#elif defined(__linux__)
    return "Linux";
#else
    return "unsupported platform";
#endif
}

const char* architecture_name() noexcept {
#if defined(_M_X64) || defined(__x86_64__)
    return "x86-64";
#elif defined(_M_ARM64) || defined(__aarch64__)
    return "ARM64";
#else
    return "unknown";
#endif
}

const char* profile_name(const memguard::policy::Profile profile) noexcept {
    using memguard::policy::Profile;
    switch (profile) {
    case Profile::performance: return "performance";
    case Profile::balanced: return "balanced";
    case Profile::hardened: return "hardened";
    case Profile::diagnostic: return "diagnostic";
    }
    return "unknown";
}

int show_capabilities() {
    const auto capabilities = memguard::platform::memory_capabilities();
    std::cout << "memguard " MEMGUARD_VERSION " capabilities\n"
              << "platform: " << platform_name() << '\n'
              << "architecture: " << architecture_name() << '\n'
              << "page size: " << capabilities.page_size << " bytes\n"
              << "allocation granularity: " << capabilities.allocation_granularity
              << " bytes\n"
              << "non-executable virtual-memory pages: "
              << (capabilities.non_executable_pages ? "available" : "unavailable") << '\n'
              << "allocator: available (development build, one mapping per allocation)\n"
              << "runtime protection profiles: partial; see DESIGN.md for uncovered requirements\n";
    return capabilities.page_size != 0 && capabilities.allocation_granularity != 0 ? 0 : 1;
}

int run_doctor() {
    const auto capabilities = memguard::platform::memory_capabilities();
    std::cout << "memguard doctor\n"
              << "platform: " << platform_name() << ' ' << architecture_name() << '\n';
    if (capabilities.page_size == 0 || capabilities.allocation_granularity == 0 ||
        !capabilities.non_executable_pages) {
        std::cerr << "doctor: required virtual-memory capabilities are unavailable\n";
        return 1;
    }

    memguard::platform::VirtualRegion region;
    if (!memguard::platform::reserve(capabilities.page_size, &region)) {
        std::cerr << "doctor: could not reserve a virtual-memory page\n";
        return 1;
    }
    if (!memguard::platform::commit(region, 0, capabilities.page_size)) {
        std::cerr << "doctor: could not commit a virtual-memory page\n";
        return 1;
    }
    if (!memguard::platform::protect(region, 0, capabilities.page_size,
                                     memguard::platform::PageAccess::no_access)) {
        std::cerr << "doctor: could not change page access to no-access\n";
        return 1;
    }
    if (!memguard::platform::protect(region, 0, capabilities.page_size,
                                     memguard::platform::PageAccess::read_write)) {
        std::cerr << "doctor: could not restore read-write page access\n";
        return 1;
    }
    if (!memguard::platform::release(&region)) {
        std::cerr << "doctor: could not release the virtual-memory page\n";
        return 1;
    }

    std::cout << "virtual memory: reserve, commit, protection changes, and release passed\n"
              << "allocator and runtime: not exercised by this check\n";
    return 0;
}

bool read_config_file(const char* path,
                      std::array<char, kMaximumConfigBytes + 1>* const buffer,
                      std::size_t* const length) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        std::cerr << "config validate: cannot open file\n";
        return false;
    }

    file.read(buffer->data(), static_cast<std::streamsize>(buffer->size()));
    const auto bytes_read = file.gcount();
    if (bytes_read < 0 || static_cast<std::uint64_t>(bytes_read) > kMaximumConfigBytes) {
        std::cerr << "config validate: file exceeds the 64 KiB limit\n";
        return false;
    }
    if (file.bad() || (file.fail() && !file.eof())) {
        std::cerr << "config validate: failed while reading file\n";
        return false;
    }
    *length = static_cast<std::size_t>(bytes_read);
    return true;
}

int validate_config(const char* path) {
    std::array<char, kMaximumConfigBytes + 1> buffer{};
    std::size_t length = 0;
    if (!read_config_file(path, &buffer, &length)) {
        return 1;
    }

    memguard::policy::RuntimeConfig config{};
    memguard::policy::ConfigError error{};
    if (!memguard::policy::parse_config(std::string_view(buffer.data(), length), &config, &error)) {
        std::cerr << "config validate: ";
        if (error.line != 0) {
            std::cerr << "line " << error.line << ": ";
        }
        std::cerr << (error.message[0] != '\0' ? error.message.data() : "invalid configuration")
                  << '\n';
        return 1;
    }

    std::cout << "configuration valid (schema " << config.schema_version
              << ", profile " << profile_name(config.profile) << ")\n";
    return 0;
}

int report_command(const int argc, char** const argv) {
    if (argc != 4 || std::string_view(argv[2]) != "--format") {
        std::cerr << "report: expected --format json|sarif\n";
        return 2;
    }
    const std::string_view format(argv[3]);
    if (format != "json" && format != "sarif") {
        std::cerr << "report: format must be json or sarif\n";
        return 2;
    }

    memguard::policy::RuntimeConfig config{};
    memguard::alloc::Error error{};
    if (!memguard::alloc::initialize(config, &error)) {
        std::cerr << "report: could not initialize allocator\n";
        return 1;
    }
    int result = 0;
    try {
        std::vector<memguard::trace::Event> events;
        events.reserve(memguard::trace::EventBuffer::kCapacity);
        memguard::trace::Event event{};
        while (events.size() < memguard::trace::EventBuffer::kCapacity &&
               memguard::alloc::try_read_event(&event)) events.push_back(event);

        memguard::alloc::Statistics statistics{};
        std::string output;
        if (!memguard::alloc::get_statistics(&statistics, &error)) {
            std::cerr << "report: could not read allocator statistics\n";
            result = 1;
        } else {
            const bool built = format == "json"
                ? memguard::report::build_json_report(events, "balanced", statistics.dropped_events,
                    static_cast<std::size_t>(config.max_report_bytes), &output)
                : memguard::report::build_sarif_report(events, "balanced", statistics.dropped_events,
                    static_cast<std::size_t>(config.max_report_bytes), &output);
            if (!built) {
                std::cerr << "report: report exceeds configured byte limit\n";
                result = 1;
            } else {
                std::cout << output << '\n';
                if (!std::cout) result = 1;
            }
        }
    } catch (...) {
        std::cerr << "report: could not build report\n";
        result = 1;
    }
    if (!memguard::alloc::shutdown(&error)) {
        std::cerr << "report: allocator shutdown failed\n";
        result = 1;
    }
    return result;
}

} // namespace

int main(const int argc, char** const argv) {
    if (argc == 1) {
        print_usage(std::cerr);
        return 2;
    }

    const std::string_view command(argv[1]);
    if (command == "help" || command == "--help" || command == "-h") {
        if (argc != 2) {
            print_usage(std::cerr);
            return 2;
        }
        print_usage(std::cout);
        return 0;
    }
    if (command == "version" || command == "--version" || command == "-V") {
        if (argc != 2) {
            print_usage(std::cerr);
            return 2;
        }
        std::cout << "memguard " MEMGUARD_VERSION << '\n';
        return 0;
    }
    if (command == "capabilities") {
        if (argc != 2) {
            print_usage(std::cerr);
            return 2;
        }
        return show_capabilities();
    }
    if (command == "doctor") {
        if (argc != 2) {
            print_usage(std::cerr);
            return 2;
        }
        return run_doctor();
    }
    if (command == "benchmark") {
        return benchmark_command(argc, argv);
    }
    if (command == "report") {
        return report_command(argc, argv);
    }
    if (command == "inspect" && argc == 3) {
        return inspect_report(argv[2]);
    }
    if (command == "config" && argc == 4 && std::string_view(argv[2]) == "validate") {
        return validate_config(argv[3]);
    }

    print_usage(std::cerr);
    std::cerr << "memguard: unknown command or invalid arguments\n";
    return 2;
}
