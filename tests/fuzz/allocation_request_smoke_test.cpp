#include "memguard/alloc/allocator.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <limits>

namespace {

constexpr std::size_t kTrackedLimit = 1U << 20;
constexpr std::array<std::size_t, 24> kBoundarySizes{
    0, 1, 2, 7, 8, 15, 16, 31, 32, 63, 64, 127, 128, 255, 256, 2047, 2048,
    2049, 4095, 4096, 65535, 65536, kTrackedLimit, kTrackedLimit + 1};
constexpr std::array<std::size_t, 15> kAlignments{
    0, 1, 2, 3, 4, 8, 16, 32, 64, 256, 4096, 65536,
    std::size_t{1} << 20, std::size_t{1} << (sizeof(std::size_t) * 8 - 1),
    std::numeric_limits<std::size_t>::max()};

std::uint64_t next_random(std::uint64_t* const state) noexcept {
    *state ^= *state << 13;
    *state ^= *state >> 7;
    *state ^= *state << 17;
    return *state;
}

bool is_power_of_two(const std::size_t value) noexcept {
    return value != 0 && (value & (value - 1)) == 0;
}

} // namespace

int main() {
    memguard::policy::RuntimeConfig config{};
    config.profile = memguard::policy::Profile::performance;
    config.guard_pages = memguard::policy::GuardPageMode::off;
    config.redzones = false;
    config.quarantine = false;
    config.quarantine_max_bytes = 0;
    config.diagnostics_enabled = false;
    config.allocation_tracking = false;
    config.stack_traces = memguard::policy::StackTraceMode::off;
    config.max_tracked_bytes = kTrackedLimit;

    memguard::alloc::Error error{};
    if (!memguard::alloc::initialize(config, &error)) {
        std::cerr << "allocator request fuzz smoke: initialization failed\n";
        return 1;
    }

    std::uint64_t random = 0x6d656d6775617264ULL;
    constexpr std::size_t kCases = 4096;
    for (std::size_t iteration = 0; iteration < kCases; ++iteration) {
        const auto random_size = static_cast<std::size_t>(next_random(&random));
        const auto random_alignment = static_cast<std::size_t>(next_random(&random));
        std::size_t size = random_size;
        std::size_t alignment = random_alignment;
        switch (iteration % 4) {
        case 0:
            size = random_size % (kTrackedLimit + 2);
            alignment = kAlignments[random_alignment % kAlignments.size()];
            break;
        case 1:
            size = kBoundarySizes[random_size % kBoundarySizes.size()];
            alignment = kAlignments[random_alignment % kAlignments.size()];
            break;
        case 2:
            break;
        default:
            size = random_size % 1024;
            alignment = std::size_t{1} << (random_alignment % 17);
            break;
        }

        const bool invalid_request = size == 0 || !is_power_of_two(alignment);
        const bool zero_initialize = (next_random(&random) & 1U) != 0;
        auto* const allocation = static_cast<unsigned char*>(
            memguard::alloc::allocate(size, alignment, zero_initialize, &error));
        if (allocation == nullptr) {
            if (invalid_request) {
                if (error != memguard::alloc::Error::invalid_argument) {
                    std::cerr << "allocator request fuzz smoke: invalid request had wrong status\n";
                    return 2;
                }
            } else if (error == memguard::alloc::Error::none ||
                       error == memguard::alloc::Error::invalid_pointer ||
                       error == memguard::alloc::Error::double_free ||
                       error == memguard::alloc::Error::metadata_corruption) {
                std::cerr << "allocator request fuzz smoke: valid request had impossible status\n";
                return 3;
            }
        } else {
            const auto address = reinterpret_cast<std::uintptr_t>(allocation);
            if (invalid_request || address % alignment != 0) {
                std::cerr << "allocator request fuzz smoke: successful request violated alignment\n";
                return 4;
            }
            if (zero_initialize &&
                (allocation[0] != 0 || allocation[size / 2] != 0 || allocation[size - 1] != 0)) {
                std::cerr << "allocator request fuzz smoke: zeroed allocation contained data\n";
                return 5;
            }
            allocation[0] = static_cast<unsigned char>(iteration);
            allocation[size / 2] = static_cast<unsigned char>(iteration >> 3);
            allocation[size - 1] = static_cast<unsigned char>(iteration >> 7);
            if (!memguard::alloc::deallocate(allocation, &error)) {
                std::cerr << "allocator request fuzz smoke: valid allocation could not be freed\n";
                return 6;
            }
        }

        if (iteration % 64 == 0 && !memguard::alloc::validate_heap(&error)) {
            std::cerr << "allocator request fuzz smoke: heap validation failed\n";
            return 7;
        }
    }

    memguard::alloc::Statistics statistics{};
    if (!memguard::alloc::get_statistics(&statistics, &error) ||
        statistics.live_allocations != 0 || statistics.live_bytes != 0 ||
        !memguard::alloc::validate_heap(&error) || !memguard::alloc::shutdown(&error)) {
        std::cerr << "allocator request fuzz smoke: final heap invariants failed\n";
        return 8;
    }
    std::cout << "allocator request fuzz smoke passed " << kCases << " cases\n";
    return 0;
}
