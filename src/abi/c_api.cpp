#include "memguard/memguard.h"

#include "memguard/alloc/allocator.hpp"
#include "memguard/policy/config.hpp"
#include "memguard/report/json_report.hpp"
#include "../alloc/report_events.hpp"
#include "../platform/emergency_report.hpp"

#include <array>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <exception>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <limits>
#include <mutex>
#include <new>
#include <string>
#include <string_view>
#include <vector>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
#endif

struct mg_config { memguard::policy::RuntimeConfig value; };
struct mg_stats { memguard::alloc::Statistics value{}; };

namespace {
constexpr std::size_t kMaximumConfigBytes = 64 * 1024;
thread_local mg_status_t last_status = MG_STATUS_OK;
memguard::policy::RuntimeConfig active_config{};
bool config_active = false;
std::mutex lifecycle_mutex;
bool report_flush_active = false;
std::atomic<unsigned long long> report_temp_sequence{0};

struct DrainedEventGuard {
    explicit DrainedEventGuard(std::unique_lock<std::mutex>& lock) noexcept : lock(lock) {
        report_flush_active = true;
    }
    DrainedEventGuard(const DrainedEventGuard&) = delete;
    DrainedEventGuard& operator=(const DrainedEventGuard&) = delete;

    std::unique_lock<std::mutex>& lock;
    std::size_t count{0};
    bool persisted{false};
    ~DrainedEventGuard() {
        if (!lock.owns_lock()) lock.lock();
        if (!persisted && count != 0) {
            memguard::alloc::record_lost_events(count);
        }
        report_flush_active = false;
    }
};

mg_status_t convert(memguard::alloc::Error e) noexcept {
    using E = memguard::alloc::Error;
    switch (e) {
    case E::none: return MG_STATUS_OK;
    case E::invalid_argument: return MG_STATUS_INVALID_ARGUMENT;
    case E::not_initialized: return MG_STATUS_NOT_INITIALIZED;
    case E::already_initialized: return MG_STATUS_ALREADY_INITIALIZED;
    case E::out_of_memory: return MG_STATUS_OUT_OF_MEMORY;
    case E::limit_exceeded: return MG_STATUS_LIMIT_EXCEEDED;
    case E::invalid_pointer: return MG_STATUS_INVALID_POINTER;
    case E::double_free: return MG_STATUS_DOUBLE_FREE;
    case E::redzone_corruption: return MG_STATUS_REDZONE_CORRUPTION;
    case E::metadata_corruption: return MG_STATUS_METADATA_CORRUPTION;
    case E::resource_failure: return MG_STATUS_RESOURCE_FAILURE;
    case E::busy: return MG_STATUS_BUSY;
    }
    return MG_STATUS_RESOURCE_FAILURE;
}
mg_status_t publish(mg_status_t s) noexcept { last_status = s; return s; }
[[noreturn]] void terminate_critical(const mg_status_t status) noexcept {
    const char* message = "MEMGUARD_FATAL: METADATA_CORRUPTION\n";
    switch (status) {
    case MG_STATUS_INVALID_POINTER: message = "MEMGUARD_FATAL: INVALID_FREE\n"; break;
    case MG_STATUS_DOUBLE_FREE: message = "MEMGUARD_FATAL: DOUBLE_FREE\n"; break;
    case MG_STATUS_REDZONE_CORRUPTION: message = "MEMGUARD_FATAL: MEMORY_FAULT\n"; break;
    case MG_STATUS_METADATA_CORRUPTION: break;
    default: message = "MEMGUARD_FATAL: UNKNOWN\n"; break;
    }
    memguard::platform::emergency_report(message);
    memguard::platform::emergency_terminate(static_cast<int>(status));
}
mg_status_t enforce_status(mg_status_t s) noexcept {
    publish(s);
    if (s == MG_STATUS_INVALID_POINTER || s == MG_STATUS_DOUBLE_FREE ||
        s == MG_STATUS_REDZONE_CORRUPTION || s == MG_STATUS_METADATA_CORRUPTION) {
        terminate_critical(s);
    }
    return s;
}
void* allocation_result(void* p, memguard::alloc::Error e) noexcept {
    enforce_status(convert(e)); return p;
}
const char* profile_name(memguard::policy::Profile p) noexcept {
    using P = memguard::policy::Profile;
    switch (p) {
    case P::performance: return "performance";
    case P::balanced: return "balanced";
    case P::hardened: return "hardened";
    case P::diagnostic: return "diagnostic";
    }
    return "balanced";
}
bool map_profile(mg_profile_t p, memguard::policy::Profile* out) noexcept {
    if (!out) return false;
    switch (p) {
    case MG_PROFILE_PERFORMANCE: *out = memguard::policy::Profile::performance; return true;
    case MG_PROFILE_BALANCED: *out = memguard::policy::Profile::balanced; return true;
    case MG_PROFILE_HARDENED: *out = memguard::policy::Profile::hardened; return true;
    case MG_PROFILE_DIAGNOSTIC: *out = memguard::policy::Profile::diagnostic; return true;
    }
    return false;
}

bool write_report_atomically(const std::filesystem::path& destination,
                             const std::string_view contents) {
    const auto parent = destination.parent_path();
    const auto base = destination.filename().string();
#if defined(_WIN32)
    const auto process_id = static_cast<unsigned long long>(GetCurrentProcessId());
#else
    const auto process_id = static_cast<unsigned long long>(::getpid());
#endif

    std::filesystem::path temporary;
#if defined(_WIN32)
    HANDLE file = INVALID_HANDLE_VALUE;
    for (unsigned int attempt = 0; attempt < 32; ++attempt) {
        const auto sequence = report_temp_sequence.fetch_add(1, std::memory_order_relaxed);
        temporary = parent / (base + ".tmp." + std::to_string(process_id) + "." +
                              std::to_string(sequence));
        file = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                           FILE_ATTRIBUTE_NORMAL | FILE_FLAG_WRITE_THROUGH, nullptr);
        if (file != INVALID_HANDLE_VALUE) break;
        const DWORD error = GetLastError();
        if (error != ERROR_FILE_EXISTS && error != ERROR_ALREADY_EXISTS) return false;
    }
    if (file == INVALID_HANDLE_VALUE) return false;

    bool success = true;
    std::size_t offset = 0;
    while (offset < contents.size()) {
        const auto chunk = static_cast<DWORD>(std::min<std::size_t>(
            contents.size() - offset, static_cast<std::size_t>(MAXDWORD)));
        DWORD written = 0;
        if (!WriteFile(file, contents.data() + offset, chunk, &written, nullptr) || written == 0) {
            success = false;
            break;
        }
        offset += written;
    }
    if (success && !FlushFileBuffers(file)) success = false;
    if (!CloseHandle(file)) success = false;
    if (success && MoveFileExW(temporary.c_str(), destination.c_str(),
                              MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
    (void)DeleteFileW(temporary.c_str());
    return false;
#else
    int file = -1;
    for (unsigned int attempt = 0; attempt < 32; ++attempt) {
        const auto sequence = report_temp_sequence.fetch_add(1, std::memory_order_relaxed);
        temporary = parent / (base + ".tmp." + std::to_string(process_id) + "." +
                              std::to_string(sequence));
        file = ::open(temporary.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
        if (file >= 0) break;
        if (errno != EEXIST) return false;
    }
    if (file < 0) return false;

    bool success = true;
    std::size_t offset = 0;
    while (offset < contents.size()) {
        const auto written = ::write(file, contents.data() + offset, contents.size() - offset);
        if (written < 0 && errno == EINTR) continue;
        if (written <= 0) {
            success = false;
            break;
        }
        offset += static_cast<std::size_t>(written);
    }
    if (success && ::fsync(file) != 0) success = false;
    if (::close(file) != 0) success = false;
    if (success && ::rename(temporary.c_str(), destination.c_str()) == 0) return true;
    (void)::unlink(temporary.c_str());
    return false;
#endif
}

bool load_config_file(const std::filesystem::path& path,
                      memguard::policy::RuntimeConfig* const output,
                      mg_status_t* const status) {
    if (output == nullptr || status == nullptr) return false;
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        *status = MG_STATUS_IO_ERROR;
        return false;
    }
    std::array<char, kMaximumConfigBytes + 1> contents{};
    file.read(contents.data(), static_cast<std::streamsize>(contents.size()));
    const auto read = file.gcount();
    if (read < 0 || static_cast<std::uint64_t>(read) > kMaximumConfigBytes) {
        *status = MG_STATUS_LIMIT_EXCEEDED;
        return false;
    }
    if (file.bad() || (file.fail() && !file.eof())) {
        *status = MG_STATUS_IO_ERROR;
        return false;
    }
    memguard::policy::ConfigError error{};
    if (!memguard::policy::parse_config(
            std::string_view(contents.data(), static_cast<std::size_t>(read)), output, &error)) {
        *status = MG_STATUS_PARSE_ERROR;
        return false;
    }
    *status = MG_STATUS_OK;
    return true;
}

bool config_from_environment(memguard::policy::RuntimeConfig* const output,
                             mg_status_t* const status) {
    if (output == nullptr || status == nullptr) return false;
#ifdef _WIN32
    const wchar_t* const config_path = _wgetenv(L"MEMGUARD_CONFIG");
#else
    const char* const config_path = std::getenv("MEMGUARD_CONFIG");
#endif
    const char* const profile = std::getenv("MEMGUARD_PROFILE");
    const bool has_config = config_path != nullptr;
    const bool has_profile = profile != nullptr;
    if (has_config && has_profile) {
        *status = MG_STATUS_INVALID_ARGUMENT;
        return false;
    }
    if (has_config) {
        if (config_path[0] == 0) {
            *status = MG_STATUS_INVALID_ARGUMENT;
            return false;
        }
        return load_config_file(std::filesystem::path(config_path), output, status);
    }
    if (has_profile) {
        if (profile[0] == '\0') {
            *status = MG_STATUS_INVALID_ARGUMENT;
            return false;
        }
        mg_profile_t mapped{};
        if (std::strcmp(profile, "performance") == 0) mapped = MG_PROFILE_PERFORMANCE;
        else if (std::strcmp(profile, "balanced") == 0) mapped = MG_PROFILE_BALANCED;
        else if (std::strcmp(profile, "hardened") == 0) mapped = MG_PROFILE_HARDENED;
        else if (std::strcmp(profile, "diagnostic") == 0) mapped = MG_PROFILE_DIAGNOSTIC;
        else {
            *status = MG_STATUS_INVALID_ARGUMENT;
            return false;
        }
        const char* const name = profile_name(mapped == MG_PROFILE_PERFORMANCE
            ? memguard::policy::Profile::performance
            : mapped == MG_PROFILE_BALANCED ? memguard::policy::Profile::balanced
            : mapped == MG_PROFILE_HARDENED ? memguard::policy::Profile::hardened
            : memguard::policy::Profile::diagnostic);
        const std::string toml = std::string("schema_version = 1\n[runtime]\nprofile = \"") +
            name + "\"\n";
        memguard::policy::ConfigError error{};
        if (!memguard::policy::parse_config(toml, output, &error)) {
            *status = MG_STATUS_PARSE_ERROR;
            return false;
        }
    } else {
        *output = memguard::policy::RuntimeConfig{};
    }
    *status = MG_STATUS_OK;
    return true;
}
}

extern "C" {
mg_config_t *mg_config_create(void) { try { auto* p = new (std::nothrow) mg_config; publish(p ? MG_STATUS_OK : MG_STATUS_OUT_OF_MEMORY); return p; } catch (...) { publish(MG_STATUS_OUT_OF_MEMORY); return nullptr; } }
void mg_config_destroy(mg_config_t *p) { try { delete p; publish(MG_STATUS_OK); } catch (...) { publish(MG_STATUS_RESOURCE_FAILURE); } }
mg_status_t mg_config_set_profile(mg_config_t *c, mg_profile_t p) {
    try {
        if (!c) return publish(MG_STATUS_INVALID_ARGUMENT);
        memguard::policy::Profile profile;
        if (!map_profile(p, &profile)) return publish(MG_STATUS_INVALID_ARGUMENT);
        const char* name = profile_name(profile);
        std::string toml = std::string("schema_version = 1\n[runtime]\nprofile = \"") + name + "\"\n";
        memguard::policy::RuntimeConfig next;
        memguard::policy::ConfigError error{};
        if (!memguard::policy::parse_config(toml, &next, &error)) return publish(MG_STATUS_PARSE_ERROR);
        c->value = std::move(next);
        return publish(MG_STATUS_OK);
    } catch (...) { return publish(MG_STATUS_RESOURCE_FAILURE); }
}
mg_status_t mg_config_load_toml(mg_config_t *c, const char *toml) {
    try {
        if (!c || !toml) return publish(MG_STATUS_INVALID_ARGUMENT);
        memguard::policy::RuntimeConfig next;
        memguard::policy::ConfigError error{};
        if (!memguard::policy::parse_config(toml, &next, &error)) return publish(MG_STATUS_PARSE_ERROR);
        c->value = std::move(next);
        return publish(MG_STATUS_OK);
    } catch (...) { return publish(MG_STATUS_RESOURCE_FAILURE); }
}
mg_stats_t *mg_stats_create(void) { try { auto* p = new (std::nothrow) mg_stats; publish(p ? MG_STATUS_OK : MG_STATUS_OUT_OF_MEMORY); return p; } catch (...) { publish(MG_STATUS_OUT_OF_MEMORY); return nullptr; } }
void mg_stats_destroy(mg_stats_t *p) { try { delete p; publish(MG_STATUS_OK); } catch (...) { publish(MG_STATUS_RESOURCE_FAILURE); } }
#define MG_STAT_ACCESSOR(name, field) uint64_t name(const mg_stats_t* s) { try { if (!s) { publish(MG_STATUS_INVALID_ARGUMENT); return 0; } publish(MG_STATUS_OK); return static_cast<uint64_t>(s->value.field); } catch (...) { publish(MG_STATUS_RESOURCE_FAILURE); return 0; } }
MG_STAT_ACCESSOR(mg_stats_live_allocations, live_allocations)
MG_STAT_ACCESSOR(mg_stats_live_bytes, live_bytes)
MG_STAT_ACCESSOR(mg_stats_peak_live_bytes, peak_live_bytes)
MG_STAT_ACCESSOR(mg_stats_failed_allocations, failed_allocations)
MG_STAT_ACCESSOR(mg_stats_quarantined_bytes, quarantined_bytes)
MG_STAT_ACCESSOR(mg_stats_guarded_allocations, guarded_allocations)
MG_STAT_ACCESSOR(mg_stats_dropped_events, dropped_events)
MG_STAT_ACCESSOR(mg_stats_small_slab_count, small_slab_count)
MG_STAT_ACCESSOR(mg_stats_medium_span_leases, medium_span_leases)
MG_STAT_ACCESSOR(mg_stats_span_free_bytes, span_free_bytes)
MG_STAT_ACCESSOR(mg_stats_span_largest_free_range_bytes, span_largest_free_range_bytes)
MG_STAT_ACCESSOR(mg_stats_span_fragmented_free_bytes, span_fragmented_free_bytes)
MG_STAT_ACCESSOR(mg_stats_reserved_virtual_bytes, reserved_virtual_bytes)
MG_STAT_ACCESSOR(mg_stats_reserved_overhead_and_free_estimate_bytes,
                 reserved_overhead_and_free_estimate_bytes)
#undef MG_STAT_ACCESSOR
mg_status_t mg_initialize(const mg_config_t *c) {
    try {
        std::lock_guard<std::mutex> lock(lifecycle_mutex);
        if (report_flush_active) return publish(MG_STATUS_ALREADY_INITIALIZED);
        memguard::policy::RuntimeConfig cfg{};
        mg_status_t config_status = MG_STATUS_OK;
        if (c) cfg = c->value;
        else if (!config_from_environment(&cfg, &config_status)) return publish(config_status);
        memguard::alloc::Error e{};
        if (!memguard::alloc::initialize(cfg, &e)) return publish(convert(e));
        active_config = std::move(cfg); config_active = true; return publish(MG_STATUS_OK);
    } catch (...) { return publish(MG_STATUS_RESOURCE_FAILURE); }
}
mg_status_t mg_shutdown(void) {
    try {
        std::lock_guard<std::mutex> lock(lifecycle_mutex);
        if (report_flush_active) return publish(MG_STATUS_BUSY);
        memguard::alloc::Error e{};
        if (!memguard::alloc::shutdown(&e)) return enforce_status(convert(e));
        config_active = false;
        active_config = {};
        return publish(MG_STATUS_OK);
    } catch (...) { return publish(MG_STATUS_RESOURCE_FAILURE); }
}
void *mg_malloc(size_t n) { try { memguard::alloc::Error e{}; void* const pointer = memguard::alloc::allocate(n, alignof(std::max_align_t), false, &e); return allocation_result(pointer, e); } catch (...) { publish(MG_STATUS_RESOURCE_FAILURE); return nullptr; } }
void *mg_calloc(size_t n, size_t s) {
    try { if (s && n > std::numeric_limits<size_t>::max() / s) { publish(MG_STATUS_INVALID_ARGUMENT); return nullptr; } memguard::alloc::Error e{}; void* const pointer = memguard::alloc::allocate(n*s, alignof(std::max_align_t), true, &e); return allocation_result(pointer, e); }
    catch (...) { publish(MG_STATUS_RESOURCE_FAILURE); return nullptr; }
}
void *mg_realloc(void *p, size_t n) { try { memguard::alloc::Error e{}; void* const pointer = memguard::alloc::reallocate(p, n, &e); return allocation_result(pointer, e); } catch (...) { publish(MG_STATUS_RESOURCE_FAILURE); return nullptr; } }
void mg_free(void *p) {
    try {
        if (!p) { publish(MG_STATUS_OK); return; }
        memguard::alloc::Error e{};
        if (!memguard::alloc::deallocate(p, &e)) { enforce_status(convert(e)); return; }
        publish(MG_STATUS_OK);
    } catch (...) { publish(MG_STATUS_RESOURCE_FAILURE); std::terminate(); }
}
void *mg_aligned_alloc(size_t alignment, size_t n) {
    try { if (alignment < sizeof(void*) || (alignment & (alignment-1)) != 0 || n % alignment != 0) { publish(MG_STATUS_INVALID_ARGUMENT); return nullptr; } memguard::alloc::Error e{}; void* const pointer = memguard::alloc::allocate(n, alignment, false, &e); return allocation_result(pointer, e); }
    catch (...) { publish(MG_STATUS_RESOURCE_FAILURE); return nullptr; }
}
mg_status_t mg_last_error(void) { return last_status; }
mg_status_t mg_get_stats(mg_stats_t *s) { try { if (!s) return publish(MG_STATUS_INVALID_ARGUMENT); memguard::alloc::Error e{}; if (!memguard::alloc::get_statistics(&s->value, &e)) return enforce_status(convert(e)); return publish(MG_STATUS_OK); } catch (...) { return publish(MG_STATUS_RESOURCE_FAILURE); } }
mg_status_t mg_validate_heap(void) { try { memguard::alloc::Error e{}; if (!memguard::alloc::validate_heap(&e)) return enforce_status(convert(e)); return publish(MG_STATUS_OK); } catch (...) { return publish(MG_STATUS_RESOURCE_FAILURE); } }
mg_status_t mg_flush_reports(void) {
    try {
        std::unique_lock<std::mutex> lock(lifecycle_mutex);
        if (!config_active) return publish(MG_STATUS_NOT_INITIALIZED);
        if (report_flush_active) return publish(MG_STATUS_BUSY);
        const auto report_config = active_config;
        std::vector<memguard::trace::Event> events;
        events.reserve(memguard::trace::EventBuffer::kCapacity);
        DrainedEventGuard drained_guard(lock);
        memguard::trace::Event ev{};
        while (events.size() < memguard::trace::EventBuffer::kCapacity &&
               memguard::alloc::try_read_raw_event(&ev)) {
            events.push_back(ev);
            ++drained_guard.count;
        }
        memguard::alloc::Statistics stats{}; memguard::alloc::Error e{};
        if (!memguard::alloc::get_statistics(&stats, &e)) return enforce_status(convert(e));
        // Loader callbacks must be able to use lifecycle APIs while this flush owns its events.
        lock.unlock();
        for (auto& event : events) memguard::alloc::resolve_event_module_bases(event);
        std::string report;
        const bool sarif = report_config.report_format == memguard::policy::ReportFormat::sarif;
        const bool built = sarif
            ? memguard::report::build_sarif_report(
                  events, profile_name(report_config.profile), stats.dropped_events,
                  static_cast<size_t>(report_config.max_report_bytes), &report, &stats)
            : memguard::report::build_json_report(
                  events, profile_name(report_config.profile), stats.dropped_events,
                  static_cast<size_t>(report_config.max_report_bytes), &report, &stats);
        if (!built) return publish(MG_STATUS_RESOURCE_FAILURE);
        if (report.size() > report_config.max_report_bytes) return publish(MG_STATUS_IO_ERROR);
        const auto path = std::filesystem::path(report_config.report_output) /
            (sarif ? "memguard-report.sarif" : "memguard-report.json");
        if (!path.parent_path().empty()) std::filesystem::create_directories(path.parent_path());
        if (!write_report_atomically(path, report)) return publish(MG_STATUS_IO_ERROR);
        drained_guard.persisted = true;
        return publish(MG_STATUS_OK);
    } catch (...) { return publish(MG_STATUS_IO_ERROR); }
}
}
