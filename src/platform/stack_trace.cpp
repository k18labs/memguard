#include "memguard/platform/stack_trace.hpp"

#include <algorithm>
#include <array>

#ifdef MEMGUARD_ENABLE_TEST_HOOKS
#include "stack_trace_test_hooks.hpp"
#include <atomic>
#endif

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#elif defined(__linux__)
#include <dlfcn.h>
#include <execinfo.h>
#endif

namespace memguard::platform {

#ifdef MEMGUARD_ENABLE_TEST_HOOKS
namespace {
std::atomic<std::size_t> module_base_lookups{0};
std::atomic<bool> fail_next_capture{false};
thread_local void (*module_base_lookup_hook)() noexcept = nullptr;
} // namespace

std::size_t testing::module_base_lookup_count() noexcept {
    return module_base_lookups.load(std::memory_order_relaxed);
}

void testing::set_module_base_lookup_hook(void (*const hook)() noexcept) noexcept {
    module_base_lookup_hook = hook;
}

void testing::fail_next_stack_trace_capture() noexcept {
    fail_next_capture.store(true, std::memory_order_relaxed);
}
#endif

std::uint64_t module_base_for_address(const std::uint64_t address) noexcept {
#ifdef MEMGUARD_ENABLE_TEST_HOOKS
    module_base_lookups.fetch_add(1, std::memory_order_relaxed);
    if (module_base_lookup_hook != nullptr) module_base_lookup_hook();
#endif
    if (address == 0) return 0;
#if defined(_WIN32)
    MEMORY_BASIC_INFORMATION information{};
    if (VirtualQuery(reinterpret_cast<const void*>(static_cast<std::uintptr_t>(address)),
                     &information, sizeof(information)) == 0 ||
        information.Type != MEM_IMAGE) {
        return 0;
    }
    const auto base = reinterpret_cast<std::uintptr_t>(information.AllocationBase);
#elif defined(__linux__)
    Dl_info information{};
    if (::dladdr(reinterpret_cast<const void*>(static_cast<std::uintptr_t>(address)),
                 &information) == 0) {
        return 0;
    }
    const auto base = reinterpret_cast<std::uintptr_t>(information.dli_fbase);
#else
    const std::uintptr_t base = 0;
#endif
    return static_cast<std::uint64_t>(base);
}

std::size_t capture_stack_trace(std::uint64_t* const frames,
                                const std::size_t capacity) noexcept {
    if (frames == nullptr || capacity == 0) return 0;
#ifdef MEMGUARD_ENABLE_TEST_HOOKS
    if (fail_next_capture.exchange(false, std::memory_order_relaxed)) return 0;
#endif
#if defined(_WIN32) || defined(__linux__)
    const std::size_t bounded_capacity = std::min(capacity, kMaximumStackTraceFrames);
    std::array<void*, kMaximumStackTraceFrames> addresses{};
#if defined(_WIN32)
    const auto count = static_cast<std::size_t>(CaptureStackBackTrace(
        0, static_cast<DWORD>(bounded_capacity), addresses.data(), nullptr));
#else
    const int captured = ::backtrace(addresses.data(), static_cast<int>(bounded_capacity));
    const auto count = captured > 0 ? static_cast<std::size_t>(captured) : 0;
#endif
    for (std::size_t index = 0; index < count; ++index) {
        frames[index] = static_cast<std::uint64_t>(
            reinterpret_cast<std::uintptr_t>(addresses[index]));
    }
    return count;
#else
    return 0;
#endif
}

} // namespace memguard::platform
