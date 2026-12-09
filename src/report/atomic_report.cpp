#include "atomic_report.hpp"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <string>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
#endif

namespace memguard::report {
namespace {

std::atomic<unsigned long long> report_temp_sequence{0};

} // namespace

bool write_report_atomically(const std::filesystem::path& destination,
                             const std::string_view contents) {
    const auto parent = destination.parent_path();
    const auto base = destination.filename();
#if defined(_WIN32)
    const auto process_id = static_cast<unsigned long long>(GetCurrentProcessId());
#else
    const auto process_id = static_cast<unsigned long long>(::getpid());
#endif

    std::filesystem::path temporary;
#if defined(_WIN32)
    HANDLE file = INVALID_HANDLE_VALUE;
    for (unsigned int attempt = 0; attempt < 32; ++attempt) {
        const auto sequence = report_temp_sequence.fetch_add(1, std::memory_order_relaxed);
        temporary = parent / base;
        temporary += ".tmp." + std::to_string(process_id) + "." + std::to_string(sequence);
        file = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                           FILE_ATTRIBUTE_NORMAL | FILE_FLAG_WRITE_THROUGH, nullptr);
        if (file != INVALID_HANDLE_VALUE) break;
        const DWORD error = GetLastError();
        if (error != ERROR_FILE_EXISTS && error != ERROR_ALREADY_EXISTS) return false;
    }
    if (file == INVALID_HANDLE_VALUE) return false;

    bool success = true;
    std::size_t offset = 0;
    while (offset < contents.size()) {
        const auto chunk = static_cast<DWORD>(std::min<std::size_t>(
            contents.size() - offset, static_cast<std::size_t>(MAXDWORD)));
        DWORD written = 0;
        if (!WriteFile(file, contents.data() + offset, chunk, &written, nullptr) || written == 0) {
            success = false;
            break;
        }
        offset += written;
    }
    if (success && !FlushFileBuffers(file)) success = false;
    if (!CloseHandle(file)) success = false;
    if (success && MoveFileExW(temporary.c_str(), destination.c_str(),
                              MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
    (void)DeleteFileW(temporary.c_str());
    return false;
#else
    int file = -1;
    for (unsigned int attempt = 0; attempt < 32; ++attempt) {
        const auto sequence = report_temp_sequence.fetch_add(1, std::memory_order_relaxed);
        temporary = parent / base;
        temporary += ".tmp." + std::to_string(process_id) + "." + std::to_string(sequence);
        file = ::open(temporary.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
        if (file >= 0) break;
        if (errno != EEXIST) return false;
    }
    if (file < 0) return false;

    bool success = true;
    std::size_t offset = 0;
    while (offset < contents.size()) {
        const auto written = ::write(file, contents.data() + offset, contents.size() - offset);
        if (written < 0 && errno == EINTR) continue;
        if (written <= 0) {
            success = false;
            break;
        }
        offset += static_cast<std::size_t>(written);
    }
    if (success && ::fsync(file) != 0) success = false;
    if (::close(file) != 0) success = false;
    if (success && ::rename(temporary.c_str(), destination.c_str()) == 0) return true;
    (void)::unlink(temporary.c_str());
    return false;
#endif
}

} // namespace memguard::report
