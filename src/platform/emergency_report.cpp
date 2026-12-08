#include "emergency_report.hpp"

#include <cstdlib>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#elif defined(__linux__)
#include <unistd.h>
#else
#error "memguard emergency reporting is currently implemented for Windows and Linux only"
#endif

namespace memguard::platform {

void emergency_report(const std::string_view message) noexcept {
    if (message.empty()) return;
#if defined(_WIN32)
    const HANDLE output = GetStdHandle(STD_ERROR_HANDLE);
    if (output == nullptr || output == INVALID_HANDLE_VALUE) return;
    const auto length = message.size() > MAXDWORD
        ? MAXDWORD : static_cast<DWORD>(message.size());
    DWORD written = 0;
    static_cast<void>(WriteFile(output, message.data(), length, &written, nullptr));
#else
    static_cast<void>(::write(STDERR_FILENO, message.data(), message.size()));
#endif
}

[[noreturn]] void emergency_terminate(const int exit_code) noexcept {
#if defined(_WIN32)
    TerminateProcess(GetCurrentProcess(), static_cast<UINT>(exit_code));
    std::abort();
#else
    _exit(exit_code);
#endif
}

} // namespace memguard::platform
