#include "emergency_report.hpp"

#include <cstdlib>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <excpt.h>
#elif defined(__linux__)
#include <csignal>
#include <unistd.h>
#else
#error "memguard emergency reporting is currently implemented for Windows and Linux only"
#endif

namespace memguard::platform {
namespace {
constexpr char kAccessFaultMessage[] =
    "MEMGUARD_FAULT: MEMORY_FAULT suspected (access violation)\n";

#if defined(_WIN32)
PVOID fault_handler_cookie = nullptr;
volatile LONG fault_handler_active = 0;

LONG CALLBACK access_fault_handler(PEXCEPTION_POINTERS exception) noexcept {
    if (InterlockedCompareExchange(&fault_handler_active, 0, 0) != 0 &&
        exception != nullptr && exception->ExceptionRecord != nullptr &&
        exception->ExceptionRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION) {
        emergency_report(std::string_view(kAccessFaultMessage, sizeof(kAccessFaultMessage) - 1));
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
#else
struct sigaction previous_segv_action {};
bool fault_handler_installed = false;
volatile sig_atomic_t fault_handler_active = 0;

void access_fault_handler(const int signal_number, siginfo_t*, void*) noexcept {
    if (fault_handler_active != 0) {
        emergency_report(std::string_view(kAccessFaultMessage, sizeof(kAccessFaultMessage) - 1));
    }

    struct sigaction next_action = previous_segv_action;
    // Ignoring a synchronous segmentation fault cannot safely resume execution.
    if (next_action.sa_handler == SIG_IGN) {
        next_action = {};
        next_action.sa_handler = SIG_DFL;
        sigemptyset(&next_action.sa_mask);
    }
    if (::sigaction(signal_number, &next_action, nullptr) != 0 || ::raise(signal_number) != 0) {
        _exit(128 + signal_number);
    }
}
#endif
} // namespace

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

bool install_fault_notifications() noexcept {
#if defined(_WIN32)
    if (fault_handler_cookie == nullptr) {
        fault_handler_cookie = AddVectoredExceptionHandler(1, access_fault_handler);
        if (fault_handler_cookie == nullptr) return false;
    }
    InterlockedExchange(&fault_handler_active, 1);
    return true;
#else
    if (!fault_handler_installed) {
        struct sigaction action {};
        action.sa_sigaction = access_fault_handler;
        action.sa_flags = SA_SIGINFO;
        sigemptyset(&action.sa_mask);
        if (::sigaction(SIGSEGV, &action, &previous_segv_action) != 0) return false;
        fault_handler_installed = true;
    }
    fault_handler_active = 1;
    return true;
#endif
}

void uninstall_fault_notifications() noexcept {
#if defined(_WIN32)
    InterlockedExchange(&fault_handler_active, 0);
    if (fault_handler_cookie != nullptr) {
        static_cast<void>(RemoveVectoredExceptionHandler(fault_handler_cookie));
        fault_handler_cookie = nullptr;
    }
#else
    fault_handler_active = 0;
    if (!fault_handler_installed) return;
    struct sigaction current_action {};
    if (::sigaction(SIGSEGV, nullptr, &current_action) == 0 &&
        (current_action.sa_flags & SA_SIGINFO) != 0 &&
        current_action.sa_sigaction == access_fault_handler) {
        static_cast<void>(::sigaction(SIGSEGV, &previous_segv_action, nullptr));
    }
    fault_handler_installed = false;
#endif
}

} // namespace memguard::platform
