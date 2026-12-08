#include "memguard/trace/event_buffer.hpp"

#include <array>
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

memguard::trace::Event event_for(std::uint64_t id) {
    return memguard::trace::Event{
        memguard::trace::EventType::ALLOC,
        memguard::trace::EventSeverity::info,
        memguard::trace::EventConfidence::observed,
        memguard::trace::EventAction::record,
        id + 100,
        id,
        id * 2,
        id * 3,
    };
}

void test_fifo_order() {
    memguard::trace::EventBuffer buffer;
    for (std::uint64_t id = 0; id < 10; ++id) {
        const auto event = event_for(id);
        expect(buffer.try_push(&event), "event is accepted");
    }

    for (std::uint64_t id = 0; id < 10; ++id) {
        memguard::trace::Event event{};
        expect(buffer.try_pop(&event), "queued event can be drained");
        expect(event.allocation_id == id && event.timestamp_ns == id + 100,
               "events are returned in FIFO order with their fields intact");
    }
    memguard::trace::Event event{};
    expect(!buffer.try_pop(&event), "empty buffer reports no event");
    expect(buffer.dropped_count() == 0, "successful FIFO use records no loss");
}

void test_full_buffer_loss_and_reuse() {
    memguard::trace::EventBuffer buffer;
    for (std::size_t index = 0; index < memguard::trace::EventBuffer::kCapacity; ++index) {
        const auto event = event_for(index);
        expect(buffer.try_push(&event), "buffer accepts events to its full capacity");
    }

    auto overflow = event_for(99'999);
    expect(!buffer.try_push(&overflow), "full buffer rejects additional events");
    expect(!buffer.try_push(&overflow), "each rejected event is counted");
    expect(buffer.dropped_count() == 2, "dropped event count is visible");

    for (std::size_t index = 0; index < memguard::trace::EventBuffer::kCapacity; ++index) {
        memguard::trace::Event event{};
        expect(buffer.try_pop(&event), "full buffer can be drained");
        expect(event.allocation_id == index, "draining preserves FIFO order");
    }

    const auto reused = event_for(1234);
    expect(buffer.try_push(&reused), "drained capacity is reusable");
    memguard::trace::Event event{};
    expect(buffer.try_pop(&event) && event.allocation_id == 1234,
           "reused slot returns the new event");
    expect(buffer.dropped_count() == 2, "draining does not erase loss history");
    expect(!buffer.try_push(nullptr), "push rejects null input");
    expect(!buffer.try_pop(nullptr), "pop rejects null output");
}

void test_explicit_report_loss_is_saturating() {
    memguard::trace::EventBuffer buffer;
    buffer.record_dropped(7);
    expect(buffer.dropped_count() == 7, "externally drained report events are counted as loss");
    buffer.record_dropped(std::numeric_limits<std::size_t>::max());
    expect(buffer.dropped_count() == std::numeric_limits<std::size_t>::max(),
           "explicit dropped count saturates rather than wrapping");
}

void test_concurrent_producers_and_consumer() {
    constexpr std::size_t producer_count = 8;
    constexpr std::size_t events_per_producer = 64;
    constexpr std::size_t total_events = producer_count * events_per_producer;
    memguard::trace::EventBuffer buffer;
    std::atomic<bool> producer_threads_joined{false};
    std::atomic<std::size_t> consumed{0};
    std::atomic<std::uint64_t> sum{0};
    std::vector<std::thread> producers;
    std::array<bool, total_events> seen{};

    std::thread consumer([&] {
        for (;;) {
            memguard::trace::Event event{};
            if (buffer.try_pop(&event)) {
                if (event.allocation_id < total_events) {
                    seen[event.allocation_id] = true;
                }
                sum.fetch_add(event.allocation_id, std::memory_order_relaxed);
                consumed.fetch_add(1, std::memory_order_release);
            } else if (producer_threads_joined.load(std::memory_order_acquire)) {
                break;
            } else {
                std::this_thread::yield();
            }
        }
    });

    for (std::size_t producer = 0; producer < producer_count; ++producer) {
        producers.emplace_back([&, producer] {
            for (std::size_t index = 0; index < events_per_producer; ++index) {
                const std::uint64_t id = producer * events_per_producer + index;
                const auto event = event_for(id);
                if (!buffer.try_push(&event)) {
                    // The test stays below the buffer bound, so a rejection is a failure.
                    sum.fetch_add(total_events, std::memory_order_relaxed);
                }
            }
        });
    }

    for (auto& producer : producers) {
        producer.join();
    }
    producer_threads_joined.store(true, std::memory_order_release);
    consumer.join();

    const std::uint64_t expected_sum = (total_events - 1) * total_events / 2;
    expect(consumed.load(std::memory_order_relaxed) == total_events,
           "consumer receives every concurrent producer event");
    expect(sum.load(std::memory_order_relaxed) == expected_sum,
           "concurrent events are neither duplicated nor corrupted");
    for (const bool found : seen) {
        expect(found, "every producer event is consumed exactly once");
    }
    expect(buffer.dropped_count() == 0, "concurrent test has no dropped events");
}

void test_event_vocabulary() {
    using memguard::trace::EventType;
    constexpr std::array<EventType, 11> required{
        EventType::ALLOC, EventType::FREE, EventType::REALLOC,
        EventType::INVALID_FREE, EventType::DOUBLE_FREE, EventType::MEMORY_FAULT,
        EventType::METADATA_CORRUPTION, EventType::OUTSTANDING_ALLOCATION,
        EventType::LIMIT_EXCEEDED, EventType::PROTECTION_DEGRADED,
        EventType::EVENT_LOSS};
    expect(required.size() == 11, "event types cover the design specification");
}

} // namespace

int main() {
    test_fifo_order();
    test_full_buffer_loss_and_reuse();
    test_explicit_report_loss_is_saturating();
    test_concurrent_producers_and_consumer();
    test_event_vocabulary();
    if (failures != 0) {
        std::cerr << failures << " event buffer assertion(s) failed\n";
        return 1;
    }
    std::cout << "event buffer tests passed\n";
    return 0;
}
