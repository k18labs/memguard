#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>

namespace memguard::trace {

enum class EventType : std::uint8_t {
    ALLOC,
    FREE,
    REALLOC,
    INVALID_FREE,
    DOUBLE_FREE,
    MEMORY_FAULT,
    METADATA_CORRUPTION,
    OUTSTANDING_ALLOCATION,
    LIMIT_EXCEEDED,
    PROTECTION_DEGRADED,
    EVENT_LOSS,
};

enum class EventSeverity : std::uint8_t {
    info,
    warning,
    error,
    critical,
};

enum class EventConfidence : std::uint8_t {
    observed,
    suspected,
    confirmed,
};

enum class EventAction : std::uint8_t {
    none,
    record,
    continue_execution,
    terminate,
};

// Fixed-size, privacy-safe event data. The caller supplies timestamps and numeric context;
// this record never stores allocation contents, paths, environment values, or strings.
struct Event {
    EventType type{EventType::ALLOC};
    EventSeverity severity{EventSeverity::info};
    EventConfidence confidence{EventConfidence::observed};
    EventAction action{EventAction::none};
    std::uint64_t timestamp_ns{0};
    std::uint64_t allocation_id{0};
    std::uint64_t value0{0};
    std::uint64_t value1{0};
    std::uint8_t stack_depth{0};
    std::array<std::uint64_t, 8> stack_trace{};
    std::array<std::uint64_t, 8> stack_module_bases{};
};

static_assert(std::is_trivially_copyable_v<Event>);

// Bounded MPMC ring. Producers and consumers perform only lock-free atomic operations;
// push never allocates, locks, throws, or waits for capacity to become available.
class EventBuffer final {
public:
    static constexpr std::size_t kCapacity = 1024;

    EventBuffer() noexcept {
        for (std::size_t index = 0; index < kCapacity; ++index) {
            cells_[index].sequence.store(index, std::memory_order_relaxed);
        }
    }

    EventBuffer(const EventBuffer&) = delete;
    EventBuffer& operator=(const EventBuffer&) = delete;

    // Returns false when the buffer is full or event is null. A full-buffer rejection
    // increments dropped_count(); callers should surface that count as EVENT_LOSS.
    [[nodiscard]] bool try_push(const Event* const event) noexcept {
        if (event == nullptr) {
            return false;
        }

        std::size_t position = enqueue_position_.load(std::memory_order_relaxed);
        Cell* cell = nullptr;
        for (;;) {
            cell = &cells_[position & (kCapacity - 1)];
            const std::size_t sequence = cell->sequence.load(std::memory_order_acquire);
            const auto difference = static_cast<std::intptr_t>(sequence - position);
            if (difference == 0) {
                if (enqueue_position_.compare_exchange_weak(
                        position, position + 1, std::memory_order_relaxed,
                        std::memory_order_relaxed)) {
                    break;
                }
            } else if (difference < 0) {
                increment_dropped_count();
                return false;
            } else {
                position = enqueue_position_.load(std::memory_order_relaxed);
            }
        }

        cell->event = *event;
        cell->sequence.store(position + 1, std::memory_order_release);
        return true;
    }

    [[nodiscard]] bool try_pop(Event* const event) noexcept {
        if (event == nullptr) {
            return false;
        }

        std::size_t position = dequeue_position_.load(std::memory_order_relaxed);
        Cell* cell = nullptr;
        for (;;) {
            cell = &cells_[position & (kCapacity - 1)];
            const std::size_t sequence = cell->sequence.load(std::memory_order_acquire);
            const auto difference =
                static_cast<std::intptr_t>(sequence - (position + 1));
            if (difference == 0) {
                if (dequeue_position_.compare_exchange_weak(
                        position, position + 1, std::memory_order_relaxed,
                        std::memory_order_relaxed)) {
                    break;
                }
            } else if (difference < 0) {
                return false;
            } else {
                position = dequeue_position_.load(std::memory_order_relaxed);
            }
        }

        *event = cell->event;
        cell->sequence.store(position + kCapacity, std::memory_order_release);
        return true;
    }

    [[nodiscard]] std::size_t dropped_count() const noexcept {
        return dropped_count_.load(std::memory_order_relaxed);
    }

    void record_dropped(const std::size_t count) noexcept {
        std::size_t current = dropped_count_.load(std::memory_order_relaxed);
        for (;;) {
            const std::size_t remaining = std::numeric_limits<std::size_t>::max() - current;
            const std::size_t next = count > remaining
                ? std::numeric_limits<std::size_t>::max()
                : current + count;
            if (dropped_count_.compare_exchange_weak(current, next,
                                                     std::memory_order_relaxed,
                                                     std::memory_order_relaxed)) {
                return;
            }
        }
    }

private:
    struct Cell {
        std::atomic<std::size_t> sequence{0};
        Event event{};
    };

    static_assert((kCapacity & (kCapacity - 1)) == 0,
                  "event buffer capacity must be a power of two");
    static_assert(std::atomic<std::size_t>::is_always_lock_free,
                  "event buffer requires lock-free size_t atomics");

    void increment_dropped_count() noexcept {
        std::size_t current = dropped_count_.load(std::memory_order_relaxed);
        while (current != std::numeric_limits<std::size_t>::max() &&
               !dropped_count_.compare_exchange_weak(
                   current, current + 1, std::memory_order_relaxed,
                   std::memory_order_relaxed)) {
        }
    }

    std::array<Cell, kCapacity> cells_{};
    alignas(64) std::atomic<std::size_t> enqueue_position_{0};
    alignas(64) std::atomic<std::size_t> dequeue_position_{0};
    std::atomic<std::size_t> dropped_count_{0};
};

} // namespace memguard::trace
