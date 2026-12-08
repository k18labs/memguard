#include "memguard/alloc/slab_pool.hpp"

#include "memguard/platform/virtual_memory.hpp"

#include <limits>

namespace memguard::alloc {
namespace {

constexpr std::uint64_t bit_for(const std::size_t block_index) noexcept {
    return std::uint64_t{1} << (block_index % 64);
}

constexpr std::size_t word_for(const std::size_t block_index) noexcept {
    return block_index / 64;
}

template <std::size_t WordCount>
bool is_set(const std::array<std::uint64_t, WordCount>& bitmap,
            const std::size_t block_index) noexcept {
    return (bitmap[word_for(block_index)] & bit_for(block_index)) != 0;
}

template <std::size_t WordCount>
void set_bit(std::array<std::uint64_t, WordCount>& bitmap,
             const std::size_t block_index) noexcept {
    bitmap[word_for(block_index)] |= bit_for(block_index);
}

template <std::size_t WordCount>
void clear_bit(std::array<std::uint64_t, WordCount>& bitmap,
               const std::size_t block_index) noexcept {
    bitmap[word_for(block_index)] &= ~bit_for(block_index);
}

} // namespace

SlabPool::~SlabPool() {
    for (auto& slab : slabs_) {
        if (slab.in_use) {
            static_cast<void>(platform::release(&slab.region));
            slab.in_use = false;
        }
    }
}

std::size_t SlabPool::class_index(const std::size_t required_bytes) const noexcept {
    if (required_bytes == 0) {
        return kClassCount;
    }
    for (std::size_t index = 0; index < kClassCount; ++index) {
        if (required_bytes <= kClassStrides[index]) {
            return index;
        }
    }
    return kClassCount;
}

void* SlabPool::allocate(const std::size_t required_bytes,
                         AllocationToken* const token) noexcept {
    if (token == nullptr) {
        return nullptr;
    }
    *token = AllocationToken{};

    const std::size_t selected_class = class_index(required_bytes);
    if (selected_class == kClassCount) {
        return nullptr;
    }

    const std::size_t first_slab = selected_class * kMaximumSlabsPerClass;
    const std::size_t limit_slab = first_slab + kMaximumSlabsPerClass;
    for (std::size_t index = first_slab; index < limit_slab; ++index) {
        if (slabs_[index].in_use) {
            if (void* const block = allocate_from_slab(index, token); block != nullptr) {
                return block;
            }
        }
    }

    for (std::size_t index = first_slab; index < limit_slab; ++index) {
        if (!slabs_[index].in_use && create_slab(index, selected_class)) {
            return allocate_from_slab(index, token);
        }
    }
    return nullptr;
}

void* SlabPool::allocate_from_slab(const std::size_t slab_index,
                                   AllocationToken* const token) noexcept {
    auto& slab = slabs_[slab_index];
    if (slab.block_count == 0) return nullptr;
    for (std::size_t probe = 0; probe < slab.block_count; ++probe) {
        const std::size_t block_index = (slab.next_block + probe) % slab.block_count;
        if (is_set(slab.allocated, block_index) || is_set(slab.retired, block_index)) {
            continue;
        }
        if (slab.generations[block_index] == std::numeric_limits<std::uint32_t>::max()) {
            set_bit(slab.retired, block_index);
            continue;
        }

        set_bit(slab.allocated, block_index);
        ++slab.generations[block_index];
        ++slab.active_blocks;
        slab.next_block = static_cast<std::uint16_t>((block_index + 1) % slab.block_count);

        token->slab_index = static_cast<std::uint16_t>(slab_index);
        token->block_offset = static_cast<std::uint32_t>(block_index * slab.stride);
        token->capacity = slab.stride;
        token->generation = slab.generations[block_index];
        return static_cast<std::byte*>(slab.region.data()) + token->block_offset;
    }
    return nullptr;
}

bool SlabPool::create_slab(const std::size_t slab_index,
                           const std::size_t selected_class) noexcept {
    auto& slab = slabs_[slab_index];
    if (!platform::reserve(kSlabBytes, &slab.region)) {
        return false;
    }
    // Commit the complete slab once as read-write storage. Small blocks are never
    // individually page-protected or guarded.
    if (slab.region.size() != kSlabBytes || !platform::commit(slab.region, 0, kSlabBytes)) {
        if (!platform::release(&slab.region) && slab.region) {
            // Retain failed cleanup for a later clear/destructor retry, but never allocate
            // from a slab whose initial commit did not complete.
            slab.in_use = true;
            slab.block_count = 0;
        }
        return false;
    }

    slab.in_use = true;
    slab.stride = kClassStrides[selected_class];
    slab.block_count = static_cast<std::uint16_t>(kSlabBytes / slab.stride);
    return true;
}

bool SlabPool::release(const AllocationToken& token) noexcept {
    const std::size_t slab_index = token.slab_index;
    if (slab_index >= slabs_.size()) {
        return false;
    }

    auto& slab = slabs_[slab_index];
    if (!slab.in_use || token.capacity != slab.stride || token.generation == 0 ||
        token.block_offset >= kSlabBytes || token.block_offset % slab.stride != 0) {
        return false;
    }

    const std::size_t block_index = token.block_offset / slab.stride;
    if (block_index >= slab.block_count || !is_set(slab.allocated, block_index) ||
        slab.generations[block_index] != token.generation) {
        return false;
    }

    clear_bit(slab.allocated, block_index);
    --slab.active_blocks;
    if (block_index < slab.next_block) {
        slab.next_block = static_cast<std::uint16_t>(block_index);
    }
    return true;
}

bool SlabPool::clear() noexcept {
    if (active_block_count() != 0) return false;
    bool success = true;
    for (auto& slab : slabs_) {
        if (!slab.in_use) continue;
        if (!platform::release(&slab.region)) {
            success = false;
            continue;
        }
        slab.in_use = false;
        slab.stride = 0;
        slab.block_count = 0;
        slab.next_block = 0;
        slab.active_blocks = 0;
        slab.allocated.fill(0);
        slab.retired.fill(0);
        slab.generations.fill(0);
    }
    return success;
}

std::size_t SlabPool::slab_count() const noexcept {
    std::size_t count = 0;
    for (const auto& slab : slabs_) {
        count += slab.in_use ? 1 : 0;
    }
    return count;
}

std::size_t SlabPool::active_block_count() const noexcept {
    std::size_t count = 0;
    for (const auto& slab : slabs_) {
        count += slab.active_blocks;
    }
    return count;
}

} // namespace memguard::alloc
