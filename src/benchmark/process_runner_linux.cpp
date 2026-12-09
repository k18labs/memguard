#include "process_runner.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <csignal>
#include <cstring>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ;

namespace memguard::benchmark {
namespace {

class Descriptor {
public:
    explicit Descriptor(const int value) : value_(value) {}
    ~Descriptor() { close(); }
    Descriptor(const Descriptor&) = delete;
    Descriptor& operator=(const Descriptor&) = delete;

    int get() const { return value_; }
    bool reserve_standard_descriptors() {
        if (value_ > STDERR_FILENO) return true;
        const int duplicated = fcntl(value_, F_DUPFD_CLOEXEC, STDERR_FILENO + 1);
        if (duplicated == -1) return false;
        close();
        value_ = duplicated;
        return true;
    }

    void close() {
        if (value_ != -1) ::close(value_);
        value_ = -1;
    }

private:
    int value_;
};

class SpawnActions {
public:
    SpawnActions() : available_(posix_spawn_file_actions_init(&actions_) == 0) {}
    ~SpawnActions() {
        if (available_) posix_spawn_file_actions_destroy(&actions_);
    }
    SpawnActions(const SpawnActions&) = delete;
    SpawnActions& operator=(const SpawnActions&) = delete;

    posix_spawn_file_actions_t* get() { return &actions_; }

    bool redirect(const int output) {
        return available_ &&
            posix_spawn_file_actions_adddup2(get(), output, STDOUT_FILENO) == 0 &&
            posix_spawn_file_actions_addopen(get(), STDIN_FILENO, "/dev/null", O_RDONLY, 0) == 0 &&
            posix_spawn_file_actions_addopen(get(), STDERR_FILENO, "/dev/null", O_WRONLY, 0) == 0;
    }

private:
    posix_spawn_file_actions_t actions_{};
    bool available_;
};

class ChildProcess {
public:
    explicit ChildProcess(const pid_t pid) : pid_(pid) {}
    ~ChildProcess() {
        if (reaped_) return;
        kill(pid_, SIGKILL);
        while (waitpid(pid_, nullptr, 0) == -1 && errno == EINTR) {}
    }
    ChildProcess(const ChildProcess&) = delete;
    ChildProcess& operator=(const ChildProcess&) = delete;

    bool check_exit() {
        if (reaped_) return true;
        pid_t waited = -1;
        do {
            waited = waitpid(pid_, &status_, WNOHANG);
        } while (waited == -1 && errno == EINTR);
        reaped_ = waited != 0;
        return waited != -1;
    }

    bool exited() const { return reaped_; }
    bool succeeded() const { return WIFEXITED(status_) && WEXITSTATUS(status_) == 0; }

private:
    pid_t pid_;
    int status_{0};
    bool reaped_{false};
};

bool make_environment(const std::span<const EnvironmentOverride> overrides,
                      std::vector<std::string>* const storage, std::vector<char*>* const entries) {
    for (char** inherited = environ; inherited != nullptr && *inherited != nullptr; ++inherited) {
        const std::string_view entry(*inherited);
        const auto name = entry.substr(0, entry.find('='));
        bool replaced = false;
        for (const auto& override : overrides) replaced |= override.name == name;
        if (!replaced) entries->push_back(*inherited);
    }
    for (const auto& [name, value] : overrides) {
        if (name.empty() || name.find('=') != name.npos || name.find('\0') != name.npos ||
            value.find('\0') != value.npos) return false;
        std::string entry(name);
        entry += '=';
        entry += value;
        storage->push_back(std::move(entry));
    }
    for (auto& entry : *storage) entries->push_back(entry.data());
    entries->push_back(nullptr);
    return true;
}

} // namespace

std::filesystem::path benchmark_executable_path() {
    return "/proc/self/exe";
}

WorkerLaunchResult launch_benchmark_worker(
    const std::filesystem::path& executable, const BenchmarkWorkerRequest& request,
    const std::chrono::milliseconds timeout, const std::span<const EnvironmentOverride> environment,
    BenchmarkWorkerRecord* const result) {
    using Result = WorkerLaunchResult;
    if (result == nullptr || executable.empty() || !valid_worker_request(request)) {
        return Result::launch_failed;
    }

    auto arguments = worker_arguments(request);
    std::string program = executable.native();
    std::array<char*, 9> argv{};
    argv.front() = program.data();
    for (std::size_t index = 0; index < arguments.size(); ++index) {
        argv[index + 1] = arguments[index].data();
    }

    std::vector<std::string> overridden_values;
    std::vector<char*> environment_entries;
    char** child_environment = environ;
    if (!environment.empty()) {
        if (!make_environment(environment, &overridden_values, &environment_entries)) {
            return Result::launch_failed;
        }
        child_environment = environment_entries.data();
    }

    std::array<int, 2> descriptors{};
    if (pipe2(descriptors.data(), O_CLOEXEC) != 0) return Result::launch_failed;
    Descriptor input(descriptors[0]);
    Descriptor output(descriptors[1]);
    if (!input.reserve_standard_descriptors() || !output.reserve_standard_descriptors() ||
        fcntl(input.get(), F_SETFL, O_NONBLOCK) != 0) return Result::launch_failed;
    SpawnActions actions;
    if (!actions.redirect(output.get())) return Result::launch_failed;
    pid_t pid = 0;
    if (posix_spawn(&pid, executable.c_str(), actions.get(), nullptr, argv.data(), child_environment) != 0) {
        return Result::launch_failed;
    }

    ChildProcess child(pid);
    output.close();
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    std::array<char, sizeof(BenchmarkWorkerRecord) + 1> buffer{};
    std::size_t received = 0;
    bool end_of_output = false;
    for (;;) {
        if (!child.check_exit() || (child.exited() && !child.succeeded())) return Result::child_failed;
        if (!end_of_output) {
            const auto count = read(input.get(), buffer.data() + received, buffer.size() - received);
            if (count > 0) {
                received += static_cast<std::size_t>(count);
                if (received == buffer.size()) return Result::invalid_record;
                continue;
            }
            if (count == 0) end_of_output = true;
            else if (errno != EAGAIN && errno != EINTR) return Result::invalid_record;
        }
        if (end_of_output && child.exited()) break;
        const auto now = std::chrono::steady_clock::now();
        if (now >= deadline) return Result::timed_out;
        std::this_thread::sleep_until(std::min(deadline, now + std::chrono::milliseconds(2)));
    }

    if (received != sizeof(BenchmarkWorkerRecord)) return Result::invalid_record;
    BenchmarkWorkerRecord record{};
    std::memcpy(&record, buffer.data(), sizeof(record));
    if (!valid_worker_record(request, record)) return Result::invalid_record;
    *result = record;
    return Result::success;
}

} // namespace memguard::benchmark
