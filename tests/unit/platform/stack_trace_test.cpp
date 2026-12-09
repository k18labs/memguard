#include "memguard/platform/stack_trace.hpp"

#include <array>
#include <cstdint>
#include <iostream>

int main() {
    std::array<std::uint64_t, memguard::platform::kMaximumStackTraceFrames> frames{};
    const auto count = memguard::platform::capture_stack_trace(frames.data(), frames.size());
    if (count == 0 || count > frames.size()) {
        std::cerr << "stack capture must return a bounded, nonempty trace\n";
        return 1;
    }
    for (std::size_t index = 0; index < count; ++index) {
        if (frames[index] == 0) {
            std::cerr << "captured frame addresses must be nonzero\n";
            return 1;
        }
    }
    std::array<std::uint64_t, 1> one_frame{};
    if (memguard::platform::capture_stack_trace(one_frame.data(), one_frame.size()) > 1) {
        std::cerr << "capture must respect caller capacity\n";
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
