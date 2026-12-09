#include "worker.hpp"

#include "../cli/process_memory.hpp"
#include "request_cache.hpp"
#include "route_index.hpp"

#include <algorithm>
#include <atomic>
#include <charconv>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vector>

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

std::uint64_t duration_ns(const Clock::time_point start, const Clock::time_point finish) noexcept {
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(finish - start).count());
}

bool measure(const BenchmarkWorkerRequest& request, const AllocatorAdapter& adapter,
             BenchmarkWorkerRecord* const record) {
    const auto iterations = static_cast<std::size_t>(request.iterations);
    const auto thread_count = static_cast<std::size_t>(request.threads);
    const auto seed = static_cast<std::size_t>(request.seed);
    const bool churn = request.workload == "churn";
    const bool request_cache = request.workload == "request_cache";
    const bool route_index = request.workload == "route_index";
    const std::size_t live_set_size = churn ? std::min(iterations, kChurnLiveSetSize) : 0;
    const std::size_t samples_per_thread = kMaximumLatencySamples / thread_count;
    const std::size_t stride = (iterations + samples_per_thread - 1) / samples_per_thread;
    std::vector<std::vector<std::uint64_t>> samples_by_thread(thread_count);
    for (auto& samples : samples_by_thread) samples.reserve(std::min(iterations, samples_per_thread));
    if (request_cache || route_index) {
        for (auto& samples : samples_by_thread) samples.resize(samples_per_thread);
    }
    std::vector<RequestCacheResult> cache_results(thread_count);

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
                for (std::size_t slot = 0; slot < live_set_size; ++slot) {
                    live[slot] = allocate_and_touch(adapter, slot + thread_index + seed);
                    if (live[slot].pointer == nullptr) {
                        succeeded.store(false, std::memory_order_relaxed);
                        break;
                    }
                }

                ready_workers.fetch_add(1, std::memory_order_release);
                while (!begin.load(std::memory_order_acquire)) std::this_thread::yield();
                if (succeeded.load(std::memory_order_relaxed)) {
                    if (request_cache || route_index) {
                        const auto thread_seed = static_cast<std::uint64_t>(seed) ^
                            (0x9e3779b97f4a7c15ULL * (thread_index + 1));
                        auto& samples = samples_by_thread[thread_index];
                        const bool workload_succeeded = route_index
                            ? run_route_index(adapter, request.iterations, thread_seed, samples,
                                              &cache_results[thread_index])
                            : run_request_cache(adapter, request.iterations, thread_seed, samples,
                                                &cache_results[thread_index]);
                        if (!workload_succeeded) {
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
                        if (!deallocate(adapter, allocation)) succeeded.store(false, std::memory_order_relaxed);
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
    if (!succeeded.load(std::memory_order_relaxed)) return false;

    record->elapsed_ns = std::max<std::uint64_t>(1, duration_ns(start, finish));
    record->operations = request.iterations * request.threads;
    if (request_cache || route_index) {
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
        request.threads != 0 && request.threads <= kMaximumBenchmarkThreads;
}

bool valid_worker_record(const BenchmarkWorkerRequest& request,
                         const BenchmarkWorkerRecord& record) noexcept {
    constexpr auto known_memory_flags = BenchmarkWorkerRecord::rss_before_available |
        BenchmarkWorkerRecord::rss_after_available | BenchmarkWorkerRecord::peak_rss_available;
    if (record.protocol_version != request.protocol_version || record.record_size != sizeof(record) ||
        record.status != 0 || (record.memory_flags & ~known_memory_flags) != 0 ||
        record.elapsed_ns == 0 || record.operations != request.iterations * request.threads ||
        record.sample_count == 0 || record.sample_count > record.latency_samples.size() ||
        record.sample_count > record.operations || record.allocator_memory.available > 1) {
        return false;
    }
    const auto* const samples = record.latency_samples.data();
    const bool logical_counts_valid = request.workload == "request_cache" || request.workload == "route_index"
        ? record.request_count == record.operations && record.allocation_count != 0
        : record.request_count == 0 && record.allocation_count == 0 &&
              record.eviction_count == 0 && record.update_count == 0 && record.checksum == 0;
    return logical_counts_valid && std::is_sorted(samples, samples + record.sample_count) &&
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
         request.workload != "request_cache" && request.workload != "route_index")) {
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
    if (!adapter->initialize()) return 1;
    bool measured = false;
    try {
        measured = measure(request, *adapter, &record);
    } catch (...) {
        static_cast<void>(adapter->shutdown(nullptr));
        return 1;
    }
    if (!adapter->shutdown(&record.allocator_memory) || !measured) return 1;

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
