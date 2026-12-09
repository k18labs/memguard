#include "memguard/platform/virtual_memory.hpp"
#include "memguard/policy/config.hpp"
#include "memguard/alloc/allocator.hpp"
#include "memguard/report/json_report.hpp"
#include "memguard/trace/event_buffer.hpp"
#include "launcher.hpp"
#include "process_memory.hpp"
#include "symbolization_report.hpp"
#include "../report/atomic_report.hpp"

#if defined(MEMGUARD_HAS_LINUX_SYMBOLIZATION) || defined(MEMGUARD_HAS_WINDOWS_SYMBOLIZATION)
#include "symbolizer.hpp"
#endif

#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <chrono>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#ifndef MEMGUARD_VERSION
#define MEMGUARD_VERSION "0.1.0"
#endif

namespace {

constexpr std::size_t kMaximumConfigBytes = 64 * 1024;
constexpr auto kMaximumReportBytes = memguard::cli::kMaximumSymbolizationReportBytes;
constexpr std::size_t kDefaultBenchmarkIterations = 5000;
constexpr std::size_t kMaximumBenchmarkIterations = 1'000'000;
constexpr std::size_t kDefaultBenchmarkRepeats = 5;
constexpr std::size_t kMaximumBenchmarkRepeats = 25;
constexpr std::size_t kDefaultBenchmarkThreads = 1;
constexpr std::size_t kMaximumBenchmarkThreads = 64;
constexpr std::size_t kMaximumLatencySamples = 1024;
constexpr std::size_t kChurnLiveSetSize = 16;
constexpr std::array<std::size_t, 16> kBenchmarkSizes{
    16, 32, 48, 64, 80, 96, 112, 128, 256, 512, 1024, 2048, 4096, 8192, 16384, 65536};

const char* platform_name() noexcept;
const char* architecture_name() noexcept;

void print_usage(std::ostream& output) {
    output << "Usage:\n"
              "  memguard help\n"
              "  memguard version\n"
              "  memguard capabilities\n"
              "  memguard doctor\n"
              "  memguard config validate FILE\n"
              "  memguard inspect REPORT\n"
              "  memguard symbolize REPORT [--module-base 0xBASE=IMAGE ...] [--output FILE]\n"
              "  memguard report --format json|sarif [--config FILE]\n"
              "  memguard run [--profile PROFILE|--config FILE] -- PROGRAM [ARGS...]\n"
              "  memguard benchmark [--iterations COUNT] [--repeats COUNT] [--threads COUNT] [--workload pair|churn]\n";
}

int inspect_report(const char* const path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        std::cerr << "inspect: cannot open report\n";
        return 1;
    }
    std::string buffer(kMaximumReportBytes + 1, '\0');
    file.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
    const auto bytes_read = file.gcount();
    if (bytes_read < 0 || static_cast<std::size_t>(bytes_read) > kMaximumReportBytes ||
        file.bad() || (file.fail() && !file.eof())) {
        std::cerr << "inspect: report exceeds 1 MiB or could not be read\n";
        return 1;
    }
    std::string_view json(buffer.data(), static_cast<std::size_t>(bytes_read));
    while (!json.empty() && std::isspace(static_cast<unsigned char>(json.front()))) {
        json.remove_prefix(1);
    }
    while (!json.empty() && std::isspace(static_cast<unsigned char>(json.back()))) {
        json.remove_suffix(1);
    }
    if (json.size() < 2 || json.front() != '{' || json.back() != '}') {
        std::cerr << "inspect: invalid schema-v1 JSON report or memguard SARIF 2.1.0 report\n";
        return 1;
    }

    memguard::cli::InspectReportSummary summary;
    if (!memguard::cli::parse_inspect_report(json, &summary)) {
        std::cerr << "inspect: invalid schema-v1 JSON report or memguard SARIF 2.1.0 report\n";
        return 1;
    }
    const auto& profile = summary.profile;
    bool safe_profile = !profile.empty();
    for (const unsigned char character : profile) {
        safe_profile = safe_profile &&
            ((character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') ||
             (character >= '0' && character <= '9') || character == '_' || character == '-' ||
             character == '.');
    }
    std::cout << "memguard report (schema 1)\n"
              << "profile: " << (safe_profile ? profile : "custom") << '\n'
              << "events: " << summary.event_count << '\n'
              << "dropped events: " << summary.dropped << '\n'
              << "omitted events: " << summary.omitted << '\n';
    return 0;
}

const char* compiler_name() noexcept {
#if defined(__clang__)
    return "Clang " __clang_version__;
#elif defined(_MSC_VER)
    return "MSVC";
#elif defined(__GNUC__)
    return "GCC " __VERSION__;
#else
    return "unknown";
#endif
}

const char* build_type() noexcept {
#ifdef NDEBUG
    return "release";
#else
    return "debug";
#endif
}

template <typename Worker>
bool run_parallel_workload(const std::size_t iterations, const std::size_t thread_count,
                           std::uint64_t* const elapsed_ns,
                           std::vector<std::uint64_t>* const latency_samples,
                           Worker&& worker) {
    const std::size_t stride = std::max<std::size_t>(
        1, (iterations + kMaximumLatencySamples - 1) / kMaximumLatencySamples);
    std::vector<std::vector<std::uint64_t>> samples_by_thread(thread_count);
    for (auto& samples : samples_by_thread) {
        samples.reserve(std::min(iterations, kMaximumLatencySamples));
    }

    std::atomic<bool> begin{false};
    std::atomic<bool> succeeded{true};
    std::vector<std::thread> workers;
    workers.reserve(thread_count);
    try {
        for (std::size_t thread_index = 0; thread_index < thread_count; ++thread_index) {
            workers.emplace_back([&, thread_index] {
                while (!begin.load(std::memory_order_acquire)) std::this_thread::yield();
                worker(thread_index, stride, &samples_by_thread[thread_index], &succeeded);
            });
        }
    } catch (...) {
        begin.store(true, std::memory_order_release);
        for (auto& thread : workers) thread.join();
        return false;
    }

    const auto start = std::chrono::steady_clock::now();
    begin.store(true, std::memory_order_release);
    for (auto& thread : workers) thread.join();
    const auto finish = std::chrono::steady_clock::now();
    *elapsed_ns = static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(finish - start).count());
    for (const auto& samples : samples_by_thread) {
        latency_samples->insert(latency_samples->end(), samples.begin(), samples.end());
    }
    return succeeded.load(std::memory_order_relaxed);
}

bool measure_system_allocator(const std::size_t iterations, const std::size_t thread_count,
                                std::uint64_t* const elapsed_ns,
                                std::vector<std::uint64_t>* const latency_samples) {
    return run_parallel_workload(iterations, thread_count, elapsed_ns, latency_samples,
        [iterations](const std::size_t thread_index, const std::size_t stride,
           std::vector<std::uint64_t>* const samples, std::atomic<bool>* const succeeded) {
            for (std::size_t index = 0; index < iterations; ++index) {
                const std::size_t size = kBenchmarkSizes[(index + thread_index) % kBenchmarkSizes.size()];
                const bool sample = index % stride == 0;
                const auto operation_start = sample ? std::chrono::steady_clock::now()
                                                    : std::chrono::steady_clock::time_point{};
                void* const allocation = std::malloc(size);
                if (allocation == nullptr) {
                    succeeded->store(false, std::memory_order_relaxed);
                    return;
                }
                auto* const memory = static_cast<volatile unsigned char*>(allocation);
                memory[0] = static_cast<unsigned char>(index + thread_index);
                memory[size - 1] = static_cast<unsigned char>((index + thread_index) >> 8);
                std::free(allocation);
                if (sample) samples->push_back(static_cast<std::uint64_t>(
                    std::chrono::duration_cast<std::chrono::nanoseconds>(
                        std::chrono::steady_clock::now() - operation_start).count()));
            }
        });
}

bool measure_memguard_allocator(const std::size_t iterations, const std::size_t thread_count,
                                std::uint64_t* const elapsed_ns,
                                std::vector<std::uint64_t>* const latency_samples,
                                memguard::alloc::Statistics* const statistics) {
    memguard::policy::RuntimeConfig config{};
    memguard::policy::ConfigError config_error{};
    constexpr std::string_view benchmark_config =
        "schema_version = 1\n[runtime]\nprofile = \"performance\"\n"
        "[diagnostics]\nenabled = false\nallocation_tracking = false\n";
    if (!memguard::policy::parse_config(benchmark_config, &config, &config_error)) {
        return false;
    }
    memguard::alloc::Error error{};
    if (!memguard::alloc::initialize(config, &error)) {
        return false;
    }

    const bool succeeded = run_parallel_workload(iterations, thread_count, elapsed_ns, latency_samples,
        [iterations](const std::size_t thread_index, const std::size_t stride,
           std::vector<std::uint64_t>* const samples, std::atomic<bool>* const all_succeeded) {
            memguard::alloc::Error worker_error{};
            for (std::size_t index = 0; index < iterations; ++index) {
                const std::size_t size = kBenchmarkSizes[(index + thread_index) % kBenchmarkSizes.size()];
                const bool sample = index % stride == 0;
                const auto operation_start = sample ? std::chrono::steady_clock::now()
                                                    : std::chrono::steady_clock::time_point{};
                void* const allocation = memguard::alloc::allocate(size, 16, false, &worker_error);
                if (allocation == nullptr) {
                    all_succeeded->store(false, std::memory_order_relaxed);
                    return;
                }
                auto* const memory = static_cast<volatile unsigned char*>(allocation);
                memory[0] = static_cast<unsigned char>(index + thread_index);
                memory[size - 1] = static_cast<unsigned char>((index + thread_index) >> 8);
                if (!memguard::alloc::deallocate(allocation, &worker_error)) {
                    all_succeeded->store(false, std::memory_order_relaxed);
                    return;
                }
                if (sample) samples->push_back(static_cast<std::uint64_t>(
                    std::chrono::duration_cast<std::chrono::nanoseconds>(
                        std::chrono::steady_clock::now() - operation_start).count()));
            }
        });
    const bool statistics_succeeded =
        memguard::alloc::get_statistics(statistics, &error);
    const bool shutdown_succeeded = memguard::alloc::shutdown(&error);
    return succeeded && statistics_succeeded && shutdown_succeeded;
}

void* churn_allocate(const bool use_memguard, const std::size_t size) noexcept {
    if (!use_memguard) return std::malloc(size);
    memguard::alloc::Error error{};
    return memguard::alloc::allocate(size, 16, false, &error);
}

bool churn_free(const bool use_memguard, void* const pointer) noexcept {
    if (pointer == nullptr) return true;
    if (!use_memguard) {
        std::free(pointer);
        return true;
    }
    memguard::alloc::Error error{};
    return memguard::alloc::deallocate(pointer, &error);
}

bool measure_churn_allocator(const bool use_memguard, const std::size_t iterations,
                             const std::size_t thread_count, std::uint64_t* const elapsed_ns,
                             std::vector<std::uint64_t>* const latency_samples,
                             memguard::alloc::Statistics* const statistics) {
    if (use_memguard) {
        memguard::policy::RuntimeConfig config{};
        memguard::policy::ConfigError config_error{};
        constexpr std::string_view benchmark_config =
            "schema_version = 1\n[runtime]\nprofile = \"performance\"\n"
            "[diagnostics]\nenabled = false\nallocation_tracking = false\n";
        if (!memguard::policy::parse_config(benchmark_config, &config, &config_error)) return false;
        memguard::alloc::Error error{};
        if (!memguard::alloc::initialize(config, &error)) return false;
    }

    const std::size_t live_set_size = std::min(iterations, kChurnLiveSetSize);
    const std::size_t stride = std::max<std::size_t>(
        1, (iterations + kMaximumLatencySamples - 1) / kMaximumLatencySamples);
    std::vector<std::vector<std::uint64_t>> samples_by_thread(thread_count);
    for (auto& samples : samples_by_thread) samples.reserve(std::min(iterations, kMaximumLatencySamples));

    std::atomic<std::size_t> ready_workers{0};
    std::atomic<std::size_t> completed_workers{0};
    std::atomic<bool> begin{false};
    std::atomic<bool> drain{false};
    std::atomic<bool> cancelled{false};
    std::atomic<bool> succeeded{true};
    std::vector<std::thread> workers;
    workers.reserve(thread_count);
    try {
        for (std::size_t thread_index = 0; thread_index < thread_count; ++thread_index) {
            workers.emplace_back([&, thread_index] {
                std::array<void*, kChurnLiveSetSize> live{};
                bool worker_succeeded = true;
                for (std::size_t slot = 0; slot < live_set_size; ++slot) {
                    const std::size_t size =
                        kBenchmarkSizes[(slot + thread_index) % kBenchmarkSizes.size()];
                    live[slot] = churn_allocate(use_memguard, size);
                    if (live[slot] == nullptr) {
                        worker_succeeded = false;
                        succeeded.store(false, std::memory_order_relaxed);
                        break;
                    }
                    auto* const memory = static_cast<volatile unsigned char*>(live[slot]);
                    memory[0] = static_cast<unsigned char>(slot + thread_index);
                    memory[size - 1] = static_cast<unsigned char>((slot + thread_index) >> 8);
                }
                ready_workers.fetch_add(1, std::memory_order_release);
                while (!begin.load(std::memory_order_acquire)) std::this_thread::yield();
                if (worker_succeeded && succeeded.load(std::memory_order_relaxed) &&
                    !cancelled.load(std::memory_order_acquire)) {
                    for (std::size_t index = 0; index < iterations; ++index) {
                        const std::size_t slot = index % live_set_size;
                        const bool sample = index % stride == 0;
                        const auto operation_start = sample ? std::chrono::steady_clock::now()
                                                            : std::chrono::steady_clock::time_point{};
                        if (!churn_free(use_memguard, live[slot])) {
                            succeeded.store(false, std::memory_order_relaxed);
                            worker_succeeded = false;
                            break;
                        }
                        live[slot] = nullptr;
                        const std::size_t size =
                            kBenchmarkSizes[(index + thread_index) % kBenchmarkSizes.size()];
                        live[slot] = churn_allocate(use_memguard, size);
                        if (live[slot] == nullptr) {
                            succeeded.store(false, std::memory_order_relaxed);
                            worker_succeeded = false;
                            break;
                        }
                        auto* const memory = static_cast<volatile unsigned char*>(live[slot]);
                        memory[0] = static_cast<unsigned char>(index + thread_index);
                        memory[size - 1] = static_cast<unsigned char>((index + thread_index) >> 8);
                        if (sample) samples_by_thread[thread_index].push_back(static_cast<std::uint64_t>(
                            std::chrono::duration_cast<std::chrono::nanoseconds>(
                                std::chrono::steady_clock::now() - operation_start).count()));
                    }
                }
                completed_workers.fetch_add(1, std::memory_order_release);
                while (!drain.load(std::memory_order_acquire)) std::this_thread::yield();
                for (auto* const allocation : live) {
                    if (!churn_free(use_memguard, allocation)) {
                        succeeded.store(false, std::memory_order_relaxed);
                    }
                }
            });
        }
    } catch (...) {
        cancelled.store(true, std::memory_order_release);
        begin.store(true, std::memory_order_release);
        drain.store(true, std::memory_order_release);
        for (auto& thread : workers) thread.join();
        if (use_memguard) {
            memguard::alloc::Error error{};
            static_cast<void>(memguard::alloc::shutdown(&error));
        }
        return false;
    }

    while (ready_workers.load(std::memory_order_acquire) != thread_count) std::this_thread::yield();
    const auto start = std::chrono::steady_clock::now();
    begin.store(true, std::memory_order_release);
    while (completed_workers.load(std::memory_order_acquire) != thread_count) std::this_thread::yield();
    const auto finish = std::chrono::steady_clock::now();
    *elapsed_ns = static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(finish - start).count());
    drain.store(true, std::memory_order_release);
    for (auto& thread : workers) thread.join();
    for (const auto& samples : samples_by_thread) {
        latency_samples->insert(latency_samples->end(), samples.begin(), samples.end());
    }

    bool shutdown_succeeded = true;
    if (use_memguard) {
        memguard::alloc::Error error{};
        shutdown_succeeded = memguard::alloc::get_statistics(statistics, &error);
        if (!shutdown_succeeded) {
            static_cast<void>(memguard::alloc::shutdown(&error));
            return false;
        }
        shutdown_succeeded = memguard::alloc::shutdown(&error);
    }
    return succeeded.load(std::memory_order_relaxed) && shutdown_succeeded;
}

std::uint64_t percentile(std::vector<std::uint64_t> samples, const std::size_t numerator) {
    std::sort(samples.begin(), samples.end());
    const std::size_t rank = (samples.size() * numerator + 99) / 100;
    return samples[std::max<std::size_t>(rank, 1) - 1];
}

void print_json_string(const std::string_view value) {
    constexpr char hex[] = "0123456789abcdef";
    std::cout.put('"');
    for (const unsigned char character : value) {
        switch (character) {
        case '"': std::cout << "\\\""; break;
        case '\\': std::cout << "\\\\"; break;
        case '\b': std::cout << "\\b"; break;
        case '\f': std::cout << "\\f"; break;
        case '\n': std::cout << "\\n"; break;
        case '\r': std::cout << "\\r"; break;
        case '\t': std::cout << "\\t"; break;
        default:
            if (character < 0x20) {
                std::cout << "\\u00" << hex[character >> 4] << hex[character & 0x0f];
            } else {
                std::cout.put(static_cast<char>(character));
            }
        }
    }
    std::cout.put('"');
}

int run_benchmark(const std::size_t iterations, const std::size_t repeats,
                  const std::size_t thread_count, const bool churn) {
    const auto memory_before = memguard::cli::process_memory_snapshot();
    const auto host = memguard::cli::host_metadata();
    std::vector<std::uint64_t> system_latencies;
    std::vector<std::uint64_t> memguard_latencies;
    std::vector<std::uint64_t> system_elapsed;
    std::vector<std::uint64_t> memguard_elapsed;
    std::vector<memguard::alloc::Statistics> memguard_statistics;
    system_latencies.reserve(std::min(iterations, kMaximumLatencySamples) * repeats);
    memguard_latencies.reserve(std::min(iterations, kMaximumLatencySamples) * repeats);
    memguard_statistics.reserve(repeats);
    for (std::size_t run = 0; run < repeats; ++run) {
        std::uint64_t system_ns = 0;
        std::uint64_t memguard_ns = 0;
        memguard::alloc::Statistics run_statistics{};
        const auto measure_system = [&] {
            return churn
                ? measure_churn_allocator(false, iterations, thread_count, &system_ns,
                                           &system_latencies, nullptr)
                : measure_system_allocator(iterations, thread_count, &system_ns, &system_latencies);
        };
        const auto measure_memguard = [&] {
            return churn
                ? measure_churn_allocator(true, iterations, thread_count, &memguard_ns,
                                          &memguard_latencies, &run_statistics)
                : measure_memguard_allocator(iterations, thread_count, &memguard_ns,
                                             &memguard_latencies, &run_statistics);
        };
        const bool measured = run % 2 == 0
            ? measure_system() && measure_memguard()
            : measure_memguard() && measure_system();
        if (!measured) {
            std::cerr << "benchmark: an allocation or runtime operation failed\n";
            return 1;
        }
        system_elapsed.push_back(system_ns);
        memguard_elapsed.push_back(memguard_ns);
        memguard_statistics.push_back(run_statistics);
    }
    const auto print_result = [iterations, thread_count, churn](const char* name,
            const std::vector<std::uint64_t>& elapsed,
            const std::vector<std::uint64_t>& latency,
            const std::vector<memguard::alloc::Statistics>* const allocator_statistics) {
        const char* const rate_key = churn
            ? "live_set_rotations_per_second" : "allocation_free_pairs_per_second";
        std::vector<std::uint64_t> sorted_elapsed = elapsed;
        std::sort(sorted_elapsed.begin(), sorted_elapsed.end());
        const auto median_elapsed = sorted_elapsed[sorted_elapsed.size() / 2];
        std::size_t median_run_index = 0;
        for (std::size_t index = 0; index < elapsed.size(); ++index) {
            if (elapsed[index] == median_elapsed) {
                median_run_index = index;
                break;
            }
        }
        const auto print_allocator_memory = [&](const std::size_t run_index) {
            if (allocator_statistics == nullptr || allocator_statistics->empty()) {
                std::cout << "null";
                return;
            }
            const auto& statistics = (*allocator_statistics)[run_index];
            std::cout << "{\"peak_live_requested_bytes\":" << statistics.peak_live_bytes
                      << ",\"live_allocations_after_run\":" << statistics.live_allocations
                      << ",\"live_bytes_after_run\":" << statistics.live_bytes
                      << ",\"quarantined_bytes_after_run\":" << statistics.quarantined_bytes
                      << ",\"span_free_bytes_after_run\":" << statistics.span_free_bytes
                      << ",\"span_largest_free_range_bytes_after_run\":"
                      << statistics.span_largest_free_range_bytes
                      << ",\"span_fragmented_free_bytes_after_run\":"
                      << statistics.span_fragmented_free_bytes
                      << ",\"reserved_virtual_bytes_after_run\":"
                      << statistics.reserved_virtual_bytes
                      << ",\"reserved_overhead_and_free_estimate_bytes_after_run\":"
                      << statistics.reserved_overhead_and_free_estimate_bytes << '}';
        };
        const double median_rate = static_cast<double>(iterations * thread_count) * 1'000'000'000.0 /
            static_cast<double>(std::max<std::uint64_t>(median_elapsed, 1));
        std::cout << "{\"allocator\":\"" << name << "\",\"threads\":" << thread_count
                  << ",\"elapsed_ns\":"
                  << median_elapsed << ",\"" << rate_key << "\":"
                  << median_rate << ",\"sample_count\":" << latency.size()
                  << ",\"latency_ns\":{\"p50_ns\":" << percentile(latency, 50)
                  << ",\"p95_ns\":" << percentile(latency, 95)
                  << ",\"p99_ns\":" << percentile(latency, 99)
                  << "},\"allocator_memory\":";
        print_allocator_memory(median_run_index);
        std::cout << ",\"runs\":[";
        for (std::size_t index = 0; index < elapsed.size(); ++index) {
            if (index != 0) std::cout << ',';
            std::cout << "{\"elapsed_ns\":" << elapsed[index]
                      << ",\"" << rate_key << "\":"
                      << static_cast<double>(iterations * thread_count) * 1'000'000'000.0 /
                          static_cast<double>(std::max<std::uint64_t>(elapsed[index], 1))
                      << ",\"allocator_memory\":";
            print_allocator_memory(index);
            std::cout << '}';
        }
        std::cout << "]}";
    };
    const auto memory_after = memguard::cli::process_memory_snapshot();
    const auto print_memory_value = [](const bool available, const std::uint64_t value) {
        if (available) std::cout << value;
        else std::cout << "null";
    };
    std::cout << std::fixed << std::setprecision(2)
              << "{\"schema_version\":1,\"measurement\":\"microbenchmark\",\"profile\":\"performance\","
              << "\"platform\":\"" << platform_name() << "\","
              << "\"architecture\":\"" << architecture_name() << "\","
              << "\"compiler\":\"" << compiler_name() << "\","
              << "\"build_type\":\"" << build_type() << "\","
              << "\"host\":{\"os_version\":";
    print_json_string(host.os_version);
    std::cout << ",\"cpu_model\":";
    print_json_string(host.cpu_model);
    std::cout << "},"
              << "\"hardware\":{\"logical_processors\":"
              << std::thread::hardware_concurrency() << "},"
              << "\"process_memory\":{\"rss_before_bytes\":";
    print_memory_value(memory_before.available, memory_before.resident_bytes);
    std::cout << ",\"rss_after_bytes\":";
    print_memory_value(memory_after.available, memory_after.resident_bytes);
    std::cout << ",\"peak_rss_bytes\":";
    print_memory_value(memory_after.available, memory_after.peak_resident_bytes);
    std::cout << "},"
              << "\"workload\":{\"operation\":\""
              << (churn ? "live-set-churn" : "allocate-write-free")
              << "\",\"live_set_allocations_per_thread\":"
              << (churn ? std::min(iterations, kChurnLiveSetSize) : 0)
              << ",\"iterations\":" << iterations
              << ",\"iterations_per_thread\":" << iterations << ",\"threads\":" << thread_count
              << ",\"total_operations_per_run\":"
              << iterations * thread_count << ",\"repeats\":" << repeats
              << ",\"sizes_bytes\":[16,32,48,64,80,96,112,128,256,512,1024,2048,4096,8192,16384,65536]},"
              << "\"results\":[";
    print_result("system_malloc", system_elapsed, system_latencies, nullptr);
    std::cout << ',';
    print_result("memguard", memguard_elapsed, memguard_latencies, &memguard_statistics);
    std::cout << "]}\n";
    return 0;
}

int benchmark_command(const int argc, char** const argv) {
    std::size_t iterations = kDefaultBenchmarkIterations;
    std::size_t repeats = kDefaultBenchmarkRepeats;
    std::size_t thread_count = kDefaultBenchmarkThreads;
    bool have_iterations = false;
    bool have_repeats = false;
    bool have_threads = false;
    bool have_workload = false;
    bool churn = false;
    for (int index = 2; index < argc; index += 2) {
        if (index + 1 >= argc) break;
        const std::string_view option(argv[index]);
        const std::string_view value(argv[index + 1]);
        if (option == "--workload") {
            if (have_workload || (value != "pair" && value != "churn")) {
                std::cerr << "benchmark: usage: memguard benchmark [--iterations COUNT] [--repeats COUNT] [--threads COUNT] [--workload pair|churn]\n";
                return 2;
            }
            churn = value == "churn";
            have_workload = true;
            continue;
        }
        std::size_t parsed_value = 0;
        const auto parsed = std::from_chars(value.data(), value.data() + value.size(), parsed_value);
        if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size() || parsed_value == 0) {
            std::cerr << "benchmark: option values must be positive integers\n";
            return 2;
        }
        if (option == "--iterations" && !have_iterations && parsed_value <= kMaximumBenchmarkIterations) {
            iterations = parsed_value;
            have_iterations = true;
        } else if (option == "--repeats" && !have_repeats && parsed_value <= kMaximumBenchmarkRepeats) {
            repeats = parsed_value;
            have_repeats = true;
        } else if (option == "--threads" && !have_threads && parsed_value <= kMaximumBenchmarkThreads) {
            thread_count = parsed_value;
            have_threads = true;
        } else {
            std::cerr << "benchmark: usage: memguard benchmark [--iterations COUNT] [--repeats COUNT] [--threads COUNT] [--workload pair|churn]\n";
            return 2;
        }
    }
    if (argc % 2 != 0) {
        std::cerr << "benchmark: usage: memguard benchmark [--iterations COUNT] [--repeats COUNT] [--threads COUNT] [--workload pair|churn]\n";
        return 2;
    }
    return run_benchmark(iterations, repeats, thread_count, churn);
}

const char* platform_name() noexcept {
#if defined(_WIN32)
    return "Windows";
#elif defined(__linux__)
    return "Linux";
#else
    return "unsupported platform";
#endif
}

const char* architecture_name() noexcept {
#if defined(_M_X64) || defined(__x86_64__)
    return "x86-64";
#elif defined(_M_ARM64) || defined(__aarch64__)
    return "ARM64";
#else
    return "unknown";
#endif
}

const char* profile_name(const memguard::policy::Profile profile) noexcept {
    using memguard::policy::Profile;
    switch (profile) {
    case Profile::performance: return "performance";
    case Profile::balanced: return "balanced";
    case Profile::hardened: return "hardened";
    case Profile::diagnostic: return "diagnostic";
    }
    return "unknown";
}

const char* symbolization_capability() noexcept {
#if defined(MEMGUARD_HAS_LINUX_SYMBOLIZATION)
    return "available (ELF/DWARF via libdwfl)";
#elif defined(MEMGUARD_HAS_WINDOWS_SYMBOLIZATION)
    return "available (PE/PDB via DbgHelp)";
#else
    return "unavailable";
#endif
}

int symbolize_report(const int argc, char** const argv) {
    if (argc < 3 || std::string_view(argv[2]).empty() || std::string_view(argv[2]).starts_with("--")) {
        std::cerr << "symbolize: a report is required\n";
        print_usage(std::cerr);
        return 2;
    }

    struct ModuleMapping {
        std::filesystem::path image;
        bool matched = false;
    };
    std::unordered_map<std::uint64_t, ModuleMapping> mappings;
    const std::filesystem::path source_path(argv[2]);
    std::filesystem::path output_path;
    for (int index = 3; index < argc; ++index) {
        const std::string_view option(argv[index]);
        if (option != "--module-base" && option != "--output") {
            print_usage(std::cerr);
            return 2;
        }
        if (++index == argc || std::string_view(argv[index]).empty() ||
            std::string_view(argv[index]).starts_with("--")) {
            std::cerr << "symbolize: " << option << " requires a value\n";
            return 2;
        }
        if (option == "--output") {
            if (!output_path.empty()) {
                std::cerr << "symbolize: duplicate --output option\n";
                return 2;
            }
            output_path = argv[index];
            continue;
        }

        const std::string_view mapping(argv[index]);
        const auto separator = mapping.find('=');
        const auto base = memguard::cli::parse_hex_address(mapping.substr(0, separator));
        if (separator == std::string_view::npos || separator + 1 == mapping.size() || !base || *base == 0) {
            std::cerr << "symbolize: invalid module mapping (expected a nonzero 0xBASE=IMAGE)\n";
            return 2;
        }
        if (!mappings.try_emplace(*base, ModuleMapping{mapping.substr(separator + 1)}).second) {
            std::cerr << "symbolize: duplicate module base\n";
            return 2;
        }
    }

    std::ifstream report(source_path, std::ios::binary);
    if (!report) {
        std::cerr << "symbolize: cannot open report\n";
        return 1;
    }
    std::string input(kMaximumReportBytes + 1, '\0');
    report.read(input.data(), static_cast<std::streamsize>(input.size()));
    const auto bytes_read = static_cast<std::size_t>(report.gcount());
    if (bytes_read > kMaximumReportBytes) {
        std::cerr << "symbolize: report exceeds 1 MiB\n";
        return 1;
    }
    if (report.bad() || (report.fail() && !report.eof())) {
        std::cerr << "symbolize: could not read report\n";
        return 1;
    }
    report.close();

    std::vector<memguard::cli::ReportedFrame> frames;
    std::string format;
    if (!memguard::cli::parse_symbolization_report(std::string_view(input.data(), bytes_read), &frames, &format)) {
        std::cerr << "symbolize: invalid report (expected schema-v1 JSON or SARIF 2.1.0 with valid stack frames)\n";
        return 1;
    }
    for (const auto& frame : frames) {
        if (!memguard::cli::checked_module_offset(frame)) continue;
        const auto mapping = mappings.find(frame.module_base);
        if (mapping != mappings.end()) mapping->second.matched = true;
    }
    if (std::any_of(mappings.begin(), mappings.end(), [](const auto& entry) { return !entry.second.matched; })) {
        std::cerr << "symbolize: supplied module base is not present in the report\n";
        return 2;
    }

#if !defined(MEMGUARD_HAS_LINUX_SYMBOLIZATION) && !defined(MEMGUARD_HAS_WINDOWS_SYMBOLIZATION)
    if (!mappings.empty()) {
        std::cerr << "symbolize: offline symbolization unavailable in this build\n";
        return 1;
    }
#endif

    std::vector<memguard::cli::SymbolizedFrame> results;
    results.reserve(frames.size());
    for (const auto& frame : frames) {
        auto& result = results.emplace_back();
        result.frame = frame;
#if defined(MEMGUARD_HAS_LINUX_SYMBOLIZATION) || defined(MEMGUARD_HAS_WINDOWS_SYMBOLIZATION)
        const auto mapping = mappings.find(frame.module_base);
        // A saved PC points just beyond the call. Leave the raw PC and offset
        // in the result, and look up the preceding byte within the same image.
        if (mapping == mappings.end() || frame.address <= frame.module_base) continue;

        auto symbol = memguard::symbol::symbolize_image(
            mapping->second.image, frame.module_base, frame.address - 1);
        if (symbol.status == memguard::symbol::SymbolizationStatus::invalid) {
            std::cerr << "symbolize: frame offset is outside the mapped image or overflows its address range\n";
            return 1;
        }
        if (symbol.status == memguard::symbol::SymbolizationStatus::resolved) {
            result.status = memguard::cli::SymbolizationStatus::resolved;
            result.function = std::move(symbol.function);
            result.file = std::move(symbol.file);
            result.line = symbol.line;
        }
#endif
    }

    std::string output;
    if (!memguard::cli::build_symbolization_report(format, results, &output)) {
        std::cerr << "symbolize: result exceeds 1 MiB or could not be encoded\n";
        return 1;
    }

    if (output_path.empty()) {
        std::cout.write(output.data(), static_cast<std::streamsize>(output.size())).flush();
        if (std::cout) return 0;
        std::cerr << "symbolize: could not write result to standard output\n";
        return 1;
    }

    std::error_code error;
    const auto destination = std::filesystem::status(output_path, error);
    if (error && error != std::errc::no_such_file_or_directory) {
        std::cerr << "symbolize: could not check output path\n";
        return 1;
    }
    if (std::filesystem::exists(destination)) {
        if (std::filesystem::equivalent(source_path, output_path, error)) {
            std::cerr << "symbolize: output must be separate from the source report\n";
            return 1;
        }
        if (error) {
            std::cerr << "symbolize: could not check output path\n";
            return 1;
        }
    }
    if (memguard::report::write_report_atomically(output_path, output)) return 0;
    std::cerr << "symbolize: could not write output file\n";
    return 1;
}

int show_capabilities() {
    const auto capabilities = memguard::platform::memory_capabilities();
    std::cout << "memguard " MEMGUARD_VERSION " capabilities\n"
              << "platform: " << platform_name() << '\n'
              << "architecture: " << architecture_name() << '\n'
              << "page size: " << capabilities.page_size << " bytes\n"
              << "allocation granularity: " << capabilities.allocation_granularity
              << " bytes\n"
              << "non-executable virtual-memory pages: "
              << (capabilities.non_executable_pages ? "available" : "unavailable") << '\n'
              << "allocator: small slabs through 2 KiB; medium spans above 2 KiB through 64 KiB; "
                 "dedicated mappings for guarded and larger requests\n"
              << "stack traces: bounded raw return addresses and module bases; offline symbolization "
              << symbolization_capability() << '\n'
              << "allocator thresholds: provisional; guarded and quarantine coverage depends on profile\n"
              << "runtime protection profiles: partial; see DESIGN.md for uncovered requirements\n";
    return capabilities.page_size != 0 && capabilities.allocation_granularity != 0 ? 0 : 1;
}

int run_doctor() {
    const auto capabilities = memguard::platform::memory_capabilities();
    std::cout << "memguard doctor\n"
              << "platform: " << platform_name() << ' ' << architecture_name() << '\n';
    if (capabilities.page_size == 0 || capabilities.allocation_granularity == 0 ||
        !capabilities.non_executable_pages) {
        std::cerr << "doctor: required virtual-memory capabilities are unavailable\n";
        return 1;
    }

    memguard::platform::VirtualRegion region;
    if (!memguard::platform::reserve(capabilities.page_size, &region)) {
        std::cerr << "doctor: could not reserve a virtual-memory page\n";
        return 1;
    }
    if (!memguard::platform::commit(region, 0, capabilities.page_size)) {
        std::cerr << "doctor: could not commit a virtual-memory page\n";
        return 1;
    }
    if (!memguard::platform::protect(region, 0, capabilities.page_size,
                                     memguard::platform::PageAccess::no_access)) {
        std::cerr << "doctor: could not change page access to no-access\n";
        return 1;
    }
    if (!memguard::platform::protect(region, 0, capabilities.page_size,
                                     memguard::platform::PageAccess::read_write)) {
        std::cerr << "doctor: could not restore read-write page access\n";
        return 1;
    }
    if (!memguard::platform::release(&region)) {
        std::cerr << "doctor: could not release the virtual-memory page\n";
        return 1;
    }

    std::cout << "virtual memory: reserve, commit, protection changes, and release passed\n"
              << "allocator and runtime: not exercised by this check\n";
    return 0;
}

bool read_config_file(const char* path,
                      std::array<char, kMaximumConfigBytes + 1>* const buffer,
                      std::size_t* const length) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        std::cerr << "config validate: cannot open file\n";
        return false;
    }

    file.read(buffer->data(), static_cast<std::streamsize>(buffer->size()));
    const auto bytes_read = file.gcount();
    if (bytes_read < 0 || static_cast<std::uint64_t>(bytes_read) > kMaximumConfigBytes) {
        std::cerr << "config validate: file exceeds the 64 KiB limit\n";
        return false;
    }
    if (file.bad() || (file.fail() && !file.eof())) {
        std::cerr << "config validate: failed while reading file\n";
        return false;
    }
    *length = static_cast<std::size_t>(bytes_read);
    return true;
}

int validate_config(const char* path) {
    std::array<char, kMaximumConfigBytes + 1> buffer{};
    std::size_t length = 0;
    if (!read_config_file(path, &buffer, &length)) {
        return 1;
    }

    memguard::policy::RuntimeConfig config{};
    memguard::policy::ConfigError error{};
    if (!memguard::policy::parse_config(std::string_view(buffer.data(), length), &config, &error)) {
        std::cerr << "config validate: ";
        if (error.line != 0) {
            std::cerr << "line " << error.line << ": ";
        }
        std::cerr << (error.message[0] != '\0' ? error.message.data() : "invalid configuration")
                  << '\n';
        return 1;
    }

    std::cout << "configuration valid (schema " << config.schema_version
              << ", profile " << profile_name(config.profile) << ")\n";
    return 0;
}

int report_command(const int argc, char** const argv) {
    std::string_view format;
    const char* config_path = nullptr;
    for (int index = 2; index < argc; ++index) {
        const std::string_view option(argv[index]);
        if (option == "--format" && index + 1 < argc && format.empty()) {
            format = argv[++index];
        } else if (option == "--config" && index + 1 < argc && config_path == nullptr) {
            config_path = argv[++index];
        } else {
            std::cerr << "report: expected --format json|sarif [--config FILE]\n";
            return 2;
        }
    }
    if (format != "json" && format != "sarif") {
        std::cerr << "report: format must be json or sarif\n";
        return 2;
    }

    memguard::policy::RuntimeConfig config{};
    if (config_path != nullptr) {
        std::array<char, kMaximumConfigBytes + 1> config_buffer{};
        std::size_t config_length = 0;
        std::ifstream config_file(config_path, std::ios::binary);
        if (!config_file) {
            std::cerr << "report: cannot open config file\n";
            return 1;
        }
        config_file.read(config_buffer.data(), static_cast<std::streamsize>(config_buffer.size()));
        const auto config_bytes = config_file.gcount();
        if (config_bytes < 0 || static_cast<std::size_t>(config_bytes) > kMaximumConfigBytes) {
            std::cerr << "report: config file exceeds the 64 KiB limit\n";
            return 1;
        }
        if (config_file.bad() || (config_file.fail() && !config_file.eof())) {
            std::cerr << "report: could not read config file\n";
            return 1;
        }
        config_length = static_cast<std::size_t>(config_bytes);
        memguard::policy::ConfigError config_error{};
        if (!memguard::policy::parse_config(
                std::string_view(config_buffer.data(), config_length), &config, &config_error)) {
            std::cerr << "report: invalid config";
            if (config_error.line != 0) std::cerr << " at line " << config_error.line;
            if (config_error.message[0] != '\0') std::cerr << ": " << config_error.message.data();
            std::cerr << '\n';
            return 1;
        }
    }

    const std::uint64_t bounded_limit = std::min<std::uint64_t>(
        config.max_report_bytes, static_cast<std::uint64_t>(kMaximumReportBytes));
    const std::filesystem::path report_path = std::filesystem::path(config.report_output) /
        (format == "json" ? "memguard-report.json" : "memguard-report.sarif");
    std::ifstream report_file(report_path, std::ios::binary);
    if (!report_file) {
        std::cerr << "report: cannot open persisted report\n";
        return 1;
    }
    std::string output(static_cast<std::size_t>(bounded_limit) + 1, '\0');
    report_file.read(output.data(), static_cast<std::streamsize>(output.size()));
    const auto bytes_read = report_file.gcount();
    if (bytes_read < 0 || static_cast<std::uint64_t>(bytes_read) > bounded_limit) {
        std::cerr << (config.max_report_bytes < kMaximumReportBytes
            ? "report: persisted report exceeds configured byte limit\n"
            : "report: persisted report exceeds the 1 MiB read limit\n");
        return 1;
    }
    if (report_file.bad() || (report_file.fail() && !report_file.eof())) {
        std::cerr << "report: could not read persisted report\n";
        return 1;
    }
    output.resize(static_cast<std::size_t>(bytes_read));
    std::cout.write(output.data(), static_cast<std::streamsize>(output.size()));
    if (!std::cout) {
        std::cerr << "report: could not write report to standard output\n";
        return 1;
    }
    return 0;
}

} // namespace

int main(const int argc, char** const argv) {
    if (argc == 1) {
        print_usage(std::cerr);
        return 2;
    }

    const std::string_view command(argv[1]);
    if (command == "help" || command == "--help" || command == "-h") {
        if (argc != 2) {
            print_usage(std::cerr);
            return 2;
        }
        print_usage(std::cout);
        return 0;
    }
    if (command == "version" || command == "--version" || command == "-V") {
        if (argc != 2) {
            print_usage(std::cerr);
            return 2;
        }
        std::cout << "memguard " MEMGUARD_VERSION << '\n';
        return 0;
    }
    if (command == "capabilities") {
        if (argc != 2) {
            print_usage(std::cerr);
            return 2;
        }
        return show_capabilities();
    }
    if (command == "doctor") {
        if (argc != 2) {
            print_usage(std::cerr);
            return 2;
        }
        return run_doctor();
    }
    if (command == "benchmark") {
        return benchmark_command(argc, argv);
    }
    if (command == "symbolize") {
        try {
            return symbolize_report(argc, argv);
        } catch (...) {
            std::cerr << "symbolize: could not process report or paths\n";
            return 1;
        }
    }
    if (command == "report") {
        return report_command(argc, argv);
    }
    if (command == "run") {
        return memguard::cli::run_command(argc, argv);
    }
    if (command == "inspect" && argc == 3) {
        return inspect_report(argv[2]);
    }
    if (command == "config" && argc == 4 && std::string_view(argv[2]) == "validate") {
        return validate_config(argv[3]);
    }

    print_usage(std::cerr);
    std::cerr << "memguard: unknown command or invalid arguments\n";
    return 2;
}
