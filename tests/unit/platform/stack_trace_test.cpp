#include "memguard/platform/stack_trace.hpp"

#include <array>
#include <cstdint>
#include <iostream>
#include <limits>

int main() {
    constexpr auto maximum = memguard::platform::kMaximumStackTraceFrames;
    constexpr auto unwritten = std::numeric_limits<std::uint64_t>::max();
    std::array<std::uint64_t, maximum + 1> frames{};
    std::array<std::uint64_t, maximum + 1> module_bases{};
    frames.fill(unwritten);
    module_bases.fill(unwritten);
    const auto count = memguard::platform::capture_stack_trace(
        frames.data(), module_bases.data(), frames.size());
    if (count == 0 || count > maximum) {
        std::cerr << "stack capture must return a bounded, nonempty trace\n";
        return 1;
    }
    bool found_module = false;
    for (std::size_t index = 0; index < count; ++index) {
        if (frames[index] == 0 || frames[index] == unwritten ||
            module_bases[index] == unwritten || module_bases[index] > frames[index]) {
            std::cerr << "each captured frame must have a corresponding module base\n";
            return 1;
        }
        found_module = found_module || module_bases[index] != 0;
    }
    if (!found_module) {
        std::cerr << "stack capture must resolve at least one image\n";
        return 1;
    }
    for (std::size_t index = count; index < frames.size(); ++index) {
        if (frames[index] != unwritten || module_bases[index] != unwritten) {
            std::cerr << "capture must leave unused output entries unchanged\n";
            return 1;
        }
    }
    const auto stack_address = static_cast<std::uint64_t>(
        reinterpret_cast<std::uintptr_t>(&frames));
    if (memguard::platform::module_base_for_address(1) != 0 ||
        memguard::platform::module_base_for_address(stack_address) != 0) {
        std::cerr << "unmapped and non-image addresses must remain unresolved\n";
        return 1;
    }
    std::array<std::uint64_t, 1> one_frame{};
    std::array<std::uint64_t, 2> one_module{unwritten, unwritten};
    if (memguard::platform::capture_stack_trace(
            one_frame.data(), one_module.data(), one_frame.size()) != 1 ||
        one_module[0] == unwritten || one_module[1] != unwritten) {
        std::cerr << "paired capture must respect caller capacity\n";
        return 1;
    }
    if (memguard::platform::capture_stack_trace(one_frame.data(), one_frame.size()) != 1 ||
        one_frame[0] == 0) {
        std::cerr << "raw capture must still return a frame\n";
        return 1;
    }
    if (memguard::platform::capture_stack_trace(nullptr, 1) != 0 ||
        memguard::platform::capture_stack_trace(frames.data(), 0) != 0) {
        std::cerr << "invalid capture requests must return zero\n";
        return 1;
    }
    std::cout << "stack trace tests passed\n";
    return 0;
}
