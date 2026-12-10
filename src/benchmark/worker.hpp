#pragma once

#include "allocator_backend.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <type_traits>

namespace memguard::benchmark {

inline constexpr std::string_view kBenchmarkWorkerCommand = "--benchmark-worker";
inline constexpr std::uint32_t kBenchmarkProtocolVersion = 5;
inline constexpr std::uint64_t kMaximumBenchmarkIterations = 1'000'000;
inline constexpr std::uint64_t kMaximumBenchmarkThreads = 64;
inline constexpr std::size_t kMaximumLatencySamples = 1024;
inline constexpr std::size_t kChurnLiveSetSize = 16;
inline constexpr std::size_t kRequestCacheCapacity = 32;
inline constexpr std::size_t kFragmentationPopulation = 512;

struct BenchmarkWorkerRequest {
    std::uint32_t protocol_version{kBenchmarkProtocolVersion};
    std::string_view workload;
    std::string_view allocator;
    std::uint64_t iterations{0};
    std::uint64_t threads{0};
    std::uint64_t seed{0};
};

struct BenchmarkWorkerRecord {
    static constexpr std::uint32_t rss_before_available = 1;
    static constexpr std::uint32_t rss_after_available = 2;
    static constexpr std::uint32_t peak_rss_available = 4;
    static constexpr std::uint32_t rss_before_staging_available = 8;
    static constexpr std::uint32_t rss_at_staged_holes_available = 16;

    struct PayloadCapacitySample {
        std::uint32_t available{0};
        std::uint64_t allocation_count{0};
        std::uint64_t requested_bytes{0};
        std::uint64_t usable_payload_bytes{0};
    };

    std::uint32_t protocol_version{kBenchmarkProtocolVersion};
    std::uint32_t record_size{sizeof(BenchmarkWorkerRecord)};
    std::uint32_t status{0};
    std::uint32_t memory_flags{0};
    std::uint64_t elapsed_ns{0};
    std::uint64_t operations{0};
    std::uint64_t sample_count{0};
    std::uint64_t p50_ns{0};
    std::uint64_t p95_ns{0};
    std::uint64_t p99_ns{0};
    std::uint64_t rss_before_bytes{0};
    std::uint64_t rss_after_bytes{0};
    std::uint64_t peak_rss_bytes{0};
    std::uint64_t rss_before_staging_bytes{0};
    std::uint64_t rss_at_staged_holes_bytes{0};
    AllocatorMemoryStats allocator_memory;
    std::uint64_t request_count{0};
    std::uint64_t allocation_count{0};
    std::uint64_t eviction_count{0};
    std::uint64_t update_count{0};
    std::uint64_t checksum{0};
    AllocatorMemoryStats allocator_fragmentation_stage;
    AllocatorNativeStats allocator_native_stats_at_staged_holes;
    PayloadCapacitySample payload_capacity_sample;
    // Retain the pooled latency summary across independent runs.
    std::array<std::uint64_t, kMaximumLatencySamples> latency_samples{};
};

static_assert(std::is_trivially_copyable_v<BenchmarkWorkerRecord>);
static_assert(sizeof(BenchmarkWorkerRecord) == 8576);

[[nodiscard]] bool valid_worker_request(const BenchmarkWorkerRequest& request) noexcept;
[[nodiscard]] bool sqlite_workload_available() noexcept;
[[nodiscard]] bool valid_worker_record(const BenchmarkWorkerRequest& request,
                                       const BenchmarkWorkerRecord& record) noexcept;
[[nodiscard]] std::array<std::string, 7> worker_arguments(const BenchmarkWorkerRequest& request);
[[nodiscard]] std::uint64_t latency_percentile(const std::uint64_t* sorted_samples,
                                               std::size_t count, std::size_t percentile) noexcept;
int benchmark_worker_command(int argc, char** argv) noexcept;

} // namespace memguard::benchmark
