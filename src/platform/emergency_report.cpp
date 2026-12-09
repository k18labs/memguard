#include "emergency_report.hpp"
#include "fault_region_registry.hpp"
#include "virtual_memory_test_hooks.hpp"

#include <atomic>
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
std::atomic<bool> fail_fault_notification_install{false};
constexpr char kAccessFaultMessage[] =
    "MEMGUARD_FAULT: MEMORY_FAULT suspected (access violation)\n";
constexpr char kGuardFaultMessage[] =
    "MEMGUARD_FAULT: MEMORY_FAULT confirmed (guard page access)\n";
constexpr char kQuarantineFaultMessage[] =
    "MEMGUARD_FAULT: MEMORY_FAULT confirmed (quarantined mapping access)\n";

std::string_view fault_message(const std::uintptr_t address) noexcept {
    switch (classify_fault_address(address)) {
    case FaultClassification::guard_page_access:
        return std::string_view(kGuardFaultMessage, sizeof(kGuardFaultMessage) - 1);
    case FaultClassification::quarantined_mapping_access:
        return std::string_view(kQuarantineFaultMessage, sizeof(kQuarantineFaultMessage) - 1);
    case FaultClassification::suspected:
        return std::string_view(kAccessFaultMessage, sizeof(kAccessFaultMessage) - 1);
    }
    return std::string_view(kAccessFaultMessage, sizeof(kAccessFaultMessage) - 1);
}

#if defined(_WIN32)
PVOID fault_handler_cookie = nullptr;
volatile LONG fault_handler_active = 0;

LONG CALLBACK access_fault_handler(PEXCEPTION_POINTERS exception) noexcept {
    if (InterlockedCompareExchange(&fault_handler_active, 0, 0) != 0 &&
        exception != nullptr && exception->ExceptionRecord != nullptr &&
        exception->ExceptionRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION) {
        const auto* record = exception->ExceptionRecord;
        const auto address = record->NumberParameters >= 2
            ? static_cast<std::uintptr_t>(record->ExceptionInformation[1]) : 0;
        emergency_report(fault_message(address));
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
#else
struct sigaction previous_segv_action {};
bool fault_handler_installed = false;
bool previous_action_initialized = false;
static_assert(std::atomic<sig_atomic_t>::is_always_lock_free,
              "signal handler state requires lock-free sig_atomic_t atomics");
std::atomic<sig_atomic_t> fault_handler_active{0};

bool same_signal_mask(const sigset_t& left, const sigset_t& right) noexcept {
    for (int signal_number = 1; signal_number < NSIG; ++signal_number) {
        if (::sigismember(&left, signal_number) != ::sigismember(&right, signal_number)) {
            return false;
        }
    }
    return true;
}

bool matches_previous_action(const struct sigaction& action) noexcept {
    if (action.sa_flags != previous_segv_action.sa_flags ||
        !same_signal_mask(action.sa_mask, previous_segv_action.sa_mask)) {
        return false;
    }
    if ((action.sa_flags & SA_SIGINFO) != 0) {
        return action.sa_sigaction == previous_segv_action.sa_sigaction;
    }
    return action.sa_handler == previous_segv_action.sa_handler;
}

void access_fault_handler(const int signal_number, siginfo_t* const info, void*) noexcept {
    if (fault_handler_active.load(std::memory_order_relaxed) != 0) {
        const auto address = info == nullptr ? 0 :
            reinterpret_cast<std::uintptr_t>(info->si_addr);
        emergency_report(fault_message(address));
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
    if (fail_fault_notification_install.exchange(false, std::memory_order_relaxed)) {
        return false;
    }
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
        if (!previous_action_initialized) {
            if (::sigaction(SIGSEGV, &action, &previous_segv_action) != 0) return false;
            previous_action_initialized = true;
        } else {
            struct sigaction current_action {};
            if (::sigaction(SIGSEGV, nullptr, &current_action) != 0 ||
                !matches_previous_action(current_action) ||
                ::sigaction(SIGSEGV, &action, nullptr) != 0) {
                return false;
            }
        }
        fault_handler_installed = true;
    }
    fault_handler_active.store(1, std::memory_order_relaxed);
    return true;
#endif
}

namespace testing {
void fail_next_fault_notification_install() noexcept {
    fail_fault_notification_install.store(true, std::memory_order_relaxed);
}
} // namespace testing

void uninstall_fault_notifications() noexcept {
#if defined(_WIN32)
    InterlockedExchange(&fault_handler_active, 0);
    if (fault_handler_cookie != nullptr) {
        static_cast<void>(RemoveVectoredExceptionHandler(fault_handler_cookie));
        fault_handler_cookie = nullptr;
    }
#else
    fault_handler_active.store(0, std::memory_order_relaxed);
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
