#include "fault_region_registry.hpp"
#include "fault_region_registry_test_hooks.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <thread>

namespace {

int failures = 0;

void expect(const bool condition, const char* const message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        ++failures;
    }
}

void test_guard_region_boundaries_and_replacement() {
    using namespace memguard::platform;
    constexpr std::size_t owner = 7;
    expect(publish_fault_region(owner, 0x1000, 0x4000, 0x2000, 0x3000,
                                FaultRegionKind::guarded),
           "guarded range is registered");
    expect(classify_fault_address(0x0fff) == FaultClassification::suspected,
           "address before mapping is suspected");
    expect(classify_fault_address(0x1000) == FaultClassification::guard_page_access,
           "leading guard start is classified");
    expect(classify_fault_address(0x1fff) == FaultClassification::guard_page_access,
           "leading guard end is classified");
    expect(classify_fault_address(0x2000) == FaultClassification::suspected,
           "accessible start is not classified as a guard fault");
    expect(classify_fault_address(0x2fff) == FaultClassification::suspected,
           "accessible end is not classified as a guard fault");
    expect(classify_fault_address(0x3000) == FaultClassification::guard_page_access,
           "trailing guard start is classified");
    expect(classify_fault_address(0x3fff) == FaultClassification::guard_page_access,
           "trailing guard end is classified");
    expect(classify_fault_address(0x4000) == FaultClassification::suspected,
           "mapping end is exclusive");

    expect(publish_fault_region(owner, 0x5000, 0x8000, 0x6000, 0x7000,
                                FaultRegionKind::guarded),
           "owner slot can publish an updated range");
    expect(classify_fault_address(0x1000) == FaultClassification::suspected,
           "replaced mapping no longer classifies");
    expect(classify_fault_address(0x5000) == FaultClassification::guard_page_access,
           "replacement mapping classifies at its new boundary");
    expect(clear_fault_region(owner), "owner slot is cleared");
    expect(classify_fault_address(0x5000) == FaultClassification::suspected,
           "cleared mapping no longer classifies");
}

void test_quarantined_region_and_invalid_ranges() {
    using namespace memguard::platform;
    constexpr std::size_t owner = 11;
    expect(publish_fault_region(owner, 0x9000, 0xa000, 0, 0,
                                FaultRegionKind::quarantined),
           "quarantined mapping is registered");
    expect(classify_fault_address(0x9000) == FaultClassification::quarantined_mapping_access,
           "quarantine mapping start is classified");
    expect(classify_fault_address(0x9fff) == FaultClassification::quarantined_mapping_access,
           "quarantine mapping end is classified");
    expect(classify_fault_address(0xa000) == FaultClassification::suspected,
           "quarantine mapping end is exclusive");
    expect(!publish_fault_region(kFaultRegionRegistryCapacity, 0x1000, 0x2000,
                                 0x1000, 0x2000, FaultRegionKind::guarded),
           "out-of-range owner index is rejected");
    expect(!publish_fault_region(owner, 0x2000, 0x1000, 0x2000, 0x2001,
                                 FaultRegionKind::guarded),
           "reversed mapping bounds are rejected");
    expect(!publish_fault_region(owner, 0x1000, 0x3000, 0x0fff, 0x2000,
                                 FaultRegionKind::guarded),
           "accessible range outside mapping is rejected");
    expect(!publish_fault_region(owner, 0x1000, 0x3000, 0x2000, 0x2000,
                                 FaultRegionKind::guarded),
           "empty accessible range is rejected");
    expect(!publish_fault_region(owner, 0x1000, 0x3000, 0, 0,
                                 static_cast<FaultRegionKind>(99)),
           "unknown region kind is rejected");
    expect(clear_fault_region(owner), "quarantine entry is cleared");
}

struct UpdatePause {
    std::atomic<bool> entered{false};
    std::atomic<bool> release{false};
};

void pause_after_update_begins(void* const context) noexcept {
    auto& pause = *static_cast<UpdatePause*>(context);
    pause.entered.store(true, std::memory_order_release);
    while (!pause.release.load(std::memory_order_acquire)) {
        std::this_thread::yield();
    }
}

void test_fault_during_registry_update_falls_back_without_retry() {
    using namespace memguard::platform;
    constexpr std::size_t owner = 13;
    expect(publish_fault_region(owner, 0x11000, 0x14000, 0x12000, 0x13000,
                                FaultRegionKind::guarded),
           "initial range is available before update");
    UpdatePause pause{};
    testing::set_fault_registry_update_hook(pause_after_update_begins, &pause);
    std::thread writer([&pause, owner] {
        static_cast<void>(publish_fault_region(owner, 0x15000, 0x18000,
                                               0x16000, 0x17000,
                                               FaultRegionKind::guarded));
        pause.release.store(true, std::memory_order_release);
    });
    for (std::size_t attempt = 0; attempt < 100'000 &&
         !pause.entered.load(std::memory_order_acquire); ++attempt) {
        std::this_thread::yield();
    }
    expect(pause.entered.load(std::memory_order_acquire),
           "writer reaches an in-progress registry snapshot");
    expect(classify_fault_address(0x11000) == FaultClassification::suspected,
           "reader does not classify a fault while registry update is in progress");
    pause.release.store(true, std::memory_order_release);
    writer.join();
    testing::set_fault_registry_update_hook(nullptr, nullptr);
    expect(classify_fault_address(0x11000) == FaultClassification::suspected,
           "old address is absent after update completes");
    expect(classify_fault_address(0x15000) == FaultClassification::guard_page_access,
           "new address appears after update completes");
    expect(clear_fault_region(owner), "updated test range is cleared");
}

} // namespace

int main() {
    test_guard_region_boundaries_and_replacement();
    test_quarantined_region_and_invalid_ranges();
    test_fault_during_registry_update_falls_back_without_retry();
    if (failures != 0) std::cerr << failures << " fault-registry assertion(s) failed\n";
    return failures == 0 ? 0 : 1;
}
