#include "span_pool.hpp"

#include <cstddef>
#include <cstdint>
#include <iostream>
#include <vector>

namespace {

int failures = 0;

void expect(const bool condition, const char* const message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        ++failures;
    }
}

void test_arenas_are_shared() {
    static memguard::alloc::SpanPool pool;
    std::vector<memguard::alloc::SpanToken> tokens;
    tokens.reserve(100);
    for (std::size_t index = 0; index < 100; ++index) {
        memguard::alloc::SpanToken token{};
        void* const block = pool.allocate(4096, &token);
        expect(block != nullptr, "medium allocation can be allocated from a shared arena");
        tokens.push_back(token);
    }
    expect(pool.arena_count() == 1, "multiple spans share one backing arena");
    expect(pool.active_count() == tokens.size(), "active span count is tracked");
    for (const auto& token : tokens) expect(pool.release(token), "shared arena span releases");
    expect(pool.active_count() == 0, "released spans leave no active leases");
    expect(pool.clear() && pool.arena_count() == 0, "empty shared arena can be cleared");
}

void test_ranges_split_and_coalesce() {
    static memguard::alloc::SpanPool pool;
    memguard::alloc::SpanToken first{};
    memguard::alloc::SpanToken second{};
    memguard::alloc::SpanToken third{};
    expect(pool.allocate(100, &first) != nullptr, "first range allocates");
    expect(pool.allocate(200, &second) != nullptr, "second range allocates after split");
    expect(pool.allocate(300, &third) != nullptr, "third range allocates after split");
    expect(first.arena_index == second.arena_index && second.arena_index == third.arena_index,
           "split extents remain in the same arena");
    expect(first.offset == 0 && second.offset == 100 && third.offset == 300,
           "first-fit split advances through the free range");
    expect(pool.release(first) && pool.release(third) && pool.release(second),
           "separated ranges can be returned and coalesced");

    memguard::alloc::SpanToken whole{};
    expect(pool.allocate(memguard::alloc::SpanPool::kArenaBytes, &whole) != nullptr,
           "adjacent frees coalesce into the complete arena");
    expect(whole.offset == 0 && whole.reserved_length == memguard::alloc::SpanPool::kArenaBytes,
           "coalesced arena produces one complete extent");
    expect(pool.release(whole) && pool.clear(), "whole arena can be returned and cleared");
}

void test_free_space_fragmentation_statistics() {
    static memguard::alloc::SpanPool pool;
    memguard::alloc::SpanToken first{};
    memguard::alloc::SpanToken second{};
    memguard::alloc::SpanToken third{};
    expect(pool.allocate(100, &first) != nullptr, "fragmentation fixture first lease allocates");
    expect(pool.allocate(200, &second) != nullptr, "fragmentation fixture second lease allocates");
    expect(pool.allocate(300, &third) != nullptr, "fragmentation fixture third lease allocates");
    expect(pool.release(first) && pool.release(third), "fragmentation fixture creates separated holes");

    memguard::alloc::SpanPoolStatistics statistics{};
    expect(pool.statistics(&statistics), "span pool reports free range statistics");
    expect(statistics.free_bytes == memguard::alloc::SpanPool::kArenaBytes - 200,
           "free bytes count all unleased arena space");
    expect(statistics.largest_free_range_bytes == memguard::alloc::SpanPool::kArenaBytes - 300,
           "largest range reports the largest contiguous available region");
    expect(pool.release(second) && pool.clear(), "fragmentation fixture cleans up");
}

void test_tokens_reject_invalid_stale_and_duplicate_release() {
    static memguard::alloc::SpanPool pool;
    memguard::alloc::SpanToken first{};
    expect(pool.allocate(128, &first) != nullptr, "token validation fixture allocates");
    auto malformed = first;
    ++malformed.offset;
    expect(!pool.release(malformed), "mismatched token offset is rejected");
    malformed = first;
    ++malformed.reserved_length;
    expect(!pool.release(malformed), "mismatched token length is rejected");
    malformed = first;
    malformed.arena_index = static_cast<std::uint32_t>(memguard::alloc::SpanPool::kMaximumArenas);
    expect(!pool.release(malformed), "out-of-range arena index is rejected");
    malformed = first;
    malformed.lease_index = static_cast<std::uint32_t>(memguard::alloc::SpanPool::kMaximumLeases);
    expect(!pool.release(malformed), "out-of-range lease index is rejected");

    const auto stale = first;
    expect(pool.release(first), "current token can be released");
    expect(!pool.release(first), "duplicate release is rejected");
    memguard::alloc::SpanToken reused{};
    expect(pool.allocate(128, &reused) != nullptr, "released extent is reusable");
    expect(reused.offset == stale.offset && reused.lease_index == stale.lease_index,
           "first-fit reuses the returned lease slot and address");
    expect(reused.generation != stale.generation, "reused lease receives a new generation");
    expect(!pool.release(stale), "stale token cannot release a newer lease");
    expect(pool.release(reused) && pool.clear(), "current lease can be cleaned up");
}

void test_capacity_and_clear_rules() {
    static memguard::alloc::SpanPool pool;
    expect(pool.allocate(0, nullptr) == nullptr, "null output token is rejected");
    memguard::alloc::SpanToken invalid{};
    expect(pool.allocate(0, &invalid) == nullptr, "zero-size span is rejected");
    expect(pool.allocate(memguard::alloc::SpanPool::kArenaBytes + 1, &invalid) == nullptr,
           "oversized span is rejected");

    std::vector<memguard::alloc::SpanToken> tokens;
    tokens.reserve(memguard::alloc::SpanPool::kMaximumArenas);
    for (std::size_t index = 0; index < memguard::alloc::SpanPool::kMaximumArenas; ++index) {
        memguard::alloc::SpanToken token{};
        expect(pool.allocate(memguard::alloc::SpanPool::kArenaBytes, &token) != nullptr,
               "each bounded arena can be fully allocated");
        tokens.push_back(token);
    }
    memguard::alloc::SpanToken extra{};
    expect(pool.allocate(1, &extra) == nullptr, "arena exhaustion is bounded");
    expect(pool.arena_count() == memguard::alloc::SpanPool::kMaximumArenas,
           "arena count stays at its fixed limit");
    expect(!pool.clear(), "clear refuses to release active spans");
    for (const auto& token : tokens) expect(pool.release(token), "full arena can be released");
    expect(pool.clear(), "empty exhausted pool can be cleared");
    expect(pool.arena_count() == 0 && pool.active_count() == 0,
           "clear resets arena resources and live counts");
}

void test_fast_shard_pool_capacity_and_metadata_size() {
    using memguard::alloc::FastSpanPool;
    static_assert(FastSpanPool::kMaximumLeases == 1'024);
    static_assert(sizeof(FastSpanPool) < 128 * 1024,
                  "fast span pool metadata must stay below 128 KiB per shard");

    FastSpanPool pool;
    std::vector<memguard::alloc::SpanToken> tokens;
    tokens.reserve(FastSpanPool::kMaximumLeases);
    for (std::size_t index = 0; index < FastSpanPool::kMaximumLeases; ++index) {
        memguard::alloc::SpanToken token{};
        expect(pool.allocate(64, &token) != nullptr,
               "fast shard pool supports every owner slot concurrently");
        tokens.push_back(token);
    }
    memguard::alloc::SpanToken extra{};
    expect(pool.allocate(64, &extra) == nullptr,
           "fast shard span lease capacity is bounded to its owner slots");
    for (const auto& token : tokens) expect(pool.release(token), "fast shard lease releases");
    expect(pool.active_count() == 0 && pool.clear(),
           "fast shard span pool can be reused after reaching capacity");
}

} // namespace

int main() {
    test_arenas_are_shared();
    test_ranges_split_and_coalesce();
    test_free_space_fragmentation_statistics();
    test_tokens_reject_invalid_stale_and_duplicate_release();
    test_capacity_and_clear_rules();
    test_fast_shard_pool_capacity_and_metadata_size();
    if (failures != 0) {
        std::cerr << failures << " span pool assertion(s) failed\n";
        return 1;
    }
    std::cout << "span pool tests passed\n";
    return 0;
}
