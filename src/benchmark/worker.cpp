#include "worker.hpp"

#include "../cli/process_memory.hpp"
#include "request_cache.hpp"
#include "route_index.hpp"
#include "memguard_usable_size.hpp"
#if defined(MEMGUARD_BENCH_HAS_SQLITE)
#include "sqlite_workload.hpp"
#endif

#include <algorithm>
#include <atomic>
#include <charconv>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <thread>
#include <vector>
#include <string>

#if defined(__linux__)
#include <dlfcn.h>
#endif

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

namespace memguard::benchmark {
namespace {

constexpr std::array<std::size_t, 16> kBenchmarkSizes{
    16, 32, 48, 64, 80, 96, 112, 128, 256, 512, 1024, 2048, 4096, 8192, 16384, 65536};
constexpr std::size_t kBenchmarkAlignment = 16;
using Clock = std::chrono::steady_clock;

struct Allocation {
    void* pointer{nullptr};
    std::size_t size{0};
};

struct WorkerFailure {
    bool failed{false};
    std::size_t iteration{0};
    const char* stage{"none"};
    const char* error{"none"};
    const char* allocator_site{"none"};
    std::size_t metadata_active{0};
    std::size_t metadata_reusable{0};
    std::size_t metadata_free{0};
    unsigned metadata_reason{0};
};

const char* allocation_failure_site_name(
    const alloc::benchmark_internal::AllocationFailureSite site) noexcept {
    using Site = alloc::benchmark_internal::AllocationFailureSite;
    switch (site) {
    case Site::none: return "none";
    case Site::owner_slots: return "owner_slots";
    case Site::virtual_reserve: return "virtual_reserve";
    case Site::metadata_insert: return "metadata_insert";
    }
    return "unknown";
}

void capture_allocator_failure(WorkerFailure* const failure) noexcept {
    if (failure == nullptr) return;
    failure->allocator_site = allocation_failure_site_name(
        alloc::benchmark_internal::last_allocation_failure_site());
    const auto metadata = alloc::benchmark_internal::last_metadata_failure_diagnostics();
    failure->metadata_active = metadata.active_allocation_count;
    failure->metadata_reusable = metadata.reusable_record_count;
    failure->metadata_free = metadata.free_node_count;
    failure->metadata_reason = metadata.failure_reason;
}

Allocation allocate_and_touch(const AllocatorAdapter& adapter, const std::size_t index) noexcept {
    const std::size_t size = kBenchmarkSizes[index % kBenchmarkSizes.size()];
    void* const pointer = adapter.allocate(size, kBenchmarkAlignment);
    if (pointer == nullptr) return {};
    auto* const memory = static_cast<volatile unsigned char*>(pointer);
    memory[0] = static_cast<unsigned char>(index);
    memory[size - 1] = static_cast<unsigned char>(index >> 8);
    return {pointer, size};
}

bool deallocate(const AllocatorAdapter& adapter, const Allocation& allocation) noexcept {
    return allocation.pointer == nullptr ||
        adapter.deallocate(allocation.pointer, allocation.size, kBenchmarkAlignment);
}

struct PopulationCleanup {
    const AllocatorAdapter& adapter;
    std::array<Allocation, kFragmentationPopulation>& population;
    ~PopulationCleanup() {
        for (const auto& allocation : population) {
            if (allocation.pointer != nullptr) static_cast<void>(deallocate(adapter, allocation));
        }
    }
};

std::uint64_t duration_ns(const Clock::time_point start, const Clock::time_point finish) noexcept {
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(finish - start).count());
}

std::uint64_t mix_value(std::uint64_t value) noexcept {
    value += 0x9e3779b97f4a7c15ULL;
    value = (value ^ (value >> 30U)) * 0xbf58476d1ce4e5b9ULL;
    value = (value ^ (value >> 27U)) * 0x94d049bb133111ebULL;
    return value ^ (value >> 31U);
}

bool measure_fragmentation(const BenchmarkWorkerRequest& request,
                           const AllocatorAdapter& adapter,
                           BenchmarkWorkerRecord* const record) {
    std::array<Allocation, kFragmentationPopulation> population{};
    PopulationCleanup cleanup{adapter, population};
    const auto rss_before_staging = cli::process_memory_snapshot();
    const auto start = Clock::now();
    std::uint64_t allocation_count = 0;
    for (std::size_t index = 0; index < population.size(); ++index) {
        const std::size_t size = 4096 + (index % 25) * 512;
        population[index] = {adapter.allocate(size, kBenchmarkAlignment), size};
        if (population[index].pointer == nullptr) return false;
        ++allocation_count;
        auto* const bytes = static_cast<unsigned char*>(population[index].pointer);
        bytes[0] = static_cast<unsigned char>(index);
        bytes[size - 1] = static_cast<unsigned char>(index >> 8);
    }

    // Release alternating blocks to create non-contiguous medium-span holes.
    for (std::size_t index = 1; index < population.size(); index += 2) {
        if (!deallocate(adapter, population[index])) return false;
        population[index] = {};
    }
    const auto rss_at_staged_holes = cli::process_memory_snapshot();
    if (rss_before_staging.available) {
        record->memory_flags |= BenchmarkWorkerRecord::rss_before_staging_available;
        record->rss_before_staging_bytes = rss_before_staging.resident_bytes;
    }
    if (rss_at_staged_holes.available) {
        record->memory_flags |= BenchmarkWorkerRecord::rss_at_staged_holes_available;
        record->rss_at_staged_holes_bytes = rss_at_staged_holes.resident_bytes;
    }

    const std::size_t samples_wanted = std::min<std::size_t>(
        static_cast<std::size_t>(request.iterations), kMaximumLatencySamples);
    const std::size_t sample_stride = std::max<std::size_t>(
        1, (static_cast<std::size_t>(request.iterations) + samples_wanted - 1) / samples_wanted);
    std::size_t sample_index = 0;
    std::uint64_t checksum = 0xcbf29ce484222325ULL;
    for (std::uint64_t probe = 0; probe < request.iterations; ++probe) {
        const std::size_t hole = 1 + 2 * static_cast<std::size_t>(
            mix_value(request.seed ^ probe) % (kFragmentationPopulation / 2));
        const std::size_t size = 4096 + static_cast<std::size_t>((probe * 17) % 25) * 512;
        const bool sample = probe % sample_stride == 0 && sample_index < record->latency_samples.size();
        const auto operation_start = sample ? Clock::now() : Clock::time_point{};
        void* const scratch = adapter.allocate(size, kBenchmarkAlignment);
        if (scratch == nullptr) return false;
        Allocation scratch_allocation{scratch, size};
        ++allocation_count;
        auto* const bytes = static_cast<unsigned char*>(scratch);
        bytes[0] = static_cast<unsigned char>(hole);
        bytes[size - 1] = static_cast<unsigned char>(size >> 8);
        if (!adapter.deallocate(scratch, size, kBenchmarkAlignment)) return false;
        scratch_allocation = {};
        checksum = (checksum ^ mix_value(static_cast<std::uint64_t>(hole) ^ size ^ probe)) *
            1099511628211ULL;
        if (sample) {
            record->latency_samples[sample_index++] = duration_ns(operation_start, Clock::now());
        }
    }

    // Validate and snapshot the live alternating pattern before releasing it.
    for (std::size_t index = 0; index < population.size(); index += 2) {
        const auto* const bytes = static_cast<const unsigned char*>(population[index].pointer);
        checksum = (checksum ^ mix_value(index ^ population[index].size ^ bytes[0] ^
                    (static_cast<std::uint64_t>(bytes[population[index].size - 1]) << 8))) *
            1099511628211ULL;
    }
    if (adapter.snapshot != nullptr && !adapter.snapshot(&record->allocator_fragmentation_stage)) return false;
    if (adapter.native_snapshot != nullptr &&
        !adapter.native_snapshot(&record->allocator_native_stats_at_staged_holes)) {
        record->allocator_native_stats_at_staged_holes = {};
    }

    for (std::size_t index = 0; index < population.size(); index += 2) {
        if (!deallocate(adapter, population[index])) return false;
        population[index] = {};
    }
    record->elapsed_ns = std::max<std::uint64_t>(1, duration_ns(start, Clock::now()));
    record->operations = request.iterations;
    record->request_count = request.iterations;
    record->allocation_count = allocation_count;
    record->checksum = checksum;
    record->sample_count = sample_index;
    std::sort(record->latency_samples.begin(), record->latency_samples.begin() + sample_index);
    record->p50_ns = latency_percentile(record->latency_samples.data(), sample_index, 50);
    record->p95_ns = latency_percentile(record->latency_samples.data(), sample_index, 95);
    record->p99_ns = latency_percentile(record->latency_samples.data(), sample_index, 99);
    return true;
}

bool measure_payload_capacity_sample(const AllocatorAdapter& adapter,
                                     BenchmarkWorkerRecord::PayloadCapacitySample* const sample) noexcept {
    if (sample == nullptr) return false;
    *sample = {};
    if (adapter.usable_payload_capacity == nullptr) return true;

    std::array<Allocation, kFragmentationPopulation> population{};
    PopulationCleanup cleanup{adapter, population};
    std::uint64_t requested_total = 0;
    std::uint64_t usable_total = 0;
    for (std::size_t index = 0; index < population.size(); ++index) {
        const std::size_t size = 4096 + (index % 25) * 512;
        void* const pointer = adapter.allocate(size, kBenchmarkAlignment);
        if (pointer == nullptr) return false;
        population[index] = {pointer, size};
        std::size_t usable = 0;
        if (!adapter.usable_payload_capacity(pointer, kBenchmarkAlignment, &usable)) {
            if (index == 0) return true; // Optional native capacity API is unavailable.
            return false;
        }
        if (usable < size || usable > std::numeric_limits<std::uint64_t>::max() - usable_total ||
            size > std::numeric_limits<std::uint64_t>::max() - requested_total) return false;
        requested_total += static_cast<std::uint64_t>(size);
        usable_total += static_cast<std::uint64_t>(usable);
    }
    for (auto& allocation : population) {
        if (!deallocate(adapter, allocation)) return false;
        allocation = {};
    }
    sample->available = 1;
    sample->allocation_count = population.size();
    sample->requested_bytes = requested_total;
    sample->usable_payload_bytes = usable_total;
    return true;
}

bool measure(const BenchmarkWorkerRequest& request, const AllocatorAdapter& adapter,
             BenchmarkWorkerRecord* const record) {
    const auto iterations = static_cast<std::size_t>(request.iterations);
    const auto thread_count = static_cast<std::size_t>(request.threads);
    const auto seed = static_cast<std::size_t>(request.seed);
    const bool churn = request.workload == "churn";
    const bool request_cache = request.workload == "request_cache";
    const bool route_index = request.workload == "route_index";
    const bool sqlite = request.workload == "sqlite";
    if (request.workload == "fragmentation") return measure_fragmentation(request, adapter, record);
    const std::size_t live_set_size = churn ? std::min(iterations, kChurnLiveSetSize) : 0;
    const std::size_t samples_per_thread = kMaximumLatencySamples / thread_count;
    const std::size_t stride = (iterations + samples_per_thread - 1) / samples_per_thread;
    std::vector<std::vector<std::uint64_t>> samples_by_thread(thread_count);
    for (auto& samples : samples_by_thread) samples.reserve(std::min(iterations, samples_per_thread));
    if (request_cache || route_index || sqlite) {
        for (auto& samples : samples_by_thread) samples.resize(samples_per_thread);
    }
    std::vector<RequestCacheResult> cache_results(thread_count);
    std::vector<WorkerFailure> worker_failures(thread_count);

    std::atomic<std::size_t> ready_workers{0};
    std::atomic<std::size_t> completed_workers{0};
    std::atomic<bool> begin{false};
    std::atomic<bool> drain{false};
    std::atomic<bool> succeeded{true};
    std::vector<std::thread> workers;
    workers.reserve(thread_count);
    try {
        for (std::size_t thread_index = 0; thread_index < thread_count; ++thread_index) {
            workers.emplace_back([&, thread_index] {
                std::array<Allocation, kChurnLiveSetSize> live{};
                auto& failure = worker_failures[thread_index];
                for (std::size_t slot = 0; slot < live_set_size; ++slot) {
                    live[slot] = allocate_and_touch(adapter, slot + thread_index + seed);
                    if (live[slot].pointer == nullptr) {
                        failure = {true, slot, "initial_allocate",
                            adapter.last_error != nullptr ? adapter.last_error() : "none"};
                        capture_allocator_failure(&failure);
                        succeeded.store(false, std::memory_order_relaxed);
                        break;
                    }
                }

                ready_workers.fetch_add(1, std::memory_order_release);
                while (!begin.load(std::memory_order_acquire)) std::this_thread::yield();
                if (succeeded.load(std::memory_order_relaxed)) {
                    if (request_cache || route_index || sqlite) {
                        const auto thread_seed = static_cast<std::uint64_t>(seed) ^
                            (0x9e3779b97f4a7c15ULL * (thread_index + 1));
                        auto& samples = samples_by_thread[thread_index];
                        bool workload_succeeded = false;
                        if (sqlite) {
#if defined(MEMGUARD_BENCH_HAS_SQLITE)
                            SqliteWorkloadResult sqlite_result{};
                            workload_succeeded = run_sqlite_workload(adapter, request.iterations,
                                thread_seed, samples, &sqlite_result);
                            cache_results[thread_index].request_count = sqlite_result.request_count;
                            cache_results[thread_index].allocation_count = sqlite_result.allocation_count;
                            cache_results[thread_index].update_count = sqlite_result.update_count;
                            cache_results[thread_index].checksum = sqlite_result.checksum;
                            cache_results[thread_index].sample_count = sqlite_result.sample_count;
#endif
                        } else if (route_index) {
                            workload_succeeded = run_route_index(adapter, request.iterations, thread_seed,
                                samples, &cache_results[thread_index]);
                        } else {
                            workload_succeeded = run_request_cache(adapter, request.iterations, thread_seed,
                                samples, &cache_results[thread_index]);
                        }
                        if (!workload_succeeded) {
                            failure = {true, 0, "application_workload",
                                adapter.last_error != nullptr ? adapter.last_error() : "none"};
                            capture_allocator_failure(&failure);
                            succeeded.store(false, std::memory_order_relaxed);
                        }
                        samples.resize(static_cast<std::size_t>(cache_results[thread_index].sample_count));
                    } else {
                        for (std::size_t index = 0; index < iterations; ++index) {
                            const bool sample = index % stride == 0;
                            const auto start = sample ? Clock::now() : Clock::time_point{};
                            bool operation_succeeded = false;
                            if (churn) {
                                auto& slot = live[index % live_set_size];
                                if (deallocate(adapter, slot)) {
                                    slot = allocate_and_touch(adapter, index + thread_index + seed);
                                    operation_succeeded = slot.pointer != nullptr;
                                }
                            } else {
                                const auto allocation = allocate_and_touch(adapter, index + thread_index + seed);
                                operation_succeeded = allocation.pointer != nullptr &&
                                    deallocate(adapter, allocation);
                            }
                            if (!operation_succeeded) {
                                failure = {true, index,
                                    churn ? "churn_operation" : "pair_operation",
                                    adapter.last_error != nullptr ? adapter.last_error() : "none"};
                                capture_allocator_failure(&failure);
                                succeeded.store(false, std::memory_order_relaxed);
                                break;
                            }
                            if (sample) {
                                samples_by_thread[thread_index].push_back(duration_ns(start, Clock::now()));
                            }
                        }
                    }
                }

                if (churn) {
                    completed_workers.fetch_add(1, std::memory_order_release);
                    while (!drain.load(std::memory_order_acquire)) std::this_thread::yield();
                    for (const auto& allocation : live) {
                        if (!deallocate(adapter, allocation)) {
                            if (!failure.failed) {
                                failure = {true, iterations, "final_drain",
                                    adapter.last_error != nullptr ? adapter.last_error() : "none"};
                                capture_allocator_failure(&failure);
                            }
                            succeeded.store(false, std::memory_order_relaxed);
                        }
                    }
                }
            });
        }
    } catch (...) {
        succeeded.store(false, std::memory_order_relaxed);
        begin.store(true, std::memory_order_release);
        drain.store(true, std::memory_order_release);
        for (auto& thread : workers) thread.join();
        return false;
    }

    // Keep churn's initial population and final drain outside the measured interval.
    if (churn) {
        while (ready_workers.load(std::memory_order_acquire) != thread_count) std::this_thread::yield();
    }
    const auto start = Clock::now();
    begin.store(true, std::memory_order_release);
    auto finish = Clock::time_point{};
    if (churn) {
        while (completed_workers.load(std::memory_order_acquire) != thread_count) std::this_thread::yield();
        finish = Clock::now();
        drain.store(true, std::memory_order_release);
    }
    for (auto& thread : workers) thread.join();
    if (!churn) finish = Clock::now();
    if (!succeeded.load(std::memory_order_relaxed)) {
        for (std::size_t index = 0; index < worker_failures.size(); ++index) {
            const auto& failure = worker_failures[index];
            if (failure.failed) {
                std::fprintf(stderr,
                    "benchmark worker: thread=%zu stage=%s iteration=%zu error=%s allocator_site=%s metadata_active=%zu metadata_reusable=%zu metadata_free=%zu metadata_reason=%u\n",
                    index, failure.stage, failure.iteration, failure.error, failure.allocator_site,
                    failure.metadata_active, failure.metadata_reusable, failure.metadata_free,
                    failure.metadata_reason);
            }
        }
        return false;
    }

    record->elapsed_ns = std::max<std::uint64_t>(1, duration_ns(start, finish));
    record->operations = request.iterations * request.threads;
    if (request_cache || route_index || sqlite) {
        record->request_count = 0;
        record->allocation_count = 0;
        record->eviction_count = 0;
        record->checksum = 0xcbf29ce484222325ULL;
        for (std::size_t thread_index = 0; thread_index < cache_results.size(); ++thread_index) {
            const auto& result = cache_results[thread_index];
            if (result.outstanding_allocations != 0 || result.request_count != request.iterations) return false;
            record->request_count += result.request_count;
            record->allocation_count += result.allocation_count;
            record->eviction_count += result.eviction_count;
            record->update_count += result.update_count;
            record->checksum ^= result.checksum +
                0x9e3779b97f4a7c15ULL * (thread_index + 1);
            record->checksum *= 1099511628211ULL;
        }
    }
    auto next = record->latency_samples.begin();
    for (const auto& samples : samples_by_thread) {
        next = std::copy(samples.begin(), samples.end(), next);
    }
    record->sample_count = static_cast<std::uint64_t>(next - record->latency_samples.begin());
    std::sort(record->latency_samples.begin(), next);
    const auto* const samples = record->latency_samples.data();
    record->p50_ns = latency_percentile(samples, record->sample_count, 50);
    record->p95_ns = latency_percentile(samples, record->sample_count, 95);
    record->p99_ns = latency_percentile(samples, record->sample_count, 99);
    return true;
}

template <class Integer>
bool parse_integer(const std::string_view input, Integer* const value) noexcept {
    const auto parsed = std::from_chars(input.data(), input.data() + input.size(), *value);
    return parsed.ec == std::errc{} && parsed.ptr == input.data() + input.size();
}

bool valid_identifier(const std::string_view id) noexcept {
    return !id.empty() && id.size() <= 64 &&
        id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") == std::string_view::npos;
}

} // namespace

bool valid_worker_request(const BenchmarkWorkerRequest& request) noexcept {
    return request.protocol_version == kBenchmarkProtocolVersion &&
        valid_identifier(request.workload) && valid_identifier(request.allocator) &&
        request.iterations != 0 && request.iterations <= kMaximumBenchmarkIterations &&
        request.threads != 0 && request.threads <= kMaximumBenchmarkThreads &&
        (request.workload != "fragmentation" || request.threads == 1) &&
        (request.workload != "sqlite" || (request.threads == 1 && sqlite_workload_available()));
}

bool sqlite_workload_available() noexcept {
#if defined(MEMGUARD_BENCH_HAS_SQLITE)
    return true;
#else
    return false;
#endif
}

bool valid_worker_record(const BenchmarkWorkerRequest& request,
                         const BenchmarkWorkerRecord& record) noexcept {
    constexpr auto known_memory_flags = BenchmarkWorkerRecord::rss_before_available |
        BenchmarkWorkerRecord::rss_after_available | BenchmarkWorkerRecord::peak_rss_available |
        BenchmarkWorkerRecord::rss_before_staging_available |
        BenchmarkWorkerRecord::rss_at_staged_holes_available;
    if (record.protocol_version != request.protocol_version || record.record_size != sizeof(record) ||
        record.status != 0 || (record.memory_flags & ~known_memory_flags) != 0 ||
        record.elapsed_ns == 0 || record.operations != request.iterations * request.threads ||
        record.sample_count == 0 || record.sample_count > record.latency_samples.size() ||
        record.sample_count > record.operations || record.allocator_memory.available > 1) {
        return false;
    }
    const auto* const samples = record.latency_samples.data();
    const bool logical_counts_valid = request.workload == "request_cache" || request.workload == "route_index" ||
            request.workload == "sqlite" || request.workload == "fragmentation"
        ? record.request_count == record.operations && record.allocation_count != 0
        : record.request_count == 0 && record.allocation_count == 0 &&
              record.eviction_count == 0 && record.update_count == 0 && record.checksum == 0;
    const bool fragmentation_snapshot_valid = request.workload != "fragmentation" ||
        ((request.allocator == "memguard" || request.allocator == "memguard_thread_cache" ||
          request.allocator == "memguard_balanced")
            ? record.allocator_fragmentation_stage.available == 1 &&
                  record.allocator_fragmentation_stage.live_allocations == kFragmentationPopulation / 2 &&
                  record.allocator_fragmentation_stage.live_bytes != 0
            : record.allocator_fragmentation_stage.available == 0);
    const auto& native = record.allocator_native_stats_at_staged_holes;
    const bool native_valid = [&] {
        const auto zero_values_after = [&](const std::uint32_t first) {
            const std::uint64_t values[]{native.value0, native.value1, native.value2, native.value3, native.value4};
            for (std::uint32_t index = first; index < 5; ++index) if (values[index] != 0) return false;
            return true;
        };
        if (request.workload != "fragmentation") return native.backend == AllocatorNativeBackend::none && native.available_fields == 0 && zero_values_after(0);
        if (native.backend == AllocatorNativeBackend::none) return native.available_fields == 0 && zero_values_after(0);
        const auto valid_fields = native.backend == AllocatorNativeBackend::mimalloc ? 15U :
            native.backend == AllocatorNativeBackend::jemalloc ? 31U : 0U;
        if (valid_fields == 0 || (native.available_fields & ~valid_fields) != 0) return false;
        const std::uint32_t count = native.backend == AllocatorNativeBackend::mimalloc ? 4U : 5U;
        if ((native.available_fields == 0 && (native.value0 != 0 || native.value1 != 0 || native.value2 != 0 || native.value3 != 0 || native.value4 != 0))) return false;
        if (native.backend == AllocatorNativeBackend::mimalloc &&
            (((native.available_fields & AllocatorNativeStats::malloc_normal_available) == 0 && native.value0 != 0) ||
             ((native.available_fields & AllocatorNativeStats::malloc_huge_available) == 0 && native.value1 != 0) ||
             ((native.available_fields & AllocatorNativeStats::reserved_available) == 0 && native.value2 != 0) ||
             ((native.available_fields & AllocatorNativeStats::committed_available) == 0 && native.value3 != 0))) return false;
        if (native.backend == AllocatorNativeBackend::jemalloc &&
            (((native.available_fields & AllocatorNativeStats::allocated_available) == 0 && native.value0 != 0) ||
             ((native.available_fields & AllocatorNativeStats::active_available) == 0 && native.value1 != 0) ||
             ((native.available_fields & AllocatorNativeStats::resident_available) == 0 && native.value2 != 0) ||
             ((native.available_fields & AllocatorNativeStats::mapped_available) == 0 && native.value3 != 0) ||
             ((native.available_fields & AllocatorNativeStats::retained_available) == 0 && native.value4 != 0))) return false;
        return zero_values_after(count);
    }();
    const auto& capacity = record.payload_capacity_sample;
    const bool capacity_sample_valid = capacity.available <= 1 &&
        (request.workload == "fragmentation"
            ? (capacity.available == 0 ||
               (capacity.allocation_count == kFragmentationPopulation &&
                capacity.requested_bytes != 0 &&
                capacity.usable_payload_bytes >= capacity.requested_bytes))
            : (capacity.available == 0 && capacity.allocation_count == 0 &&
               capacity.requested_bytes == 0 && capacity.usable_payload_bytes == 0));
    const bool staged_rss_valid = request.workload == "fragmentation"
        ? (((record.memory_flags & BenchmarkWorkerRecord::rss_before_staging_available) == 0 ||
            record.rss_before_staging_bytes != 0) &&
           ((record.memory_flags & BenchmarkWorkerRecord::rss_at_staged_holes_available) == 0 ||
            record.rss_at_staged_holes_bytes != 0))
        : ((record.memory_flags & (BenchmarkWorkerRecord::rss_before_staging_available |
                                   BenchmarkWorkerRecord::rss_at_staged_holes_available)) == 0 &&
           record.rss_before_staging_bytes == 0 && record.rss_at_staged_holes_bytes == 0);
    return logical_counts_valid && fragmentation_snapshot_valid && native_valid && capacity_sample_valid && staged_rss_valid &&
        std::is_sorted(samples, samples + record.sample_count) &&
        record.p50_ns == latency_percentile(samples, record.sample_count, 50) &&
        record.p95_ns == latency_percentile(samples, record.sample_count, 95) &&
        record.p99_ns == latency_percentile(samples, record.sample_count, 99);
}

std::array<std::string, 7> worker_arguments(const BenchmarkWorkerRequest& request) {
    return {
        std::string(kBenchmarkWorkerCommand), std::to_string(request.protocol_version),
        std::string(request.workload), std::string(request.allocator), std::to_string(request.iterations),
        std::to_string(request.threads), std::to_string(request.seed),
    };
}

std::uint64_t latency_percentile(const std::uint64_t* const sorted_samples,
                                 const std::size_t count, const std::size_t percentile) noexcept {
    return sorted_samples[(count * percentile + 99) / 100 - 1];
}

int benchmark_worker_command(const int argc, char** const argv) noexcept {
    if (argc != 8) return 2;
    BenchmarkWorkerRequest request{};
    request.workload = argv[3];
    request.allocator = argv[4];
    if (!parse_integer(argv[2], &request.protocol_version) ||
        !parse_integer(argv[5], &request.iterations) ||
        !parse_integer(argv[6], &request.threads) ||
        !parse_integer(argv[7], &request.seed) ||
        !valid_worker_request(request) ||
        (request.workload != "pair" && request.workload != "churn" &&
         request.workload != "request_cache" && request.workload != "route_index" &&
         request.workload != "fragmentation" && request.workload != "sqlite")) {
        return 2;
    }
    const auto* const adapter = find_allocator_adapter(request.allocator);
    if (adapter == nullptr) return 2;
#if defined(__linux__)
    if (request.allocator == "scudo" || request.allocator == "hardened_malloc") {
        const char* const requested_library = std::getenv("MEMGUARD_BENCH_REPLACEMENT_LIBRARY");
        if (requested_library == nullptr || requested_library[0] == '\0') return 2;
        void* const loaded = dlopen(requested_library, RTLD_NOW | RTLD_NOLOAD);
        if (loaded == nullptr) return 2;
        dlclose(loaded);
    }
#endif

    BenchmarkWorkerRecord record{};
    const auto before = cli::process_memory_snapshot();
    if (!adapter->initialize()) {
        std::fprintf(stderr, "benchmark worker: allocator initialization failed (%.*s)\n",
                     static_cast<int>(request.allocator.size()), request.allocator.data());
        return 1;
    }
    bool measured = false;
    try {
        measured = measure(request, *adapter, &record);
        if (measured && request.workload == "fragmentation") {
            measured = measure_payload_capacity_sample(*adapter, &record.payload_capacity_sample);
        }
    } catch (...) {
#if defined(MEMGUARD_BENCH_HAS_SQLITE)
        if (request.workload == "sqlite") static_cast<void>(shutdown_sqlite_workload());
#endif
        static_cast<void>(adapter->shutdown(nullptr));
        std::fprintf(stderr, "benchmark worker: workload threw (%.*s, %.*s, %llu workers)\n",
                     static_cast<int>(request.workload.size()), request.workload.data(),
                     static_cast<int>(request.allocator.size()), request.allocator.data(),
                     static_cast<unsigned long long>(request.threads));
        return 1;
    }
#if defined(MEMGUARD_BENCH_HAS_SQLITE)
    const bool sqlite_shutdown_ok = request.workload != "sqlite" || shutdown_sqlite_workload();
#else
    const bool sqlite_shutdown_ok = true;
#endif
    const bool shutdown_ok = adapter->shutdown(&record.allocator_memory);
    if (!shutdown_ok || !measured || !sqlite_shutdown_ok) {
        std::fprintf(stderr,
            "benchmark worker: stage failed (workload=%.*s allocator=%.*s measured=%d shutdown=%d sqlite_shutdown=%d)\n",
            static_cast<int>(request.workload.size()), request.workload.data(),
            static_cast<int>(request.allocator.size()), request.allocator.data(),
            measured ? 1 : 0, shutdown_ok ? 1 : 0, sqlite_shutdown_ok ? 1 : 0);
        if (adapter->last_error != nullptr)
            std::fprintf(stderr, "benchmark worker: allocator error=%s\n", adapter->last_error());
        return 1;
    }

    const auto after = cli::process_memory_snapshot();
    if (before.available) {
        record.memory_flags |= BenchmarkWorkerRecord::rss_before_available;
        record.rss_before_bytes = before.resident_bytes;
    }
    if (after.available) {
        record.memory_flags |= BenchmarkWorkerRecord::rss_after_available |
            BenchmarkWorkerRecord::peak_rss_available;
        record.rss_after_bytes = after.resident_bytes;
        record.peak_rss_bytes = after.peak_resident_bytes;
    }
#ifdef _WIN32
    if (_setmode(_fileno(stdout), _O_BINARY) == -1) return 1;
#endif
    return std::fwrite(&record, 1, sizeof(record), stdout) == sizeof(record) &&
        std::fflush(stdout) == 0 ? 0 : 1;
}

} // namespace memguard::benchmark
