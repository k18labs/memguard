#include "memguard/meta/metadata_store.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <limits>
#include <thread>
#include <vector>

namespace {

int failures = 0;

void expect(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        ++failures;
    }
}

memguard::meta::MetadataStore& transition_store() {
    static memguard::meta::MetadataStore store;
    return store;
}

memguard::meta::MetadataStore& capacity_store() {
    static memguard::meta::MetadataStore store;
    return store;
}

memguard::meta::MetadataStore& concurrency_store() {
    static memguard::meta::MetadataStore store;
    return store;
}

memguard::meta::AllocationRecord record_for(void* pointer) {
    return memguard::meta::AllocationRecord{
        pointer, pointer, 4096, 64, 64, 0, 0,
        memguard::meta::LifecycleState::allocated};
}

std::size_t shard_for_test_pointer(void* pointer) {
    std::uint64_t value = static_cast<std::uint64_t>(
        reinterpret_cast<std::uintptr_t>(pointer));
    value ^= value >> 33;
    value *= UINT64_C(0xff51afd7ed558ccd);
    value ^= value >> 33;
    value *= UINT64_C(0xc4ceb9fe1a85ec53);
    value ^= value >> 33;
    return static_cast<std::size_t>(value) &
        (memguard::meta::kMetadataShardCount - 1);
}

bool count_records(const memguard::meta::AllocationRecord&,
                   void* context) noexcept {
    ++*static_cast<std::size_t*>(context);
    return true;
}

void test_lifecycle_transitions() {
    using memguard::meta::AllocationRecord;
    using memguard::meta::LifecycleState;
    auto& store = transition_store();

    auto* pointer = reinterpret_cast<void*>(static_cast<std::uintptr_t>(0x100000));
    auto allocation = record_for(pointer);
    expect(store.insert(allocation), "valid allocation metadata can be inserted");
    memguard::meta::MetadataStatistics stats{};
    expect(store.statistics(&stats) && stats.active_allocation_count == 1 &&
               stats.active_requested_bytes == 64,
           "allocation counters include inserted live bytes");

    AllocationRecord found{};
    expect(store.find(pointer, &found), "inserted allocation can be found");
    expect(found.requested_size == 64 && found.lifecycle == LifecycleState::allocated,
           "allocation metadata is retained");
    expect(!store.mark_released(pointer, found.generation + 1, found.owner_index),
           "conditional release rejects a stale generation");
    expect(!store.mark_released(pointer, found.generation, found.owner_index + 1),
           "conditional release rejects a mismatched owner");
    std::size_t visited = 0;
    expect(store.visit_records(count_records, &visited), "record table can be visited");
    expect(visited == 1, "visitor sees the retained allocation record");
    expect(!store.visit_records(nullptr, nullptr), "record visitor must not be null");
    expect(!store.insert(allocation), "duplicate live pointer cannot be inserted");
    expect(store.mark_released(pointer), "allocated record can be released");
    expect(store.statistics(&stats) && stats.active_allocation_count == 0 &&
               stats.active_requested_bytes == 0,
           "release removes allocation from active counters");
    expect(!store.mark_released(pointer), "released record cannot be released twice");
    expect(store.mark_quarantined(pointer), "released record can be quarantined");
    expect(store.mark_reusable(pointer), "quarantined record can be made reusable");
    expect(store.statistics(&stats) && stats.reusable_record_count == 1,
           "reusable transition increments reusable counter");

    auto next_allocation = record_for(pointer);
    expect(store.insert(next_allocation), "reusable address can be allocated again");
    expect(store.statistics(&stats) && stats.active_allocation_count == 1 &&
               stats.active_requested_bytes == 64 && stats.reusable_record_count == 0,
           "reallocation moves cached counters from reusable to active");
    expect(store.find(pointer, &found) && found.generation == 2,
           "reused address receives a new generation");
    expect(!store.find(nullptr, &found), "null pointers are not tracked");
    expect(!store.find(pointer, nullptr), "find rejects a null output pointer");
}

void test_quarantine_transition_checks_record_identity() {
    using namespace memguard::meta;
    static MetadataStore store;
    auto* const pointer = reinterpret_cast<void*>(static_cast<std::uintptr_t>(0x160000));
    AllocationRecord inserted{};
    expect(store.insert(record_for(pointer), &inserted), "quarantine identity record is inserted");
    expect(store.mark_released(pointer, inserted.generation, inserted.owner_index),
           "quarantine identity record is released with its identity");
    expect(!store.mark_quarantined(pointer, inserted.generation + 1, inserted.owner_index),
           "quarantine rejects a stale generation");
    expect(!store.mark_quarantined(pointer, inserted.generation, inserted.owner_index + 1),
           "quarantine rejects a mismatched owner");
    AllocationRecord found{};
    expect(store.find(pointer, &found) && found.lifecycle == LifecycleState::released,
           "rejected quarantine transitions leave lifecycle unchanged");
    expect(store.mark_quarantined(pointer, inserted.generation, inserted.owner_index),
           "quarantine accepts the current generation and owner");
}

void test_invalid_records() {
    auto& store = transition_store();
    auto valid = record_for(reinterpret_cast<void*>(static_cast<std::uintptr_t>(0x200000)));
    auto invalid = valid;
    invalid.user_pointer = nullptr;
    expect(!store.insert(invalid), "null user pointers are rejected");
    invalid = valid;
    invalid.mapping_base = nullptr;
    expect(!store.insert(invalid), "null mapping pointers are rejected");
    invalid = valid;
    invalid.mapping_size = 0;
    expect(!store.insert(invalid), "zero-sized mappings are rejected");
    invalid = valid;
    invalid.alignment = 0;
    expect(!store.insert(invalid), "zero alignment is rejected");
    invalid = valid;
    invalid.alignment = 3;
    expect(!store.insert(invalid), "non-power-of-two alignment is rejected");
}

void test_fast_release_to_reusable_transition() {
    using memguard::meta::LifecycleState;
    static memguard::meta::MetadataStore store;
    auto* pointer = reinterpret_cast<void*>(static_cast<std::uintptr_t>(0x180000));
    memguard::meta::AllocationRecord inserted{};
    expect(store.insert(record_for(pointer), &inserted), "fast-path metadata can be inserted");
    expect(inserted.generation == 1 && inserted.lifecycle == LifecycleState::allocated,
           "metadata insertion returns the committed generation without another lookup");
    memguard::meta::AllocationRecord found{};
    expect(store.find(pointer, &found), "fast-path metadata is available before release");
    expect(!store.mark_reusable_after_fast_release(pointer, found.generation + 1,
                                                   found.owner_index),
           "fast-path release rejects a stale generation");
    expect(!store.mark_reusable_after_fast_release(pointer, found.generation,
                                                   found.owner_index + 1),
           "fast-path release rejects a different owner");
    memguard::meta::MetadataStatistics stats{};
    expect(store.statistics(&stats) && stats.active_allocation_count == 1 &&
               stats.active_requested_bytes == 64 && stats.reusable_record_count == 0,
           "rejected fast-path releases leave metadata counters unchanged");
    expect(store.mark_reusable_after_fast_release(pointer, found.generation,
                                                   found.owner_index),
           "fast-path release atomically makes an active record reusable");
    expect(store.find(pointer, &found) && found.lifecycle == LifecycleState::reusable,
           "fast-path release retains reusable pointer history for double-free checks");
    expect(!store.mark_reusable_after_fast_release(pointer, found.generation,
                                                   found.owner_index),
           "fast-path release cannot retire the same allocation twice");
    expect(store.statistics(&stats) && stats.active_allocation_count == 0 &&
               stats.active_requested_bytes == 0 && stats.reusable_record_count == 1,
           "fast-path release updates active and reusable counters exactly once");
    expect(store.insert(record_for(pointer), &inserted),
           "fast-path reusable metadata can be allocated again");
    expect(inserted.generation == 2 && inserted.lifecycle == LifecycleState::allocated,
           "reinsertion returns the incremented generation");
    expect(store.find(pointer, &found) && found.lifecycle == LifecycleState::allocated &&
               found.generation == 2,
           "reallocated fast-path address receives a fresh generation");
}

void test_active_byte_totals_are_shard_local() {
    using memguard::meta::MetadataStore;
    static MetadataStore store;
    constexpr std::uintptr_t base = 0x280000;
    void* first_pointer = reinterpret_cast<void*>(base);
    void* second_pointer = nullptr;
    const auto first_shard = shard_for_test_pointer(first_pointer);
    for (std::uintptr_t candidate = 1; candidate < 256; ++candidate) {
        auto* const pointer = reinterpret_cast<void*>(base + candidate * 64);
        if (shard_for_test_pointer(pointer) != first_shard) {
            second_pointer = pointer;
            break;
        }
    }
    expect(second_pointer != nullptr, "fixture finds pointers in different metadata shards");
    if (second_pointer == nullptr) return;

    auto first = record_for(first_pointer);
    first.requested_size = std::numeric_limits<std::size_t>::max();
    auto second = record_for(second_pointer);
    second.requested_size = 1;
    expect(store.insert(first), "one shard accepts a representable active byte total");
    expect(store.insert(second),
           "a different shard retains metadata when aggregate byte statistics overflow");

    memguard::meta::MetadataStatistics stats{7, 8, 9, 10};
    expect(!store.statistics(&stats), "unrepresentable aggregate byte statistics are rejected");
    expect(stats.active_allocation_count == 7 && stats.active_requested_bytes == 8 &&
               stats.reusable_record_count == 9 && stats.capacity == 10,
           "failed aggregate statistics leave the caller output unchanged");
    expect(store.mark_released(first_pointer), "overflow fixture can release its large record");
    expect(store.statistics(&stats) && stats.active_allocation_count == 1 &&
               stats.active_requested_bytes == 1,
           "per-shard byte totals recover after the large record is released");
}

void test_capacity_and_reuse() {
    using memguard::meta::AllocationRecord;
    static memguard::meta::MetadataStore overflow_store;
    static memguard::meta::MetadataStore full_store;
    auto& store = capacity_store();
    constexpr std::uintptr_t base = 0x10000000;
    constexpr std::uintptr_t stride = 256;

    std::array<std::vector<void*>, memguard::meta::kMetadataShardCount> pointers_by_shard;
    std::size_t populated_shards = 0;
    for (std::size_t candidate = 0;
         populated_shards != memguard::meta::kMetadataShardCount && candidate < 2'000'000;
         ++candidate) {
        auto* pointer = reinterpret_cast<void*>(base + candidate * stride);
        auto& shard_pointers = pointers_by_shard[shard_for_test_pointer(pointer)];
        if (shard_pointers.size() == memguard::meta::kRecordsPerMetadataShard) continue;
        shard_pointers.push_back(pointer);
        if (shard_pointers.size() == memguard::meta::kRecordsPerMetadataShard) {
            ++populated_shards;
        }
    }
    expect(populated_shards == memguard::meta::kMetadataShardCount,
           "capacity fixture finds enough pointers for every shard");
    if (populated_shards != memguard::meta::kMetadataShardCount) return;

    const std::size_t full_shard = shard_for_test_pointer(pointers_by_shard[0][0]);
    for (auto* pointer : pointers_by_shard[full_shard]) {
        if (!overflow_store.insert(record_for(pointer))) {
            expect(false, "one metadata shard accepts records to its local capacity");
            return;
        }
    }
    auto* same_shard_extra = reinterpret_cast<void*>(base + 2'000'001 * stride);
    while (shard_for_test_pointer(same_shard_extra) != full_shard) {
        same_shard_extra = reinterpret_cast<void*>(
            reinterpret_cast<std::uintptr_t>(same_shard_extra) + stride);
    }
    expect(overflow_store.insert(record_for(same_shard_extra)),
           "a hash shard can use records from the global capacity pool");
    std::size_t inserted_global = memguard::meta::kRecordsPerMetadataShard + 1;
    for (std::size_t shard_index = 0; shard_index < pointers_by_shard.size(); ++shard_index) {
        if (shard_index == full_shard) continue;
        for (std::size_t index = 0;
             index < pointers_by_shard[shard_index].size(); ++index) {
            auto* pointer = pointers_by_shard[shard_index][index];
            if (inserted_global >= memguard::meta::kMaximumRecords) break;
            if (!overflow_store.insert(record_for(pointer))) {
                expect(false, "global pool accepts records until total capacity");
                return;
            }
            ++inserted_global;
        }
    }
    expect(inserted_global == memguard::meta::kMaximumRecords,
           "global pool reaches its declared total capacity");
    expect(inserted_global == memguard::meta::kMaximumRecords,
           "global pool reaches its exact total capacity");
    for (const auto& shard_pointers : pointers_by_shard) {
        for (auto* pointer : shard_pointers) {
            if (!full_store.insert(record_for(pointer))) {
                expect(false, "separate fixture fills global metadata capacity");
                return;
            }
        }
    }

    auto* extra_pointer = reinterpret_cast<void*>(base + 5'000'001 * stride);
    const auto target_shard = shard_for_test_pointer(pointers_by_shard[0][0]);
    while (shard_for_test_pointer(extra_pointer) != target_shard) {
        extra_pointer = reinterpret_cast<void*>(
            reinterpret_cast<std::uintptr_t>(extra_pointer) + stride);
    }
    auto extra = record_for(extra_pointer);
    memguard::meta::MetadataStatistics full_stats{};
    static_cast<void>(full_store.statistics(&full_stats));
    expect(full_stats.active_allocation_count == memguard::meta::kMaximumRecords,
           "fixture reaches the global record capacity");
    expect(!full_store.insert(extra), "a full global table rejects a record beyond total capacity");
    AllocationRecord unknown{};
    expect(!store.find(reinterpret_cast<void*>(base + 0x70000000), &unknown),
           "unknown pointers are not found in a full global table");

    auto* retired_pointer = pointers_by_shard[target_shard][0];
    expect(full_store.mark_released(retired_pointer), "capacity fixture can release a record");
    expect(full_store.mark_reusable(retired_pointer), "capacity fixture can reuse a record");
    AllocationRecord retired_record{};
    expect(full_store.find(retired_pointer, &retired_record), "reusable record keeps its generation");
    expect(full_store.insert(record_for(retired_pointer), &retired_record),
           "same address can reuse its retained metadata node at full capacity");
    expect(retired_record.generation == 2,
           "same-address reuse increments generation under full capacity");
    expect(full_store.mark_released(retired_pointer, retired_record.generation,
                                    retired_record.owner_index),
           "same-address reused record releases with current identity");
    expect(full_store.mark_reusable(retired_pointer),
           "same-address reused record returns to reusable state");
    auto* cross_shard_extra = reinterpret_cast<void*>(base + 4'000'001 * stride);
    while (shard_for_test_pointer(cross_shard_extra) == target_shard) {
        cross_shard_extra = reinterpret_cast<void*>(
            reinterpret_cast<std::uintptr_t>(cross_shard_extra) + stride);
    }
    expect(full_store.insert(record_for(cross_shard_extra)),
           "full pool reclaims a reusable record from another hash shard");
    memguard::meta::MetadataStatistics reuse_stats{};
    expect(full_store.statistics(&reuse_stats) &&
               reuse_stats.active_allocation_count == memguard::meta::kMaximumRecords,
           "cross-shard reuse keeps active allocation totals accurate");
    expect(reuse_stats.active_requested_bytes ==
               memguard::meta::kMaximumRecords * 64,
           "cross-shard reuse preserves active requested byte totals");
    AllocationRecord found{};
    expect(full_store.find(cross_shard_extra, &found), "cross-shard replacement remains searchable");
}

void test_clustered_capacity_and_lifetime_churn() {
    using memguard::meta::LifecycleState;
    static memguard::meta::MetadataStore store;
    constexpr std::uintptr_t base = 0x60000000;
    constexpr std::uintptr_t stride = 256;
    const auto target_shard = shard_for_test_pointer(reinterpret_cast<void*>(base));
    std::vector<void*> clustered;
    clustered.reserve(memguard::meta::kRecordsPerMetadataShard + 2);
    for (std::size_t index = 0; clustered.size() < memguard::meta::kRecordsPerMetadataShard + 1 &&
                                 index < 2'000'000; ++index) {
        auto* pointer = reinterpret_cast<void*>(base + index * stride);
        if (shard_for_test_pointer(pointer) == target_shard) clustered.push_back(pointer);
    }
    expect(clustered.size() == memguard::meta::kRecordsPerMetadataShard + 1,
           "clustered fixture finds more than the former per-shard capacity");
    for (auto* pointer : clustered) {
        expect(store.insert(record_for(pointer)),
               "one pointer shard can exceed the former 1,024-record limit");
    }
    for (auto* pointer : clustered) {
        expect(store.mark_released(pointer) && store.mark_reusable(pointer),
               "clustered allocation can become reusable");
    }
    memguard::meta::MetadataStatistics stats{};
    expect(store.statistics(&stats) && stats.active_allocation_count == 0 &&
               stats.reusable_record_count == clustered.size(),
           "clustered reusable counters remain exact");

    constexpr std::size_t churn_count = memguard::meta::kMaximumRecords * 2 + 64;
    for (std::size_t index = 0; index < churn_count; ++index) {
        auto* pointer = reinterpret_cast<void*>(0x70000000 + index * stride);
        if (!store.insert(record_for(pointer)) || !store.mark_released(pointer) ||
            !store.mark_reusable(pointer)) {
            expect(false, "fixed metadata pool sustains repeated distinct-address churn");
            break;
        }
    }
    expect(store.statistics(&stats) && stats.active_allocation_count == 0 &&
               stats.reusable_record_count <= memguard::meta::kMaximumRecords,
           "lifetime churn keeps reusable accounting within global capacity");
    memguard::meta::AllocationRecord evicted{};
    expect(!store.find(reinterpret_cast<void*>(0x70000000 +
                    (churn_count - memguard::meta::kMaximumRecords - 8) * stride), &evicted),
           "the oldest stale address leaves the index when its node is recycled");
    auto* recent = reinterpret_cast<void*>(0x70000000 +
        (churn_count - 1) * stride);
    expect(store.find(recent, &evicted) && evicted.lifecycle == LifecycleState::reusable,
           "recent stale addresses remain indexed until pool pressure requires eviction");
    auto* current = reinterpret_cast<void*>(0x7FFF0000);
    auto next = record_for(current);
    expect(store.insert(next) && store.find(current, &next) &&
               next.lifecycle == LifecycleState::allocated,
           "pool remains available for new active records after lifetime churn");
}

void test_concurrent_lifecycle() {
    constexpr std::size_t thread_count = 8;
    constexpr std::size_t allocations_per_thread = 512;
    constexpr std::uintptr_t base = 0x40000000;
    constexpr std::uintptr_t stride = 256;
    auto& store = concurrency_store();
    std::vector<std::thread> workers;
    std::atomic<int> worker_failures{0};

    for (std::size_t thread_index = 0; thread_index < thread_count; ++thread_index) {
        workers.emplace_back([&, thread_index] {
            const std::uintptr_t thread_base =
                base + thread_index * allocations_per_thread * stride;
            for (std::size_t index = 0; index < allocations_per_thread; ++index) {
                auto* pointer = reinterpret_cast<void*>(thread_base + index * stride);
                auto allocation = record_for(pointer);
                if (!store.insert(allocation) || !store.mark_released(pointer) ||
                    !store.mark_reusable(pointer)) {
                    worker_failures.fetch_add(1, std::memory_order_relaxed);
                }
            }
        });
    }
    for (auto& worker : workers) {
        worker.join();
    }

    expect(worker_failures.load(std::memory_order_relaxed) == 0,
           "concurrent allocation lifecycle transitions are synchronized");
    memguard::meta::MetadataStatistics stats{};
    expect(store.statistics(&stats), "concurrent metadata statistics are available");
    expect(stats.active_allocation_count == 0,
           "concurrent released allocations are not left active");
}

void test_concurrent_full_pool_recycling() {
    static memguard::meta::MetadataStore store;
    constexpr std::size_t thread_count = 8;
    constexpr std::size_t seed_count = memguard::meta::kMaximumRecords;
    constexpr std::size_t churn_per_thread = 2'048;
    constexpr std::uintptr_t base = 0x180000000ULL;
    constexpr std::uintptr_t stride = 256;

    for (std::size_t index = 0; index < seed_count; ++index) {
        const auto address = base + index * stride;
        if (!store.insert(record_for(reinterpret_cast<void*>(address)))) {
            expect(false, "concurrent recycle fixture fills the global metadata pool");
            return;
        }
    }
    for (std::size_t index = 0; index < seed_count; ++index) {
        auto* pointer = reinterpret_cast<void*>(base + index * stride);
        if (!store.mark_released(pointer) || !store.mark_reusable(pointer)) {
            expect(false, "concurrent recycle fixture makes the global pool reusable");
            return;
        }
    }

    std::atomic<int> worker_failures{0};
    std::vector<std::thread> workers;
    for (std::size_t thread_index = 0; thread_index < thread_count; ++thread_index) {
        workers.emplace_back([&, thread_index] {
            const auto worker_base = base + (seed_count + thread_index * churn_per_thread) * stride;
            for (std::size_t index = 0; index < churn_per_thread; ++index) {
                auto* pointer = reinterpret_cast<void*>(worker_base + index * stride);
                if (!store.insert(record_for(pointer)) || !store.mark_released(pointer) ||
                    !store.mark_reusable(pointer)) {
                    worker_failures.fetch_add(1, std::memory_order_relaxed);
                    break;
                }
            }
        });
    }
    for (auto& worker : workers) worker.join();

    expect(worker_failures.load(std::memory_order_relaxed) == 0,
           "concurrent cross-shard recycling succeeds at full metadata capacity");
    memguard::meta::MetadataStatistics stats{};
    expect(store.statistics(&stats) && stats.active_allocation_count == 0 &&
               stats.reusable_record_count == memguard::meta::kMaximumRecords,
           "concurrent full-pool recycling preserves exact reusable accounting");
}

} // namespace

int main() {
    test_lifecycle_transitions();
    test_quarantine_transition_checks_record_identity();
    test_invalid_records();
    test_fast_release_to_reusable_transition();
    test_active_byte_totals_are_shard_local();
    test_capacity_and_reuse();
    test_clustered_capacity_and_lifetime_churn();
    test_concurrent_lifecycle();
    test_concurrent_full_pool_recycling();
    if (failures != 0) {
        std::cerr << failures << " metadata assertion(s) failed\n";
        return 1;
    }
    std::cout << "metadata store tests passed\n";
    return 0;
}
