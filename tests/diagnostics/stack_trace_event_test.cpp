#include "memguard/alloc/allocator.hpp"
#include "memguard/report/json_report.hpp"
#include "stack_trace_test_hooks.hpp"

#include <iostream>
#include <span>
#include <string>

int main() {
    using memguard::platform::testing::module_base_lookup_count;

    const auto initial_lookup_count = module_base_lookup_count();
    memguard::policy::RuntimeConfig config{};
    config.profile = memguard::policy::Profile::diagnostic;
    config.guard_pages = memguard::policy::GuardPageMode::increased;
    config.stack_traces = memguard::policy::StackTraceMode::all;
    memguard::alloc::Error error{};
    if (!memguard::alloc::initialize(config, &error)) {
        std::cerr << "diagnostic runtime initialization failed\n";
        return 1;
    }

    void* const allocation = memguard::alloc::allocate(48, 16, false, &error);
    if (allocation == nullptr) {
        std::cerr << "diagnostic allocation failed\n";
        static_cast<void>(memguard::alloc::shutdown(&error));
        return 1;
    }
    if (module_base_lookup_count() != initial_lookup_count) {
        std::cerr << "diagnostic event producers must publish raw frames without module lookup\n";
        return 1;
    }

    bool found_allocation_trace = false;
    bool found_allocation_module = false;
    memguard::trace::Event allocation_event{};
    memguard::trace::Event event{};
    for (;;) {
        const auto lookups_before_read = module_base_lookup_count();
        if (!memguard::alloc::try_read_event(&event)) break;
        if (module_base_lookup_count() - lookups_before_read != event.stack_depth) {
            std::cerr << "event consumption must perform one module lookup per captured frame\n";
            return 1;
        }
        if (event.type != memguard::trace::EventType::ALLOC) continue;
        allocation_event = event;
        found_allocation_trace = event.stack_depth > 0 &&
            event.stack_depth <= event.stack_trace.size();
        found_allocation_module = false;
        for (std::size_t index = 0; found_allocation_trace && index < event.stack_depth; ++index) {
            const auto address = event.stack_trace[index];
            const auto base = event.stack_module_bases[index];
            found_allocation_trace = address != 0 && base <= address;
            found_allocation_module = found_allocation_module || base != 0;
        }
    }
    if (!found_allocation_trace || !found_allocation_module) {
        std::cerr << "diagnostic ALLOC event must contain bounded frames and module bases\n";
        static_cast<void>(memguard::alloc::deallocate(allocation, &error));
        static_cast<void>(memguard::alloc::shutdown(&error));
        return 1;
    }
    std::string report;
    if (!memguard::report::build_json_report(std::span(&allocation_event, 1), "diagnostic",
            0, 4096, &report) ||
        report.find("\"stack_trace\":[\"0x") == std::string::npos ||
        report.find("\"stack_trace_available\":true") == std::string::npos) {
        std::cerr << "captured stack frames were not serialized into the report\n";
        static_cast<void>(memguard::alloc::deallocate(allocation, &error));
        static_cast<void>(memguard::alloc::shutdown(&error));
        return 1;
    }
    if (!memguard::alloc::deallocate(allocation, &error) ||
        !memguard::alloc::shutdown(&error)) {
        std::cerr << "diagnostic allocation cleanup failed\n";
        return 1;
    }
    std::cout << "stack trace event tests passed\n";
    return 0;
}
