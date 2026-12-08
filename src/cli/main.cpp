#include "memguard/platform/virtual_memory.hpp"
#include "memguard/policy/config.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <string_view>

#ifndef MEMGUARD_VERSION
#define MEMGUARD_VERSION "0.1.0"
#endif

namespace {

constexpr std::size_t kMaximumConfigBytes = 64 * 1024;

void print_usage(std::ostream& output) {
    output << "Usage:\n"
              "  memguard help\n"
              "  memguard version\n"
              "  memguard capabilities\n"
              "  memguard doctor\n"
              "  memguard config validate FILE\n";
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
    if (command == "config" && argc == 4 && std::string_view(argv[2]) == "validate") {
        return validate_config(argv[3]);
    }

    print_usage(std::cerr);
    std::cerr << "memguard: unknown command or invalid arguments\n";
    return 2;
}
