#include "memguard/alloc/allocator.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>

namespace {

void invariant_failure() { std::abort(); }

} // namespace

namespace {

bool initialize_allocator() {
    memguard::policy::RuntimeConfig config{};
    config.profile = memguard::policy::Profile::performance;
    config.guard_pages = memguard::policy::GuardPageMode::off;
    config.redzones = false;
    config.quarantine = false;
    config.quarantine_max_bytes = 0;
    config.diagnostics_enabled = false;
    config.allocation_tracking = false;
    config.stack_traces = memguard::policy::StackTraceMode::off;
    config.max_tracked_bytes = 1U << 20;
    memguard::alloc::Error error{};
    return memguard::alloc::initialize(config, &error);
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, const std::size_t size) {
    static const bool initialized = initialize_allocator();
    if (!initialized) invariant_failure();

    const auto byte = [data, size](const std::size_t index) -> std::uint8_t {
        return index < size ? data[index] : 0;
    };
    const std::size_t request_size = 1U +
        ((static_cast<std::size_t>(byte(0)) | (static_cast<std::size_t>(byte(1)) << 8)) % 65536U);
    const unsigned exponent = static_cast<unsigned>(byte(2) % 13U);
    const std::size_t alignment = std::size_t{1} << exponent;
    const bool zero_initialize = (byte(3) & 1U) != 0;

    memguard::alloc::Error error{};
    auto* const allocation = static_cast<std::uint8_t*>(
        memguard::alloc::allocate(request_size, alignment, zero_initialize, &error));
    if (allocation != nullptr) {
        if (reinterpret_cast<std::uintptr_t>(allocation) % alignment != 0) invariant_failure();
        if (zero_initialize && (allocation[0] != 0 || allocation[request_size - 1] != 0)) invariant_failure();
        const std::size_t probes[] = {0, request_size / 2, request_size - 1};
        for (const auto index : probes) allocation[index] = byte(index % std::max<std::size_t>(size, 1));
        if (!memguard::alloc::deallocate(allocation, &error)) invariant_failure();
    }
    if (!memguard::alloc::validate_heap(&error)) invariant_failure();
    return 0;
}
