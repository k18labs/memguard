#include "process_runner.hpp"

#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string_view>
#include <thread>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <fcntl.h>
#include <io.h>
#else
#include <csignal>
#endif

#if defined(_MSC_VER) && defined(_DEBUG) && defined(_M_X64) && !defined(__SANITIZE_ADDRESS__)
#include <crtdbg.h>
#endif

namespace {

using namespace std::chrono_literals;
using namespace memguard::benchmark;

int child_mode() {
    const char* const fixture = std::getenv("MEMGUARD_BENCH_TEST_MODE");
    if (fixture == nullptr) return 3;
    const std::string_view mode(fixture);
    if (mode == "preload-check") {
        const char* const preload_marker = std::getenv("MEMGUARD_BENCH_PRELOAD_FIXTURE");
        if (preload_marker == nullptr || std::string_view(preload_marker) != "loaded") return 4;
    }
    if (mode == "timeout") std::this_thread::sleep_for(15s);
    if (mode == "failure") std::fputs("worker fixture failure detail\n", stderr);
    if (mode == "terminate") {
        // End the fixture without invoking a Debug CRT assertion dialog or writing a record.
#ifdef _WIN32
        TerminateProcess(GetCurrentProcess(), 1);
#else
        std::raise(SIGKILL);
#endif
        return 0;
    }

#ifdef _WIN32
    if (_setmode(_fileno(stdout), _O_BINARY) == -1) return 3;
#endif
    BenchmarkWorkerRecord record{};
    record.status = mode == "bad-status" ? 1 : 0;
    record.elapsed_ns = 42;
    record.operations = 8;
    record.sample_count = 8;
    record.latency_samples.fill(2);
    record.p50_ns = 2;
    record.p95_ns = 2;
    record.p99_ns = 2;
    if (mode == "wrong-version") ++record.protocol_version;
    if (mode == "wrong-size") --record.record_size;
    if (mode == "wrong-operations") ++record.operations;
    if (mode == "invalid-native-stats") {
        record.allocator_native_stats_at_staged_holes.backend = AllocatorNativeBackend::mimalloc;
        record.allocator_native_stats_at_staged_holes.available_fields = AllocatorNativeStats::malloc_normal_available;
        record.allocator_native_stats_at_staged_holes.value1 = 1024;
    }
    const auto size = sizeof(record) - (mode == "truncated" ? 1 : 0);
    if (std::fwrite(&record, 1, size, stdout) != size) return 3;
    if (mode == "excess") {
        std::array<char, 4096> extra{};
        for (int block = 0; block < 512; ++block) {
            if (std::fwrite(extra.data(), 1, extra.size(), stdout) != extra.size()) return 3;
        }
    }
    return mode == "failure" ? 1 : 0;
}

bool check(const bool condition, const std::string_view name) {
    if (!condition) std::cerr << "Failed: " << name << '\n';
    return condition;
}

#if defined(_MSC_VER) && defined(_DEBUG) && defined(_M_X64) && !defined(__SANITIZE_ADDRESS__)
std::size_t crt_request_size = 0;
void* crt_expected_free = nullptr;
bool crt_matching_free = false;

int __cdecl observe_crt_allocation(const int type, void* const pointer, const std::size_t size,
                                  int, long, const unsigned char*, int) {
    if (type == _HOOK_ALLOC) crt_request_size = size;
    if (type == _HOOK_FREE && pointer == crt_expected_free) crt_matching_free = true;
    return TRUE;
}

bool check_native_malloc(const AllocatorAdapter& system) {
    constexpr std::size_t bytes = 63;
    constexpr std::size_t alignment = 16;
    const auto previous_hook = _CrtSetAllocHook(observe_crt_allocation);
    void* const allocation = system.allocate(bytes, alignment);
    crt_expected_free = allocation;
    const bool freed = allocation != nullptr && system.deallocate(allocation, bytes, alignment);
    _CrtSetAllocHook(previous_hook);
    return check(freed && crt_request_size == bytes && crt_matching_free,
                 "16-byte system allocation uses matching native malloc and free");
}
#endif

bool check_system_alignment() {
    const auto* const system = find_allocator_adapter("system_malloc");
    if (!check(system != nullptr, "system allocator is registered")) return false;
    bool ok = true;
#if defined(_MSC_VER) && defined(_DEBUG) && defined(_M_X64) && !defined(__SANITIZE_ADDRESS__)
    ok &= check_native_malloc(*system);
#endif
    constexpr std::size_t bytes = 63;
    constexpr std::size_t alignment = 64;
    void* const allocation = system->allocate(bytes, alignment);
    ok &= check(allocation != nullptr && reinterpret_cast<std::uintptr_t>(allocation) % alignment == 0,
                "system supports alignment above native malloc");
    if (allocation != nullptr) {
        ok &= check(system->deallocate(allocation, bytes, alignment), "system pairs over-aligned free");
    }
    return ok;
}

} // namespace

int main(const int argc, char** const argv) {
    if (argc > 1 && std::string_view(argv[1]) == kBenchmarkWorkerCommand) return child_mode();
    if (argc != 2 && argc != 3) return 2;

    const auto fixture = std::filesystem::absolute(argv[0]);
    const auto cli = std::filesystem::absolute(argv[1]);
    BenchmarkWorkerRequest request{kBenchmarkProtocolVersion, "pair", "system_malloc", 8, 1, 0};
    BenchmarkWorkerRecord record{};
    bool ok = check_system_alignment();
    const auto run = [&](const std::string_view mode, const std::chrono::milliseconds timeout = 5s) {
        const EnvironmentOverride environment{"MEMGUARD_BENCH_TEST_MODE", mode};
        return launch_benchmark_worker(fixture, request, timeout, std::span(&environment, 1), &record);
    };
    using Result = WorkerLaunchResult;
    ok &= check(run("valid") == Result::success && record.elapsed_ns == 42 &&
                    record.operations == 8 && record.p99_ns == 2,
                "capture valid record from child-only environment");
    ok &= check(std::getenv("MEMGUARD_BENCH_TEST_MODE") == nullptr, "preserve parent environment");
#if defined(__linux__)
    if (argc == 3) {
        const char* const original_marker = std::getenv("MEMGUARD_BENCH_PRELOAD_FIXTURE");
        const std::string original_marker_value = original_marker == nullptr ? "" : original_marker;
        const char* const original_preload = std::getenv("LD_PRELOAD");
        const std::string original_preload_value = original_preload == nullptr ? "" : original_preload;
        std::array<EnvironmentOverride, 2> preload_environment{{
            {"MEMGUARD_BENCH_TEST_MODE", "preload-check"}, {"LD_PRELOAD", argv[2]}}};
        ok &= check(launch_benchmark_worker(fixture, request, 5s, preload_environment, &record) == Result::success,
                    "preload fixture is loaded only in benchmark child");
        const char* const marker_after = std::getenv("MEMGUARD_BENCH_PRELOAD_FIXTURE");
        const char* const preload_after = std::getenv("LD_PRELOAD");
        ok &= check((marker_after == nullptr ? "" : marker_after) == original_marker_value &&
                        (preload_after == nullptr ? "" : preload_after) == original_preload_value,
                    "preload fixture does not modify parent environment");
    }
#endif
    ok &= check(run("wrong-version") == Result::invalid_record, "reject wrong version");
    ok &= check(run("wrong-size") == Result::invalid_record, "reject wrong size");
    ok &= check(run("bad-status") == Result::invalid_record, "reject failed record status");
    ok &= check(run("wrong-operations") == Result::invalid_record, "reject wrong operation count");
    ok &= check(run("invalid-native-stats") == Result::invalid_record, "reject native stats on non-fragmentation request");
    ok &= check(run("truncated") == Result::invalid_record, "reject truncated record");
    ok &= check(run("excess") == Result::invalid_record, "bound output from noisy child");
    std::string child_diagnostic;
    ok &= check(launch_benchmark_worker(fixture, request, 5s,
                    std::array<EnvironmentOverride, 1>{{{"MEMGUARD_BENCH_TEST_MODE", "failure"}}},
                    &record, &child_diagnostic) == Result::child_failed &&
                    child_diagnostic.find("worker fixture failure detail") != std::string::npos,
                "capture bounded stderr when worker exits unsuccessfully");
    ok &= check(run("terminate") == Result::child_failed, "reject abnormal termination");
    ok &= check(run("timeout", 100ms) == Result::timed_out, "terminate timed-out child");
    ok &= check(launch_benchmark_worker(fixture / "missing", request, 1s, {}, &record) ==
                    Result::launch_failed,
                "detect executable startup failure");

    request.iterations = 4096;
    request.threads = 2;
    ok &= check(launch_benchmark_worker(cli, request, 15s, {}, &record) == Result::success &&
                    record.operations == 8192 && record.sample_count == 1024 &&
                    record.allocator_memory.available == 0,
                "measure system backend within total sample cap");
    request.workload = "churn";
    request.allocator = "memguard";
    request.iterations = 8;
    ok &= check(launch_benchmark_worker(cli, request, 15s, {}, &record) == Result::success &&
                    record.operations == 16 && record.allocator_memory.available == 1 &&
                    record.allocator_memory.live_allocations == 0,
                "measure memguard churn and free live set");
    request.workload = "fragmentation";
    request.allocator = "memguard_thread_cache";
    request.iterations = 8;
    request.threads = 1;
    ok &= check(launch_benchmark_worker(cli, request, 15s, {}, &record) == Result::success &&
                    record.allocator_fragmentation_stage.available == 1 &&
                    record.allocator_fragmentation_stage.live_allocations == 256 &&
                    (record.memory_flags & BenchmarkWorkerRecord::rss_before_staging_available) != 0 &&
                    (record.memory_flags & BenchmarkWorkerRecord::rss_at_staged_holes_available) != 0 &&
                    record.rss_before_staging_bytes != 0 &&
                    record.rss_at_staged_holes_bytes != 0 &&
                    record.payload_capacity_sample.available == 1 &&
                    record.payload_capacity_sample.allocation_count == kFragmentationPopulation &&
                    record.payload_capacity_sample.usable_payload_bytes >=
                        record.payload_capacity_sample.requested_bytes,
                "measure staged fragmentation and post-timing payload capacity with thread cache enabled");
    request.allocator = "memguard_balanced";
    ok &= check(launch_benchmark_worker(cli, request, 15s, {}, &record) == Result::success &&
                    record.allocator_fragmentation_stage.available == 1 &&
                    record.allocator_fragmentation_stage.live_allocations == 256 &&
                    (record.memory_flags & BenchmarkWorkerRecord::rss_before_staging_available) != 0 &&
                    (record.memory_flags & BenchmarkWorkerRecord::rss_at_staged_holes_available) != 0 &&
                    record.rss_before_staging_bytes != 0 &&
                    record.rss_at_staged_holes_bytes != 0 &&
                    record.payload_capacity_sample.available == 1 &&
                    record.payload_capacity_sample.allocation_count == kFragmentationPopulation &&
                    record.payload_capacity_sample.usable_payload_bytes >=
                        record.payload_capacity_sample.requested_bytes,
                "measure staged fragmentation and post-timing payload capacity with balanced profile");
    request.allocator = "system_malloc";
    ok &= check(launch_benchmark_worker(cli, request, 15s, {}, &record) == Result::success &&
                    (record.memory_flags & BenchmarkWorkerRecord::rss_before_staging_available) != 0 &&
                    (record.memory_flags & BenchmarkWorkerRecord::rss_at_staged_holes_available) != 0 &&
                    record.rss_before_staging_bytes != 0 &&
                    record.rss_at_staged_holes_bytes != 0 &&
                    record.allocator_fragmentation_stage.available == 0,
                "measure comparable process residency at staged holes for system allocation");
    if (sqlite_workload_available()) {
        request.workload = "sqlite";
        request.allocator = "system_malloc";
        request.iterations = 128;
        request.threads = 1;
        BenchmarkWorkerRecord system_sqlite{};
        ok &= check(launch_benchmark_worker(cli, request, 15s, {}, &system_sqlite) == Result::success &&
                        system_sqlite.request_count == 128 && system_sqlite.update_count == 26 &&
                        system_sqlite.allocation_count > 0,
                    "measure SQLite through system allocator in its child worker");
        request.allocator = "memguard";
        ok &= check(launch_benchmark_worker(cli, request, 15s, {}, &record) == Result::success &&
                        record.request_count == 128 && record.update_count == 26 &&
                        record.allocation_count == system_sqlite.allocation_count &&
                        record.checksum == system_sqlite.checksum &&
                        record.allocator_memory.live_allocations == 0,
                    "measure matching SQLite work through memguard and release all allocations");
        request.threads = 2;
        ok &= check(!valid_worker_request(request), "reject multi-thread SQLite worker requests");
    }
    request.workload = "unsupported";
    ok &= check(launch_benchmark_worker(cli, request, 15s, {}, &record) == Result::child_failed,
                "reject unsupported worker request");
    return ok ? 0 : 1;
}
