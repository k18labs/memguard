#include "memguard/platform/virtual_memory.hpp"
#include "memguard/policy/config.hpp"
#include "memguard/report/json_report.hpp"
#include "memguard/trace/event_buffer.hpp"
#include "launcher.hpp"
#include "process_memory.hpp"
#include "symbolization_report.hpp"
#include "../benchmark/process_runner.hpp"
#include "../report/atomic_report.hpp"

#if defined(MEMGUARD_HAS_LINUX_SYMBOLIZATION) || defined(MEMGUARD_HAS_WINDOWS_SYMBOLIZATION)
#include "symbolizer.hpp"
#endif

#include <algorithm>
#include <array>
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
#include <locale>
#include <sstream>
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
constexpr std::size_t kDefaultBenchmarkRepeats = 5;
constexpr std::size_t kMaximumBenchmarkRepeats = 25;
constexpr std::size_t kDefaultBenchmarkThreads = 1;
namespace benchmark = memguard::benchmark;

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
              "  memguard benchmark [--iterations COUNT] [--repeats COUNT] [--threads COUNT] [--workload pair|churn|request-cache|route-index|fragmentation|sqlite] [--allocator NAME ...]\n"
              "  memguard benchmark --list-allocators\n";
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

void print_json_string(std::ostream& output, const std::string_view value) {
    constexpr char hex[] = "0123456789abcdef";
    output.put('"');
    for (const unsigned char character : value) {
        switch (character) {
        case '"': output << "\\\""; break;
        case '\\': output << "\\\\"; break;
        case '\b': output << "\\b"; break;
        case '\f': output << "\\f"; break;
        case '\n': output << "\\n"; break;
        case '\r': output << "\\r"; break;
        case '\t': output << "\\t"; break;
        default:
            if (character < 0x20) {
                output << "\\u00" << hex[character >> 4] << hex[character & 0x0f];
            } else {
                output.put(static_cast<char>(character));
            }
        }
    }
    output.put('"');
}

const char* worker_error(const benchmark::WorkerLaunchResult result) noexcept {
    using Result = benchmark::WorkerLaunchResult;
    switch (result) {
    case Result::launch_failed: return "could not start worker";
    case Result::child_failed: return "worker exited unsuccessfully";
    case Result::timed_out: return "worker exceeded the 120-second timeout";
    case Result::invalid_record: return "worker returned an invalid result";
    case Result::success: break;
    }
    return "unexpected worker result";
}

void print_process_memory(std::ostream& output, const std::uint32_t availability,
                          const std::uint64_t before, const std::uint64_t after,
                          const std::uint64_t peak) {
    using Record = benchmark::BenchmarkWorkerRecord;
    const auto print_value = [&](const std::uint32_t flag, const std::uint64_t value) {
        if ((availability & flag) != 0) output << value;
        else output << "null";
    };
    output << "{\"rss_before_bytes\":";
    print_value(Record::rss_before_available, before);
    output << ",\"rss_after_bytes\":";
    print_value(Record::rss_after_available, after);
    output << ",\"peak_rss_bytes\":";
    print_value(Record::peak_rss_available, peak);
    output << '}';
}

void print_allocator_memory(std::ostream& output, const benchmark::AllocatorMemoryStats& statistics) {
    if (statistics.available == 0) {
        output << "null";
        return;
    }
    output << "{\"peak_live_requested_bytes\":" << statistics.peak_live_bytes
           << ",\"live_allocations_after_run\":" << statistics.live_allocations
           << ",\"live_bytes_after_run\":" << statistics.live_bytes
           << ",\"quarantined_bytes_after_run\":" << statistics.quarantined_bytes
           << ",\"span_free_bytes_after_run\":" << statistics.span_free_bytes
           << ",\"span_largest_free_range_bytes_after_run\":" << statistics.span_largest_free_range_bytes
           << ",\"span_fragmented_free_bytes_after_run\":" << statistics.span_fragmented_free_bytes
           << ",\"reserved_virtual_bytes_after_run\":" << statistics.reserved_virtual_bytes
           << ",\"reserved_overhead_and_free_estimate_bytes_after_run\":"
           << statistics.reserved_overhead_and_free_estimate_bytes << '}';
}

void print_fragmentation_stage(std::ostream& output, const benchmark::AllocatorMemoryStats& statistics) {
    if (statistics.available == 0) {
        output << "null";
        return;
    }
    output << "{\"live_allocations\":" << statistics.live_allocations
           << ",\"live_bytes\":" << statistics.live_bytes
           << ",\"span_free_bytes\":" << statistics.span_free_bytes
           << ",\"span_largest_free_range_bytes\":" << statistics.span_largest_free_range_bytes
           << ",\"span_fragmented_free_bytes\":" << statistics.span_fragmented_free_bytes
           << ",\"reserved_virtual_bytes\":" << statistics.reserved_virtual_bytes << '}';
}

void print_native_allocator_stats(std::ostream& output, const benchmark::AllocatorNativeStats& stats) {
    if (stats.backend == benchmark::AllocatorNativeBackend::none) { output << "null"; return; }
    const auto value = [&](const std::uint32_t bit, const std::uint64_t number) {
        if ((stats.available_fields & bit) == 0) output << "null";
        else output << number;
    };
    if (stats.backend == benchmark::AllocatorNativeBackend::mimalloc) {
        output << "{\"backend\":\"mimalloc\",\"malloc_normal_current_bytes\":";
        value(benchmark::AllocatorNativeStats::malloc_normal_available, stats.value0);
        output << ",\"malloc_huge_current_bytes\":";
        value(benchmark::AllocatorNativeStats::malloc_huge_available, stats.value1);
        output << ",\"reserved_current_bytes\":";
        value(benchmark::AllocatorNativeStats::reserved_available, stats.value2);
        output << ",\"committed_current_bytes\":";
        value(benchmark::AllocatorNativeStats::committed_available, stats.value3);
    } else {
        output << "{\"backend\":\"jemalloc\",\"stats_allocated_bytes\":";
        value(benchmark::AllocatorNativeStats::allocated_available, stats.value0);
        output << ",\"stats_active_bytes\":";
        value(benchmark::AllocatorNativeStats::active_available, stats.value1);
        output << ",\"stats_resident_bytes\":";
        value(benchmark::AllocatorNativeStats::resident_available, stats.value2);
        output << ",\"stats_mapped_bytes\":";
        value(benchmark::AllocatorNativeStats::mapped_available, stats.value3);
        output << ",\"stats_retained_bytes\":";
        value(benchmark::AllocatorNativeStats::retained_available, stats.value4);
    }
    output << '}';
}
void print_payload_capacity_sample(
    std::ostream& output, const benchmark::BenchmarkWorkerRecord::PayloadCapacitySample& sample) {
    if (sample.available == 0) {
        output << "null";
        return;
    }
    output << "{\"allocation_count\":" << sample.allocation_count
           << ",\"requested_bytes\":" << sample.requested_bytes
           << ",\"usable_payload_bytes\":" << sample.usable_payload_bytes
           << ",\"payload_capacity_slack_bytes\":"
           << (sample.usable_payload_bytes - sample.requested_bytes) << '}';
}

void print_staged_process_residency(std::ostream& output,
                                    const benchmark::BenchmarkWorkerRecord& record) {
    const bool before_available =
        (record.memory_flags & benchmark::BenchmarkWorkerRecord::rss_before_staging_available) != 0;
    const bool holes_available =
        (record.memory_flags & benchmark::BenchmarkWorkerRecord::rss_at_staged_holes_available) != 0;
    output << "{\"resident_before_staging_bytes\":";
    if (before_available) output << record.rss_before_staging_bytes;
    else output << "null";
    output << ",\"resident_at_staged_holes_bytes\":";
    if (holes_available) output << record.rss_at_staged_holes_bytes;
    else output << "null";
    output << ",\"resident_delta_bytes\":";
    if (!before_available || !holes_available) {
        output << "null";
    } else if (record.rss_at_staged_holes_bytes >= record.rss_before_staging_bytes) {
        output << record.rss_at_staged_holes_bytes - record.rss_before_staging_bytes;
    } else {
        output << '-' << record.rss_before_staging_bytes - record.rss_at_staged_holes_bytes;
    }
    output << '}';
}

void print_benchmark_result(std::ostream& output, const benchmark::AllocatorAdapter& allocator,
                            const bool churn, const bool request_cache, const bool route_index,
                            const bool fragmentation, const bool sqlite,
                            const std::size_t threads,
                            const std::vector<benchmark::BenchmarkWorkerRecord>& runs) {
    const bool application_workload = request_cache || route_index || sqlite;
    const bool logical_workload = application_workload || fragmentation;
    const char* const rate_key = fragmentation ? "fragmentation_probes_per_second" : (application_workload ? "requests_per_second" : (churn
        ? "live_set_rotations_per_second" : "allocation_free_pairs_per_second"));
    std::vector<std::uint64_t> elapsed;
    std::vector<std::uint64_t> latency;
    elapsed.reserve(runs.size());
    latency.reserve(runs.size() * benchmark::kMaximumLatencySamples);
    for (const auto& run : runs) {
        elapsed.push_back(run.elapsed_ns);
        latency.insert(latency.end(), run.latency_samples.begin(), run.latency_samples.begin() + run.sample_count);
    }
    std::sort(elapsed.begin(), elapsed.end());
    std::sort(latency.begin(), latency.end());
    const auto median_elapsed = elapsed[elapsed.size() / 2];
    const auto median_run = std::find_if(runs.begin(), runs.end(), [median_elapsed](const auto& run) {
        return run.elapsed_ns == median_elapsed;
    });
    const auto throughput = [](const benchmark::BenchmarkWorkerRecord& run) {
        return static_cast<double>(run.operations) * 1'000'000'000.0 / static_cast<double>(run.elapsed_ns);
    };
    const auto percentile = [&](const std::size_t p) {
        return benchmark::latency_percentile(latency.data(), latency.size(), p);
    };

    output << "{\"allocator\":";
    print_json_string(output, allocator.id);
    output << ",\"protection_profile\":";
    if (allocator.protection_profile.empty()) output << "null";
    else print_json_string(output, allocator.protection_profile);
    output << ",\"allocator_version\":";
    if (allocator.version == nullptr || allocator.version() == nullptr) output << "null";
    else print_json_string(output, allocator.version());
    output << ",\"threads\":" << threads << ",\"elapsed_ns\":" << median_elapsed
           << ",\"" << rate_key << "\":" << throughput(*median_run)
           << ",\"sample_count\":" << latency.size()
           << ",\"latency_ns\":{\"p50_ns\":" << percentile(50)
           << ",\"p95_ns\":" << percentile(95) << ",\"p99_ns\":" << percentile(99)
           << '}';
    if (logical_workload) {
        output << ",\"request_count\":" << median_run->request_count
               << ",\"allocation_count\":" << median_run->allocation_count
               << ",\"eviction_count\":" << median_run->eviction_count
               << ",\"update_count\":" << median_run->update_count
               << ",\"checksum\":" << median_run->checksum;
    }
    output << ",\"allocator_memory\":";
    print_allocator_memory(output, median_run->allocator_memory);
    if (fragmentation) {
        output << ",\"allocator_fragmentation_at_staged_holes\":";
        print_fragmentation_stage(output, median_run->allocator_fragmentation_stage);
        output << ",\"allocator_native_stats_at_staged_holes\":";
        print_native_allocator_stats(output, median_run->allocator_native_stats_at_staged_holes);
        output << ",\"payload_capacity_slack_sample\":";
        print_payload_capacity_sample(output, median_run->payload_capacity_sample);
        output << ",\"staged_process_residency\":";
        print_staged_process_residency(output, *median_run);
    }
    output << ",\"runs\":[";
    for (std::size_t index = 0; index < runs.size(); ++index) {
        const auto& run = runs[index];
        if (index != 0) output << ',';
        output << "{\"elapsed_ns\":" << run.elapsed_ns << ",\"" << rate_key << "\":" << throughput(run);
        if (logical_workload) {
            output << ",\"request_count\":" << run.request_count
                   << ",\"allocation_count\":" << run.allocation_count
                   << ",\"eviction_count\":" << run.eviction_count
                   << ",\"update_count\":" << run.update_count
                   << ",\"checksum\":" << run.checksum;
        }
        output << ",\"allocator_memory\":";
        print_allocator_memory(output, run.allocator_memory);
        if (fragmentation) {
            output << ",\"allocator_fragmentation_at_staged_holes\":";
            print_fragmentation_stage(output, run.allocator_fragmentation_stage);
            output << ",\"allocator_native_stats_at_staged_holes\":";
            print_native_allocator_stats(output, run.allocator_native_stats_at_staged_holes);
            output << ",\"payload_capacity_slack_sample\":";
            print_payload_capacity_sample(output, run.payload_capacity_sample);
            output << ",\"staged_process_residency\":";
            print_staged_process_residency(output, run);
        }
        output << ",\"process_memory\":";
        print_process_memory(output, run.memory_flags, run.rss_before_bytes, run.rss_after_bytes, run.peak_rss_bytes);
        output << '}';
    }
    output << "]}";
}

int run_benchmark(const std::size_t iterations, const std::size_t repeats,
                  const std::size_t thread_count, const bool churn, const bool request_cache,
                  const bool route_index, const bool fragmentation, const bool sqlite,
                  const std::span<const std::string_view> selected_allocators,
                  const std::span<const std::pair<std::string_view, std::filesystem::path>> replacement_libraries) {
    using Record = benchmark::BenchmarkWorkerRecord;
    const auto memory_before = memguard::cli::process_memory_snapshot();
    const auto host = memguard::cli::host_metadata();
    const auto executable = benchmark::benchmark_executable_path();
    constexpr std::array<std::string_view, 2> defaults{"system_malloc", "memguard"};
    const auto allocators = selected_allocators.empty()
        ? std::span<const std::string_view>(defaults)
        : selected_allocators;
    std::vector<std::vector<Record>> results(allocators.size());
    for (auto& runs : results) runs.resize(repeats);

    benchmark::BenchmarkWorkerRequest request{
        .workload = sqlite ? "sqlite" : (fragmentation ? "fragmentation" : (request_cache ? "request_cache" : (route_index ? "route_index" : (churn ? "churn" : "pair")))),
        .iterations = iterations,
        .threads = thread_count,
    };
    for (std::size_t run = 0; run < repeats; ++run) {
        for (std::size_t offset = 0; offset < allocators.size(); ++offset) {
            const std::size_t backend = (run + offset) % allocators.size();
            request.allocator = allocators[backend];
            std::string preload_environment;
            std::string replacement_library_path;
            std::array<benchmark::EnvironmentOverride, 2> environment_overrides{};
            std::size_t environment_override_count = 0;
            std::span<const benchmark::EnvironmentOverride> environment;
#if defined(__linux__)
            const bool replacement = request.allocator == "scudo" || request.allocator == "hardened_malloc";
            const auto mapped_library = std::find_if(replacement_libraries.begin(), replacement_libraries.end(),
                [&](const auto& mapping) { return mapping.first == request.allocator; });
            if (replacement) {
                if (mapped_library == replacement_libraries.end()) {
                    std::cerr << "benchmark: replacement allocator requires a matching --allocator-library mapping\n";
                    return 1;
                }
                replacement_library_path = mapped_library->second.string();
            } else if (request.allocator == "jemalloc") {
                const char* const library_path = benchmark::allocator_worker_library_path(request.allocator);
                if (library_path == nullptr) {
                    std::cerr << "benchmark: jemalloc worker library path is unavailable\n";
                    return 1;
                }
                preload_environment = library_path;
                if (const char* const existing_preload = std::getenv("LD_PRELOAD");
                    existing_preload != nullptr && existing_preload[0] != '\0') {
                    preload_environment.push_back(':');
                    preload_environment.append(existing_preload);
                }
                environment_overrides[environment_override_count++] = {"LD_PRELOAD", preload_environment};
            }
            if (replacement) {
                preload_environment = replacement_library_path;
                if (const char* const existing_preload = std::getenv("LD_PRELOAD");
                    existing_preload != nullptr && existing_preload[0] != '\0') {
                    preload_environment.push_back(':');
                    preload_environment.append(existing_preload);
                }
                environment_overrides[environment_override_count++] = {"LD_PRELOAD", preload_environment};
                environment_overrides[environment_override_count++] = {
                    "MEMGUARD_BENCH_REPLACEMENT_LIBRARY", replacement_library_path};
            }
            environment = std::span(environment_overrides).first(environment_override_count);
#endif
            std::string child_diagnostic;
            const auto launched = benchmark::launch_benchmark_worker(
                executable, request, std::chrono::seconds(120), environment,
                &results[backend][run], &child_diagnostic);
            if (launched != benchmark::WorkerLaunchResult::success) {
                std::cerr << "benchmark: " << request.allocator << " run " << run + 1
                          << ": " << worker_error(launched);
                if (!child_diagnostic.empty()) std::cerr << ": " << child_diagnostic;
                std::cerr << '\n';
                return 1;
            }
        }
    }

    const auto memory_after = memguard::cli::process_memory_snapshot();
    const std::uint32_t memory_flags =
        (memory_before.available ? Record::rss_before_available : 0U) |
        (memory_after.available ? Record::rss_after_available | Record::peak_rss_available : 0U);
    std::ostringstream output;
    output.imbue(std::locale::classic());
    output << std::fixed << std::setprecision(2)
           << "{\"schema_version\":1,\"measurement\":\"" << ((route_index || sqlite) ? "application-workload" : (fragmentation ? "fragmentation-study" : "microbenchmark"))
           << "\",\"profile\":\"performance\","
           << "\"platform\":\"" << platform_name() << "\","
           << "\"architecture\":\"" << architecture_name() << "\",\"compiler\":";
    print_json_string(output, compiler_name());
    output << ",\"build_type\":\"" << build_type() << "\",\"host\":{\"os_version\":";
    print_json_string(output, host.os_version);
    output << ",\"cpu_model\":";
    print_json_string(output, host.cpu_model);
    output << "},\"hardware\":{\"logical_processors\":" << std::thread::hardware_concurrency() << "},"
           << "\"process_memory\":";
    print_process_memory(output, memory_flags, memory_before.resident_bytes, memory_after.resident_bytes,
                         memory_after.peak_resident_bytes);
    output << ",\"workload\":{\"operation\":\""
           << (sqlite ? "sqlite-memory-insert-select-update-delete" : (request_cache ? "request-cache-insert-lookup-update-evict" :
               (route_index ? "route-config-index-build-lookup-update" :
               (fragmentation ? "alternating-medium-span-holes" :
               (churn ? "live-set-churn" : "allocate-write-free")))
               ))
           << "\",\"live_set_allocations_per_thread\":"
           << (churn ? std::min(iterations, benchmark::kChurnLiveSetSize) : 0)
           << ",\"iterations\":" << iterations
           << ",\"iterations_per_thread\":" << iterations << ",\"threads\":" << thread_count
           << ",\"total_operations_per_run\":" << iterations * thread_count << ",\"repeats\":" << repeats
           << (sqlite
                ? ",\"database_engine\":\"SQLite\",\"database_mode\":\"in-memory\",\"request_operations\":[\"insert\",\"select\",\"update\",\"delete\"]},"
                : (request_cache
                ? ",\"key_size_bytes_range\":[3,42],\"value_size_bytes_range\":[24,128],\"cache_capacity\":32},"
                : (route_index
                    ? ",\"index_entries\":512,\"config_value_bytes_range\":[72,256],\"update_fraction\":0.2},"
                    : (fragmentation
                        ? ",\"population\":512,\"population_size_bytes_range\":[4096,16384],\"released_fraction\":0.5},"
                        : ",\"sizes_bytes\":[16,32,48,64,80,96,112,128,256,512,1024,2048,4096,8192,16384,65536]} ,"))))
           << "\"results\":[";
    for (std::size_t backend = 0; backend < allocators.size(); ++backend) {
        if (backend != 0) output << ',';
        const auto* const adapter = benchmark::find_allocator_adapter(allocators[backend]);
        if (adapter == nullptr) {
            std::cerr << "benchmark: allocator became unavailable during the run\n";
            return 1;
        }
        print_benchmark_result(output, *adapter, churn, request_cache, route_index, fragmentation, sqlite, thread_count, results[backend]);
    }
    output << "]}\n";

    constexpr std::size_t kMaximumBenchmarkResultBytes = 1024 * 1024;
    if (!output || output.view().size() > kMaximumBenchmarkResultBytes) {
        std::cerr << "benchmark: could not serialize result within 1 MiB\n";
        return 1;
    }
    std::cout << output.view();
    return std::cout ? 0 : 1;
}

int list_benchmark_allocators() {
    constexpr std::array<std::string_view, 8> names{
        "system_malloc", "memguard", "memguard_thread_cache", "memguard_balanced",
        "mimalloc", "jemalloc", "scudo", "hardened_malloc"};
    for (const auto name : names) {
        if (name == "scudo" || name == "hardened_malloc") {
            std::cout << name << "\t";
#if defined(__linux__)
            std::cout << "requires an explicit local --allocator-library mapping";
#else
            std::cout << "unavailable (Linux only)";
#endif
            std::cout << '\n';
            continue;
        }
        const auto* const adapter = benchmark::find_allocator_adapter(name);
        std::cout << name << "\t";
        if (adapter == nullptr) {
            std::cout << "unavailable";
            if (name == "mimalloc" || name == "jemalloc") {
                std::cout << " (configure with MEMGUARD_BENCH_ENABLE_OPTIONAL_ALLOCATORS=ON and install locally)";
            } else if (name == "scudo" || name == "hardened_malloc") {
                std::cout << " (Linux only; requires an explicit local library path)";
            }
        } else {
            std::cout << "available\tversion=";
            const char* const version = adapter->version == nullptr ? nullptr : adapter->version();
            if (version == nullptr) std::cout << "unknown";
            else std::cout << version;
        }
        std::cout << '\n';
    }
    return std::cout ? 0 : 1;
}

int benchmark_command(const int argc, char** const argv) {
    if (argc == 3 && std::string_view(argv[2]) == "--list-allocators") return list_benchmark_allocators();
    std::size_t iterations = kDefaultBenchmarkIterations;
    std::size_t repeats = kDefaultBenchmarkRepeats;
    std::size_t thread_count = kDefaultBenchmarkThreads;
    bool have_iterations = false;
    bool have_repeats = false;
    bool have_threads = false;
    bool have_workload = false;
    bool churn = false;
    bool request_cache = false;
    bool route_index = false;
    bool fragmentation = false;
    bool sqlite = false;
    std::vector<std::string_view> allocators;
    std::vector<std::pair<std::string_view, std::filesystem::path>> replacement_libraries;
    for (int index = 2; index < argc;) {
        const std::string_view option(argv[index++]);
        if (option == "--list-allocators") {
            std::cerr << "benchmark: --list-allocators cannot be combined with other options\n";
            return 2;
        }
        if (index >= argc) {
            std::cerr << "benchmark: missing value for " << option << '\n';
            return 2;
        }
        const std::string_view value(argv[index++]);
        if (option == "--allocator-library") {
#if defined(__linux__)
            const auto separator = value.find('=');
            if (separator == value.npos || separator == 0 || separator + 1 >= value.size()) {
                std::cerr << "benchmark: --allocator-library requires NAME=PATH\n";
                return 2;
            }
            const auto name = value.substr(0, separator);
            const bool replacement = name == "scudo" || name == "hardened_malloc";
            if (!replacement) {
                std::cerr << "benchmark: --allocator-library supports only scudo and hardened_malloc\n";
                return 2;
            }
            if (std::find_if(replacement_libraries.begin(), replacement_libraries.end(),
                    [&](const auto& mapping) { return mapping.first == name; }) != replacement_libraries.end()) {
                std::cerr << "benchmark: duplicate --allocator-library mapping\n";
                return 2;
            }
            std::error_code filesystem_error;
            const std::filesystem::path supplied_path(value.substr(separator + 1));
            if (!std::filesystem::is_regular_file(supplied_path, filesystem_error) || filesystem_error) {
                std::cerr << "benchmark: replacement library path must name a local regular file\n";
                return 2;
            }
            const auto canonical_path = std::filesystem::canonical(supplied_path, filesystem_error);
            if (filesystem_error || canonical_path.empty()) {
                std::cerr << "benchmark: replacement library path must name a local regular file\n";
                return 2;
            }
            replacement_libraries.emplace_back(name, canonical_path);
            continue;
#else
            std::cerr << "benchmark: replacement allocators are Linux-only\n";
            return 2;
#endif
        }
        if (option == "--allocator") {
            if (std::find(allocators.begin(), allocators.end(), value) != allocators.end()) {
                std::cerr << "benchmark: allocator was selected more than once: " << value << '\n';
                return 2;
            }
            if (!benchmark::is_known_allocator_name(value)) {
                std::cerr << "benchmark: unknown allocator '" << value << "'\n";
                return 2;
            }
            const bool replacement = value == "scudo" || value == "hardened_malloc";
#if !defined(__linux__)
            if (replacement) {
                std::cerr << "benchmark: replacement allocators are Linux-only\n";
                return 2;
            }
#endif
            if (!replacement && benchmark::find_allocator_adapter(value) == nullptr) {
                std::cerr << "benchmark: allocator '" << value
                          << "' is unavailable; configure with MEMGUARD_BENCH_ENABLE_OPTIONAL_ALLOCATORS=ON "
                             "and install its local development package\n";
                return 2;
            }
            allocators.push_back(value);
            continue;
        }
        if (option == "--workload") {
            if (have_workload || (value != "pair" && value != "churn" && value != "request-cache" && value != "route-index" && value != "fragmentation" && value != "sqlite")) {
                std::cerr << "benchmark: usage: memguard benchmark [--iterations COUNT] [--repeats COUNT] [--threads COUNT] [--workload pair|churn|request-cache|route-index|fragmentation|sqlite]\n";
                return 2;
            }
            if (value == "sqlite" && !benchmark::sqlite_workload_available()) {
                std::cerr << "benchmark: sqlite workload is unavailable; configure with MEMGUARD_BENCH_ENABLE_SQLITE=ON and install SQLite3 development files\n";
                return 2;
            }
            churn = value == "churn";
            request_cache = value == "request-cache";
            route_index = value == "route-index";
            fragmentation = value == "fragmentation";
            sqlite = value == "sqlite";
            have_workload = true;
            continue;
        }
        std::size_t parsed_value = 0;
        const auto parsed = std::from_chars(value.data(), value.data() + value.size(), parsed_value);
        if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size() || parsed_value == 0) {
            std::cerr << "benchmark: option values must be positive integers\n";
            return 2;
        }
        if (option == "--iterations" && !have_iterations && parsed_value <= benchmark::kMaximumBenchmarkIterations) {
            iterations = parsed_value;
            have_iterations = true;
        } else if (option == "--repeats" && !have_repeats && parsed_value <= kMaximumBenchmarkRepeats) {
            repeats = parsed_value;
            have_repeats = true;
        } else if (option == "--threads" && !have_threads && parsed_value <= benchmark::kMaximumBenchmarkThreads) {
            thread_count = parsed_value;
            have_threads = true;
        } else {
            std::cerr << "benchmark: usage: memguard benchmark [--iterations COUNT] [--repeats COUNT] [--threads COUNT] [--workload pair|churn|request-cache|route-index|fragmentation]\n";
            return 2;
        }
    }
    for (const auto& [name, path] : replacement_libraries) {
        static_cast<void>(path);
        if (std::find(allocators.begin(), allocators.end(), name) == allocators.end()) {
            std::cerr << "benchmark: --allocator-library mapping has no matching selected allocator\n";
            return 2;
        }
    }
    for (const auto name : allocators) {
        if ((name == "scudo" || name == "hardened_malloc") &&
            std::find_if(replacement_libraries.begin(), replacement_libraries.end(),
                [&](const auto& mapping) { return mapping.first == name; }) == replacement_libraries.end()) {
            std::cerr << "benchmark: selected replacement allocator requires a matching --allocator-library mapping\n";
            return 2;
        }
    }
    if (fragmentation && thread_count != 1) {
        std::cerr << "benchmark: fragmentation workload currently requires --threads 1\n";
        return 2;
    }
    if (sqlite && thread_count != 1) {
        std::cerr << "benchmark: sqlite workload currently requires --threads 1\n";
        return 2;
    }
    return run_benchmark(iterations, repeats, thread_count, churn, request_cache, route_index, fragmentation, sqlite,
                         allocators, replacement_libraries);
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
    if (command == benchmark::kBenchmarkWorkerCommand) {
        return benchmark::benchmark_worker_command(argc, argv);
    }
    if (command == "benchmark") {
        try {
            return benchmark_command(argc, argv);
        } catch (...) {
            std::cerr << "benchmark: could not complete measurement or serialize result\n";
            return 1;
        }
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
