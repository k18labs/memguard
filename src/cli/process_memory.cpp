#include "process_memory.hpp"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winternl.h>
#include <psapi.h>
#include <intrin.h>
#elif defined(__linux__)
#include <fcntl.h>
#include <sys/resource.h>
#include <sys/utsname.h>
#include <unistd.h>
#include <limits>
#endif

#include <cstdio>
#include <algorithm>
#include <cstring>

namespace memguard::cli {

ProcessMemorySnapshot process_memory_snapshot() noexcept {
#if defined(_WIN32)
    PROCESS_MEMORY_COUNTERS counters{};
    counters.cb = sizeof(counters);
    if (GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters)) == 0) {
        return {};
    }
    return {static_cast<std::uint64_t>(counters.WorkingSetSize),
            static_cast<std::uint64_t>(counters.PeakWorkingSetSize), true};
#elif defined(__linux__)
    const int statm_fd = open("/proc/self/statm", O_RDONLY | O_CLOEXEC);
    if (statm_fd < 0) return {};
    char statm[128]{};
    const auto bytes_read = read(statm_fd, statm, sizeof(statm) - 1);
    close(statm_fd);
    if (bytes_read <= 0) return {};
    std::uint64_t resident_pages = 0;
    std::size_t cursor = 0;
    while (cursor < static_cast<std::size_t>(bytes_read) && statm[cursor] >= '0' && statm[cursor] <= '9') {
        ++cursor;
    }
    if (cursor == 0 || cursor == static_cast<std::size_t>(bytes_read)) return {};
    while (cursor < static_cast<std::size_t>(bytes_read) &&
           (statm[cursor] == ' ' || statm[cursor] == '\t')) {
        ++cursor;
    }
    if (cursor == static_cast<std::size_t>(bytes_read) || statm[cursor] < '0' || statm[cursor] > '9') {
        return {};
    }
    for (; cursor < static_cast<std::size_t>(bytes_read) && statm[cursor] >= '0' && statm[cursor] <= '9'; ++cursor) {
        const auto digit = static_cast<std::uint64_t>(statm[cursor] - '0');
        if (resident_pages > (std::numeric_limits<std::uint64_t>::max() - digit) / 10) return {};
        resident_pages = resident_pages * 10 + digit;
    }
    const long page_size = sysconf(_SC_PAGESIZE);
    if (page_size <= 0 || resident_pages >
            std::numeric_limits<std::uint64_t>::max() / static_cast<std::uint64_t>(page_size)) {
        return {};
    }
    rusage usage{};
    if (getrusage(RUSAGE_SELF, &usage) != 0 || usage.ru_maxrss < 0) return {};
    constexpr std::uint64_t kLinuxRusageKilobytes = 1024;
    return {static_cast<std::uint64_t>(resident_pages) * static_cast<std::uint64_t>(page_size),
            static_cast<std::uint64_t>(usage.ru_maxrss) * kLinuxRusageKilobytes, true};
#else
    return {};
#endif
}

HostMetadata host_metadata() noexcept {
    HostMetadata result{};
#if defined(_WIN32)
    using RtlGetVersionFunction = LONG (WINAPI*)(PRTL_OSVERSIONINFOW);
    const auto ntdll = GetModuleHandleW(L"ntdll.dll");
    const auto get_version = ntdll == nullptr ? nullptr : reinterpret_cast<RtlGetVersionFunction>(
        GetProcAddress(ntdll, "RtlGetVersion"));
    RTL_OSVERSIONINFOW version{};
    version.dwOSVersionInfoSize = sizeof(version);
    if (get_version != nullptr && get_version(&version) == 0) {
        static_cast<void>(std::snprintf(result.os_version, sizeof(result.os_version),
            "Windows %lu.%lu.%lu", version.dwMajorVersion, version.dwMinorVersion,
            version.dwBuildNumber));
    }
#if defined(_M_X64) || defined(_M_IX86)
    int registers[4]{};
    __cpuid(registers, 0x80000000);
    if (static_cast<unsigned int>(registers[0]) >= 0x80000004U) {
        int brand[12]{};
        __cpuid(brand, 0x80000002);
        __cpuid(brand + 4, 0x80000003);
        __cpuid(brand + 8, 0x80000004);
        std::memcpy(result.cpu_model, brand, sizeof(brand));
        result.cpu_model[sizeof(result.cpu_model) - 1] = '\0';
        char* model = result.cpu_model;
        while (*model == ' ') ++model;
        if (model != result.cpu_model) {
            std::memmove(result.cpu_model, model, std::strlen(model) + 1);
        }
        std::size_t length = std::strlen(result.cpu_model);
        while (length != 0 && result.cpu_model[length - 1] == ' ') {
            result.cpu_model[--length] = '\0';
        }
    }
#endif
#elif defined(__linux__)
    utsname name{};
    if (uname(&name) == 0) {
        static_cast<void>(std::snprintf(result.os_version, sizeof(result.os_version),
            "%s %s", name.sysname, name.release));
    }
    const int cpuinfo_fd = open("/proc/cpuinfo", O_RDONLY | O_CLOEXEC);
    if (cpuinfo_fd >= 0) {
        char cpuinfo[8192]{};
        const auto bytes_read = read(cpuinfo_fd, cpuinfo, sizeof(cpuinfo) - 1);
        close(cpuinfo_fd);
        if (bytes_read > 0) {
            cpuinfo[bytes_read] = '\0';
            const char* const keys[] = {"model name", "Hardware", "Processor"};
            for (const char* key : keys) {
                const std::size_t key_length = std::strlen(key);
                const char* line = cpuinfo;
                while (line < cpuinfo + bytes_read) {
                    const char* const end = std::strchr(line, '\n');
                    const char* line_end = end == nullptr ? cpuinfo + bytes_read : end;
                    if (static_cast<std::size_t>(line_end - line) > key_length &&
                        std::memcmp(line, key, key_length) == 0) {
                        const char* value = line + key_length;
                        while (value < line_end && (*value == ' ' || *value == '\t' || *value == ':')) ++value;
                        while (line_end > value && (line_end[-1] == ' ' || line_end[-1] == '\t' || line_end[-1] == '\r')) {
                            --line_end;
                        }
                        const std::size_t value_length = static_cast<std::size_t>(line_end - value);
                        const std::size_t copy_length = std::min(value_length, sizeof(result.cpu_model) - 1);
                        std::memcpy(result.cpu_model, value, copy_length);
                        result.cpu_model[copy_length] = '\0';
                        return result;
                    }
                    line = end == nullptr ? cpuinfo + bytes_read : end + 1;
                }
            }

            char cpu_implementer[32]{};
            char cpu_part[32]{};
            const auto read_field = [&](const char* const key, char* const destination,
                                        const std::size_t destination_size) noexcept {
                const std::size_t key_length = std::strlen(key);
                const char* line = cpuinfo;
                while (line < cpuinfo + bytes_read) {
                    const char* const end = std::strchr(line, '\n');
                    const char* line_end = end == nullptr ? cpuinfo + bytes_read : end;
                    if (static_cast<std::size_t>(line_end - line) > key_length &&
                        std::memcmp(line, key, key_length) == 0) {
                        const char* value = line + key_length;
                        while (value < line_end && (*value == ' ' || *value == '\t' || *value == ':')) ++value;
                        while (line_end > value &&
                               (line_end[-1] == ' ' || line_end[-1] == '\t' || line_end[-1] == '\r')) {
                            --line_end;
                        }
                        const std::size_t value_length = static_cast<std::size_t>(line_end - value);
                        if (value_length == 0 || value_length >= destination_size) return false;
                        std::memcpy(destination, value, value_length);
                        destination[value_length] = '\0';
                        return true;
                    }
                    line = end == nullptr ? cpuinfo + bytes_read : end + 1;
                }
                return false;
            };
            if (read_field("CPU implementer", cpu_implementer, sizeof(cpu_implementer)) &&
                read_field("CPU part", cpu_part, sizeof(cpu_part))) {
                static_cast<void>(std::snprintf(result.cpu_model, sizeof(result.cpu_model),
                    "ARM CPU implementer %s part %s", cpu_implementer, cpu_part));
            }
        }
    }
#endif
    return result;
}

} // namespace memguard::cli
