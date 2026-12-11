#include "memguard/alloc/allocator.hpp"
#include "allocator_test_hooks.hpp"
#include "virtual_memory_test_hooks.hpp"
#include "stack_trace_test_hooks.hpp"
#include "memguard/memguard.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <limits>
#include <thread>

namespace {

int failures = 0;

void expect(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        ++failures;
    }
}

void test_allocate_resize_free_and_statistics() {
    using memguard::alloc::Error;
    using memguard::alloc::Statistics;
    using memguard::policy::RuntimeConfig;

    Error error = Error::none;
    const RuntimeConfig config{};
    expect(memguard::alloc::initialize(config, &error), "balanced runtime initializes");
    expect(error == Error::none, "successful initialization clears the error");

    auto* bytes = static_cast<unsigned char*>(
        memguard::alloc::allocate(16, 16, false, &error));
    expect(bytes != nullptr, "small allocation succeeds");
    if (bytes == nullptr) {
        return;
    }
    expect(reinterpret_cast<std::uintptr_t>(bytes) % 16 == 0,
           "requested alignment is satisfied");
    for (std::size_t index = 0; index < 16; ++index) {
        bytes[index] = static_cast<unsigned char>(index + 1);
    }

    Statistics stats{};
    expect(memguard::alloc::get_statistics(&stats, &error), "allocation statistics are available");
    expect(stats.live_allocations == 1 && stats.live_bytes == 16,
           "statistics account for the live request");
    expect(memguard::alloc::validate_heap(&error), "heap validates before resize");

    auto* resized = static_cast<unsigned char*>(
        memguard::alloc::reallocate(bytes, 64, &error));
    expect(resized != nullptr, "realloc grows the allocation");
    if (resized != nullptr) {
        for (std::size_t index = 0; index < 16; ++index) {
            expect(resized[index] == index + 1, "realloc preserves old contents");
        }
        expect(memguard::alloc::deallocate(resized, &error), "resized block can be freed");
    }

    expect(memguard::alloc::get_statistics(&stats, &error), "post-free statistics are available");
    expect(stats.live_allocations == 0 && stats.live_bytes == 0,
           "freed block is no longer live");
    expect(stats.quarantined_bytes != 0, "balanced profile quarantines released storage");
    expect(stats.guarded_allocations == 0,
           "guard utilization excludes freed allocations in quarantine");
    expect(memguard::alloc::shutdown(&error), "shutdown flushes quarantine after all frees");
    expect(error == Error::none, "successful shutdown clears the error");
}

void test_errors_and_event_reporting() {
    using memguard::alloc::Error;
    using memguard::policy::RuntimeConfig;
    using memguard::trace::EventType;

    Error error = Error::none;
    expect(!memguard::alloc::deallocate(reinterpret_cast<void*>(static_cast<std::uintptr_t>(0x12345)),
                                        &error),
           "invalid free is reported");
    expect(error == Error::not_initialized, "free before initialization is rejected");

    expect(memguard::alloc::initialize(RuntimeConfig{}, &error), "runtime initializes again");
    expect(memguard::alloc::allocate(0, 16, false, &error) == nullptr,
           "zero-sized allocation is rejected");
    expect(error == Error::invalid_argument, "zero size reports invalid argument");
    expect(memguard::alloc::allocate(16, 3, false, &error) == nullptr,
           "non-power-of-two alignment is rejected");

    expect(!memguard::alloc::deallocate(reinterpret_cast<void*>(static_cast<std::uintptr_t>(0x12345)),
                                        &error),
           "invalid pointer is rejected while initialized");
    expect(error == Error::invalid_pointer, "invalid pointer has a distinct error");
    memguard::trace::Event event{};
    bool found_invalid_free = false;
    while (memguard::alloc::try_read_event(&event)) {
        found_invalid_free = found_invalid_free || event.type == EventType::INVALID_FREE;
    }
    expect(found_invalid_free, "invalid free emits the design event vocabulary");
    expect(memguard::alloc::shutdown(&error), "empty runtime shuts down");
}

void test_allocator_routes_small_requests_to_shared_slabs() {
    using namespace memguard;
    policy::RuntimeConfig config{};
    config.profile = policy::Profile::performance;
    config.guard_pages = policy::GuardPageMode::off;
    config.redzones = false;
    config.quarantine = false;
    config.quarantine_max_bytes = 0;
    config.stack_traces = policy::StackTraceMode::off;
    alloc::Error error{};
    expect(alloc::initialize(config, &error), "performance runtime initializes for slab routing");
    void* first = alloc::allocate(16, 16, false, &error);
    void* second = alloc::allocate(24, 16, false, &error);
    expect(first != nullptr && second != nullptr, "small allocations use slab classes");
    expect(first != second, "simultaneous small allocations have distinct addresses");
    alloc::Statistics stats{};
    expect(alloc::get_statistics(&stats, &error) && stats.small_slab_count == 1,
           "small allocations share one backing slab");
    expect(alloc::deallocate(first, &error) && alloc::deallocate(second, &error),
           "slab allocations can be released");
    expect(alloc::shutdown(&error), "slab mappings release at runtime shutdown");
}

void test_slab_quarantine_is_logical_and_block_sized() {
    using namespace memguard;
    alloc::Error error{};
    expect(alloc::initialize(policy::RuntimeConfig{}, &error),
           "balanced runtime initializes for slab quarantine");
    void* guarded = alloc::allocate(8, 16, false, &error);
    void* first_slab_block = alloc::allocate(8, 16, false, &error);
    void* second_slab_block = alloc::allocate(8, 16, false, &error);
    expect(guarded != nullptr && first_slab_block != nullptr && second_slab_block != nullptr,
           "guarded and slab backed allocations succeed");
    expect(alloc::deallocate(first_slab_block, &error) &&
               alloc::deallocate(second_slab_block, &error),
           "slab blocks enter quarantine without protecting their shared pages");
    alloc::Statistics stats{};
    expect(alloc::get_statistics(&stats, &error) && stats.quarantined_bytes == 128,
           "slab quarantine accounts for block capacity instead of the whole slab");
    expect(alloc::validate_heap(&error), "other allocations remain valid while slab blocks quarantine");
    expect(alloc::deallocate(guarded, &error), "guarded mapping can be freed alongside slab blocks");
    expect(alloc::shutdown(&error), "shutdown flushes mapping and slab quarantine");
}

void test_quarantine_ring_saturates_and_evicts_oldest() {
    using namespace memguard;
    constexpr std::size_t quarantine_capacity = 4096;
    constexpr std::size_t allocation_count = quarantine_capacity + 8;
    policy::RuntimeConfig config{};
    config.quarantine = true;
    config.quarantine_max_bytes = 16 * 1024 * 1024;
    config.stack_traces = policy::StackTraceMode::off;
    alloc::Error error{};
    expect(alloc::initialize(config, &error), "runtime initializes for quarantine saturation");

    std::array<void*, allocation_count> allocations{};
    bool operations_succeeded = true;
    for (auto& pointer : allocations) {
        pointer = alloc::allocate(8, 16, false, &error);
        if (pointer == nullptr) {
            operations_succeeded = false;
            break;
        }
    }
    for (void* pointer : allocations) {
        if (pointer != nullptr && !alloc::deallocate(pointer, &error)) {
            operations_succeeded = false;
        }
    }
    expect(operations_succeeded,
           "more allocations than the quarantine ring capacity can be released");

    alloc::Statistics stats{};
    expect(alloc::get_statistics(&stats, &error) && stats.live_allocations == 0 &&
               stats.live_bytes == 0 && stats.quarantined_bytes <= config.quarantine_max_bytes,
           "quarantine accounting remains bounded after oldest-entry eviction");
    expect(alloc::testing::quarantine_entry_count() == quarantine_capacity,
           "quarantine entry ring remains full at its fixed capacity after eviction");
    expect(!alloc::deallocate(allocations.back(), &error) && error == alloc::Error::double_free,
           "newest released allocation remains protected after ring saturation");
    expect(alloc::validate_heap(&error), "heap remains valid after quarantine ring saturation");
    trace::Event discarded_event{};
    while (alloc::try_read_event(&discarded_event)) {}
    expect(alloc::shutdown(&error), "shutdown flushes the saturated quarantine ring");
}

void test_all_guard_mode_uses_dedicated_mappings() {
    using namespace memguard;
    policy::RuntimeConfig config{};
    config.guard_pages = policy::GuardPageMode::all;
    alloc::Error error{};
    expect(alloc::initialize(config, &error), "all-guard runtime initializes");
    void* guarded = alloc::allocate(128, 16, false, &error);
    expect(guarded != nullptr, "guarded allocation succeeds");
    alloc::Statistics stats{};
    expect(alloc::get_statistics(&stats, &error) && stats.guarded_allocations == 1,
           "all-guard mode reports the live guarded mapping");
    expect(stats.small_slab_count == 0,
           "guarded small requests do not share slab mappings");
    expect(alloc::deallocate(guarded, &error),
           "guarded allocation releases into quarantine");
    expect(alloc::get_statistics(&stats, &error) && stats.guarded_allocations == 0,
           "guard utilization excludes a released guarded allocation");
    expect(alloc::shutdown(&error), "guarded mapping and quarantine release at shutdown");
}

void test_allocator_routes_medium_requests_to_spans() {
    using namespace memguard;
    policy::RuntimeConfig config{};
    config.profile = policy::Profile::performance;
    config.guard_pages = policy::GuardPageMode::off;
    config.redzones = false;
    config.quarantine = false;
    config.quarantine_max_bytes = 0;
    config.stack_traces = policy::StackTraceMode::off;
    alloc::Error error{};
    expect(alloc::initialize(config, &error), "performance runtime initializes for span routing");
    void* first = alloc::allocate(4096, 16, false, &error);
    void* second = alloc::allocate(8192, 16, false, &error);
    void* aligned = alloc::allocate(3000, 4096, false, &error);
    expect(first != nullptr && second != nullptr && aligned != nullptr,
           "medium allocations use span arenas");
    expect(reinterpret_cast<std::uintptr_t>(aligned) % 4096 == 0,
           "medium spans preserve page-sized requested alignment");
    alloc::Statistics stats{};
    expect(alloc::get_statistics(&stats, &error) && stats.medium_span_leases == 3,
           "allocator tracks live medium span allocations");
    expect(alloc::deallocate(first, &error) && alloc::deallocate(second, &error) &&
               alloc::deallocate(aligned, &error),
           "span allocations can be released and coalesced");
    expect(alloc::get_statistics(&stats, &error) && stats.medium_span_leases == 0,
           "span allocation count falls after releases");
    expect(alloc::shutdown(&error), "span arenas release at runtime shutdown");
}

void test_quarantine_and_redzone_detection() {
    using memguard::alloc::Error;
    using memguard::policy::RuntimeConfig;

    RuntimeConfig config{};
    Error error = Error::none;
    expect(memguard::alloc::initialize(config, &error), "runtime initializes without quarantine");
    auto* bytes = static_cast<unsigned char*>(
        memguard::alloc::allocate(8, alignof(std::max_align_t), false, &error));
    expect(bytes != nullptr, "redzone fixture allocates");
    if (bytes != nullptr) {
        bytes[8] = 0;
        expect(!memguard::alloc::deallocate(bytes, &error),
               "redzone overwrite is detected at free");
        expect(error == Error::redzone_corruption, "redzone corruption is classified");
        bool found_memory_fault = false;
        memguard::trace::Event event{};
        while (memguard::alloc::try_read_event(&event)) {
            found_memory_fault = found_memory_fault ||
                event.type == memguard::trace::EventType::MEMORY_FAULT;
        }
        expect(found_memory_fault, "redzone corruption emits a memory fault event");
        bytes[8] = 0xFA;
        expect(memguard::alloc::deallocate(bytes, &error),
               "restoring the checked redzone permits cleanup");
    }

    auto* resize_bytes = static_cast<unsigned char*>(
        memguard::alloc::allocate(8, alignof(std::max_align_t), false, &error));
    expect(resize_bytes != nullptr, "realloc redzone fixture allocates");
    if (resize_bytes != nullptr) {
        resize_bytes[8] = 0;
        expect(memguard::alloc::reallocate(resize_bytes, 16, &error) == nullptr,
               "redzone overwrite is detected before realloc");
        expect(error == Error::redzone_corruption,
               "realloc classifies redzone corruption");
        bool found_memory_fault = false;
        memguard::trace::Event event{};
        while (memguard::alloc::try_read_event(&event)) {
            found_memory_fault = found_memory_fault ||
                event.type == memguard::trace::EventType::MEMORY_FAULT;
        }
        expect(found_memory_fault, "realloc redzone corruption emits a memory fault event");
        resize_bytes[8] = 0xFA;
        expect(memguard::alloc::deallocate(resize_bytes, &error),
               "restoring the realloc fixture redzone permits cleanup");
    }
    expect(memguard::alloc::shutdown(&error), "runtime shuts down after redzone cleanup");
}

void test_slot_mapping_mismatch_is_metadata_corruption_on_free_and_realloc() {
    using namespace memguard;
    alloc::Error error{};
    expect(alloc::initialize(policy::RuntimeConfig{}, &error),
           "runtime initializes for owner-slot identity checks");

    void* free_pointer = alloc::allocate(32, 16, false, &error);
    expect(free_pointer != nullptr, "free identity fixture allocates");
    if (free_pointer != nullptr) {
        expect(alloc::testing::toggle_slot_mapping_size(free_pointer),
               "free fixture slot mapping can be corrupted");
        expect(!alloc::deallocate(free_pointer, &error),
               "free rejects a slot mapping mismatch");
        expect(error == alloc::Error::metadata_corruption,
               "free classifies a slot mapping mismatch as metadata corruption");
        expect(alloc::testing::toggle_slot_mapping_size(free_pointer),
               "free fixture slot mapping can be restored");
        bool found_metadata_corruption = false;
        bool found_memory_fault = false;
        trace::Event event{};
        while (alloc::try_read_event(&event)) {
            found_metadata_corruption = found_metadata_corruption ||
                event.type == trace::EventType::METADATA_CORRUPTION;
            found_memory_fault = found_memory_fault ||
                event.type == trace::EventType::MEMORY_FAULT;
        }
        expect(found_metadata_corruption,
               "free slot mismatch emits metadata corruption");
        expect(!found_memory_fault,
               "free slot mismatch does not emit a memory fault");
        expect(alloc::deallocate(free_pointer, &error),
               "restored free fixture remains releasable");
    }

    void* realloc_pointer = alloc::allocate(32, 16, false, &error);
    expect(realloc_pointer != nullptr, "realloc identity fixture allocates");
    if (realloc_pointer != nullptr) {
        expect(alloc::testing::toggle_slot_mapping_size(realloc_pointer),
               "realloc fixture slot mapping can be corrupted");
        expect(alloc::reallocate(realloc_pointer, 64, &error) == nullptr,
               "realloc rejects a slot mapping mismatch");
        expect(error == alloc::Error::metadata_corruption,
               "realloc classifies a slot mapping mismatch as metadata corruption");
        expect(alloc::testing::toggle_slot_mapping_size(realloc_pointer),
               "realloc fixture slot mapping can be restored");
        bool found_metadata_corruption = false;
        bool found_memory_fault = false;
        trace::Event event{};
        while (alloc::try_read_event(&event)) {
            found_metadata_corruption = found_metadata_corruption ||
                event.type == trace::EventType::METADATA_CORRUPTION;
            found_memory_fault = found_memory_fault ||
                event.type == trace::EventType::MEMORY_FAULT;
        }
        expect(found_metadata_corruption,
               "realloc slot mismatch emits metadata corruption");
        expect(!found_memory_fault,
               "realloc slot mismatch does not emit a memory fault");
        expect(alloc::deallocate(realloc_pointer, &error),
               "restored realloc fixture remains releasable");
    }

    expect(alloc::shutdown(&error), "identity-check runtime shuts down cleanly");
}

void test_byte_limit_and_failed_realloc_preservation() {
    using memguard::alloc::Error;
    using memguard::policy::RuntimeConfig;

    RuntimeConfig config{};
    config.max_tracked_bytes = 8;
    Error error = Error::none;
    expect(memguard::alloc::initialize(config, &error), "limited runtime initializes");
    auto* original = static_cast<unsigned char*>(
        memguard::alloc::allocate(8, 16, false, &error));
    expect(original != nullptr, "allocation exactly at the byte limit succeeds");
    if (original != nullptr) {
        std::memset(original, 0x5a, 8);
        expect(memguard::alloc::reallocate(original, 9, &error) == nullptr,
               "realloc beyond the tracked-byte limit fails");
        expect(error == Error::limit_exceeded, "budget failure is classified");
        for (std::size_t index = 0; index < 8; ++index) {
            expect(original[index] == 0x5a, "failed realloc preserves the original block");
        }
        expect(memguard::alloc::deallocate(original, &error), "original block remains freeable");
    }
    expect(memguard::alloc::shutdown(&error), "limited runtime shuts down after cleanup");
}

void test_failed_realloc_and_quarantined_double_free() {
    using namespace memguard;
    alloc::Error error{};
    expect(alloc::initialize(policy::RuntimeConfig{}, &error),
           "runtime initializes for oversized resize and double-free checks");
    auto* original = static_cast<unsigned char*>(alloc::allocate(32, 16, false, &error));
    expect(original != nullptr, "allocation for failed resize succeeds");
    if (original != nullptr) {
        std::memset(original, 0x6b, 32);
        expect(alloc::reallocate(original, std::numeric_limits<std::size_t>::max(), &error) == nullptr,
               "oversized realloc fails without allocating");
        expect(error == alloc::Error::limit_exceeded,
               "oversized realloc reports the configured allocation limit");
        for (std::size_t index = 0; index < 32; ++index) {
            expect(original[index] == 0x6b, "failed oversized realloc preserves original contents");
        }
        expect(alloc::deallocate(original, &error), "original allocation remains releasable");
        expect(alloc::reallocate(original, 48, &error) == nullptr,
               "realloc on a quarantined pointer is rejected");
        expect(error == alloc::Error::double_free,
               "realloc on a quarantined pointer reports double free");
        expect(!alloc::deallocate(original, &error),
               "a pointer retained in quarantine is recognized as a double free");
        expect(error == alloc::Error::double_free,
               "quarantined double free has the dedicated error code");
    }
    bool found_double_free = false;
    trace::Event event{};
    while (alloc::try_read_event(&event)) {
        found_double_free = found_double_free || event.type == trace::EventType::DOUBLE_FREE;
    }
    expect(found_double_free, "quarantined double free emits a diagnostic event");
    expect(alloc::shutdown(&error), "runtime shuts down after double-free diagnostic");
}

void test_shutdown_refuses_live_allocations_without_stopping_runtime() {
    using namespace memguard;
    alloc::Error error{};
    expect(alloc::initialize(policy::RuntimeConfig{}, &error),
           "runtime initializes for live-allocation shutdown check");
    void* live = alloc::allocate(24, 16, false, &error);
    expect(live != nullptr, "live allocation is created");
    expect(!alloc::shutdown(&error), "shutdown refuses to discard a live allocation");
    expect(error == alloc::Error::busy, "live-allocation shutdown reports busy");
    alloc::Statistics stats{};
    expect(alloc::get_statistics(&stats, &error) && stats.live_allocations == 1,
           "runtime remains active with the live allocation tracked");
    expect(alloc::deallocate(live, &error), "live allocation can be freed after busy shutdown");
    expect(alloc::shutdown(&error), "shutdown succeeds after the live allocation is freed");
}

void test_seeded_property_mixed_lifecycle_sequences() {
    using namespace memguard;
    struct LiveAllocation {
        unsigned char* pointer{nullptr};
        std::size_t size{0};
        std::size_t alignment{0};
        unsigned char value{0};
    };
    policy::RuntimeConfig config{};
    config.profile = policy::Profile::performance;
    config.guard_pages = policy::GuardPageMode::off;
    config.redzones = false;
    config.quarantine = false;
    config.quarantine_max_bytes = 0;
    config.stack_traces = policy::StackTraceMode::off;
    alloc::Error error{};
    constexpr std::array<std::uint32_t, 4> seeds{
        0x9e3779b9U, 0x243f6a88U, 0xb7e15162U, 0xdeadbeefU};
    constexpr std::array<std::size_t, 4> alignments{16, 64, 4096, 256};
    bool all_sequences_ok = true;
    for (const auto seed : seeds) {
        std::array<LiveAllocation, 64> live{};
        expect(alloc::initialize(config, &error),
               "performance runtime initializes for seeded lifecycle sequence");
        std::uint32_t random = seed;
        auto next_random = [&random]() {
            random ^= random << 13;
            random ^= random >> 17;
            random ^= random << 5;
            return random;
        };
        bool sequence_ok = true;
        for (std::size_t iteration = 0; iteration < 1200; ++iteration) {
            const auto index = static_cast<std::size_t>(next_random()) % live.size();
            auto& entry = live[index];
            const auto operation = next_random() % 3;
            if (entry.pointer == nullptr) {
                const auto requested = static_cast<std::size_t>(next_random() % 8192) + 1;
                const auto alignment = alignments[next_random() % alignments.size()];
                auto* pointer = static_cast<unsigned char*>(
                    alloc::allocate(requested, alignment, false, &error));
                if (pointer == nullptr ||
                    reinterpret_cast<std::uintptr_t>(pointer) % alignment != 0) {
                    sequence_ok = false;
                    break;
                }
                entry = LiveAllocation{pointer, requested, alignment,
                    static_cast<unsigned char>((index * 37 + iteration + seed) & 0xff)};
                std::memset(entry.pointer, entry.value, entry.size);
            } else if (operation == 0) {
                const auto requested = static_cast<std::size_t>(next_random() % 8192) + 1;
                auto* resized = static_cast<unsigned char*>(
                    alloc::reallocate(entry.pointer, requested, &error));
                if (resized == nullptr) {
                    for (std::size_t byte = 0; byte < entry.size; ++byte) {
                        if (entry.pointer[byte] != entry.value) sequence_ok = false;
                    }
                } else {
                    const auto preserved = std::min(entry.size, requested);
                    for (std::size_t byte = 0; byte < preserved; ++byte) {
                        if (resized[byte] != entry.value) sequence_ok = false;
                    }
                    if (reinterpret_cast<std::uintptr_t>(resized) % entry.alignment != 0) {
                        sequence_ok = false;
                    }
                    entry.pointer = resized;
                    entry.size = requested;
                    std::memset(entry.pointer, entry.value, entry.size);
                }
            } else {
                if (!alloc::deallocate(entry.pointer, &error)) sequence_ok = false;
                entry = LiveAllocation{};
            }

            if (iteration % 40 == 0) {
                std::size_t expected_count = 0;
                std::size_t expected_bytes = 0;
                for (const auto& allocation : live) {
                    if (allocation.pointer == nullptr) continue;
                    ++expected_count;
                    expected_bytes += allocation.size;
                    for (std::size_t byte = 0; byte < allocation.size; ++byte) {
                        if (allocation.pointer[byte] != allocation.value) sequence_ok = false;
                    }
                }
                alloc::Statistics stats{};
                if (!alloc::validate_heap(&error) ||
                    !alloc::get_statistics(&stats, &error) ||
                    stats.live_allocations != expected_count || stats.live_bytes != expected_bytes) {
                    sequence_ok = false;
                }
            }
        }
        for (auto& entry : live) {
            if (entry.pointer == nullptr) continue;
            for (std::size_t byte = 0; byte < entry.size; ++byte) {
                if (entry.pointer[byte] != entry.value) sequence_ok = false;
            }
            if (!alloc::deallocate(entry.pointer, &error)) sequence_ok = false;
            entry = LiveAllocation{};
        }
        alloc::Statistics stats{};
        if (!alloc::get_statistics(&stats, &error) || stats.live_allocations != 0 ||
            stats.live_bytes != 0 || !alloc::shutdown(&error)) {
            sequence_ok = false;
        }
        all_sequences_ok = all_sequences_ok && sequence_ok;
    }
    expect(all_sequences_ok,
           "seeded mixed lifecycles preserve alignment, contents, statistics, and heap invariants");
}

void test_disabled_allocation_tracking_suppresses_routine_events() {
    using namespace memguard;
    policy::RuntimeConfig config{};
    config.allocation_tracking = false;
    alloc::Error error{};
    expect(alloc::initialize(config, &error), "runtime initializes with allocation events disabled");
    trace::Event event{};
    while (alloc::try_read_event(&event)) {}
    void* allocation = alloc::allocate(24, 16, false, &error);
    expect(allocation != nullptr, "allocation still succeeds with event tracking disabled");
    expect(alloc::deallocate(allocation, &error), "allocation still releases with event tracking disabled");

    bool found_routine_event = false;
    while (alloc::try_read_event(&event)) {
        found_routine_event = found_routine_event || event.type == trace::EventType::ALLOC ||
            event.type == trace::EventType::FREE || event.type == trace::EventType::REALLOC ||
            event.type == trace::EventType::OUTSTANDING_ALLOCATION;
    }
    expect(!found_routine_event, "disabled tracking omits routine lifecycle events");
    expect(alloc::shutdown(&error), "runtime shuts down after untracked allocation events");
}

void test_concurrent_allocation_lifecycle() {
    using memguard::alloc::Error;
    using memguard::policy::RuntimeConfig;

    Error error = Error::none;
    expect(memguard::alloc::initialize(RuntimeConfig{}, &error),
           "runtime initializes for concurrent operations");
    std::atomic<std::size_t> failures_seen{0};
    std::array<std::thread, 4> workers;
    for (std::size_t worker = 0; worker < workers.size(); ++worker) {
        workers[worker] = std::thread([worker, &failures_seen] {
            for (std::size_t iteration = 0; iteration < 100; ++iteration) {
                Error local_error = Error::none;
                auto* bytes = static_cast<unsigned char*>(
                    memguard::alloc::allocate(24, 16, false, &local_error));
                if (bytes == nullptr || local_error != Error::none) {
                    ++failures_seen;
                    continue;
                }
                std::memset(bytes, static_cast<int>(worker + 1), 24);
                if (!memguard::alloc::validate_heap(&local_error) ||
                    !memguard::alloc::deallocate(bytes, &local_error)) {
                    ++failures_seen;
                }
            }
        });
    }
    for (auto& worker : workers) worker.join();

    memguard::alloc::Statistics stats{};
    expect(failures_seen.load() == 0, "concurrent allocate, validate, and free calls succeed");
    expect(memguard::alloc::get_statistics(&stats, &error),
           "concurrent lifecycle statistics are available");
    expect(stats.live_allocations == 0 && stats.live_bytes == 0,
           "concurrent lifecycle leaves no live allocations");
    expect(memguard::alloc::shutdown(&error), "concurrent runtime shuts down cleanly");
}

void test_performance_allocator_sharded_concurrency() {
    using namespace memguard;
    using Error = alloc::Error;
    policy::RuntimeConfig config{};
    config.profile = policy::Profile::performance;
    config.guard_pages = policy::GuardPageMode::off;
    config.redzones = false;
    config.quarantine = false;
    config.quarantine_max_bytes = 0;
    config.stack_traces = policy::StackTraceMode::off;
    config.diagnostics_enabled = false;
    config.allocation_tracking = false;
    alloc::Error error{};
    expect(alloc::initialize(config, &error),
           "performance runtime initializes for sharded concurrency");

    constexpr std::size_t worker_count = 8;
    constexpr std::size_t allocations_per_worker = 64;
    std::array<std::array<void*, allocations_per_worker>, worker_count> allocations{};
    std::atomic<std::size_t> failures_seen{0};
    std::array<std::thread, worker_count> workers;
    for (std::size_t worker = 0; worker < worker_count; ++worker) {
        workers[worker] = std::thread([worker, &allocations, &failures_seen] {
            for (std::size_t index = 0; index < allocations_per_worker; ++index) {
                Error local_error{};
                void* pointer = alloc::allocate(24 + (index % 4), 16, false, &local_error);
                if (pointer == nullptr || local_error != Error::none) {
                    ++failures_seen;
                    continue;
                }
                std::memset(pointer, static_cast<int>(worker + 1), 24 + (index % 4));
                allocations[worker][index] = pointer;
            }
        });
    }
    for (auto& worker : workers) worker.join();

    alloc::Statistics stats{};
    expect(failures_seen.load() == 0, "parallel performance allocations all succeed");
    expect(alloc::get_statistics(&stats, &error),
           "sharded live-allocation statistics are available");
    expect(stats.live_allocations == worker_count * allocations_per_worker,
           "metadata count includes allocations from all shards");
    expect(stats.live_bytes == worker_count * (24 * allocations_per_worker + 6 * 16),
           "live-byte accounting includes variable request sizes across shards");

    for (std::size_t worker = 0; worker < worker_count; ++worker) {
        workers[worker] = std::thread([worker, &allocations, &failures_seen] {
            const std::size_t source = (worker + 1) % worker_count;
            for (std::size_t index = 0; index < allocations_per_worker; ++index) {
                Error local_error{};
                if (allocations[source][index] != nullptr &&
                    !alloc::deallocate(allocations[source][index], &local_error)) {
                    ++failures_seen;
                }
            }
        });
    }
    for (auto& worker : workers) worker.join();

    constexpr std::size_t medium_count = 12;
    std::array<std::array<void*, medium_count>, worker_count> medium_allocations{};
    for (std::size_t worker = 0; worker < worker_count; ++worker) {
        workers[worker] = std::thread([worker, &medium_allocations, &failures_seen] {
            for (std::size_t index = 0; index < medium_count; ++index) {
                Error local_error{};
                const std::size_t size = 4096 + index * 257;
                void* pointer = alloc::allocate(size, 64, false, &local_error);
                if (pointer == nullptr || local_error != Error::none) ++failures_seen;
                else {
                    std::memset(pointer, static_cast<int>(worker + 1), size);
                    medium_allocations[worker][index] = pointer;
                }
            }
        });
    }
    for (auto& worker : workers) worker.join();
    expect(failures_seen.load() == 0, "parallel medium span allocations all succeed");
    expect(alloc::get_statistics(&stats, &error) &&
               stats.medium_span_leases == worker_count * medium_count &&
               stats.reserved_virtual_bytes >= 1024 * 1024,
           "medium span leases and reserved arenas aggregate across shards");
    for (std::size_t worker = 0; worker < worker_count; ++worker) {
        workers[worker] = std::thread([worker, &medium_allocations, &failures_seen] {
            const std::size_t source = (worker + 3) % worker_count;
            for (void* pointer : medium_allocations[source]) {
                Error local_error{};
                if (pointer != nullptr && !alloc::deallocate(pointer, &local_error)) ++failures_seen;
            }
        });
    }
    for (auto& worker : workers) worker.join();
    expect(failures_seen.load() == 0, "cross-thread medium span frees all succeed");
    expect(alloc::get_statistics(&stats, &error) && stats.medium_span_leases == 0 &&
               stats.span_free_bytes > 0 && stats.span_fragmented_free_bytes <= stats.span_free_bytes,
           "medium span free-space and fragmentation statistics aggregate");

    void* reusable_medium = alloc::allocate(65 * 1024, 64, false, &error);
    alloc::Statistics before_reuse{};
    expect(reusable_medium != nullptr && alloc::get_statistics(&before_reuse, &error),
           "65 KiB request obtains a reusable medium span");
    expect(reusable_medium != nullptr && alloc::deallocate(reusable_medium, &error),
           "65 KiB medium span releases to its arena");
    reusable_medium = alloc::allocate(65 * 1024, 64, false, &error);
    alloc::Statistics after_reuse{};
    expect(reusable_medium != nullptr && alloc::get_statistics(&after_reuse, &error) &&
               after_reuse.reserved_virtual_bytes == before_reuse.reserved_virtual_bytes,
           "repeated 65 KiB request reuses its bounded arena");
    if (reusable_medium != nullptr) expect(alloc::deallocate(reusable_medium, &error),
                                            "reused 65 KiB span frees cleanly");
    expect(alloc::validate_heap(&error), "medium span heap validates after cross-thread frees");

    constexpr std::size_t realloc_worker_count = 16;
    std::array<std::thread, realloc_worker_count> realloc_workers;
    for (std::size_t worker = 0; worker < realloc_worker_count; ++worker) {
        realloc_workers[worker] = std::thread([&failures_seen] {
            for (std::size_t index = 0; index < 64; ++index) {
                Error local_error{};
                void* pointer = alloc::allocate(4096 + (index % 8) * 128, 64, false,
                                                &local_error);
                if (pointer == nullptr || local_error != Error::none) {
                    ++failures_seen;
                    continue;
                }
                if (alloc::reallocate(pointer, 0, &local_error) != nullptr ||
                    local_error != Error::none) {
                    ++failures_seen;
                    static_cast<void>(alloc::deallocate(pointer, &local_error));
                }
            }
        });
    }
    for (auto& worker : realloc_workers) worker.join();
    expect(failures_seen.load() == 0,
           "concurrent medium realloc-to-zero releases use synchronized shard pools");
    expect(alloc::get_statistics(&stats, &error) && stats.medium_span_leases == 0 &&
               alloc::validate_heap(&error),
           "medium realloc releases leave span leases and metadata consistent");

    for (std::size_t worker = 0; worker < worker_count; ++worker) {
        workers[worker] = std::thread([worker, &failures_seen] {
            for (std::size_t index = 0; index < 256; ++index) {
                Error local_error{};
                void* pointer = alloc::allocate(8 + (index % 32), 16, false, &local_error);
                if (pointer == nullptr || !alloc::deallocate(pointer, &local_error)) {
                    ++failures_seen;
                }
            }
            static_cast<void>(worker);
        });
    }
    for (auto& worker : workers) worker.join();

    void* shared_pointer = alloc::allocate(32, 16, false, &error);
    std::atomic<std::size_t> successful_frees{0};
    std::atomic<std::size_t> double_free_errors{0};
    std::array<std::thread, 2> competing_frees;
    for (auto& worker : competing_frees) {
        worker = std::thread([shared_pointer, &successful_frees, &double_free_errors] {
            Error local_error{};
            if (alloc::deallocate(shared_pointer, &local_error)) {
                ++successful_frees;
            } else if (local_error == Error::double_free) {
                ++double_free_errors;
            }
        });
    }
    for (auto& worker : competing_frees) worker.join();
    expect(shared_pointer != nullptr && successful_frees.load() == 1 &&
               double_free_errors.load() == 1,
           "competing fast frees release one generation exactly once");

    expect(failures_seen.load() == 0,
           "cross-thread frees and overlapping allocation/free loops succeed");
    expect(alloc::get_statistics(&stats, &error) && stats.live_allocations == 0 &&
               stats.live_bytes == 0,
           "sharded accounting returns to zero after concurrent frees");
    expect(alloc::validate_heap(&error), "sharded heap validates after concurrency");
    expect(alloc::shutdown(&error), "performance shards shut down cleanly");

    config.max_tracked_bytes = 2 * 65 * 1024;
    expect(alloc::initialize(config, &error),
           "performance runtime initializes for concurrent medium-span budget enforcement");
    std::array<std::array<void*, 4>, worker_count> medium_budget_allocations{};
    std::atomic<std::size_t> medium_budget_successes{0};
    std::atomic<std::size_t> medium_budget_unexpected_errors{0};
    for (std::size_t worker = 0; worker < worker_count; ++worker) {
        workers[worker] = std::thread([worker, &medium_budget_allocations,
                                       &medium_budget_successes,
                                       &medium_budget_unexpected_errors] {
            for (void*& pointer : medium_budget_allocations[worker]) {
                Error local_error{};
                pointer = alloc::allocate(65 * 1024, 64, false, &local_error);
                if (pointer != nullptr) ++medium_budget_successes;
                else if (local_error != Error::limit_exceeded) ++medium_budget_unexpected_errors;
            }
        });
    }
    for (auto& worker : workers) worker.join();
    expect(medium_budget_unexpected_errors.load() == 0 && medium_budget_successes.load() <= 2,
           "concurrent medium spans respect the exact tracked-byte budget");
    expect(alloc::get_statistics(&stats, &error) && stats.live_bytes <= config.max_tracked_bytes,
           "medium span live-byte statistics stay within budget");
    for (auto& worker_allocations : medium_budget_allocations) {
        for (void* pointer : worker_allocations) {
            if (pointer != nullptr) expect(alloc::deallocate(pointer, &error),
                                           "budgeted medium span can be freed");
        }
    }
    expect(alloc::shutdown(&error), "medium span budget runtime shuts down cleanly");

    config.max_tracked_bytes = 256;
    expect(alloc::initialize(config, &error),
           "performance runtime initializes for concurrent budget enforcement");
    std::array<std::array<void*, 64>, worker_count> budget_allocations{};
    std::atomic<std::size_t> budget_successes{0};
    std::atomic<std::size_t> unexpected_errors{0};
    for (std::size_t worker = 0; worker < worker_count; ++worker) {
        workers[worker] = std::thread([worker, &budget_allocations,
                                       &budget_successes, &unexpected_errors] {
            for (std::size_t index = 0; index < budget_allocations[worker].size(); ++index) {
                Error local_error{};
                void* pointer = alloc::allocate(16, 16, false, &local_error);
                if (pointer != nullptr) {
                    budget_allocations[worker][index] = pointer;
                    ++budget_successes;
                } else if (local_error != Error::limit_exceeded) {
                    ++unexpected_errors;
                }
            }
        });
    }
    for (auto& worker : workers) worker.join();
    expect(unexpected_errors.load() == 0,
           "concurrent budget denials use the documented limit error");
    expect(budget_successes.load() <= config.max_tracked_bytes / 16,
           "concurrent reservations never exceed the tracked-byte budget");
    expect(alloc::get_statistics(&stats, &error) && stats.live_bytes <= 256,
           "live-byte statistics remain within the concurrent budget");
    for (const auto& worker_allocations : budget_allocations) {
        for (void* pointer : worker_allocations) {
            if (pointer != nullptr) expect(alloc::deallocate(pointer, &error),
                                           "budgeted concurrent allocation can be freed");
        }
    }
    expect(alloc::shutdown(&error), "budget test shards shut down cleanly");
}

void test_balanced_guard_sampling_and_cross_thread_release_contract() {
    using namespace memguard;
    policy::RuntimeConfig config{};
    config.profile = policy::Profile::balanced;
    config.guard_pages = policy::GuardPageMode::sampled;
    config.redzones = true;
    config.quarantine = true;
    config.quarantine_max_bytes = 16 * 1024 * 1024;
    config.stack_traces = policy::StackTraceMode::off;
    config.diagnostics_enabled = false;
    config.allocation_tracking = false;
    alloc::Error error{};
    expect(alloc::initialize(config, &error), "balanced mixed runtime initializes");

    constexpr std::size_t worker_count = 8;
    constexpr std::size_t per_worker = 32;
    std::array<std::array<void*, per_worker>, worker_count> pointers{};
    std::atomic<std::size_t> failures_seen{0};
    std::array<std::thread, worker_count> workers;
    for (std::size_t worker = 0; worker < worker_count; ++worker) {
        workers[worker] = std::thread([worker, &pointers, &failures_seen] {
            for (std::size_t index = 0; index < per_worker; ++index) {
                alloc::Error local{};
                const std::size_t size = index % 2 == 0 ? 48 : 4096 + (index % 7) * 128;
                void* pointer = alloc::allocate(size, 64, false, &local);
                if (pointer == nullptr || local != alloc::Error::none) {
                    ++failures_seen;
                    continue;
                }
                std::memset(pointer, static_cast<int>(worker + 1), size);
                pointers[worker][index] = pointer;
            }
        });
    }
    for (auto& worker : workers) worker.join();
    alloc::Statistics stats{};
    expect(failures_seen.load() == 0, "balanced concurrent small and medium allocations succeed");
    expect(alloc::get_statistics(&stats, &error) &&
           stats.live_allocations == worker_count * per_worker &&
           stats.guarded_allocations == worker_count * per_worker / 16,
           "balanced concurrent requests preserve one in sixteen guard sampling");
    expect(alloc::validate_heap(&error), "balanced redzones validate after mixed writes");

    void* competing_pointer = alloc::allocate(96, 16, false, &error);
    std::atomic<std::size_t> successful_competing_frees{0};
    std::atomic<std::size_t> competing_double_frees{0};
    std::array<std::thread, 2> competing_frees;
    for (auto& worker : competing_frees) {
        worker = std::thread([competing_pointer, &successful_competing_frees,
                              &competing_double_frees] {
            alloc::Error local_error{};
            if (alloc::deallocate(competing_pointer, &local_error)) {
                ++successful_competing_frees;
            } else if (local_error == alloc::Error::double_free) {
                ++competing_double_frees;
            }
        });
    }
    for (auto& worker : competing_frees) worker.join();
    expect(competing_pointer != nullptr && successful_competing_frees.load() == 1 &&
           competing_double_frees.load() == 1,
           "competing balanced frees commit one generation exactly once");

    for (std::size_t worker = 0; worker < worker_count; ++worker) {
        workers[worker] = std::thread([worker, &pointers, &failures_seen] {
            for (void* pointer : pointers[(worker + 1) % worker_count]) {
                alloc::Error local{};
                if (pointer != nullptr && !alloc::deallocate(pointer, &local)) ++failures_seen;
            }
        });
    }
    for (auto& worker : workers) worker.join();
    expect(failures_seen.load() == 0, "balanced cross-thread releases all succeed");
    expect(alloc::get_statistics(&stats, &error) && stats.live_allocations == 0 &&
           stats.live_bytes == 0 && stats.guarded_allocations == 0 &&
           stats.quarantined_bytes != 0,
           "balanced quarantine accounts for released guarded and pooled slots");
    expect(alloc::validate_heap(&error), "balanced heap validates after concurrent releases");
    expect(alloc::shutdown(&error), "balanced runtime shuts down after mixed releases");
}

void test_balanced_shard_borrows_idle_slots() {
    using namespace memguard;
    policy::RuntimeConfig config{};
    config.profile = policy::Profile::balanced;
    config.guard_pages = policy::GuardPageMode::sampled;
    config.redzones = true;
    config.quarantine = true;
    config.quarantine_max_bytes = 16 * 1024 * 1024;
    config.stack_traces = policy::StackTraceMode::off;
    config.allocation_tracking = false;
    config.diagnostics_enabled = false;
    alloc::Error error{};
    expect(alloc::initialize(config, &error), "balanced borrowing fixture initializes");

    constexpr std::size_t workers_count = 4;
    constexpr std::size_t per_worker = 2400;
    std::array<std::array<void*, per_worker>, workers_count> pointers{};
    std::array<std::thread, workers_count> workers;
    std::atomic<std::size_t> failures_seen{0};
    for (std::size_t worker = 0; worker < workers_count; ++worker) {
        workers[worker] = std::thread([worker, &pointers, &failures_seen] {
            for (std::size_t index = 0; index < per_worker; ++index) {
                alloc::Error local{};
                auto* pointer = alloc::allocate(32, 16, false, &local);
                if (pointer == nullptr || local != alloc::Error::none) ++failures_seen;
                else pointers[worker][index] = pointer;
            }
        });
    }
    for (auto& worker : workers) worker.join();
    expect(failures_seen.load() == 0,
           "balanced round-robin allocation uses aggregate shard capacity");
    for (const auto& worker_pointers : pointers) {
        for (auto* pointer : worker_pointers) {
            if (pointer != nullptr) expect(alloc::deallocate(pointer, &error),
                                           "round-robin balanced slot releases to its owner shard");
        }
    }
    alloc::Statistics stats{};
    expect(alloc::get_statistics(&stats, &error) && stats.live_allocations == 0,
           "borrowed-slot release accounting returns to zero");
    expect(alloc::shutdown(&error), "balanced borrowing fixture shuts down");
}

void test_balanced_concurrent_dedicated_mapping_reuse() {
    using namespace memguard;
    policy::RuntimeConfig config{};
    config.profile = policy::Profile::balanced;
    config.guard_pages = policy::GuardPageMode::all;
    config.redzones = true;
    config.stack_traces = policy::StackTraceMode::off;
    config.allocation_tracking = false;
    config.diagnostics_enabled = false;
    alloc::Error error{};
    expect(alloc::initialize(config, &error),
           "balanced dedicated-mapping stress runtime initializes");

    constexpr std::size_t worker_count = 8;
    constexpr std::size_t iterations = 4000;
    std::atomic<std::size_t> failures_seen{0};
    std::array<std::thread, worker_count> workers;
    for (std::size_t worker = 0; worker < worker_count; ++worker) {
        workers[worker] = std::thread([worker, &failures_seen] {
            for (std::size_t index = 0; index < iterations; ++index) {
                alloc::Error local{};
                const auto size = 32 + ((worker + index) % 5) * 16;
                auto* pointer = static_cast<unsigned char*>(
                    alloc::allocate(size, 16, false, &local));
                if (pointer == nullptr || local != alloc::Error::none) {
                    ++failures_seen;
                    continue;
                }
                pointer[0] = static_cast<unsigned char>(worker + index);
                pointer[size - 1] = static_cast<unsigned char>(index >> 3);
                if (!alloc::deallocate(pointer, &local)) ++failures_seen;
            }
        });
    }
    for (auto& worker : workers) worker.join();

    alloc::Statistics stats{};
    expect(failures_seen.load() == 0,
           "balanced concurrent dedicated mappings allocate and release without metadata collisions");
    expect(alloc::get_statistics(&stats, &error) && stats.live_allocations == 0 &&
               stats.live_bytes == 0 && stats.guarded_allocations == 0,
           "dedicated mapping stress leaves no live or guarded allocations");
    expect(alloc::validate_heap(&error),
           "dedicated mapping metadata remains consistent after address reuse pressure");
    expect(alloc::shutdown(&error), "dedicated mapping stress runtime shuts down");
}

void test_balanced_mixed_allocations_keep_guard_cadence_and_quarantine_bound() {
    using namespace memguard;
    policy::RuntimeConfig config{};
    config.profile = policy::Profile::balanced;
    config.guard_pages = policy::GuardPageMode::sampled;
    config.redzones = true;
    config.quarantine = true;
    config.quarantine_max_bytes = 1024 * 1024;
    config.stack_traces = policy::StackTraceMode::off;
    config.allocation_tracking = false;
    config.diagnostics_enabled = false;
    alloc::Error error{};
    expect(alloc::initialize(config, &error), "balanced slab runtime initializes");
    constexpr std::size_t worker_count = 8;
    constexpr std::size_t per_worker = 640;
    std::array<std::array<void*, per_worker>, worker_count> allocations{};
    std::array<std::thread, worker_count> workers;
    std::atomic<std::size_t> failures_seen{0};
    for (std::size_t worker = 0; worker < worker_count; ++worker) {
        workers[worker] = std::thread([worker, &allocations, &failures_seen] {
            for (std::size_t index = 0; index < per_worker; ++index) {
                alloc::Error local{};
                const auto size = index % 2 == 0 ? 24 : 4096 + (worker % 4) * 128;
                auto* pointer = alloc::allocate(size, 16, false, &local);
                if (pointer == nullptr || local != alloc::Error::none) ++failures_seen;
                else allocations[worker][index] = pointer;
            }
        });
    }
    for (auto& worker : workers) worker.join();
    alloc::Statistics stats{};
    expect(failures_seen.load() == 0, "balanced mixed allocations succeed under concurrency");
    expect(alloc::get_statistics(&stats, &error) &&
           stats.live_allocations == worker_count * per_worker &&
           stats.guarded_allocations == worker_count * per_worker / 16,
           "balanced mixed requests preserve sampled guard cadence");
    for (std::size_t worker = 0; worker < worker_count; ++worker) {
        workers[worker] = std::thread([worker, &allocations, &failures_seen] {
            for (void* pointer : allocations[(worker + 1) % worker_count]) {
                alloc::Error local{};
                if (pointer != nullptr && !alloc::deallocate(pointer, &local)) ++failures_seen;
            }
        });
    }
    for (auto& worker : workers) worker.join();
    expect(failures_seen.load() == 0, "balanced mixed cross-thread frees succeed under queue pressure");
    expect(alloc::get_statistics(&stats, &error) && stats.live_allocations == 0 &&
           stats.live_bytes == 0 && stats.quarantined_bytes <= config.quarantine_max_bytes &&
           alloc::testing::quarantine_entry_count() <= 4096,
           "balanced concurrent quarantine remains within both configured bounds");
    expect(alloc::validate_heap(&error), "balanced heap validates after queue pressure");
    expect(alloc::shutdown(&error), "balanced queue-pressure runtime shuts down");

    config.quarantine_max_bytes = 64 * 1024;
    expect(alloc::initialize(config, &error), "balanced runtime reinitializes for repeated shard recycling");
    constexpr std::size_t cycles = 40;
    std::array<std::thread, worker_count> recycling_workers;
    std::atomic<std::size_t> recycling_failures{0};
    for (std::size_t worker = 0; worker < worker_count; ++worker) {
        recycling_workers[worker] = std::thread([worker, &recycling_failures] {
            for (std::size_t cycle = 0; cycle < cycles; ++cycle) {
                alloc::Error local{};
                const auto size = (worker + cycle) % 2 == 0 ? 64u : 8192u;
                void* pointer = alloc::allocate(size, 16, false, &local);
                if (pointer == nullptr || local != alloc::Error::none ||
                    !alloc::deallocate(pointer, &local)) {
                    ++recycling_failures;
                }
            }
        });
    }
    for (auto& worker : recycling_workers) worker.join();
    expect(recycling_failures.load() == 0,
           "balanced concurrent frees recycle shard slots through quarantine eviction");
    expect(alloc::validate_heap(&error),
           "balanced heap validates after concurrent quarantine eviction and slot recycling");
    expect(alloc::shutdown(&error), "balanced recycling runtime shuts down");

    expect(alloc::initialize(config, &error), "balanced runtime reinitializes for observer stress");
    std::atomic<bool> stop_observers{false};
    std::atomic<std::size_t> statistics_failures{0};
    std::atomic<std::size_t> validation_failures{0};
    std::atomic<std::size_t> churn_failures{0};
    std::thread statistics_observer([&] {
        while (!stop_observers.load(std::memory_order_relaxed)) {
            alloc::Statistics snapshot{};
            alloc::Error local{};
            if (!alloc::get_statistics(&snapshot, &local) ||
                snapshot.quarantined_bytes > config.quarantine_max_bytes) {
                ++statistics_failures;
            }
        }
    });
    std::thread heap_observer([&] {
        while (!stop_observers.load(std::memory_order_relaxed)) {
            alloc::Error local{};
            if (!alloc::validate_heap(&local)) ++validation_failures;
        }
    });
    std::array<std::thread, 2> churn_workers;
    for (std::size_t worker = 0; worker < churn_workers.size(); ++worker) {
        churn_workers[worker] = std::thread([worker, &churn_failures] {
            for (std::size_t cycle = 0; cycle < 120; ++cycle) {
                alloc::Error local{};
                void* pointer = alloc::allocate(64 + worker * 4096, 16, false, &local);
                if (pointer == nullptr || !alloc::deallocate(pointer, &local)) {
                    ++churn_failures;
                }
            }
        });
    }
    for (auto& worker : churn_workers) worker.join();
    stop_observers.store(true, std::memory_order_relaxed);
    statistics_observer.join();
    heap_observer.join();
    expect(statistics_failures.load() == 0 && validation_failures.load() == 0 &&
           churn_failures.load() == 0,
           "balanced allocation, quarantine eviction, statistics, and validation run concurrently");
    expect(alloc::shutdown(&error), "balanced observer-stress runtime shuts down");
}

void test_virtual_memory_failure_fallbacks() {
    using memguard::alloc::Error;
    using memguard::policy::RuntimeConfig;
    using memguard::platform::testing::Operation;
    using memguard::platform::testing::clear_failures;
    using memguard::platform::testing::fail_next;

    Error error{};
    RuntimeConfig performance{};
    performance.profile = memguard::policy::Profile::performance;
    performance.guard_pages = memguard::policy::GuardPageMode::off;
    performance.redzones = false;
    performance.quarantine = false;
    performance.quarantine_max_bytes = 0;
    performance.stack_traces = memguard::policy::StackTraceMode::off;
    expect(memguard::alloc::initialize(performance, &error),
           "runtime initializes for slab reserve fallback");
    fail_next(Operation::reserve);
    void* allocation = memguard::alloc::allocate(128, alignof(std::max_align_t), false, &error);
    expect(allocation != nullptr,
           "failed slab reservation falls back to a dedicated mapping");
    if (allocation != nullptr) {
        expect(memguard::alloc::deallocate(allocation, &error),
               "fallback allocation can be released");
    }
    expect(memguard::alloc::shutdown(&error), "fallback runtime shuts down");
    clear_failures();

    RuntimeConfig guarded{};
    guarded.guard_pages = memguard::policy::GuardPageMode::all;
    expect(memguard::alloc::initialize(guarded, &error),
           "runtime initializes for dedicated mapping failures");
    fail_next(Operation::reserve);
    expect(memguard::alloc::allocate(128, alignof(std::max_align_t), false, &error) == nullptr,
           "failed guarded reservation rejects allocation");
    expect(error == Error::out_of_memory, "reserve failure is classified as out of memory");

    fail_next(Operation::commit);
    expect(memguard::alloc::allocate(128, alignof(std::max_align_t), false, &error) == nullptr,
           "failed page commit rejects allocation");
    expect(error == Error::resource_failure, "commit failure is classified as resource failure");
    clear_failures();
    expect(memguard::alloc::shutdown(&error),
           "failed reserve and commit paths leave runtime cleanly stoppable");
}

memguard::policy::RuntimeConfig thread_cache_config(bool strict) {
    using namespace memguard;
    policy::RuntimeConfig config{};
    config.profile = policy::Profile::performance;
    config.strict = strict;
    config.guard_pages = policy::GuardPageMode::off;
    config.redzones = false;
    config.quarantine = false;
    config.quarantine_max_bytes = 0;
    config.stack_traces = policy::StackTraceMode::off;
    config.thread_cache = true;
    return config;
}

void test_thread_cache_is_supported_in_strict_mode() {
    using namespace memguard;
    alloc::Error error{};
    const bool initialized = alloc::initialize(thread_cache_config(true), &error);
    expect(initialized, "strict runtime accepts a requested thread cache");
    if (initialized) {
        expect(error == alloc::Error::none, "strict thread cache initialization clears the error");
        expect(alloc::shutdown(&error), "strict thread cache runtime shuts down");
    }
}

void test_thread_cache_requires_an_eligible_profile() {
    using namespace memguard;
    auto config = policy::RuntimeConfig{};
    config.thread_cache = true;
    alloc::Error error{};
    expect(!alloc::initialize(config, &error) && error == alloc::Error::resource_failure,
           "strict cache request fails when the selected profile cannot use it");
    auto secure_clear_config = thread_cache_config(true);
    secure_clear_config.secure_clear = true;
    expect(!alloc::initialize(secure_clear_config, &error) &&
               error == alloc::Error::resource_failure,
           "strict cache request fails when secure clearing is enabled");

    config.strict = false;
    const bool degraded_initialized = alloc::initialize(config, &error);
    expect(degraded_initialized, "non-strict incompatible cache request continues");
    if (degraded_initialized) {
        trace::Event event{};
        bool saw_degradation = false;
        while (alloc::try_read_event(&event)) {
            saw_degradation |= event.type == trace::EventType::PROTECTION_DEGRADED;
        }
        expect(saw_degradation, "non-strict incompatible cache request records degradation");
        expect(alloc::shutdown(&error), "non-strict incompatible cache runtime shuts down");
    }
    const bool initialized = alloc::initialize(thread_cache_config(false), &error);
    expect(initialized, "unsupported strict cache request leaves the runtime available");
    if (initialized) {
        expect(alloc::shutdown(&error), "runtime after an unsupported request shuts down");
    }
}

void test_thread_cache_reuses_and_bounds_slab_tokens() {
    using namespace memguard;
    alloc::Error error{};
    const bool initialized = alloc::initialize(thread_cache_config(false), &error);
    expect(initialized, "non-strict runtime initializes for thread cache reuse");
    if (!initialized) return;

    std::array<void*, 9> blocks{};
    for (void*& block : blocks) {
        block = alloc::allocate(8, 16, false, &error);
        expect(block != nullptr, "a 32-byte allocation succeeds for the thread cache");
    }
    for (void* block : blocks) {
        if (block != nullptr) {
            expect(alloc::deallocate(block, &error), "thread cache test block can be freed");
        }
    }
    expect(alloc::testing::cached_slab_token_count() == 8,
           "freeing nine slab blocks retains eight thread cache tokens");
    alloc::Statistics stats{};
    expect(alloc::get_statistics(&stats, &error) &&
               stats.live_allocations == 0 && stats.live_bytes == 0,
           "retained slab tokens do not count as live allocations or bytes");
    expect(alloc::validate_heap(&error), "heap validates with retained slab tokens");

    void* reused = alloc::allocate(32, 16, false, &error);
    expect(reused != nullptr, "a cached 32-byte block can be allocated");
    expect(alloc::testing::cached_slab_token_count() == 7,
           "allocating a cached slab block consumes one token");
    if (reused != nullptr) {
        expect(alloc::deallocate(reused, &error), "a reused slab block can be freed");
    }
    expect(alloc::testing::cached_slab_token_count() == 8,
           "freeing a reused slab block restores the cached token");
    expect(alloc::shutdown(&error), "thread cache runtime shuts down");
    expect(alloc::testing::cached_slab_token_count() == 0,
           "shutdown drains all cached slab tokens");
}

void test_thread_cache_reuses_tokens_across_lanes_in_same_shard() {
    using namespace memguard;
    alloc::Error error{};
    const bool initialized = alloc::initialize(thread_cache_config(false), &error);
    expect(initialized, "non-strict runtime initializes for cross-lane cache reuse");
    if (!initialized) return;

    constexpr std::size_t shard_count = 8;
    const auto main_lane = alloc::testing::thread_cache_lane_index();
    bool matched_lane = false;
    std::uintptr_t worker_address = 0;
    bool worker_freed_block = false;
    for (std::size_t attempt = 0; attempt < 8 && !matched_lane; ++attempt) {
        std::thread worker([&] {
            const auto worker_lane = alloc::testing::thread_cache_lane_index();
            if (worker_lane == main_lane || worker_lane % shard_count != main_lane % shard_count) {
                return;
            }
            matched_lane = true;
            alloc::Error worker_error{};
            void* block = alloc::allocate(32, 16, false, &worker_error);
            if (block != nullptr) {
                worker_address = reinterpret_cast<std::uintptr_t>(block);
                worker_freed_block = alloc::deallocate(block, &worker_error);
            }
        });
        worker.join();
    }
    expect(matched_lane, "a worker has another cache lane in the main thread's shard");
    expect(worker_freed_block, "the worker releases its 32-byte block");
    if (worker_freed_block) {
        expect(alloc::testing::cached_slab_token_count() == 1,
               "the worker's slab token remains cached after thread exit");
        void* reused = alloc::allocate(32, 16, false, &error);
        expect(reused != nullptr && reinterpret_cast<std::uintptr_t>(reused) == worker_address,
               "allocation reuses the worker's address from another cache lane");
        expect(alloc::testing::cached_slab_token_count() == 0,
               "cross-lane allocation consumes the worker's cached token");
        if (reused != nullptr) {
            expect(alloc::deallocate(reused, &error), "the cross-lane reused block can be freed");
        }
    }
    expect(alloc::shutdown(&error), "cross-lane cache runtime shuts down");
}

void test_thread_cache_cross_thread_frees_follow_the_owner_shard() {
    using namespace memguard;
    alloc::Error error{};
    const bool initialized = alloc::initialize(thread_cache_config(false), &error);
    expect(initialized, "runtime initializes for cross-thread cache frees");
    if (!initialized) return;

    constexpr std::size_t shard_count = 8;
    const auto owner_lane = alloc::testing::thread_cache_lane_index();
    const auto owner_shard = owner_lane % shard_count;
    void* other_shard_block = alloc::allocate(32, 16, false, &error);
    void* owner_shard_block = alloc::allocate(32, 16, false, &error);
    expect(other_shard_block != nullptr && owner_shard_block != nullptr,
           "both blocks are allocated in the owner shard");
    const auto owner_shard_address = reinterpret_cast<std::uintptr_t>(owner_shard_block);
    for (std::size_t attempt = 0;
         attempt <= shard_count && (other_shard_block != nullptr || owner_shard_block != nullptr);
         ++attempt) {
        std::thread worker([&] {
            const auto worker_lane = alloc::testing::thread_cache_lane_index();
            if (worker_lane == owner_lane) return;
            void*& block = worker_lane % shard_count == owner_shard
                ? owner_shard_block : other_shard_block;
            alloc::Error worker_error{};
            if (block != nullptr && alloc::deallocate(block, &worker_error)) block = nullptr;
        });
        worker.join();
    }
    expect(other_shard_block == nullptr, "a worker in another shard can free the block");
    expect(owner_shard_block == nullptr, "a worker in the owner shard can free the block");
    expect(alloc::testing::cached_slab_token_count() == 1,
           "only the free by a worker in the owner shard retains a token");

    alloc::Statistics stats{};
    expect(alloc::get_statistics(&stats, &error) &&
               stats.live_allocations == 0 && stats.live_bytes == 0,
           "cross-thread cache frees return live accounting to zero");
    expect(alloc::validate_heap(&error), "heap validates after cross-thread cache frees");

    void* reused = alloc::allocate(32, 16, false, &error);
    expect(reused != nullptr && reinterpret_cast<std::uintptr_t>(reused) == owner_shard_address,
           "the allocation shard reuses the block freed by its worker");
    expect(alloc::testing::cached_slab_token_count() == 0,
           "the allocation shard consumes its retained token");
    for (void* block : {other_shard_block, owner_shard_block, reused}) {
        if (block != nullptr) expect(alloc::deallocate(block, &error), "test block can be freed");
    }
    expect(alloc::shutdown(&error), "cross-thread cache runtime shuts down");
}

void test_thread_cache_preserves_the_live_byte_limit() {
    using namespace memguard;
    auto config = thread_cache_config(false);
    config.max_tracked_bytes = 80;
    alloc::Error error{};
    const bool initialized = alloc::initialize(config, &error);
    expect(initialized, "runtime initializes for the cached live-byte limit");
    if (!initialized) return;

    std::array<void*, 3> seed_blocks{};
    for (void*& block : seed_blocks) {
        block = alloc::allocate(8, 16, false, &error);
        expect(block != nullptr, "a slab block is allocated to seed the cache");
    }
    for (void* block : seed_blocks) {
        if (block != nullptr) expect(alloc::deallocate(block, &error), "seed block can be freed");
    }
    expect(alloc::testing::cached_slab_token_count() == 3,
           "three tokens are available before testing the live-byte limit");

    void* other = alloc::allocate(48, 16, false, &error);
    expect(other != nullptr, "48 live bytes fit while both 32-byte blocks are cached");
    expect(alloc::testing::cached_slab_token_count() == 2,
           "the first small allocation consumes one cached token");
    void* reused = alloc::allocate(32, 16, false, &error);
    expect(reused != nullptr, "a cached block can be reused at the exact live-byte limit");
    expect(alloc::testing::cached_slab_token_count() == 1,
           "reaching the live-byte limit consumes one cached token");
    alloc::Statistics stats{};
    expect(alloc::get_statistics(&stats, &error) &&
               stats.live_allocations == 2 && stats.live_bytes == 80,
           "live accounting includes the reused block's requested bytes");

    void* denied = alloc::allocate(32, 16, false, &error);
    expect(denied == nullptr && error == alloc::Error::limit_exceeded,
           "a remaining cached token cannot bypass the live-byte limit");
    expect(alloc::testing::cached_slab_token_count() == 1,
           "a denied allocation leaves the cached token available");
    for (void* block : {other, reused, denied}) {
        if (block != nullptr) expect(alloc::deallocate(block, &error), "limited block can be freed");
    }
    expect(alloc::shutdown(&error), "limited thread cache runtime shuts down");
}

void test_thread_cache_preserves_realloc_behavior() {
    using namespace memguard;
    alloc::Error error{};
    const bool initialized = alloc::initialize(thread_cache_config(false), &error);
    expect(initialized, "runtime initializes for cached realloc");
    if (!initialized) return;

    void* seed = alloc::allocate(32, 16, false, &error);
    expect(seed != nullptr, "a slab block is allocated to seed cached realloc");
    if (seed != nullptr) expect(alloc::deallocate(seed, &error), "realloc seed block can be freed");
    expect(alloc::testing::cached_slab_token_count() == 1,
           "a cached token is available for the realloc source allocation");

    auto* original = static_cast<unsigned char*>(alloc::allocate(32, 16, false, &error));
    expect(original != nullptr, "the realloc source allocation succeeds");
    expect(alloc::testing::cached_slab_token_count() == 0,
           "the realloc source allocation consumes the cached token");
    if (original != nullptr) {
        for (std::size_t index = 0; index < 32; ++index) {
            original[index] = static_cast<unsigned char>(index + 1);
        }
        auto* grown = static_cast<unsigned char*>(alloc::reallocate(original, 128, &error));
        expect(grown != nullptr && error == alloc::Error::none, "realloc grows a reused block");
        if (grown != nullptr) {
            for (std::size_t index = 0; index < 32; ++index) {
                expect(grown[index] == index + 1, "realloc preserves the reused block's contents");
            }
            expect(alloc::reallocate(grown, 0, &error) == nullptr && error == alloc::Error::none,
                   "realloc to zero releases the grown block");
        } else {
            expect(alloc::deallocate(original, &error), "the original block can still be freed");
        }
    }
    alloc::Statistics stats{};
    expect(alloc::get_statistics(&stats, &error) &&
               stats.live_allocations == 0 && stats.live_bytes == 0,
           "realloc to zero returns live accounting to zero");
    expect(alloc::validate_heap(&error), "heap validates after cached realloc");
    expect(alloc::shutdown(&error), "cached realloc runtime shuts down");
}

void test_thread_cache_disabled_retains_no_tokens() {
    using namespace memguard;
    auto config = thread_cache_config(false);
    config.thread_cache = false;
    alloc::Error error{};
    const bool initialized = alloc::initialize(config, &error);
    expect(initialized, "performance runtime initializes with the thread cache disabled");
    if (!initialized) return;

    void* block = alloc::allocate(32, 16, false, &error);
    expect(block != nullptr, "small performance allocation succeeds with the cache disabled");
    alloc::Statistics stats{};
    expect(alloc::get_statistics(&stats, &error) && stats.small_slab_count == 1,
           "the allocation uses a slab with the cache disabled");
    if (block != nullptr) expect(alloc::deallocate(block, &error), "uncached block can be freed");
    expect(alloc::testing::cached_slab_token_count() == 0,
           "disabling the cache prevents slab-token retention");
    expect(alloc::shutdown(&error), "cache-disabled runtime shuts down");
}

void test_thread_cache_drains_only_on_successful_shutdown() {
    using namespace memguard;
    const auto config = thread_cache_config(false);
    alloc::Error error{};
    const bool initialized = alloc::initialize(config, &error);
    expect(initialized, "runtime initializes for thread cache shutdown");
    if (!initialized) return;

    void* live = alloc::allocate(32, 16, false, &error);
    void* seed = alloc::allocate(32, 16, false, &error);
    expect(live != nullptr && seed != nullptr, "both shutdown test blocks are allocated");
    if (seed != nullptr) expect(alloc::deallocate(seed, &error), "shutdown seed block can be freed");
    expect(alloc::testing::cached_slab_token_count() == 1, "one token is cached before shutdown");
    if (live != nullptr) {
        expect(!alloc::shutdown(&error) && error == alloc::Error::busy,
               "shutdown with a live allocation reports busy");
        expect(alloc::testing::cached_slab_token_count() == 1,
               "busy shutdown preserves the cached token");
        expect(alloc::deallocate(live, &error), "live block can be freed after busy shutdown");
    }
    const bool stopped = alloc::shutdown(&error);
    expect(stopped, "shutdown succeeds when all blocks have been freed");
    if (!stopped) return;
    expect(alloc::testing::cached_slab_token_count() == 0,
           "successful shutdown drains the thread cache");

    const bool restarted = alloc::initialize(config, &error);
    expect(restarted, "runtime reinitializes after draining the thread cache");
    if (!restarted) return;
    expect(alloc::testing::cached_slab_token_count() == 0,
           "reinitialization starts with no cached tokens");
    expect(alloc::validate_heap(&error), "the reinitialized heap validates");
    expect(alloc::shutdown(&error), "the reinitialized runtime shuts down");
}

void test_initialization_failure_and_protection_degradation() {
    using namespace memguard;
    using platform::testing::Operation;
    using platform::testing::clear_capabilities_override;
    using platform::testing::fail_next;
    using platform::testing::override_capabilities;

    alloc::Error error{};
    const auto native = platform::memory_capabilities();
    override_capabilities(platform::MemoryCapabilities{0, native.allocation_granularity,
                                                        native.non_executable_pages});
    expect(!alloc::initialize(policy::RuntimeConfig{}, &error),
           "runtime rejects unavailable page-size capability");
    expect(error == alloc::Error::resource_failure,
           "missing mandatory page size is classified as resource failure");
    override_capabilities(platform::MemoryCapabilities{native.page_size,
        native.allocation_granularity, false});
    expect(!alloc::initialize(policy::RuntimeConfig{}, &error),
           "runtime rejects executable-capable memory configuration");
    expect(error == alloc::Error::resource_failure,
           "missing non-executable page support is classified as resource failure");
    clear_capabilities_override();

    expect(alloc::initialize(policy::RuntimeConfig{}, &error),
           "runtime initializes for protection degradation test");
    void* allocation = alloc::allocate(128, alignof(std::max_align_t), false, &error);
    expect(allocation != nullptr, "guarded allocation succeeds before protection failure");
    fail_next(Operation::protect);
    expect(alloc::deallocate(allocation, &error),
           "failed quarantine protection does not suppress release");
    trace::Event event{};
    bool saw_degradation = false;
    while (alloc::try_read_event(&event)) {
        saw_degradation |= event.type == trace::EventType::PROTECTION_DEGRADED;
    }
    expect(saw_degradation, "failed quarantine protection emits a degradation event");
    platform::testing::clear_failures();
    expect(alloc::shutdown(&error), "degraded protection runtime shuts down");

#if defined(MEMGUARD_TEST_FAULT_NOTIFICATIONS)
    policy::RuntimeConfig strict_faults{};
    platform::testing::fail_next_fault_notification_install();
    expect(alloc::initialize(strict_faults, &error),
           "strict runtime continues when automatic optional fault notifications are unavailable");
    saw_degradation = false;
    while (alloc::try_read_event(&event)) {
        saw_degradation |= event.type == trace::EventType::PROTECTION_DEGRADED;
    }
    expect(saw_degradation,
           "fault-notification failure is reported as degraded coverage in strict mode");
    expect(alloc::shutdown(&error), "strict runtime with degraded notification shuts down");
#endif
}

void test_stack_capture_strictness_and_degradation() {
    using namespace memguard;
    policy::RuntimeConfig config{};
    config.stack_traces = policy::StackTraceMode::all;
    config.strict = true;
    alloc::Error error{};
    platform::testing::fail_next_stack_trace_capture();
    expect(!alloc::initialize(config, &error),
           "strict initialization rejects unavailable requested stack capture");
    expect(error == alloc::Error::resource_failure,
           "unavailable strict stack capture reports resource failure");

    config.strict = false;
    platform::testing::fail_next_stack_trace_capture();
    expect(alloc::initialize(config, &error),
           "non-strict initialization continues without requested stack capture");
    trace::Event event{};
    bool saw_degradation = false;
    while (alloc::try_read_event(&event)) {
        saw_degradation |= event.type == trace::EventType::PROTECTION_DEGRADED;
    }
    expect(saw_degradation,
           "unavailable non-strict stack capture emits a degradation event");
    expect(alloc::shutdown(&error), "degraded stack-capture runtime shuts down");
}

} // namespace

int main(int argc, char** argv) {
    if (argc == 2 && std::strcmp(argv[1], "--expect-fatal-metadata") == 0) {
        if (mg_initialize(nullptr) != MG_STATUS_OK) return 101;
        void* const pointer = mg_malloc(32);
        if (pointer == nullptr) return 102;
        if (!memguard::alloc::testing::toggle_slot_mapping_size(pointer)) return 103;
        mg_free(pointer);
        return 104;
    }
    test_allocate_resize_free_and_statistics();
    test_errors_and_event_reporting();
    test_allocator_routes_small_requests_to_shared_slabs();
    test_slab_quarantine_is_logical_and_block_sized();
    test_quarantine_ring_saturates_and_evicts_oldest();
    test_all_guard_mode_uses_dedicated_mappings();
    test_allocator_routes_medium_requests_to_spans();
    test_quarantine_and_redzone_detection();
    test_slot_mapping_mismatch_is_metadata_corruption_on_free_and_realloc();
    test_byte_limit_and_failed_realloc_preservation();
    test_failed_realloc_and_quarantined_double_free();
    test_shutdown_refuses_live_allocations_without_stopping_runtime();
    test_seeded_property_mixed_lifecycle_sequences();
    test_disabled_allocation_tracking_suppresses_routine_events();
    test_concurrent_allocation_lifecycle();
    test_performance_allocator_sharded_concurrency();
    test_balanced_guard_sampling_and_cross_thread_release_contract();
    test_balanced_shard_borrows_idle_slots();
    test_balanced_concurrent_dedicated_mapping_reuse();
    test_balanced_mixed_allocations_keep_guard_cadence_and_quarantine_bound();
    test_virtual_memory_failure_fallbacks();
    test_initialization_failure_and_protection_degradation();
    test_stack_capture_strictness_and_degradation();
    test_thread_cache_is_supported_in_strict_mode();
    test_thread_cache_requires_an_eligible_profile();
    test_thread_cache_reuses_and_bounds_slab_tokens();
    test_thread_cache_reuses_tokens_across_lanes_in_same_shard();
    test_thread_cache_cross_thread_frees_follow_the_owner_shard();
    test_thread_cache_preserves_the_live_byte_limit();
    test_thread_cache_preserves_realloc_behavior();
    test_thread_cache_disabled_retains_no_tokens();
    test_thread_cache_drains_only_on_successful_shutdown();
    if (failures != 0) {
        std::cerr << failures << " allocator assertion(s) failed\n";
        return 1;
    }
    std::cout << "allocator tests passed\n";
    return 0;
}
