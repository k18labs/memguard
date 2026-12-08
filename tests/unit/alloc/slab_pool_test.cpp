#include "memguard/alloc/slab_pool.hpp"

#include <cstddef>
#include <cstdint>
#include <iostream>
#include <vector>

namespace {

int failures = 0;

void expect(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        ++failures;
    }
}

void test_allocations_share_a_slab() {
    memguard::alloc::SlabPool pool;
    memguard::alloc::AllocationToken first_token{};
    memguard::alloc::AllocationToken second_token{};
    auto* const first = static_cast<std::byte*>(pool.allocate(24, &first_token));
    auto* const second = static_cast<std::byte*>(pool.allocate(60, &second_token));

    expect(first != nullptr && second != nullptr, "small blocks can be allocated");
    expect(first_token.slab_index == second_token.slab_index,
           "same size-class allocations share a slab");
    expect(first_token.capacity == 64 && second_token.capacity == 64,
           "requested sizes map to the smallest fitting stride");
    if (first != nullptr && second != nullptr) {
        const auto pointer_delta = static_cast<std::size_t>(
            reinterpret_cast<std::uintptr_t>(second) -
            reinterpret_cast<std::uintptr_t>(first));
        const auto token_delta = second_token.block_offset - first_token.block_offset;
        expect(pointer_delta == token_delta,
               "token offsets identify positions within the shared slab");
    }
    expect(pool.slab_count() == 1 && pool.active_block_count() == 2,
           "the pool tracks one active slab with two live blocks");
}

void test_released_block_is_reused_with_new_generation() {
    memguard::alloc::SlabPool pool;
    memguard::alloc::AllocationToken first_token{};
    auto* const first = pool.allocate(80, &first_token);
    expect(first != nullptr, "first block can be allocated");
    const auto stale_token = first_token;
    expect(pool.release(first_token), "valid token can be released");
    expect(!pool.release(first_token), "double release is rejected");

    memguard::alloc::AllocationToken reused_token{};
    auto* const reused = pool.allocate(128, &reused_token);
    expect(reused == first, "released block is reused before another slab is allocated");
    expect(reused_token.block_offset == stale_token.block_offset &&
               reused_token.slab_index == stale_token.slab_index,
           "reused token identifies the same block");
    expect(reused_token.generation == stale_token.generation + 1,
           "reused block receives a new generation");
    expect(!pool.release(stale_token), "stale token cannot release a reused block");
    expect(pool.release(reused_token), "current generation token can be released");
}

void test_exhaustion_is_bounded_per_class() {
    memguard::alloc::SlabPool pool;
    std::vector<memguard::alloc::AllocationToken> tokens;
    tokens.reserve(memguard::alloc::SlabPool::kMaximumSlabsPerClass * 32);
    constexpr std::size_t blocks_per_slab = memguard::alloc::SlabPool::kSlabBytes / 2048;
    constexpr std::size_t max_blocks =
        memguard::alloc::SlabPool::kMaximumSlabsPerClass * blocks_per_slab;

    for (std::size_t index = 0; index < max_blocks; ++index) {
        memguard::alloc::AllocationToken token{};
        void* const block = pool.allocate(2048, &token);
        if (block == nullptr) {
            expect(false, "all blocks within fixed slab capacity can be allocated");
            return;
        }
        tokens.push_back(token);
    }

    memguard::alloc::AllocationToken extra_token{};
    expect(pool.allocate(2048, &extra_token) == nullptr,
           "allocation fails after the fixed per-class slab limit");
    expect(pool.slab_count() == memguard::alloc::SlabPool::kMaximumSlabsPerClass,
           "slab descriptor count stays bounded");
    expect(pool.active_block_count() == max_blocks,
           "active block count stays within the configured bound");
}

void test_invalid_and_cross_class_tokens() {
    memguard::alloc::SlabPool pool;
    memguard::alloc::AllocationToken token{};
    expect(pool.allocate(0, &token) == nullptr, "zero-byte request is rejected");
    expect(token.capacity == 0 && token.generation == 0,
           "invalid allocation clears its output token");
    expect(pool.allocate(2049, &token) == nullptr, "oversized request is rejected");
    expect(pool.allocate(64, nullptr) == nullptr, "null token output is rejected");

    auto* const block = pool.allocate(64, &token);
    expect(block != nullptr, "valid block can be allocated for token checks");
    auto invalid = token;
    invalid.slab_index = static_cast<std::uint16_t>(memguard::alloc::SlabPool::kMaximumSlabs);
    expect(!pool.release(invalid), "out-of-range slab index is rejected");
    invalid = token;
    ++invalid.block_offset;
    expect(!pool.release(invalid), "unaligned block offset is rejected");
    invalid = token;
    ++invalid.capacity;
    expect(!pool.release(invalid), "wrong block capacity is rejected");
    invalid = token;
    ++invalid.generation;
    expect(!pool.release(invalid), "wrong generation is rejected");
    expect(pool.release(token), "valid token remains releasable after bad tokens");
}

void test_clear_requires_no_active_blocks() {
    memguard::alloc::SlabPool pool;
    memguard::alloc::AllocationToken token{};
    expect(pool.allocate(32, &token) != nullptr, "block can be allocated before pool clear");
    expect(!pool.clear(), "pool refuses to clear while blocks remain active");
    expect(pool.release(token), "active block can be released before pool clear");
    expect(pool.clear(), "empty pool releases its slab mapping");
    expect(pool.slab_count() == 0, "clear resets slab descriptors");
}

} // namespace

int main() {
    test_allocations_share_a_slab();
    test_released_block_is_reused_with_new_generation();
    test_exhaustion_is_bounded_per_class();
    test_invalid_and_cross_class_tokens();
    test_clear_requires_no_active_blocks();
    if (failures != 0) {
        std::cerr << failures << " slab pool assertion(s) failed\n";
        return 1;
    }
    std::cout << "slab pool tests passed\n";
    return 0;
}
