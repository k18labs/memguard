#include "process_runner.hpp"

#include <algorithm>
#include <array>
#include <climits>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

namespace memguard::benchmark {
namespace {

class Handle {
public:
    explicit Handle(const HANDLE handle) : handle_(handle) {}
    ~Handle() { close(); }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;

    HANDLE get() const { return handle_; }
    void close() {
        if (handle_ != nullptr && handle_ != INVALID_HANDLE_VALUE) CloseHandle(handle_);
        handle_ = nullptr;
    }

private:
    HANDLE handle_;
};

class ChildProcess {
public:
    explicit ChildProcess(const HANDLE process) : process_(process) {}
    ~ChildProcess() {
        if (!exited_ && TerminateProcess(process_.get(), 1)) {
            WaitForSingleObject(process_.get(), INFINITE);
        }
    }
    ChildProcess(const ChildProcess&) = delete;
    ChildProcess& operator=(const ChildProcess&) = delete;

    bool check_exit() {
        if (exited_) return true;
        const auto wait_result = WaitForSingleObject(process_.get(), 0);
        if (wait_result == WAIT_TIMEOUT) return true;
        exited_ = wait_result == WAIT_OBJECT_0;
        return exited_ && GetExitCodeProcess(process_.get(), &exit_code_);
    }

    bool exited() const { return exited_; }
    bool succeeded() const { return exit_code_ == 0; }

private:
    Handle process_;
    DWORD exit_code_{1};
    bool exited_{false};
};

struct EnvironmentNameLess {
    bool operator()(const std::wstring& left, const std::wstring& right) const {
        return CompareStringOrdinal(left.c_str(), -1, right.c_str(), -1, TRUE) == CSTR_LESS_THAN;
    }
};

bool utf8_to_wide(const std::string_view value, std::wstring* const converted) {
    if (value.empty()) {
        converted->clear();
        return true;
    }
    if (value.size() > INT_MAX || value.find('\0') != value.npos) return false;
    const auto length = static_cast<int>(value.size());
    const auto size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), length, nullptr, 0);
    if (size == 0) return false;
    converted->resize(size);
    return MultiByteToWideChar(
        CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), length, converted->data(), size) == size;
}

bool make_environment(const std::span<const EnvironmentOverride> overrides, std::wstring* const block) {
    const std::unique_ptr<wchar_t, decltype(&FreeEnvironmentStringsW)> environment(
        GetEnvironmentStringsW(), FreeEnvironmentStringsW);
    if (environment == nullptr) return false;

    std::map<std::wstring, std::wstring, EnvironmentNameLess> entries;
    for (const wchar_t* current = environment.get(); *current != L'\0';) {
        const std::wstring_view entry(current);
        // Entries beginning with '=' hold hidden per-drive working directories.
        const auto separator = entry.find(L'=', 1);
        if (separator != entry.npos) {
            entries.emplace(entry.substr(0, separator), entry.substr(separator + 1));
        }
        current += entry.size() + 1;
    }
    for (const auto& [name, value] : overrides) {
        std::wstring wide_name, wide_value;
        if (name.empty() || name.find('=') != name.npos || !utf8_to_wide(name, &wide_name) ||
            !utf8_to_wide(value, &wide_value)) return false;
        entries.insert_or_assign(std::move(wide_name), std::move(wide_value));
    }
    for (const auto& [name, value] : entries) {
        *block += name;
        *block += L'=';
        *block += value;
        *block += L'\0';
    }
    *block += L'\0';
    return true;
}

class HandleList {
public:
    HandleList() {
        SIZE_T size = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
        if (size == 0) return;
        storage_.resize(size);
        auto* attributes = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage_.data());
        if (InitializeProcThreadAttributeList(attributes, 1, 0, &size)) list_ = attributes;
    }

    ~HandleList() {
        if (list_ != nullptr) DeleteProcThreadAttributeList(list_);
    }
    HandleList(const HandleList&) = delete;
    HandleList& operator=(const HandleList&) = delete;

    LPPROC_THREAD_ATTRIBUTE_LIST get() const { return list_; }

    bool initialize(std::array<HANDLE, 3>& handles) {
        return list_ != nullptr &&
            UpdateProcThreadAttribute(list_, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                      handles.data(), sizeof(handles), nullptr, nullptr);
    }

private:
    std::vector<std::byte> storage_;
    LPPROC_THREAD_ATTRIBUTE_LIST list_{nullptr};
};

} // namespace

std::filesystem::path benchmark_executable_path() {
    std::wstring path(32768, L'\0');
    const auto length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    if (length == 0 || length == path.size()) return {};
    path.resize(length);
    return path;
}

WorkerLaunchResult launch_benchmark_worker(
    const std::filesystem::path& executable, const BenchmarkWorkerRequest& request,
    const std::chrono::milliseconds timeout, const std::span<const EnvironmentOverride> environment,
    BenchmarkWorkerRecord* const result, std::string* const child_diagnostic) {
    using Result = WorkerLaunchResult;
    if (child_diagnostic != nullptr) child_diagnostic->clear();
    if (result == nullptr || executable.empty() || !valid_worker_request(request)) {
        return Result::launch_failed;
    }

    // Worker arguments are validated ASCII identifiers and decimal integers.
    std::wstring command_line = L"\"" + executable.native() + L"\"";
    for (const auto& argument : worker_arguments(request)) {
        command_line += L' ';
        command_line.append(argument.begin(), argument.end());
    }
    std::wstring environment_block;
    if (!environment.empty() && !make_environment(environment, &environment_block)) {
        return Result::launch_failed;
    }

    SECURITY_ATTRIBUTES security{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
    HANDLE pipe_input = nullptr;
    HANDLE pipe_output = nullptr;
    if (!CreatePipe(&pipe_input, &pipe_output, &security, 0)) return Result::launch_failed;
    Handle input(pipe_input);
    Handle output(pipe_output);
    if (!SetHandleInformation(input.get(), HANDLE_FLAG_INHERIT, 0)) return Result::launch_failed;
    HANDLE error_pipe_input = nullptr;
    HANDLE error_pipe_output = nullptr;
    if (!CreatePipe(&error_pipe_input, &error_pipe_output, &security, 0)) return Result::launch_failed;
    Handle error_input(error_pipe_input);
    Handle error_output(error_pipe_output);
    if (!SetHandleInformation(error_input.get(), HANDLE_FLAG_INHERIT, 0)) return Result::launch_failed;
    Handle null_stream(CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                 &security, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
    if (null_stream.get() == INVALID_HANDLE_VALUE) return Result::launch_failed;

    HandleList attributes;
    std::array<HANDLE, 3> child_handles{output.get(), error_output.get(), null_stream.get()};
    if (!attributes.initialize(child_handles)) return Result::launch_failed;
    STARTUPINFOEXW startup{};
    startup.StartupInfo.cb = sizeof(startup);
    startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    startup.StartupInfo.hStdInput = null_stream.get();
    startup.StartupInfo.hStdOutput = output.get();
    startup.StartupInfo.hStdError = error_output.get();
    startup.lpAttributeList = attributes.get();

    PROCESS_INFORMATION process{};
    if (!CreateProcessW(executable.c_str(), command_line.data(), nullptr, nullptr, TRUE,
                        EXTENDED_STARTUPINFO_PRESENT | CREATE_UNICODE_ENVIRONMENT | CREATE_NO_WINDOW,
                        environment.empty() ? nullptr : environment_block.data(), nullptr,
                        &startup.StartupInfo, &process)) return Result::launch_failed;

    ChildProcess child(process.hProcess);
    const Handle thread(process.hThread);
    output.close();
    error_output.close();
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    std::array<char, sizeof(BenchmarkWorkerRecord) + 1> buffer{};
    std::array<char, 2048> error_buffer{};
    std::size_t received = 0;
    std::size_t error_received = 0;
    bool end_of_output = false;
    bool end_of_error = false;
    for (;;) {
        if (!child.check_exit()) return Result::child_failed;
        if (!end_of_error) {
            DWORD available = 0;
            if (!PeekNamedPipe(error_input.get(), nullptr, 0, nullptr, &available, nullptr)) {
                if (GetLastError() == ERROR_BROKEN_PIPE) end_of_error = true;
            } else if (available != 0 && error_received < error_buffer.size()) {
                DWORD count = 0;
                const auto to_read = std::min(available,
                    static_cast<DWORD>(error_buffer.size() - error_received));
                if (ReadFile(error_input.get(), error_buffer.data() + error_received,
                              to_read, &count, nullptr) && count != 0) {
                    error_received += count;
                }
            }
        }
        if (child.exited() && !child.succeeded()) {
            if (child_diagnostic != nullptr) child_diagnostic->assign(error_buffer.data(), error_received);
            return Result::child_failed;
        }
        if (!end_of_output) {
            DWORD available = 0;
            if (!PeekNamedPipe(input.get(), nullptr, 0, nullptr, &available, nullptr)) {
                if (GetLastError() != ERROR_BROKEN_PIPE) return Result::invalid_record;
                end_of_output = true;
            } else if (available != 0) {
                DWORD count = 0;
                const auto to_read = std::min(available, static_cast<DWORD>(buffer.size() - received));
                if (!ReadFile(input.get(), buffer.data() + received, to_read, &count, nullptr) || count == 0) {
                    return Result::invalid_record;
                }
                received += count;
                if (received == buffer.size()) return Result::invalid_record;
                continue;
            }
        }
        if (end_of_output && end_of_error && child.exited()) break;
        const auto now = std::chrono::steady_clock::now();
        if (now >= deadline) {
            if (child_diagnostic != nullptr) child_diagnostic->assign(error_buffer.data(), error_received);
            return Result::timed_out;
        }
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
