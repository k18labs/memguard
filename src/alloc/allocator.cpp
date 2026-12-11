#include "memguard/alloc/allocator.hpp"
#include "../benchmark/memguard_usable_size.hpp"
#include "report_events.hpp"
#include "slab_pool.hpp"
#include "span_pool.hpp"
#ifdef MEMGUARD_ENABLE_TEST_HOOKS
#include "allocator_test_hooks.hpp"
#endif

#include "memguard/core/checked_math.hpp"
#include "memguard/meta/metadata_store.hpp"
#include "../platform/fault_region_registry.hpp"
#include "memguard/platform/virtual_memory.hpp"
#include "memguard/platform/stack_trace.hpp"
#include "../platform/emergency_report.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstring>
#include <exception>
#include <limits>
#include <mutex>
#include <optional>
#include <shared_mutex>

namespace memguard::alloc {
namespace {

thread_local benchmark_internal::AllocationFailureSite g_last_allocation_failure_site =
    benchmark_internal::AllocationFailureSite::none;
thread_local benchmark_internal::MetadataFailureDiagnostics g_last_metadata_failure_diagnostics{};

constexpr std::size_t kMaximumQuarantineEntries = 4096;
constexpr std::size_t kRedzoneBytes = 16;
constexpr unsigned char kRedzonePattern = 0xfa;
constexpr std::size_t kFastShardCount = 8;
constexpr std::size_t kThreadCacheLanesPerShard = 8;
constexpr std::size_t kThreadCacheLaneCount = kFastShardCount * kThreadCacheLanesPerShard;
constexpr std::size_t kThreadCacheTokensPerLane = 8;
constexpr std::size_t kThreadCacheMaximumBlockBytes = 2048;
constexpr std::size_t kThreadCacheMaximumRetainedBytes = 1024 * 1024;
static_assert(kThreadCacheLaneCount * kThreadCacheTokensPerLane *
              kThreadCacheMaximumBlockBytes <= kThreadCacheMaximumRetainedBytes);
constexpr std::size_t kFastSlotCount = meta::kMaximumRecords / 2;
constexpr std::size_t kFastSlotsPerShard = kFastSlotCount / kFastShardCount;
constexpr std::size_t kBalancedSlotsPerShard = meta::kMaximumRecords / kFastShardCount;
constexpr std::size_t kFastMaximumSpanRequestBytes = 128 * 1024;
static_assert(platform::kFaultRegionRegistryCapacity == meta::kMaximumRecords);
static_assert(kFastSlotCount % kFastShardCount == 0);
static_assert(meta::kMaximumRecords % kFastShardCount == 0);

struct AllocationSlot {
    platform::VirtualRegion region;
    AllocationToken slab_token{};
    SpanToken span_token{};
    void* backing_base{nullptr};
    void* mapping_base{nullptr};
    std::size_t mapping_size{0};
    bool slab_backed{false};
    bool span_backed{false};
    void* user_pointer{nullptr};
    std::size_t requested_size{0};
    std::size_t alignment{0};
    std::size_t payload_offset{0};
    std::size_t accessible_offset{0};
    std::size_t accessible_size{0};
    std::size_t redzone_size{0};
    std::uint64_t metadata_generation{0};
    bool guarded{false};
    bool leased{false};
    bool fast_backed{false};
};

struct FastShard {
    std::mutex mutex;
    SlabPool slabs;
    FastSpanPool spans;
    std::array<std::size_t, kBalancedSlotsPerShard> free_slots{};
    std::size_t free_slot_count{0};
    struct CachedSlabToken { void* block{nullptr}; AllocationToken token{}; };
    struct ThreadCacheLane {
        std::array<CachedSlabToken, kThreadCacheTokensPerLane> tokens{};
        std::size_t count{0};
    };
    std::array<ThreadCacheLane, kThreadCacheLanesPerShard> thread_cache{};
};

struct QuarantineEntry {
    std::size_t owner_index{0};
    std::size_t bytes{0};
    std::uint64_t generation{0};
};

struct QuarantinePopResult {
    QuarantineEntry entry{};
    bool available{false};
};

struct AllocatorState {
    std::shared_mutex lifecycle_mutex;
    std::mutex mutex;
    // Serialize only dedicated Balanced mapping reservation/release with the
    // corresponding metadata insertion/reuse transition.
    std::mutex balanced_mapping_metadata_mutex;
    std::mutex quarantine_maintenance_mutex;
    std::mutex quarantine_mutex;
    std::optional<policy::RuntimeConfig> config;
    std::array<AllocationSlot, meta::kMaximumRecords> slots{};
    SlabPool slabs;
    std::array<FastShard, kFastShardCount> fast_shards{};
    SpanPool spans;
    std::array<std::size_t, meta::kMaximumRecords> free_slots{};
    std::size_t free_slot_count{meta::kMaximumRecords};
    std::array<QuarantineEntry, kMaximumQuarantineEntries> quarantine{};
    std::size_t quarantine_start{0};
    std::size_t quarantine_count{0};
    std::size_t quarantine_bytes{0};
    std::atomic<std::size_t> guard_sequence{0};
    std::atomic<std::size_t> active_live_bytes{0};
    std::atomic<std::size_t> peak_live_bytes{0};
    std::atomic<std::size_t> failed_allocations{0};
    trace::EventBuffer events;
    bool initialized{false};

    AllocatorState() noexcept {
        for (std::size_t index = 0; index < free_slots.size(); ++index) {
            free_slots[index] = free_slots.size() - index - 1;
        }
    }
};

AllocatorState& state() noexcept {
    static AllocatorState instance;
    return instance;
}

void set_error(Error* const error, const Error value) noexcept {
    if (error != nullptr) {
        *error = value;
    }
}

std::uint64_t timestamp_ns() noexcept {
    const auto elapsed = std::chrono::steady_clock::now().time_since_epoch();
    const auto count = std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count();
    return count < 0 ? 0 : static_cast<std::uint64_t>(count);
}

void emit(AllocatorState& runtime,
          const trace::EventType type,
          const trace::EventSeverity severity,
          const trace::EventConfidence confidence,
          const trace::EventAction action,
          const std::uint64_t allocation_id = 0,
          const std::uint64_t value0 = 0,
          const std::uint64_t value1 = 0) noexcept {
    if (!runtime.config.has_value() || !runtime.config->diagnostics_enabled) {
        return;
    }
    if (!runtime.config->allocation_tracking &&
        (type == trace::EventType::ALLOC || type == trace::EventType::FREE ||
         type == trace::EventType::REALLOC ||
         type == trace::EventType::OUTSTANDING_ALLOCATION)) {
        return;
    }
    trace::Event event{type, severity, confidence, action, timestamp_ns(),
                       allocation_id, value0, value1};
    const auto stack_mode = runtime.config->stack_traces;
    const bool sample_stack =
        (type == trace::EventType::ALLOC || type == trace::EventType::REALLOC) &&
        allocation_id != 0 && allocation_id % 64 == 0;
    const bool capture_stack = stack_mode == policy::StackTraceMode::all ||
        (stack_mode == policy::StackTraceMode::sampled &&
         (severity == trace::EventSeverity::critical || sample_stack));
    if (capture_stack) {
        event.stack_depth = static_cast<std::uint8_t>(platform::capture_stack_trace(
            event.stack_trace.data(), event.stack_trace.size()));
    }
    static_cast<void>(runtime.events.try_push(&event));
}

void count_failure(AllocatorState& runtime) noexcept {
    auto current = runtime.failed_allocations.load(std::memory_order_relaxed);
    while (current != std::numeric_limits<std::size_t>::max() &&
           !runtime.failed_allocations.compare_exchange_weak(
               current, current + 1, std::memory_order_relaxed,
               std::memory_order_relaxed)) {}
}

bool reserve_live_bytes(AllocatorState& runtime,
                        const std::size_t bytes,
                        const std::size_t maximum) noexcept {
    auto current = runtime.active_live_bytes.load(std::memory_order_relaxed);
    for (;;) {
        if (current > maximum || bytes > maximum - current) return false;
        std::size_t next = 0;
        if (!core::checked_add(current, bytes, &next)) return false;
        if (runtime.active_live_bytes.compare_exchange_weak(
                current, next, std::memory_order_relaxed,
                std::memory_order_relaxed)) {
            auto peak = runtime.peak_live_bytes.load(std::memory_order_relaxed);
            while (peak < next && !runtime.peak_live_bytes.compare_exchange_weak(
                       peak, next, std::memory_order_relaxed,
                       std::memory_order_relaxed)) {}
            return true;
        }
    }
}

bool release_live_bytes(AllocatorState& runtime, const std::size_t bytes) noexcept {
    auto current = runtime.active_live_bytes.load(std::memory_order_relaxed);
    for (;;) {
        if (bytes > current) return false;
        if (runtime.active_live_bytes.compare_exchange_weak(
                current, current - bytes, std::memory_order_relaxed,
                std::memory_order_relaxed)) return true;
    }
}

struct LiveByteReservation {
    AllocatorState& runtime;
    std::size_t bytes;
    bool committed{false};
    ~LiveByteReservation() {
        if (!committed) static_cast<void>(release_live_bytes(runtime, bytes));
    }
};

bool round_up_to_page(const std::size_t value,
                      const std::size_t page_size,
                      std::size_t* const result) noexcept {
    if (result == nullptr || page_size == 0) {
        return false;
    }
    const std::size_t remainder = value % page_size;
    if (remainder == 0) {
        *result = value;
        return true;
    }
    return core::checked_add(value, page_size - remainder, result);
}

bool is_power_of_two(const std::size_t value) noexcept {
    return value != 0 && (value & (value - 1)) == 0;
}

bool check_redzones(const AllocationSlot& slot) noexcept {
    if (slot.redzone_size == 0) {
        return true;
    }
    const auto* const base = static_cast<const unsigned char*>(slot.backing_base);
    if (base == nullptr || slot.payload_offset < slot.redzone_size) {
        return false;
    }
    const std::size_t accessible_end = slot.accessible_offset + slot.accessible_size;
    std::size_t payload_end = 0;
    if (!core::checked_add(slot.payload_offset, slot.requested_size, &payload_end) ||
        payload_end > accessible_end || slot.redzone_size > accessible_end - payload_end) {
        return false;
    }
    for (std::size_t index = 0; index < slot.redzone_size; ++index) {
        if (base[slot.payload_offset - slot.redzone_size + index] != kRedzonePattern ||
            base[payload_end + index] != kRedzonePattern) {
            return false;
        }
    }
    return true;
}

void set_redzones(AllocationSlot& slot) noexcept {
    if (slot.redzone_size == 0) {
        return;
    }
    auto* const base = static_cast<unsigned char*>(slot.backing_base);
    std::memset(base + slot.payload_offset - slot.redzone_size,
                kRedzonePattern, slot.redzone_size);
    std::memset(base + slot.payload_offset + slot.requested_size,
                kRedzonePattern, slot.redzone_size);
}

void secure_clear(void* const pointer, const std::size_t bytes) noexcept {
    auto* output = static_cast<volatile unsigned char*>(pointer);
    for (std::size_t index = 0; index < bytes; ++index) {
        output[index] = 0;
    }
    std::atomic_signal_fence(std::memory_order_seq_cst);
}

void return_slot(AllocatorState& runtime, const std::size_t owner_index) noexcept {
    auto& slot = runtime.slots[owner_index];
    const bool fast_backed = slot.fast_backed;
    slot.slab_token = AllocationToken{};
    slot.span_token = SpanToken{};
    slot.backing_base = nullptr;
    slot.mapping_base = nullptr;
    slot.mapping_size = 0;
    slot.slab_backed = false;
    slot.span_backed = false;
    slot.user_pointer = nullptr;
    slot.requested_size = 0;
    slot.alignment = 0;
    slot.payload_offset = 0;
    slot.accessible_offset = 0;
    slot.accessible_size = 0;
    slot.redzone_size = 0;
    slot.metadata_generation = 0;
    slot.guarded = false;
    slot.leased = false;
    slot.fast_backed = false;
    const bool balanced_sharded = runtime.config.has_value() &&
        runtime.config->profile == policy::Profile::balanced;
    if ((fast_backed && owner_index < kFastSlotCount) || balanced_sharded) {
        const std::size_t shard_index = balanced_sharded
            ? owner_index / kBalancedSlotsPerShard
            : owner_index / kFastSlotsPerShard;
        auto& shard = runtime.fast_shards[shard_index];
        if (shard.free_slot_count < shard.free_slots.size()) {
            shard.free_slots[shard.free_slot_count++] = owner_index;
        }
    } else if (runtime.free_slot_count < runtime.free_slots.size()) {
        runtime.free_slots[runtime.free_slot_count++] = owner_index;
    }
}

bool publish_slot_fault_region(const std::size_t owner_index,
                               const AllocationSlot& slot,
                               const platform::FaultRegionKind kind) noexcept {
#if defined(MEMGUARD_ENABLE_FAULT_NOTIFICATIONS)
    if (owner_index >= meta::kMaximumRecords) return false;
    if (kind == platform::FaultRegionKind::none || slot.slab_backed || slot.span_backed) {
        return platform::clear_fault_region(owner_index);
    }
    if (!slot.region || slot.mapping_base == nullptr || slot.mapping_size == 0) return false;

    const auto mapping_begin = reinterpret_cast<std::uintptr_t>(slot.mapping_base);
    const auto maximum_address = std::numeric_limits<std::uintptr_t>::max();
    if (slot.mapping_size > maximum_address - mapping_begin) return false;
    const auto mapping_end = mapping_begin + slot.mapping_size;
    if (kind == platform::FaultRegionKind::quarantined) {
        return platform::publish_fault_region(owner_index, mapping_begin, mapping_end, 0, 0, kind);
    }
    if (kind != platform::FaultRegionKind::guarded || !slot.guarded ||
        slot.accessible_offset > slot.mapping_size ||
        slot.accessible_size > slot.mapping_size - slot.accessible_offset) {
        return false;
    }
    const auto accessible_begin = mapping_begin + slot.accessible_offset;
    if (slot.accessible_size > maximum_address - accessible_begin) return false;
    const auto accessible_end = accessible_begin + slot.accessible_size;
    return platform::publish_fault_region(owner_index, mapping_begin, mapping_end,
                                          accessible_begin, accessible_end, kind);
#else
    static_cast<void>(owner_index);
    static_cast<void>(slot);
    static_cast<void>(kind);
    return true;
#endif
}

bool release_slot(AllocatorState& runtime,
                  const std::size_t owner_index,
                  const void* const expected_pointer,
                  const platform::FaultRegionKind prior_fault_kind,
                  const bool owning_shard_locked = false,
                  const std::size_t cache_lane = kThreadCacheLaneCount,
                  const meta::AllocationRecord* const fast_release_record = nullptr,
                  const bool defer_return_slot = false) noexcept {
    if (owner_index >= runtime.slots.size()) {
        return false;
    }
    auto& slot = runtime.slots[owner_index];
    const bool balanced_sharded = runtime.config.has_value() &&
        runtime.config->profile == policy::Profile::balanced;
    const bool slot_is_sharded = (slot.fast_backed && owner_index < kFastSlotCount) ||
        balanced_sharded;
    const std::size_t shard_index = balanced_sharded
        ? owner_index / kBalancedSlotsPerShard : owner_index / kFastSlotsPerShard;
    std::unique_lock<std::mutex> shard_lock;
    if (slot_is_sharded && !owning_shard_locked) {
        shard_lock = std::unique_lock<std::mutex>(
            runtime.fast_shards[shard_index].mutex);
    }
    if (!slot.leased || slot.user_pointer != expected_pointer) {
        return false;
    }
    const bool registry_managed = prior_fault_kind != platform::FaultRegionKind::none &&
        !slot.slab_backed && !slot.span_backed;
    const bool balanced_dedicated_mapping = balanced_sharded &&
        !slot.slab_backed && !slot.span_backed;
    std::unique_lock<std::mutex> balanced_mapping_metadata_lock(
        runtime.balanced_mapping_metadata_mutex, std::defer_lock);
    if (balanced_dedicated_mapping) balanced_mapping_metadata_lock.lock();
#if defined(MEMGUARD_ENABLE_FAULT_NOTIFICATIONS)
    if (registry_managed && !platform::clear_fault_region(owner_index)) return false;
#endif
    bool cached = false;
    if (cache_lane < kThreadCacheLaneCount && slot.fast_backed && slot.slab_backed &&
        slot.slab_token.capacity <= kThreadCacheMaximumBlockBytes) {
        auto& lane = runtime.fast_shards[shard_index].thread_cache[cache_lane / kFastShardCount];
        if (lane.count < lane.tokens.size()) {
            lane.tokens[lane.count++] = {slot.backing_base, slot.slab_token};
            cached = true;
        }
    }
    const bool released = cached || (slot.slab_backed
        ? (slot.fast_backed || balanced_sharded
            ? runtime.fast_shards[shard_index].slabs.release(slot.slab_token)
            : runtime.slabs.release(slot.slab_token))
        : slot.span_backed ? (slot.fast_backed || balanced_sharded
            ? runtime.fast_shards[shard_index].spans.release(slot.span_token)
            : runtime.spans.release(slot.span_token))
        : platform::release(&slot.region));
    if (!released) {
        if (registry_managed) {
            static_cast<void>(publish_slot_fault_region(owner_index, slot, prior_fault_kind));
        }
        return false;
    }
    const bool metadata_reusable = fast_release_record != nullptr
        ? meta::global_metadata_store().mark_reusable_after_fast_release(
              slot.user_pointer, fast_release_record->generation,
              fast_release_record->owner_index)
        : meta::global_metadata_store().mark_reusable(slot.user_pointer);
    if (!metadata_reusable) {
        emit(runtime, trace::EventType::METADATA_CORRUPTION,
             trace::EventSeverity::critical, trace::EventConfidence::confirmed,
             trace::EventAction::terminate);
        platform::emergency_report("MEMGUARD_FATAL: METADATA_CORRUPTION\n");
        platform::emergency_terminate(128 + SIGABRT);
    }
    if (balanced_mapping_metadata_lock.owns_lock()) balanced_mapping_metadata_lock.unlock();
    if (!defer_return_slot) return_slot(runtime, owner_index);
    return true;
}

bool evict_oldest(AllocatorState& runtime,
                  const bool maintenance_locked = false) noexcept {
    std::unique_lock<std::mutex> maintenance_lock(runtime.quarantine_maintenance_mutex,
                                                   std::defer_lock);
    if (!maintenance_locked) maintenance_lock.lock();
    QuarantineEntry entry{};
    {
        std::lock_guard<std::mutex> queue_lock(runtime.quarantine_mutex);
        if (runtime.quarantine_count == 0) return false;
        entry = runtime.quarantine[runtime.quarantine_start];
    }
    if (entry.owner_index >= runtime.slots.size()) {
        return false;
    }
    auto& slot = runtime.slots[entry.owner_index];
    const bool balanced_sharded = runtime.config.has_value() &&
        runtime.config->profile == policy::Profile::balanced;
    const std::size_t shard_index = balanced_sharded
        ? entry.owner_index / kBalancedSlotsPerShard
        : entry.owner_index / kFastSlotsPerShard;
    std::unique_lock<std::mutex> shard_lock;
    if (balanced_sharded) {
        shard_lock = std::unique_lock<std::mutex>(runtime.fast_shards[shard_index].mutex);
    }
    meta::AllocationRecord record{};
    if (!slot.leased || slot.metadata_generation != entry.generation ||
        !meta::global_metadata_store().find(slot.user_pointer, &record) ||
        record.generation != entry.generation || record.owner_index != entry.owner_index ||
        record.lifecycle != meta::LifecycleState::quarantined) {
        return false;
    }
    const auto user_pointer = runtime.slots[entry.owner_index].user_pointer;
    // Keep maintenance ownership until the head is popped. For Balanced, defer
    // putting the released owner index on the free list until queue accounting
    // is done, so no allocation can reuse it while the old head is still live.
    if (balanced_sharded && (!slot.leased || slot.user_pointer != user_pointer ||
                             slot.metadata_generation != entry.generation)) return false;
    if (!release_slot(runtime, entry.owner_index, user_pointer,
                      platform::FaultRegionKind::quarantined, balanced_sharded,
                      kThreadCacheLaneCount, nullptr, balanced_sharded)) {
        return false;
    }
    {
        std::lock_guard<std::mutex> queue_lock(runtime.quarantine_mutex);
        if (runtime.quarantine_count == 0 ||
            runtime.quarantine[runtime.quarantine_start].owner_index != entry.owner_index ||
            runtime.quarantine[runtime.quarantine_start].generation != entry.generation) {
            return false;
        }
        runtime.quarantine_start = (runtime.quarantine_start + 1) % runtime.quarantine.size();
        --runtime.quarantine_count;
        runtime.quarantine_bytes -= entry.bytes;
    }
    if (balanced_sharded) return_slot(runtime, entry.owner_index);
    return true;
}

bool flush_quarantine_locked(AllocatorState& runtime,
                             const bool maintenance_locked = false) noexcept {
    for (;;) {
        {
            std::lock_guard<std::mutex> queue_lock(runtime.quarantine_mutex);
            if (runtime.quarantine_count == 0) return true;
        }
        if (!evict_oldest(runtime, maintenance_locked)) {
            return false;
        }
    }
}

std::size_t current_fast_shard() noexcept {
    static std::atomic<std::size_t> next_shard{0};
    thread_local const std::size_t shard =
        next_shard.fetch_add(1, std::memory_order_relaxed) % kFastShardCount;
    return shard;
}

std::size_t current_thread_cache_lane() noexcept {
    static std::atomic<std::size_t> next_lane{0};
    thread_local const std::size_t lane =
        next_lane.fetch_add(1, std::memory_order_relaxed) % kThreadCacheLaneCount;
    return lane;
}

std::size_t balanced_shard_for_thread() noexcept {
    static std::atomic<std::size_t> next_shard{0};
    return next_shard.fetch_add(1, std::memory_order_relaxed) % kFastShardCount;
}

// Returns true when the request was handled by the performance-profile fast path,
// including a reported allocation failure. False leaves the request for the
// serialized general allocator.
bool try_allocate_fast(AllocatorState& runtime,
                       const std::size_t size,
                       const std::size_t requested_alignment,
                       const bool zero_initialize,
                       void** const result,
                       Error* const error) noexcept {
    if (!runtime.initialized || !runtime.config.has_value() ||
        runtime.config->profile != policy::Profile::performance ||
        runtime.config->guard_pages != policy::GuardPageMode::off ||
        runtime.config->redzones || runtime.config->quarantine ||
        runtime.config->secure_clear || size == 0 || !is_power_of_two(requested_alignment)) {
        return false;
    }
    const std::size_t alignment = std::max(requested_alignment, alignof(std::max_align_t));
    if (alignment > 4096) return false;
    std::size_t required_bytes = 0;
    if (!core::checked_add(size, alignment - 1, &required_bytes)) return false;
    const bool slab_backed = alignment <= 64 &&
        required_bytes <= SlabPool::kClassStrides.back();
    const bool span_backed = !slab_backed &&
        required_bytes > SlabPool::kClassStrides.back() &&
        required_bytes <= kFastMaximumSpanRequestBytes;
    if (!slab_backed && !span_backed) return false;

    const bool use_cache = runtime.config->thread_cache && slab_backed &&
        required_bytes <= kThreadCacheMaximumBlockBytes;
    const auto cache_lane = use_cache ? current_thread_cache_lane() : kThreadCacheLaneCount;
    const auto shard_index = use_cache ? cache_lane % kFastShardCount : current_fast_shard();
    auto& shard = runtime.fast_shards[shard_index];
    std::unique_lock<std::mutex> shard_lock(shard.mutex);
    if (shard.free_slot_count == 0) return false;

    const auto max_tracked = static_cast<std::size_t>(runtime.config->max_tracked_bytes);
    if (!reserve_live_bytes(runtime, size, max_tracked)) {
        count_failure(runtime);
        set_error(error, Error::limit_exceeded);
        return true;
    }
    LiveByteReservation live_reservation{runtime, size};

    const std::size_t owner_index = shard.free_slots[--shard.free_slot_count];
    auto& slot = runtime.slots[owner_index];
    AllocationToken token{};
    SpanToken span_token{};
    void* block = nullptr;
    if (use_cache) {
        const auto preferred_lane = cache_lane / kFastShardCount;
        for (std::size_t offset = 0; offset < kThreadCacheLanesPerShard && block == nullptr; ++offset) {
            auto& lane = shard.thread_cache[(preferred_lane + offset) % kThreadCacheLanesPerShard];
            for (std::size_t index = lane.count; index > 0; --index) {
                const auto cached = lane.tokens[index - 1];
                if (cached.token.capacity < required_bytes) continue;
                lane.tokens[index - 1] = lane.tokens[--lane.count];
                block = cached.block;
                token = cached.token;
                break;
            }
        }
    }
    if (block == nullptr) {
        block = slab_backed ? shard.slabs.allocate(required_bytes, &token)
                            : shard.spans.allocate(required_bytes, &span_token);
    }
    if (block == nullptr) {
        shard.free_slots[shard.free_slot_count++] = owner_index;
        return false;
    }
    const auto base_address = reinterpret_cast<std::uintptr_t>(block);
    std::size_t aligned_candidate = 0;
    if (!core::checked_add(static_cast<std::size_t>(base_address), alignment - 1,
                           &aligned_candidate)) {
        if (slab_backed) static_cast<void>(shard.slabs.release(token));
        else static_cast<void>(shard.spans.release(span_token));
        shard.free_slots[shard.free_slot_count++] = owner_index;
        count_failure(runtime);
        set_error(error, Error::invalid_argument);
        return true;
    }
    const auto payload_address = aligned_candidate & ~(alignment - 1);
    if (payload_address < base_address) {
        if (slab_backed) static_cast<void>(shard.slabs.release(token));
        else static_cast<void>(shard.spans.release(span_token));
        shard.free_slots[shard.free_slot_count++] = owner_index;
        count_failure(runtime);
        set_error(error, Error::invalid_argument);
        return true;
    }
    const std::size_t capacity = slab_backed
        ? token.capacity : span_token.reserved_length;
    const auto payload_offset = payload_address - base_address;
    if (payload_offset > capacity || size > capacity - payload_offset) {
        if (slab_backed) static_cast<void>(shard.slabs.release(token));
        else static_cast<void>(shard.spans.release(span_token));
        shard.free_slots[shard.free_slot_count++] = owner_index;
        count_failure(runtime);
        set_error(error, Error::invalid_argument);
        return true;
    }

    slot.slab_token = token;
    slot.span_token = span_token;
    slot.backing_base = slab_backed ? block
        : static_cast<std::byte*>(block) - span_token.offset;
    slot.mapping_base = slab_backed
        ? static_cast<void*>(static_cast<std::byte*>(block) - token.block_offset)
        : slot.backing_base;
    slot.mapping_size = slab_backed ? SlabPool::kSlabBytes : SpanPool::kArenaBytes;
    slot.slab_backed = slab_backed;
    slot.span_backed = span_backed;
    slot.user_pointer = reinterpret_cast<void*>(payload_address);
    slot.requested_size = size;
    slot.alignment = alignment;
    slot.payload_offset = payload_offset;
    slot.accessible_offset = 0;
    slot.accessible_size = capacity;
    slot.redzone_size = 0;
    slot.guarded = false;
    slot.leased = true;
    slot.fast_backed = true;

    meta::AllocationRecord record{};
    record.user_pointer = slot.user_pointer;
    record.mapping_base = slot.mapping_base;
    record.mapping_size = slot.mapping_size;
    record.requested_size = size;
    record.alignment = alignment;
    record.owner_index = owner_index;
    record.lifecycle = meta::LifecycleState::allocated;
    meta::AllocationRecord committed_record{};
    if (!meta::global_metadata_store().insert(record, &committed_record)) {
        if (slab_backed) static_cast<void>(shard.slabs.release(token));
        else static_cast<void>(shard.spans.release(span_token));
        return_slot(runtime, owner_index);
        count_failure(runtime);
        set_error(error, Error::out_of_memory);
        return true;
    }
    slot.metadata_generation = committed_record.generation;
    record = committed_record;
    // The slot and metadata are committed, and no caller can see the pointer
    // until this function returns. Keep payload clearing out of the shard's
    // critical section so large zero-initialized requests do not block other
    // allocations and releases owned by the same shard.
    shard_lock.unlock();
    if (zero_initialize) std::memset(slot.user_pointer, 0, size);
    live_reservation.committed = true;
    emit(runtime, trace::EventType::ALLOC, trace::EventSeverity::info,
         trace::EventConfidence::confirmed, trace::EventAction::record,
         record.generation, size, alignment);
    *result = slot.user_pointer;
    return true;
}

bool try_deallocate_fast(AllocatorState& runtime,
                         void* const pointer,
                         Error* const error,
                         bool* const handled) noexcept {
    if (handled != nullptr) *handled = false;
    if (pointer == nullptr || !runtime.initialized || !runtime.config.has_value() ||
        runtime.config->profile != policy::Profile::performance) return false;
    auto& metadata = meta::global_metadata_store();
    meta::AllocationRecord record{};
    if (!metadata.find(pointer, &record) || record.owner_index >= kFastSlotCount) return false;
    const std::size_t shard_index = record.owner_index / kFastSlotsPerShard;
    auto& shard = runtime.fast_shards[shard_index];
    std::lock_guard<std::mutex> shard_lock(shard.mutex);
    auto& slot = runtime.slots[record.owner_index];
    if (!slot.fast_backed) return false;
    if (record.lifecycle != meta::LifecycleState::allocated) {
        if (handled != nullptr) *handled = true;
        emit(runtime, trace::EventType::DOUBLE_FREE,
             trace::EventSeverity::critical, trace::EventConfidence::confirmed,
             trace::EventAction::terminate, record.generation);
        set_error(error, Error::double_free);
        return false;
    }
    if (!slot.leased) return false;
    if (slot.metadata_generation != record.generation) {
        if (handled != nullptr) *handled = true;
        emit(runtime, trace::EventType::DOUBLE_FREE,
             trace::EventSeverity::critical, trace::EventConfidence::confirmed,
             trace::EventAction::terminate, record.generation);
        set_error(error, Error::double_free);
        return false;
    }
    if (slot.user_pointer != pointer) {
        meta::AllocationRecord current_record{};
        const bool current_record_found = metadata.find(pointer, &current_record);
        if (current_record_found &&
            (current_record.lifecycle != meta::LifecycleState::allocated ||
             current_record.generation != record.generation)) {
            if (handled != nullptr) *handled = true;
            emit(runtime, trace::EventType::DOUBLE_FREE,
                 trace::EventSeverity::critical, trace::EventConfidence::confirmed,
                 trace::EventAction::terminate, record.generation);
            set_error(error, Error::double_free);
            return false;
        }
        if (handled != nullptr) *handled = true;
        emit(runtime, trace::EventType::METADATA_CORRUPTION,
             trace::EventSeverity::critical, trace::EventConfidence::confirmed,
             trace::EventAction::terminate, record.generation);
        set_error(error, Error::metadata_corruption);
        return false;
    }
    if (slot.mapping_base != record.mapping_base || slot.mapping_size != record.mapping_size) {
        if (handled != nullptr) *handled = true;
        emit(runtime, trace::EventType::METADATA_CORRUPTION,
             trace::EventSeverity::critical, trace::EventConfidence::confirmed,
             trace::EventAction::terminate, record.generation);
        set_error(error, Error::metadata_corruption);
        return false;
    }
    if (handled != nullptr) *handled = true;
    if (!release_live_bytes(runtime, record.requested_size)) {
        emit(runtime, trace::EventType::METADATA_CORRUPTION,
             trace::EventSeverity::critical, trace::EventConfidence::confirmed,
             trace::EventAction::terminate, record.generation);
        set_error(error, Error::metadata_corruption);
        return false;
    }
    const auto cache_lane = runtime.config.has_value() && runtime.config->thread_cache &&
        slot.slab_backed && slot.slab_token.capacity <= kThreadCacheMaximumBlockBytes &&
        current_thread_cache_lane() % kFastShardCount == shard_index
        ? current_thread_cache_lane() : kThreadCacheLaneCount;
    if (!release_slot(runtime, record.owner_index, pointer,
                      platform::FaultRegionKind::none, true, cache_lane, &record)) {
        emit(runtime, trace::EventType::METADATA_CORRUPTION,
             trace::EventSeverity::critical, trace::EventConfidence::confirmed,
             trace::EventAction::terminate, record.generation);
        set_error(error, Error::resource_failure);
        return false;
    }
    emit(runtime, trace::EventType::FREE, trace::EventSeverity::info,
         trace::EventConfidence::confirmed, trace::EventAction::record,
         record.generation, record.requested_size);
    set_error(error, Error::none);
    return true;
}

void* allocate_locked(AllocatorState& runtime,
                      const std::size_t size,
                      std::size_t alignment,
                      const bool zero_initialize,
                      Error* const error) noexcept {
    set_error(error, Error::none);
    g_last_allocation_failure_site = benchmark_internal::AllocationFailureSite::none;
    g_last_metadata_failure_diagnostics = {};
    if (!runtime.initialized || !runtime.config.has_value()) {
        set_error(error, Error::not_initialized);
        return nullptr;
    }
    if (size == 0 || !is_power_of_two(alignment)) {
        set_error(error, Error::invalid_argument);
        return nullptr;
    }
    alignment = std::max(alignment, alignof(std::max_align_t));

    const bool balanced_sharded = runtime.config->profile == policy::Profile::balanced;
    const std::size_t shard_index = balanced_sharded ? balanced_shard_for_thread() : 0;
    auto& shard = runtime.fast_shards[shard_index];
    std::unique_lock<std::mutex> shard_lock;
    if (balanced_sharded) shard_lock = std::unique_lock<std::mutex>(shard.mutex);
    const bool no_free_slots = balanced_sharded
        ? shard.free_slot_count == 0 : runtime.free_slot_count == 0;
    if (no_free_slots) {
        g_last_allocation_failure_site = benchmark_internal::AllocationFailureSite::owner_slots;
        count_failure(runtime);
        set_error(error, Error::out_of_memory);
        return nullptr;
    }
    const auto max_tracked = runtime.config->max_tracked_bytes;
    if (!reserve_live_bytes(runtime, size, static_cast<std::size_t>(max_tracked))) {
        count_failure(runtime);
        emit(runtime, trace::EventType::LIMIT_EXCEEDED,
             trace::EventSeverity::error, trace::EventConfidence::confirmed,
             trace::EventAction::record, 0, size, max_tracked);
        set_error(error, Error::limit_exceeded);
        return nullptr;
    }
    LiveByteReservation live_reservation{runtime, size};
    auto& metadata = meta::global_metadata_store();

    const auto capabilities = platform::memory_capabilities();
    if (capabilities.page_size == 0) {
        count_failure(runtime);
        set_error(error, Error::resource_failure);
        return nullptr;
    }
    const std::size_t redzone_size = runtime.config->redzones ? kRedzoneBytes : 0;
    std::size_t redzone_pair = 0;
    std::size_t required_bytes = 0;
    if (!core::checked_multiply(redzone_size, 2, &redzone_pair) ||
        !core::checked_add(size, alignment - 1, &required_bytes) ||
        !core::checked_add(required_bytes, redzone_pair, &required_bytes)) {
        count_failure(runtime);
        set_error(error, Error::invalid_argument);
        return nullptr;
    }

    bool guarded = false;
    switch (runtime.config->guard_pages) {
    case policy::GuardPageMode::off:
        break;
    case policy::GuardPageMode::sampled:
        guarded = runtime.guard_sequence.fetch_add(1, std::memory_order_relaxed) % 16 == 0;
        break;
    case policy::GuardPageMode::increased:
        guarded = runtime.guard_sequence.fetch_add(1, std::memory_order_relaxed) % 4 == 0;
        break;
    case policy::GuardPageMode::all:
        guarded = true;
        break;
    }
    if (runtime.config->guard_pages == policy::GuardPageMode::off ||
        runtime.config->guard_pages == policy::GuardPageMode::all) {
        runtime.guard_sequence.fetch_add(1, std::memory_order_relaxed);
    }

    const std::size_t owner_index = balanced_sharded
        ? shard.free_slots[--shard.free_slot_count]
        : runtime.free_slots[--runtime.free_slot_count];
    auto return_uncommitted_slot = [&]() noexcept {
        if (balanced_sharded) shard.free_slots[shard.free_slot_count++] = owner_index;
        else runtime.free_slots[runtime.free_slot_count++] = owner_index;
    };
    auto release_slab_token = [&](const AllocationToken& token) noexcept {
        return balanced_sharded ? shard.slabs.release(token) : runtime.slabs.release(token);
    };
    auto release_span_token = [&](const SpanToken& token) noexcept {
        return balanced_sharded ? shard.spans.release(token) : runtime.spans.release(token);
    };
    auto allocate_slab_token = [&](const std::size_t required, AllocationToken* token) noexcept {
        return balanced_sharded ? shard.slabs.allocate(required, token)
                                : runtime.slabs.allocate(required, token);
    };
    auto allocate_span_token = [&](const std::size_t required, SpanToken* token) noexcept {
        return balanced_sharded ? shard.spans.allocate(required, token)
                                : runtime.spans.allocate(required, token);
    };
    auto& slot = runtime.slots[owner_index];
    bool slab_backed = false;
    bool span_backed = false;
    AllocationToken slab_token{};
    SpanToken span_token{};
    void* backing_base = nullptr;
    void* mapping_base = nullptr;
    std::size_t mapping_size = 0;
    std::size_t accessible_offset = 0;
    std::size_t accessible_bytes = 0;
    std::unique_lock<std::mutex> balanced_mapping_metadata_lock(
        runtime.balanced_mapping_metadata_mutex, std::defer_lock);
    if (!guarded && alignment <= 64 && required_bytes <= SlabPool::kClassStrides.back()) {
        if (void* const block = allocate_slab_token(required_bytes, &slab_token);
            block != nullptr) {
            slab_backed = true;
            backing_base = block;
            mapping_base = static_cast<std::byte*>(block) - slab_token.block_offset;
            mapping_size = SlabPool::kSlabBytes;
            accessible_bytes = slab_token.capacity;
        }
    }

    if (!guarded && !slab_backed && alignment <= 4096 &&
        required_bytes > SlabPool::kClassStrides.back() &&
        required_bytes <= 64 * 1024) {
        if (void* const span = allocate_span_token(required_bytes, &span_token);
            span != nullptr) {
            span_backed = true;
            backing_base = span;
            mapping_base = static_cast<std::byte*>(span) - span_token.offset;
            mapping_size = SpanPool::kArenaBytes;
            accessible_bytes = span_token.reserved_length;
        }
    }

    if (!slab_backed && !span_backed) {
        if (!round_up_to_page(required_bytes, capabilities.page_size, &accessible_bytes)) {
            return_uncommitted_slot();
            count_failure(runtime);
            set_error(error, Error::invalid_argument);
            return nullptr;
        }
        std::size_t guard_bytes = 0;
        std::size_t reserved_bytes = accessible_bytes;
        accessible_offset = guarded ? capabilities.page_size : 0;
        if (guarded &&
            (!core::checked_multiply(capabilities.page_size, 2, &guard_bytes) ||
             !core::checked_add(accessible_bytes, guard_bytes, &reserved_bytes))) {
            return_uncommitted_slot();
            count_failure(runtime);
            set_error(error, Error::invalid_argument);
            return nullptr;
        }
        if (balanced_sharded) balanced_mapping_metadata_lock.lock();
        if (!platform::reserve(reserved_bytes, &slot.region)) {
            g_last_allocation_failure_site = benchmark_internal::AllocationFailureSite::virtual_reserve;
            return_uncommitted_slot();
            count_failure(runtime);
            set_error(error, Error::out_of_memory);
            return nullptr;
        }
        if (!platform::commit(slot.region, accessible_offset, accessible_bytes)) {
            if (platform::release(&slot.region)) {
                return_uncommitted_slot();
            } else {
                slot.leased = true;
            }
            count_failure(runtime);
            set_error(error, Error::resource_failure);
            return nullptr;
        }
        backing_base = slot.region.data();
        mapping_base = slot.region.data();
        mapping_size = slot.region.size();
    }

    const auto base_address = reinterpret_cast<std::uintptr_t>(backing_base);
    std::size_t first_payload_address = 0;
    std::size_t aligned_candidate = 0;
    std::size_t absolute_payload_address = 0;
    std::size_t payload_offset = 0;
    std::size_t accessible_end = 0;
    std::size_t payload_end = 0;
    if (!core::checked_add(static_cast<std::size_t>(base_address), accessible_offset,
                           &first_payload_address) ||
        !core::checked_add(first_payload_address, redzone_size, &first_payload_address) ||
        !core::checked_add(first_payload_address, alignment - 1, &aligned_candidate)) {
        if (slab_backed) static_cast<void>(release_slab_token(slab_token));
        else if (span_backed) static_cast<void>(release_span_token(span_token));
        else static_cast<void>(platform::release(&slot.region));
        return_uncommitted_slot();
        count_failure(runtime);
        set_error(error, Error::invalid_argument);
        return nullptr;
    }
    absolute_payload_address = aligned_candidate & ~(alignment - 1);
    if (absolute_payload_address < base_address) {
        if (slab_backed) static_cast<void>(release_slab_token(slab_token));
        else if (span_backed) static_cast<void>(release_span_token(span_token));
        else static_cast<void>(platform::release(&slot.region));
        return_uncommitted_slot();
        count_failure(runtime);
        set_error(error, Error::invalid_argument);
        return nullptr;
    }
    payload_offset = absolute_payload_address - base_address;
    if (!core::checked_add(accessible_offset, accessible_bytes, &accessible_end) ||
        !core::checked_add(payload_offset, size, &payload_end) ||
        payload_offset < accessible_offset + redzone_size || payload_end > accessible_end ||
        redzone_size > accessible_end - payload_end) {
        if (slab_backed) static_cast<void>(release_slab_token(slab_token));
        else if (span_backed) static_cast<void>(release_span_token(span_token));
        else static_cast<void>(platform::release(&slot.region));
        return_uncommitted_slot();
        count_failure(runtime);
        set_error(error, Error::invalid_argument);
        return nullptr;
    }

    slot.user_pointer = reinterpret_cast<void*>(absolute_payload_address);
    slot.slab_token = slab_token;
    slot.span_token = span_token;
    slot.backing_base = backing_base;
    slot.mapping_base = mapping_base;
    slot.mapping_size = mapping_size;
    slot.slab_backed = slab_backed;
    slot.span_backed = span_backed;
    slot.requested_size = size;
    slot.alignment = alignment;
    slot.payload_offset = payload_offset;
    slot.accessible_offset = accessible_offset;
    slot.accessible_size = accessible_bytes;
    slot.redzone_size = redzone_size;
    slot.guarded = guarded;
    slot.leased = true;
    slot.fast_backed = balanced_sharded;

    meta::AllocationRecord record{};
    record.user_pointer = slot.user_pointer;
    record.mapping_base = slot.mapping_base;
    record.mapping_size = slot.mapping_size;
    record.requested_size = size;
    record.alignment = alignment;
    record.owner_index = owner_index;
    record.lifecycle = meta::LifecycleState::allocated;
    meta::AllocationRecord committed_record{};
    if (!metadata.insert(record, &committed_record)) {
        g_last_allocation_failure_site = benchmark_internal::AllocationFailureSite::metadata_insert;
        const auto metadata_failure = metadata.last_insert_failure_diagnostics();
        g_last_metadata_failure_diagnostics = {
            metadata_failure.active_allocation_count,
            metadata_failure.reusable_record_count,
            metadata_failure.free_node_count,
            metadata_failure.failure_reason};
        const bool released = slot.slab_backed
            ? release_slab_token(slot.slab_token)
            : slot.span_backed ? release_span_token(slot.span_token)
            : platform::release(&slot.region);
        if (released) {
            return_slot(runtime, owner_index);
        } else {
            slot.leased = true;
        }
        count_failure(runtime);
        set_error(error, Error::out_of_memory);
        return nullptr;
    }
    slot.metadata_generation = committed_record.generation;
    record = committed_record;
    if (balanced_mapping_metadata_lock.owns_lock()) balanced_mapping_metadata_lock.unlock();

    // The record is visible to observers only after this owner shard is
    // released. Balance zeroing with transaction publication so a concurrent
    // free/realloc can never reclaim the slot while its payload is cleared.
    if (zero_initialize) std::memset(slot.user_pointer, 0, size);

    if (slot.guarded && !publish_slot_fault_region(owner_index, slot,
                                                   platform::FaultRegionKind::guarded)) {
        emit(runtime, trace::EventType::PROTECTION_DEGRADED,
             trace::EventSeverity::warning, trace::EventConfidence::confirmed,
             trace::EventAction::record, record.generation);
    }

    set_redzones(slot);
    live_reservation.committed = true;
    emit(runtime, trace::EventType::ALLOC,
         trace::EventSeverity::info, trace::EventConfidence::confirmed,
         trace::EventAction::record, record.generation, size, alignment);
    return slot.user_pointer;
}

bool deallocate_locked(AllocatorState& runtime,
                       void* const pointer,
                       Error* const error) noexcept {
    set_error(error, Error::none);
    if (pointer == nullptr) {
        return true;
    }
    if (!runtime.initialized || !runtime.config.has_value()) {
        set_error(error, Error::not_initialized);
        return false;
    }

    bool fast_handled = false;
    const bool fast_success = try_deallocate_fast(runtime, pointer, error, &fast_handled);
    if (fast_handled) return fast_success;

    auto& metadata = meta::global_metadata_store();
    meta::AllocationRecord record{};
    if (!metadata.find(pointer, &record)) {
        emit(runtime, trace::EventType::INVALID_FREE,
             trace::EventSeverity::critical, trace::EventConfidence::confirmed,
             trace::EventAction::terminate);
        set_error(error, Error::invalid_pointer);
        return false;
    }
    if (record.lifecycle != meta::LifecycleState::allocated) {
        emit(runtime, trace::EventType::DOUBLE_FREE,
             trace::EventSeverity::critical, trace::EventConfidence::confirmed,
             trace::EventAction::terminate, record.generation);
        set_error(error, Error::double_free);
        return false;
    }
    if (record.owner_index >= runtime.slots.size()) {
        emit(runtime, trace::EventType::METADATA_CORRUPTION,
             trace::EventSeverity::critical, trace::EventConfidence::confirmed,
             trace::EventAction::terminate, record.generation);
        set_error(error, Error::metadata_corruption);
        return false;
    }
    auto& slot = runtime.slots[record.owner_index];
    if (!slot.leased || slot.user_pointer != pointer ||
        slot.mapping_base != record.mapping_base ||
        slot.mapping_size != record.mapping_size) {
        emit(runtime, trace::EventType::METADATA_CORRUPTION,
             trace::EventSeverity::critical, trace::EventConfidence::confirmed,
             trace::EventAction::terminate, record.generation);
        set_error(error, Error::metadata_corruption);
        return false;
    }
    if (!check_redzones(slot)) {
        emit(runtime, trace::EventType::MEMORY_FAULT,
             trace::EventSeverity::critical, trace::EventConfidence::confirmed,
             trace::EventAction::terminate, record.generation, record.requested_size);
        set_error(error, Error::redzone_corruption);
        return false;
    }

    const std::size_t retained_bytes = slot.slab_backed
        ? slot.slab_token.capacity : slot.span_backed ? slot.span_token.reserved_length
        : slot.region.size();
    const bool can_quarantine = runtime.config->quarantine &&
        runtime.config->quarantine_max_bytes != 0 &&
        retained_bytes <= runtime.config->quarantine_max_bytes;
    std::unique_lock<std::mutex> quarantine_maintenance_lock(
        runtime.quarantine_maintenance_mutex, std::defer_lock);
    if (can_quarantine) {
        quarantine_maintenance_lock.lock();
        const std::size_t max_bytes = static_cast<std::size_t>(
            runtime.config->quarantine_max_bytes);
        auto exceeds_quarantine_limit = [&runtime, max_bytes, retained_bytes]() noexcept {
            std::lock_guard<std::mutex> queue_lock(runtime.quarantine_mutex);
            return runtime.quarantine_count == runtime.quarantine.size() ||
                runtime.quarantine_bytes > max_bytes - retained_bytes;
        };
        while (exceeds_quarantine_limit()) {
            if (!evict_oldest(runtime, true)) {
                emit(runtime, trace::EventType::PROTECTION_DEGRADED,
                     trace::EventSeverity::warning, trace::EventConfidence::confirmed,
                     trace::EventAction::record, record.generation, retained_bytes);
                set_error(error, Error::resource_failure);
                return false;
            }
        }
    }

    if (record.requested_size > runtime.active_live_bytes.load(std::memory_order_relaxed)) {
        emit(runtime, trace::EventType::METADATA_CORRUPTION,
             trace::EventSeverity::critical, trace::EventConfidence::confirmed,
             trace::EventAction::terminate, record.generation);
        set_error(error, Error::metadata_corruption);
        return false;
    }
    if (runtime.config->secure_clear) {
        secure_clear(pointer, record.requested_size);
    }
    if (!metadata.mark_released(pointer, record.generation, record.owner_index)) {
        emit(runtime, trace::EventType::METADATA_CORRUPTION,
             trace::EventSeverity::critical, trace::EventConfidence::confirmed,
             trace::EventAction::terminate, record.generation);
        set_error(error, Error::metadata_corruption);
        return false;
    }
    if (!release_live_bytes(runtime, record.requested_size)) {
        emit(runtime, trace::EventType::METADATA_CORRUPTION,
             trace::EventSeverity::critical, trace::EventConfidence::confirmed,
             trace::EventAction::terminate, record.generation);
        set_error(error, Error::metadata_corruption);
        return false;
    }

    if (can_quarantine && !slot.slab_backed && !slot.span_backed) {
        if (!platform::protect(slot.region, slot.accessible_offset, slot.accessible_size,
                               platform::PageAccess::no_access)) {
            emit(runtime, trace::EventType::PROTECTION_DEGRADED,
                 trace::EventSeverity::warning, trace::EventConfidence::confirmed,
                 trace::EventAction::record, record.generation);
        } else if (!metadata.mark_quarantined(pointer, record.generation,
                                               record.owner_index)) {
            static_cast<void>(platform::protect(slot.region, slot.accessible_offset,
                                                slot.accessible_size,
                                                platform::PageAccess::read_write));
            emit(runtime, trace::EventType::METADATA_CORRUPTION,
                 trace::EventSeverity::critical, trace::EventConfidence::confirmed,
                 trace::EventAction::terminate, record.generation);
            set_error(error, Error::metadata_corruption);
            return false;
        } else {
            if (!publish_slot_fault_region(record.owner_index, slot,
                                           platform::FaultRegionKind::quarantined)) {
                emit(runtime, trace::EventType::PROTECTION_DEGRADED,
                     trace::EventSeverity::warning, trace::EventConfidence::confirmed,
                     trace::EventAction::record, record.generation);
            }
            {
                std::lock_guard<std::mutex> queue_lock(runtime.quarantine_mutex);
                const std::size_t tail = (runtime.quarantine_start + runtime.quarantine_count) %
                    runtime.quarantine.size();
                runtime.quarantine[tail] = QuarantineEntry{record.owner_index, retained_bytes,
                                                           record.generation};
                ++runtime.quarantine_count;
                runtime.quarantine_bytes += retained_bytes;
            }
            emit(runtime, trace::EventType::FREE,
                 trace::EventSeverity::info, trace::EventConfidence::confirmed,
                 trace::EventAction::record, record.generation, record.requested_size);
            return true;
        }
    } else if (can_quarantine) {
        if (!metadata.mark_quarantined(pointer, record.generation, record.owner_index)) {
            emit(runtime, trace::EventType::METADATA_CORRUPTION,
                 trace::EventSeverity::critical, trace::EventConfidence::confirmed,
                 trace::EventAction::terminate, record.generation);
            set_error(error, Error::metadata_corruption);
            return false;
        }
        {
            std::lock_guard<std::mutex> queue_lock(runtime.quarantine_mutex);
            const std::size_t tail = (runtime.quarantine_start + runtime.quarantine_count) %
                runtime.quarantine.size();
            runtime.quarantine[tail] = QuarantineEntry{record.owner_index, retained_bytes,
                                                       record.generation};
            ++runtime.quarantine_count;
            runtime.quarantine_bytes += retained_bytes;
        }
        emit(runtime, trace::EventType::FREE,
             trace::EventSeverity::info, trace::EventConfidence::confirmed,
             trace::EventAction::record, record.generation, record.requested_size);
        return true;
    } else if (runtime.config->quarantine) {
        emit(runtime, trace::EventType::PROTECTION_DEGRADED,
             trace::EventSeverity::warning, trace::EventConfidence::confirmed,
             trace::EventAction::record, record.generation, retained_bytes);
    }

    const auto prior_fault_kind = slot.guarded
        ? platform::FaultRegionKind::guarded : platform::FaultRegionKind::none;
    if (!release_slot(runtime, record.owner_index, pointer, prior_fault_kind)) {
        emit(runtime, trace::EventType::METADATA_CORRUPTION,
             trace::EventSeverity::critical, trace::EventConfidence::confirmed,
             trace::EventAction::terminate, record.generation);
        set_error(error, Error::resource_failure);
        return false;
    }
    emit(runtime, trace::EventType::FREE,
         trace::EventSeverity::info, trace::EventConfidence::confirmed,
         trace::EventAction::record, record.generation, record.requested_size);
    return true;
}

bool deallocate_balanced(AllocatorState& runtime,
                         void* const pointer,
                         Error* const error) noexcept {
    set_error(error, Error::none);
    if (pointer == nullptr) return true;
    if (!runtime.initialized || !runtime.config.has_value() ||
        runtime.config->profile != policy::Profile::balanced) {
        set_error(error, Error::not_initialized);
        return false;
    }
    auto& metadata = meta::global_metadata_store();
    meta::AllocationRecord record{};
    if (!metadata.find(pointer, &record)) {
        emit(runtime, trace::EventType::INVALID_FREE, trace::EventSeverity::critical,
             trace::EventConfidence::confirmed, trace::EventAction::terminate);
        set_error(error, Error::invalid_pointer);
        return false;
    }
    if (record.lifecycle != meta::LifecycleState::allocated) {
        emit(runtime, trace::EventType::DOUBLE_FREE, trace::EventSeverity::critical,
             trace::EventConfidence::confirmed, trace::EventAction::terminate,
             record.generation);
        set_error(error, Error::double_free);
        return false;
    }
    if (record.owner_index >= runtime.slots.size()) {
        set_error(error, Error::metadata_corruption);
        return false;
    }
    const std::size_t shard_index = record.owner_index / kBalancedSlotsPerShard;
    auto& shard = runtime.fast_shards[shard_index];
    std::unique_lock<std::mutex> shard_lock(shard.mutex);
    auto& slot = runtime.slots[record.owner_index];
    meta::AllocationRecord current{};
    if (!metadata.find(pointer, &current)) {
        set_error(error, Error::metadata_corruption);
        return false;
    }
    if (current.generation != record.generation ||
        current.lifecycle != meta::LifecycleState::allocated) {
        if (current.lifecycle == meta::LifecycleState::released ||
            current.lifecycle == meta::LifecycleState::quarantined ||
            current.lifecycle == meta::LifecycleState::reusable) {
            emit(runtime, trace::EventType::DOUBLE_FREE, trace::EventSeverity::critical,
                 trace::EventConfidence::confirmed, trace::EventAction::terminate,
                 record.generation);
            set_error(error, Error::double_free);
        } else {
            set_error(error, Error::metadata_corruption);
        }
        return false;
    }
    if (!slot.leased || !slot.fast_backed || slot.user_pointer != pointer ||
        slot.mapping_base != record.mapping_base || slot.mapping_size != record.mapping_size ||
        slot.metadata_generation != record.generation) {
        emit(runtime, trace::EventType::METADATA_CORRUPTION, trace::EventSeverity::critical,
             trace::EventConfidence::confirmed, trace::EventAction::terminate,
             record.generation);
        set_error(error, Error::metadata_corruption);
        return false;
    }
    if (!check_redzones(slot)) {
        emit(runtime, trace::EventType::MEMORY_FAULT, trace::EventSeverity::critical,
             trace::EventConfidence::confirmed, trace::EventAction::terminate,
             record.generation, record.requested_size);
        set_error(error, Error::redzone_corruption);
        return false;
    }
    const std::size_t retained_bytes = slot.slab_backed ? slot.slab_token.capacity
        : slot.span_backed ? slot.span_token.reserved_length : slot.region.size();
    const bool can_quarantine = runtime.config->quarantine &&
        runtime.config->quarantine_max_bytes != 0 &&
        retained_bytes <= runtime.config->quarantine_max_bytes;
    if (record.requested_size > runtime.active_live_bytes.load(std::memory_order_relaxed)) {
        set_error(error, Error::metadata_corruption);
        return false;
    }
    if (runtime.config->secure_clear) secure_clear(pointer, record.requested_size);
    if (!metadata.mark_released(pointer, record.generation, record.owner_index) ||
        !release_live_bytes(runtime, record.requested_size)) {
        set_error(error, Error::metadata_corruption);
        return false;
    }

    shard_lock.unlock();
    std::unique_lock<std::mutex> maintenance_lock(runtime.quarantine_maintenance_mutex);
    shard_lock.lock();
    if (!slot.leased || !slot.fast_backed || slot.user_pointer != pointer ||
        slot.metadata_generation != record.generation) {
        set_error(error, Error::metadata_corruption);
        return false;
    }

    if (can_quarantine) {
        meta::AllocationRecord released{};
        if (!metadata.find(pointer, &released) ||
            released.generation != record.generation ||
            released.owner_index != record.owner_index ||
            released.lifecycle != meta::LifecycleState::released) {
            set_error(error, Error::metadata_corruption);
            return false;
        }
    }

    if (can_quarantine) {
        const std::size_t max_bytes = static_cast<std::size_t>(
            runtime.config->quarantine_max_bytes);
        for (;;) {
            bool over_limit = false;
            {
                std::lock_guard<std::mutex> queue_lock(runtime.quarantine_mutex);
                over_limit = runtime.quarantine_count == runtime.quarantine.size() ||
                    runtime.quarantine_bytes > max_bytes - retained_bytes;
            }
            if (!over_limit) break;
            shard_lock.unlock();
            const bool evicted = evict_oldest(runtime, true);
            shard_lock.lock();
            meta::AllocationRecord released{};
            if (!evicted || !slot.leased || slot.user_pointer != pointer ||
                slot.metadata_generation != record.generation ||
                !metadata.find(pointer, &released) ||
                released.generation != record.generation ||
                released.lifecycle != meta::LifecycleState::released) {
                set_error(error, Error::resource_failure);
                return false;
            }
        }
        if (!slot.slab_backed && !slot.span_backed &&
            !platform::protect(slot.region, slot.accessible_offset, slot.accessible_size,
                               platform::PageAccess::no_access)) {
            emit(runtime, trace::EventType::PROTECTION_DEGRADED, trace::EventSeverity::warning,
                 trace::EventConfidence::confirmed, trace::EventAction::record,
                 record.generation);
        }
        if (!metadata.mark_quarantined(pointer, record.generation, record.owner_index)) {
            set_error(error, Error::metadata_corruption);
            return false;
        }
        if (!slot.slab_backed && !slot.span_backed) {
            if (!publish_slot_fault_region(record.owner_index, slot,
                                           platform::FaultRegionKind::quarantined)) {
                emit(runtime, trace::EventType::PROTECTION_DEGRADED, trace::EventSeverity::warning,
                     trace::EventConfidence::confirmed, trace::EventAction::record,
                     record.generation);
            }
        }
        {
            std::lock_guard<std::mutex> queue_lock(runtime.quarantine_mutex);
            const std::size_t tail = (runtime.quarantine_start + runtime.quarantine_count) %
                runtime.quarantine.size();
            runtime.quarantine[tail] = QuarantineEntry{record.owner_index, retained_bytes,
                                                       record.generation};
            ++runtime.quarantine_count;
            runtime.quarantine_bytes += retained_bytes;
        }
        emit(runtime, trace::EventType::FREE, trace::EventSeverity::info,
             trace::EventConfidence::confirmed, trace::EventAction::record,
             record.generation, record.requested_size);
        return true;
    }

    if (runtime.config->quarantine) {
        emit(runtime, trace::EventType::PROTECTION_DEGRADED, trace::EventSeverity::warning,
             trace::EventConfidence::confirmed, trace::EventAction::record,
             record.generation, retained_bytes);
    }
    const auto prior_fault_kind = slot.guarded
        ? platform::FaultRegionKind::guarded : platform::FaultRegionKind::none;
    if (!release_slot(runtime, record.owner_index, pointer, prior_fault_kind, true)) {
        set_error(error, Error::resource_failure);
        return false;
    }
    emit(runtime, trace::EventType::FREE, trace::EventSeverity::info,
         trace::EventConfidence::confirmed, trace::EventAction::record,
         record.generation, record.requested_size);
    return true;
}

struct ValidationContext {
    AllocatorState* runtime;
    bool valid;
    Error error;
};

struct GuardCountContext {
    const AllocatorState* runtime;
    std::size_t count{0};
};

bool count_guarded_record(const meta::AllocationRecord& record, void* const context_ptr) noexcept {
    if (record.lifecycle != meta::LifecycleState::allocated) {
        return true;
    }
    auto& context = *static_cast<GuardCountContext*>(context_ptr);
    if (record.owner_index >= context.runtime->slots.size()) {
        return false;
    }
    const auto& slot = context.runtime->slots[record.owner_index];
    if (!slot.leased || slot.user_pointer != record.user_pointer) {
        return false;
    }
    if (slot.guarded && context.count != std::numeric_limits<std::size_t>::max()) {
        ++context.count;
    }
    return true;
}

bool validate_record(const meta::AllocationRecord& record, void* const context_ptr) noexcept {
    auto& context = *static_cast<ValidationContext*>(context_ptr);
    if (record.lifecycle != meta::LifecycleState::allocated) {
        return true;
    }
    if (record.owner_index >= context.runtime->slots.size()) {
        context.valid = false;
        context.error = Error::metadata_corruption;
        return false;
    }
    const auto& slot = context.runtime->slots[record.owner_index];
    if (!slot.leased || slot.user_pointer != record.user_pointer ||
        slot.mapping_base != record.mapping_base ||
        slot.mapping_size != record.mapping_size) {
        context.valid = false;
        context.error = Error::metadata_corruption;
        return false;
    }
    if (!check_redzones(slot)) {
        context.valid = false;
        context.error = Error::redzone_corruption;
        return false;
    }
    return true;
}

} // namespace

#ifdef MEMGUARD_ENABLE_TEST_HOOKS
bool testing::toggle_slot_mapping_size(void* const pointer) noexcept {
    auto& runtime = state();
    std::lock_guard<std::mutex> lock(runtime.mutex);
    if (!runtime.initialized || pointer == nullptr) return false;
    meta::AllocationRecord record{};
    if (!meta::global_metadata_store().find(pointer, &record) ||
        record.owner_index >= runtime.slots.size()) {
        return false;
    }
    auto& slot = runtime.slots[record.owner_index];
    if (!slot.leased || slot.user_pointer != pointer) return false;
    slot.mapping_size ^= std::size_t{1};
    return true;
}
#endif

bool initialize(const policy::RuntimeConfig& config, Error* const error) noexcept {
    // Linux backtrace() can load its unwind support on first use. Warm it before
    // taking the allocator lock so that initialization cannot re-enter emit().
    bool stack_trace_unavailable = false;
    if (config.stack_traces != policy::StackTraceMode::off) {
        std::array<std::uint64_t, platform::kMaximumStackTraceFrames> frames{};
        stack_trace_unavailable =
            platform::capture_stack_trace(frames.data(), frames.size()) == 0;
    }
    auto& runtime = state();
    std::unique_lock<std::shared_mutex> lifecycle_lock(runtime.lifecycle_mutex);
    std::lock_guard<std::mutex> lock(runtime.mutex);
    set_error(error, Error::none);
    if (runtime.initialized) {
        set_error(error, Error::already_initialized);
        return false;
    }
    policy::ConfigError config_error{};
    if (!policy::validate_config(config, &config_error)) {
        set_error(error, Error::invalid_argument);
        return false;
    }
    const auto capabilities = platform::memory_capabilities();
    if (capabilities.page_size == 0 || capabilities.allocation_granularity == 0 ||
        !capabilities.non_executable_pages) {
        emit(runtime, trace::EventType::PROTECTION_DEGRADED,
             trace::EventSeverity::critical, trace::EventConfidence::confirmed,
             trace::EventAction::terminate);
        set_error(error, Error::resource_failure);
        return false;
    }
    try {
        runtime.config.emplace(config);
    } catch (...) {
        set_error(error, Error::out_of_memory);
        return false;
    }
    runtime.free_slot_count = 0;
    for (auto& shard : runtime.fast_shards) shard.free_slot_count = 0;
    if (config.profile == policy::Profile::performance) {
        for (std::size_t shard_index = 0; shard_index < kFastShardCount; ++shard_index) {
            auto& shard = runtime.fast_shards[shard_index];
            for (std::size_t local = 0; local < kFastSlotsPerShard; ++local) {
                shard.free_slots[shard.free_slot_count++] =
                    shard_index * kFastSlotsPerShard + (kFastSlotsPerShard - local - 1);
            }
        }
        for (std::size_t index = kFastSlotCount; index < meta::kMaximumRecords; ++index) {
            runtime.free_slots[runtime.free_slot_count++] = meta::kMaximumRecords -
                (index - kFastSlotCount) - 1;
        }
    } else if (config.profile == policy::Profile::balanced) {
        for (std::size_t shard_index = 0; shard_index < kFastShardCount; ++shard_index) {
            auto& shard = runtime.fast_shards[shard_index];
            for (std::size_t local = 0; local < kBalancedSlotsPerShard; ++local) {
                shard.free_slots[shard.free_slot_count++] =
                    shard_index * kBalancedSlotsPerShard + (kBalancedSlotsPerShard - local - 1);
            }
        }
    } else {
        for (std::size_t index = 0; index < meta::kMaximumRecords; ++index) {
            runtime.free_slots[runtime.free_slot_count++] = meta::kMaximumRecords - index - 1;
        }
    }
    runtime.initialized = true;
    runtime.guard_sequence.store(0, std::memory_order_relaxed);
    runtime.active_live_bytes.store(0, std::memory_order_relaxed);
    runtime.peak_live_bytes.store(0, std::memory_order_relaxed);
    runtime.failed_allocations.store(0, std::memory_order_relaxed);
    runtime.quarantine_start = 0;
    runtime.quarantine_count = 0;
    runtime.quarantine_bytes = 0;
    if (stack_trace_unavailable) {
        emit(runtime, trace::EventType::PROTECTION_DEGRADED,
             trace::EventSeverity::warning, trace::EventConfidence::confirmed,
             trace::EventAction::record);
        if (config.strict) {
            runtime.initialized = false;
            runtime.config.reset();
            set_error(error, Error::resource_failure);
            return false;
        }
    }
    const bool thread_cache_unavailable = config.thread_cache &&
        (config.profile != policy::Profile::performance || config.secure_clear);
    if (thread_cache_unavailable) {
        emit(runtime, trace::EventType::PROTECTION_DEGRADED,
             trace::EventSeverity::warning, trace::EventConfidence::confirmed,
             trace::EventAction::record);
        if (config.strict) {
            runtime.initialized = false;
            runtime.config.reset();
            set_error(error, Error::resource_failure);
            return false;
        }
    }
#if defined(MEMGUARD_ENABLE_FAULT_NOTIFICATIONS)
    if (!platform::install_fault_notifications()) {
        emit(runtime, trace::EventType::PROTECTION_DEGRADED,
             trace::EventSeverity::warning, trace::EventConfidence::confirmed,
             trace::EventAction::record);
    }
#endif
    return true;
}

bool shutdown(Error* const error) noexcept {
    auto& runtime = state();
    std::unique_lock<std::shared_mutex> lifecycle_lock(runtime.lifecycle_mutex);
    std::lock_guard<std::mutex> maintenance_lock(runtime.quarantine_maintenance_mutex);
    std::lock_guard<std::mutex> lock(runtime.mutex);
    set_error(error, Error::none);
    if (!runtime.initialized) {
        set_error(error, Error::not_initialized);
        return false;
    }
    meta::MetadataStatistics current{};
    if (!meta::global_metadata_store().statistics(&current)) {
        set_error(error, Error::metadata_corruption);
        return false;
    }
    if (current.active_allocation_count != 0) {
        emit(runtime, trace::EventType::OUTSTANDING_ALLOCATION,
             trace::EventSeverity::warning, trace::EventConfidence::confirmed,
             trace::EventAction::record, 0, current.active_allocation_count,
             current.active_requested_bytes);
        set_error(error, Error::busy);
        return false;
    }
    if (!flush_quarantine_locked(runtime, true)) {
        set_error(error, Error::resource_failure);
        return false;
    }
    std::array<std::unique_lock<std::mutex>, kFastShardCount> fast_locks{};
    for (std::size_t index = 0; index < runtime.fast_shards.size(); ++index) {
        fast_locks[index] = std::unique_lock<std::mutex>(runtime.fast_shards[index].mutex);
    }
    if (!runtime.slabs.clear()) {
        set_error(error, Error::resource_failure);
        return false;
    }
    for (auto& shard : runtime.fast_shards) {
        for (auto& lane : shard.thread_cache) {
            while (lane.count != 0) {
                const auto& cached = lane.tokens[lane.count - 1];
                if (!shard.slabs.release(cached.token)) {
                    set_error(error, Error::resource_failure);
                    return false;
                }
                --lane.count;
            }
        }
        if (!shard.slabs.clear() || !shard.spans.clear()) {
            set_error(error, Error::resource_failure);
            return false;
        }
    }
    if (!runtime.spans.clear()) {
        set_error(error, Error::resource_failure);
        return false;
    }
#if defined(MEMGUARD_ENABLE_FAULT_NOTIFICATIONS)
    platform::uninstall_fault_notifications();
#endif
    runtime.config.reset();
    runtime.initialized = false;
    return true;
}

void* allocate(const std::size_t size,
               const std::size_t alignment,
               const bool zero_initialize,
               Error* const error) noexcept {
    auto& runtime = state();
    std::shared_lock<std::shared_mutex> lifecycle_lock(runtime.lifecycle_mutex);
    void* fast_result = nullptr;
    if (try_allocate_fast(runtime, size, alignment, zero_initialize,
                          &fast_result, error)) {
        return fast_result;
    }
    if (runtime.config.has_value() && runtime.config->profile == policy::Profile::balanced) {
        return allocate_locked(runtime, size, alignment, zero_initialize, error);
    }
    std::lock_guard<std::mutex> lock(runtime.mutex);
    return allocate_locked(runtime, size, alignment, zero_initialize, error);
}

bool deallocate(void* const pointer, Error* const error) noexcept {
    auto& runtime = state();
    std::shared_lock<std::shared_mutex> lifecycle_lock(runtime.lifecycle_mutex);
    if (runtime.config.has_value() && runtime.config->profile == policy::Profile::balanced) {
        return deallocate_balanced(runtime, pointer, error);
    }
    bool fast_handled = false;
    const bool fast_success = try_deallocate_fast(runtime, pointer, error, &fast_handled);
    if (fast_handled) return fast_success;
    std::lock_guard<std::mutex> lock(runtime.mutex);
    return deallocate_locked(runtime, pointer, error);
}

void* reallocate(void* const pointer,
                 const std::size_t new_size,
                 Error* const error) noexcept {
    if (pointer == nullptr) {
        return allocate(new_size, alignof(std::max_align_t), false, error);
    }
    auto& runtime = state();
    std::shared_lock<std::shared_mutex> lifecycle_lock(runtime.lifecycle_mutex);
    if (new_size > 0 && runtime.config.has_value() &&
        runtime.config->profile == policy::Profile::balanced) {
        std::unique_lock<std::mutex> lock(runtime.mutex);
        set_error(error, Error::none);
        meta::AllocationRecord record{};
        if (!meta::global_metadata_store().find(pointer, &record)) {
            set_error(error, Error::invalid_pointer);
            return nullptr;
        }
        if (record.lifecycle != meta::LifecycleState::allocated) {
            if (record.lifecycle == meta::LifecycleState::released ||
                record.lifecycle == meta::LifecycleState::quarantined ||
                record.lifecycle == meta::LifecycleState::reusable) {
                emit(runtime, trace::EventType::DOUBLE_FREE, trace::EventSeverity::critical,
                     trace::EventConfidence::confirmed, trace::EventAction::terminate,
                     record.generation);
                set_error(error, Error::double_free);
            } else {
                set_error(error, Error::invalid_pointer);
            }
            return nullptr;
        }
        if (record.owner_index >= runtime.slots.size()) {
            emit(runtime, trace::EventType::METADATA_CORRUPTION,
                 trace::EventSeverity::critical, trace::EventConfidence::confirmed,
                 trace::EventAction::terminate, record.generation);
            set_error(error, Error::metadata_corruption);
            return nullptr;
        }
        auto& old_slot = runtime.slots[record.owner_index];
        if (!old_slot.leased || old_slot.user_pointer != pointer ||
            old_slot.metadata_generation != record.generation ||
            old_slot.mapping_base != record.mapping_base ||
            old_slot.mapping_size != record.mapping_size) {
            emit(runtime, trace::EventType::METADATA_CORRUPTION,
                 trace::EventSeverity::critical, trace::EventConfidence::confirmed,
                 trace::EventAction::terminate, record.generation, record.requested_size);
            set_error(error, Error::metadata_corruption);
            return nullptr;
        }
        if (!check_redzones(old_slot)) {
            emit(runtime, trace::EventType::MEMORY_FAULT, trace::EventSeverity::critical,
                 trace::EventConfidence::confirmed, trace::EventAction::terminate,
                 record.generation, record.requested_size);
            set_error(error, Error::redzone_corruption);
            return nullptr;
        }
        const std::size_t old_size = record.requested_size;
        const std::size_t old_alignment = record.alignment;
        void* const replacement = allocate_locked(runtime, new_size, old_alignment, false, error);
        if (replacement == nullptr) return nullptr;
        std::memcpy(replacement, pointer, std::min(old_size, new_size));
        meta::AllocationRecord current{};
        if (!meta::global_metadata_store().find(pointer, &current) ||
            current.lifecycle != meta::LifecycleState::allocated ||
            current.generation != record.generation) {
            Error ignored{};
            static_cast<void>(deallocate_locked(runtime, replacement, &ignored));
            set_error(error, Error::double_free);
            return nullptr;
        }
        lock.unlock();
        if (!deallocate_balanced(runtime, pointer, error)) {
            Error ignored{};
            static_cast<void>(deallocate_balanced(runtime, replacement, &ignored));
            return nullptr;
        }
        set_error(error, Error::none);
        emit(runtime, trace::EventType::REALLOC, trace::EventSeverity::info,
             trace::EventConfidence::confirmed, trace::EventAction::record,
             record.generation, old_size, new_size);
        return replacement;
    }
    if (new_size == 0 && runtime.config.has_value() &&
        runtime.config->profile == policy::Profile::balanced) {
        if (!deallocate_balanced(runtime, pointer, error)) return nullptr;
        return nullptr;
    }
    std::lock_guard<std::mutex> lock(runtime.mutex);
    set_error(error, Error::none);
    if (new_size == 0) {
        if (!deallocate_locked(runtime, pointer, error)) {
            return nullptr;
        }
        return nullptr;
    }

    meta::AllocationRecord record{};
    if (!meta::global_metadata_store().find(pointer, &record)) {
        set_error(error, Error::invalid_pointer);
        return nullptr;
    }
    if (record.lifecycle != meta::LifecycleState::allocated) {
        if (record.lifecycle == meta::LifecycleState::released ||
            record.lifecycle == meta::LifecycleState::quarantined ||
            record.lifecycle == meta::LifecycleState::reusable) {
            emit(runtime, trace::EventType::DOUBLE_FREE,
                 trace::EventSeverity::critical, trace::EventConfidence::confirmed,
                 trace::EventAction::terminate, record.generation);
            set_error(error, Error::double_free);
        } else {
            set_error(error, Error::invalid_pointer);
        }
        return nullptr;
    }
    if (record.owner_index >= runtime.slots.size()) {
        emit(runtime, trace::EventType::METADATA_CORRUPTION,
             trace::EventSeverity::critical, trace::EventConfidence::confirmed,
             trace::EventAction::terminate, record.generation);
        set_error(error, Error::metadata_corruption);
        return nullptr;
    }
    const auto& old_slot = runtime.slots[record.owner_index];
    if (!old_slot.leased || old_slot.user_pointer != pointer ||
        old_slot.mapping_base != record.mapping_base ||
        old_slot.mapping_size != record.mapping_size) {
        emit(runtime, trace::EventType::METADATA_CORRUPTION,
             trace::EventSeverity::critical, trace::EventConfidence::confirmed,
             trace::EventAction::terminate, record.generation);
        set_error(error, Error::metadata_corruption);
        return nullptr;
    }
    if (!check_redzones(old_slot)) {
        emit(runtime, trace::EventType::MEMORY_FAULT,
             trace::EventSeverity::critical, trace::EventConfidence::confirmed,
             trace::EventAction::terminate, record.generation, record.requested_size);
        set_error(error, Error::redzone_corruption);
        return nullptr;
    }
    void* const replacement = allocate_locked(runtime, new_size, record.alignment, false, error);
    if (replacement == nullptr) {
        return nullptr;
    }
    std::memcpy(replacement, pointer, std::min(record.requested_size, new_size));
    if (!deallocate_locked(runtime, pointer, error)) {
        Error ignored{};
        static_cast<void>(deallocate_locked(runtime, replacement, &ignored));
        return nullptr;
    }
    set_error(error, Error::none);
    emit(runtime, trace::EventType::REALLOC,
         trace::EventSeverity::info, trace::EventConfidence::confirmed,
         trace::EventAction::record, record.generation, record.requested_size, new_size);
    return replacement;
}

bool validate_heap(Error* const error) noexcept {
    auto& runtime = state();
    std::shared_lock<std::shared_mutex> lifecycle_lock(runtime.lifecycle_mutex);
    std::lock_guard<std::mutex> maintenance_lock(runtime.quarantine_maintenance_mutex);
    std::lock_guard<std::mutex> lock(runtime.mutex);
    set_error(error, Error::none);
    if (!runtime.initialized) {
        set_error(error, Error::not_initialized);
        return false;
    }
    std::array<std::unique_lock<std::mutex>, kFastShardCount> fast_locks{};
    for (std::size_t index = 0; index < runtime.fast_shards.size(); ++index) {
        fast_locks[index] = std::unique_lock<std::mutex>(runtime.fast_shards[index].mutex);
    }
    ValidationContext context{&runtime, true, Error::none};
    if (!meta::global_metadata_store().visit_records(validate_record, &context) ||
        !context.valid) {
        const auto event_type = context.error == Error::redzone_corruption
            ? trace::EventType::MEMORY_FAULT : trace::EventType::METADATA_CORRUPTION;
        emit(runtime, event_type,
             trace::EventSeverity::critical, trace::EventConfidence::confirmed,
             trace::EventAction::terminate);
        set_error(error, context.error == Error::none ? Error::metadata_corruption : context.error);
        return false;
    }
    return true;
}

bool get_statistics(Statistics* const result, Error* const error) noexcept {
    auto& runtime = state();
    std::shared_lock<std::shared_mutex> lifecycle_lock(runtime.lifecycle_mutex);
    std::lock_guard<std::mutex> maintenance_lock(runtime.quarantine_maintenance_mutex);
    std::lock_guard<std::mutex> lock(runtime.mutex);
    set_error(error, Error::none);
    if (result == nullptr) {
        set_error(error, Error::invalid_argument);
        return false;
    }
    std::array<std::unique_lock<std::mutex>, kFastShardCount> fast_locks{};
    for (std::size_t index = 0; index < runtime.fast_shards.size(); ++index) {
        fast_locks[index] = std::unique_lock<std::mutex>(runtime.fast_shards[index].mutex);
    }
    meta::MetadataStatistics metadata{};
    if (!meta::global_metadata_store().statistics(&metadata)) {
        set_error(error, Error::metadata_corruption);
        return false;
    }
    if (metadata.active_requested_bytes !=
        runtime.active_live_bytes.load(std::memory_order_relaxed)) {
        set_error(error, Error::metadata_corruption);
        return false;
    }
    std::size_t guarded_count = 0;
    GuardCountContext guard_context{&runtime, 0};
    if (!meta::global_metadata_store().visit_records(count_guarded_record, &guard_context)) {
        set_error(error, Error::metadata_corruption);
        return false;
    }
    guarded_count = guard_context.count;
    SpanPoolStatistics span_statistics{};
    if (!runtime.spans.statistics(&span_statistics) ||
        span_statistics.largest_free_range_bytes > span_statistics.free_bytes) {
        set_error(error, Error::metadata_corruption);
        return false;
    }
    std::size_t reserved_virtual_bytes = 0;
    std::size_t small_slab_count = runtime.slabs.slab_count();
    std::size_t span_leases = runtime.spans.active_count();
    std::size_t span_arena_count = runtime.spans.arena_count();
    for (const auto& shard : runtime.fast_shards) {
        if (!core::checked_add(small_slab_count, shard.slabs.slab_count(),
                               &small_slab_count)) {
            set_error(error, Error::metadata_corruption);
            return false;
        }
        SpanPoolStatistics shard_span_statistics{};
        if (!shard.spans.statistics(&shard_span_statistics) ||
            shard_span_statistics.largest_free_range_bytes > shard_span_statistics.free_bytes ||
            !core::checked_add(span_statistics.free_bytes, shard_span_statistics.free_bytes,
                               &span_statistics.free_bytes) ||
            !core::checked_add(span_leases, shard.spans.active_count(), &span_leases) ||
            !core::checked_add(span_arena_count, shard.spans.arena_count(), &span_arena_count)) {
            set_error(error, Error::metadata_corruption);
            return false;
        }
        span_statistics.largest_free_range_bytes = std::max(
            span_statistics.largest_free_range_bytes,
            shard_span_statistics.largest_free_range_bytes);
    }
    std::size_t slab_bytes = 0;
    if (!core::checked_multiply(small_slab_count, SlabPool::kSlabBytes, &slab_bytes)) {
        set_error(error, Error::metadata_corruption);
        return false;
    }
    std::size_t span_bytes = 0;
    if (!core::checked_multiply(span_arena_count, SpanPool::kArenaBytes, &span_bytes)) {
        set_error(error, Error::metadata_corruption);
        return false;
    }
    if (!core::checked_add(slab_bytes, span_bytes, &reserved_virtual_bytes)) {
        set_error(error, Error::metadata_corruption);
        return false;
    }
    for (const auto& slot : runtime.slots) {
        if (!slot.leased || slot.slab_backed || slot.span_backed) continue;
        if (!core::checked_add(reserved_virtual_bytes, slot.mapping_size,
                               &reserved_virtual_bytes)) {
            set_error(error, Error::metadata_corruption);
            return false;
        }
    }
    std::size_t quarantine_bytes = 0;
    {
        std::lock_guard<std::mutex> queue_lock(runtime.quarantine_mutex);
        quarantine_bytes = runtime.quarantine_bytes;
    }
    std::size_t accounted_payload_and_quarantine = 0;
    if (!core::checked_add(metadata.active_requested_bytes, quarantine_bytes,
                           &accounted_payload_and_quarantine) ||
        accounted_payload_and_quarantine > reserved_virtual_bytes) {
        set_error(error, Error::metadata_corruption);
        return false;
    }
    *result = Statistics{metadata.active_allocation_count,
                         metadata.active_requested_bytes,
                         runtime.peak_live_bytes.load(std::memory_order_relaxed),
                         runtime.failed_allocations.load(std::memory_order_relaxed),
                         quarantine_bytes,
                         guarded_count,
                         runtime.events.dropped_count(),
                         small_slab_count,
                         span_leases,
                         span_statistics.free_bytes,
                         span_statistics.largest_free_range_bytes,
                         span_statistics.free_bytes - span_statistics.largest_free_range_bytes,
                         reserved_virtual_bytes,
                         reserved_virtual_bytes - accounted_payload_and_quarantine};
    return true;
}

namespace benchmark_internal {

AllocationFailureSite last_allocation_failure_site() noexcept {
    return g_last_allocation_failure_site;
}

MetadataFailureDiagnostics last_metadata_failure_diagnostics() noexcept {
    return g_last_metadata_failure_diagnostics;
}

bool usable_payload_capacity(void* const pointer, std::size_t* const capacity) noexcept {
    if (pointer == nullptr || capacity == nullptr) return false;
    auto& runtime = state();
    std::shared_lock<std::shared_mutex> lifecycle_lock(runtime.lifecycle_mutex);
    std::lock_guard<std::mutex> maintenance_lock(runtime.quarantine_maintenance_mutex);
    std::lock_guard<std::mutex> lock(runtime.mutex);
    if (!runtime.initialized) return false;

    // Match get_statistics' lock order. This is deliberately a benchmark-only query;
    // the locking and metadata lookup stay outside timed allocation loops.
    std::array<std::unique_lock<std::mutex>, kFastShardCount> fast_locks{};
    for (std::size_t index = 0; index < runtime.fast_shards.size(); ++index) {
        fast_locks[index] = std::unique_lock<std::mutex>(runtime.fast_shards[index].mutex);
    }
    meta::AllocationRecord record{};
    if (!meta::global_metadata_store().find(pointer, &record) ||
        record.lifecycle != meta::LifecycleState::allocated ||
        record.owner_index >= runtime.slots.size()) return false;
    const auto& slot = runtime.slots[record.owner_index];
    if (!slot.leased || slot.user_pointer != pointer ||
        slot.requested_size != record.requested_size ||
        slot.accessible_offset > slot.mapping_size ||
        slot.accessible_size > slot.mapping_size - slot.accessible_offset ||
        slot.payload_offset < slot.accessible_offset ||
        slot.payload_offset - slot.accessible_offset > slot.accessible_size) return false;
    const auto accessible_end = slot.accessible_offset + slot.accessible_size;
    const auto payload_offset = slot.payload_offset;
    const auto remaining = accessible_end - payload_offset;
    if (slot.requested_size > remaining ||
        slot.redzone_size > remaining - slot.requested_size) return false;
    // Redzones start immediately after the requested payload, so protected allocations
    // cannot expose any additional usable bytes even if the mapping has spare space.
    const auto usable = slot.redzone_size == 0 ? remaining : slot.requested_size;
    *capacity = usable;
    return true;
}

} // namespace benchmark_internal

bool try_read_raw_event(trace::Event* const event) noexcept {
    return state().events.try_pop(event);
}

void resolve_event_module_bases(trace::Event& event) noexcept {
    // Resolve the consumer's copy. The Linux loader lock can be held by code
    // that calls the allocator.
    const auto frame_count = std::min<std::size_t>(event.stack_depth, event.stack_trace.size());
    for (std::size_t index = 0; index < frame_count; ++index) {
        event.stack_module_bases[index] = platform::module_base_for_address(event.stack_trace[index]);
    }
}

bool try_read_event(trace::Event* const event) noexcept {
    if (!try_read_raw_event(event)) return false;
    resolve_event_module_bases(*event);
    return true;
}

#ifdef MEMGUARD_ENABLE_TEST_HOOKS
namespace testing {
std::size_t quarantine_entry_count() noexcept {
    auto& runtime = state();
    std::lock_guard<std::mutex> lock(runtime.quarantine_mutex);
    return runtime.quarantine_count;
}

std::size_t cached_slab_token_count() noexcept {
    auto& runtime = state();
    std::shared_lock<std::shared_mutex> lifecycle_lock(runtime.lifecycle_mutex);
    std::array<std::unique_lock<std::mutex>, kFastShardCount> locks{};
    for (std::size_t index = 0; index < locks.size(); ++index) {
        locks[index] = std::unique_lock<std::mutex>(runtime.fast_shards[index].mutex);
    }
    std::size_t count = 0;
    for (const auto& shard : runtime.fast_shards) {
        for (const auto& lane : shard.thread_cache) count += lane.count;
    }
    return count;
}

std::size_t thread_cache_lane_index() noexcept {
    return current_thread_cache_lane();
}
} // namespace testing
#endif

void record_lost_events(const std::size_t count) noexcept {
    state().events.record_dropped(count);
}

} // namespace memguard::alloc
