#include "span_pool.hpp"

#include "memguard/core/checked_math.hpp"

#include <algorithm>
#include <limits>

namespace memguard::alloc {
namespace {

bool checked_add_u32(const std::uint32_t left,
                     const std::uint32_t right,
                     std::uint32_t* const result) noexcept {
    if (result == nullptr) return false;
    std::size_t sum = 0;
    if (!core::checked_add(static_cast<std::size_t>(left),
                           static_cast<std::size_t>(right), &sum) ||
        sum > std::numeric_limits<std::uint32_t>::max()) return false;
    *result = static_cast<std::uint32_t>(sum);
    return true;
}

} // namespace

template<std::size_t MaximumLeases, std::size_t MaximumArenas>
BasicSpanPool<MaximumLeases, MaximumArenas>::~BasicSpanPool() {
    for (auto& arena : arenas_) {
        if (arena.in_use) {
            static_cast<void>(platform::release(&arena.region));
            arena.in_use = false;
        }
    }
}

template<std::size_t MaximumLeases, std::size_t MaximumArenas>
bool BasicSpanPool<MaximumLeases, MaximumArenas>::create_arena(
    const std::size_t index) noexcept {
    auto& arena = arenas_[index];
    if (!platform::reserve(kArenaBytes, &arena.region)) return false;
    if (arena.region.size() != kArenaBytes || !platform::commit(arena.region, 0, kArenaBytes)) {
        if (!platform::release(&arena.region) && arena.region) {
            arena.in_use = true;
            arena.usable = false;
        }
        return false;
    }
    arena.in_use = true;
    arena.usable = true;
    arena.ranges[0] = FreeRange{0, static_cast<std::uint32_t>(kArenaBytes)};
    arena.range_count = 1;
    arena.active_count = 0;
    return true;
}

template<std::size_t MaximumLeases, std::size_t MaximumArenas>
std::size_t BasicSpanPool<MaximumLeases, MaximumArenas>::find_free_lease() noexcept {
    for (std::size_t index = 0; index < leases_.size(); ++index) {
        auto& lease = leases_[index];
        if (lease.active || lease.retired) continue;
        if (lease.generation == std::numeric_limits<std::uint32_t>::max()) {
            lease.retired = true;
            continue;
        }
        return index;
    }
    return leases_.size();
}

template<std::size_t MaximumLeases, std::size_t MaximumArenas>
void* BasicSpanPool<MaximumLeases, MaximumArenas>::allocate(
    const std::size_t required_bytes,
    SpanToken* const token) noexcept {
    if (token == nullptr) return nullptr;
    *token = SpanToken{};
    if (required_bytes == 0 || required_bytes > kArenaBytes ||
        active_count_ == kMaximumLeases) return nullptr;

    const std::size_t lease_index = find_free_lease();
    if (lease_index == leases_.size()) return nullptr;

    for (std::size_t arena_index = 0; arena_index < arenas_.size(); ++arena_index) {
        auto& arena = arenas_[arena_index];
        if (!arena.in_use || !arena.usable) continue;
        for (std::size_t range_index = 0; range_index < arena.range_count; ++range_index) {
            auto& range = arena.ranges[range_index];
            if (range.length < required_bytes) continue;

            const auto offset = range.offset;
            const auto length = static_cast<std::uint32_t>(required_bytes);
            if (range.length == length) {
                for (std::size_t move = range_index + 1; move < arena.range_count; ++move) {
                    arena.ranges[move - 1] = arena.ranges[move];
                }
                --arena.range_count;
            } else {
                std::uint32_t next_offset = 0;
                if (!checked_add_u32(range.offset, length, &next_offset)) return nullptr;
                range.offset = next_offset;
                range.length -= length;
            }

            auto& lease = leases_[lease_index];
            ++lease.generation;
            lease.active = true;
            lease.arena_index = static_cast<std::uint32_t>(arena_index);
            lease.offset = offset;
            lease.length = length;
            ++arena.active_count;
            ++active_count_;

            token->arena_index = static_cast<std::uint32_t>(arena_index);
            token->lease_index = static_cast<std::uint32_t>(lease_index);
            token->offset = offset;
            token->reserved_length = length;
            token->generation = lease.generation;
            return static_cast<std::byte*>(arena.region.data()) + offset;
        }
    }

    for (std::size_t arena_index = 0; arena_index < arenas_.size(); ++arena_index) {
        if (arenas_[arena_index].in_use) continue;
        if (!create_arena(arena_index)) continue;
        return allocate(required_bytes, token);
    }
    return nullptr;
}

template<std::size_t MaximumLeases, std::size_t MaximumArenas>
bool BasicSpanPool<MaximumLeases, MaximumArenas>::insert_free_range(
    Arena& arena,
    const std::uint32_t offset,
    const std::uint32_t length) noexcept {
    if (length == 0 || offset > kArenaBytes || length > kArenaBytes - offset) return false;

    std::size_t index = 0;
    while (index < arena.range_count && arena.ranges[index].offset < offset) ++index;
    std::uint32_t end = 0;
    if (!checked_add_u32(offset, length, &end)) return false;
    if (index > 0) {
        const auto& previous = arena.ranges[index - 1];
        std::uint32_t previous_end = 0;
        if (!checked_add_u32(previous.offset, previous.length, &previous_end) ||
            previous_end > offset) return false;
    }
    if (index < arena.range_count && end > arena.ranges[index].offset) return false;

    const bool joins_previous = index > 0 &&
        arena.ranges[index - 1].offset <=
            std::numeric_limits<std::uint32_t>::max() - arena.ranges[index - 1].length &&
        arena.ranges[index - 1].offset + arena.ranges[index - 1].length == offset;
    const bool joins_next = index < arena.range_count && end == arena.ranges[index].offset;
    if (joins_previous) {
        auto& previous = arena.ranges[index - 1];
        std::uint32_t combined = 0;
        if (!checked_add_u32(previous.length, length, &combined)) return false;
        previous.length = combined;
        if (joins_next) {
            if (!checked_add_u32(previous.length, arena.ranges[index].length, &combined)) {
                return false;
            }
            previous.length = combined;
            for (std::size_t move = index + 1; move < arena.range_count; ++move) {
                arena.ranges[move - 1] = arena.ranges[move];
            }
            --arena.range_count;
        }
        return true;
    }
    if (joins_next) {
        auto& next = arena.ranges[index];
        std::uint32_t combined = 0;
        if (!checked_add_u32(length, next.length, &combined)) return false;
        next.offset = offset;
        next.length = combined;
        return true;
    }

    if (arena.range_count >= arena.ranges.size()) return false;
    for (std::size_t move = arena.range_count; move > index; --move) {
        arena.ranges[move] = arena.ranges[move - 1];
    }
    arena.ranges[index] = FreeRange{offset, length};
    ++arena.range_count;
    return true;
}

template<std::size_t MaximumLeases, std::size_t MaximumArenas>
bool BasicSpanPool<MaximumLeases, MaximumArenas>::release(
    const SpanToken& token) noexcept {
    const auto lease_index = static_cast<std::size_t>(token.lease_index);
    const auto arena_index = static_cast<std::size_t>(token.arena_index);
    if (lease_index >= leases_.size() || arena_index >= arenas_.size() ||
        token.generation == 0 || token.reserved_length == 0) return false;

    auto& lease = leases_[lease_index];
    auto& arena = arenas_[arena_index];
    if (!lease.active || !arena.in_use || !arena.usable ||
        lease.arena_index != token.arena_index || lease.offset != token.offset ||
        lease.length != token.reserved_length || lease.generation != token.generation ||
        arena.active_count == 0 || active_count_ == 0) return false;
    if (!insert_free_range(arena, lease.offset, lease.length)) return false;

    lease.active = false;
    if (lease.generation == std::numeric_limits<std::uint32_t>::max()) {
        lease.retired = true;
    }
    --arena.active_count;
    --active_count_;
    return true;
}

template<std::size_t MaximumLeases, std::size_t MaximumArenas>
bool BasicSpanPool<MaximumLeases, MaximumArenas>::clear() noexcept {
    if (active_count_ != 0) return false;
    bool success = true;
    for (auto& arena : arenas_) {
        if (!arena.in_use) continue;
        if (!platform::release(&arena.region)) {
            success = false;
            continue;
        }
        arena.in_use = false;
        arena.usable = false;
        arena.range_count = 0;
        arena.active_count = 0;
        arena.ranges.fill(FreeRange{});
    }
    return success;
}

template<std::size_t MaximumLeases, std::size_t MaximumArenas>
std::size_t BasicSpanPool<MaximumLeases, MaximumArenas>::arena_count() const noexcept {
    std::size_t count = 0;
    for (const auto& arena : arenas_) count += arena.in_use ? 1 : 0;
    return count;
}

template<std::size_t MaximumLeases, std::size_t MaximumArenas>
bool BasicSpanPool<MaximumLeases, MaximumArenas>::statistics(
    SpanPoolStatistics* const result) const noexcept {
    if (result == nullptr) return false;
    SpanPoolStatistics current{};
    for (const auto& arena : arenas_) {
        if (!arena.in_use || !arena.usable) continue;
        for (std::size_t index = 0; index < arena.range_count; ++index) {
            const auto length = static_cast<std::size_t>(arena.ranges[index].length);
            if (length > std::numeric_limits<std::size_t>::max() - current.free_bytes) return false;
            current.free_bytes += length;
            current.largest_free_range_bytes =
                std::max(current.largest_free_range_bytes, length);
        }
    }
    *result = current;
    return true;
}

template class BasicSpanPool<16'384, 8>;
template class BasicSpanPool<1'024, 8>;

} // namespace memguard::alloc
