#pragma once

#include "worker.hpp"

#include <chrono>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>

namespace memguard::benchmark {

struct EnvironmentOverride {
    // UTF-8 on Windows; names and values cannot contain embedded nulls.
    std::string_view name;
    std::string_view value;
};

enum class WorkerLaunchResult {
    success,
    launch_failed,
    child_failed,
    timed_out,
    invalid_record,
};

[[nodiscard]] std::filesystem::path benchmark_executable_path();
[[nodiscard]] WorkerLaunchResult launch_benchmark_worker(
    const std::filesystem::path& executable, const BenchmarkWorkerRequest& request,
    std::chrono::milliseconds timeout, std::span<const EnvironmentOverride> environment,
    BenchmarkWorkerRecord* result, std::string* child_diagnostic = nullptr);

} // namespace memguard::benchmark
