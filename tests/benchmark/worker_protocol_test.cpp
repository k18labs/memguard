#include "process_runner.hpp"

#include <array>
#include <chrono>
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

namespace {

using namespace std::chrono_literals;
using namespace memguard::benchmark;

int child_mode() {
    const char* const fixture = std::getenv("MEMGUARD_BENCH_TEST_MODE");
    if (fixture == nullptr) return 3;
    const std::string_view mode(fixture);
    if (mode == "timeout") std::this_thread::sleep_for(15s);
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

} // namespace

int main(const int argc, char** const argv) {
    if (argc > 1 && std::string_view(argv[1]) == kBenchmarkWorkerCommand) return child_mode();
    if (argc != 2) return 2;

    const auto fixture = std::filesystem::absolute(argv[0]);
    const auto cli = std::filesystem::absolute(argv[1]);
    BenchmarkWorkerRequest request{kBenchmarkProtocolVersion, "pair", "system_malloc", 8, 1, 0};
    BenchmarkWorkerRecord record{};
    bool ok = true;
    const auto run = [&](const std::string_view mode, const std::chrono::milliseconds timeout = 5s) {
        const EnvironmentOverride environment{"MEMGUARD_BENCH_TEST_MODE", mode};
        return launch_benchmark_worker(fixture, request, timeout, std::span(&environment, 1), &record);
    };
    using Result = WorkerLaunchResult;
    ok &= check(run("valid") == Result::success && record.elapsed_ns == 42 &&
                    record.operations == 8 && record.p99_ns == 2,
                "capture valid record from child-only environment");
    ok &= check(std::getenv("MEMGUARD_BENCH_TEST_MODE") == nullptr, "preserve parent environment");
    ok &= check(run("wrong-version") == Result::invalid_record, "reject wrong version");
    ok &= check(run("wrong-size") == Result::invalid_record, "reject wrong size");
    ok &= check(run("bad-status") == Result::invalid_record, "reject failed record status");
    ok &= check(run("wrong-operations") == Result::invalid_record, "reject wrong operation count");
    ok &= check(run("truncated") == Result::invalid_record, "reject truncated record");
    ok &= check(run("excess") == Result::invalid_record, "bound output from noisy child");
    ok &= check(run("failure") == Result::child_failed, "require zero exit status");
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
    request.workload = "unsupported";
    ok &= check(launch_benchmark_worker(cli, request, 15s, {}, &record) == Result::child_failed,
                "reject unsupported worker request");
    return ok ? 0 : 1;
}
