#include "process_memory.hpp"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#elif defined(__linux__)
#include <fcntl.h>
#include <sys/resource.h>
#include <unistd.h>
#include <limits>
#endif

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

} // namespace memguard::cli
