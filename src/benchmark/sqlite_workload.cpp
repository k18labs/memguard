#include "sqlite_workload.hpp"

#include <sqlite3.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <new>
#include <string_view>

namespace memguard::benchmark {
namespace {

using Clock = std::chrono::steady_clock;

// SQLite requires allocations aligned for any built-in type. The prefix is a
// multiple of max_align_t, so returning the address immediately after it keeps
// the payload suitably aligned while retaining the original adapter pointer.
struct alignas(std::max_align_t) AllocationHeader {
    void* raw{nullptr};
    std::size_t requested{0};
};
static_assert(sizeof(AllocationHeader) % alignof(std::max_align_t) == 0);

struct AllocatorState {
    const AllocatorAdapter* adapter{nullptr};
    std::atomic<std::uint64_t> allocations{0};
    std::atomic<bool> healthy{true};
    bool configured{false};
};

AllocatorState g_state;
std::atomic<bool> g_sqlite_started{false};

[[nodiscard]] void* sqlite_allocate(const int requested) noexcept {
    const auto* const adapter = g_state.adapter;
    if (adapter == nullptr || requested <= 0 || !adapter->allocate || !adapter->deallocate) return nullptr;
    const auto bytes = static_cast<std::size_t>(requested);
    if (bytes > std::numeric_limits<std::size_t>::max() - sizeof(AllocationHeader)) return nullptr;
    const auto total = sizeof(AllocationHeader) + bytes;
    void* const raw = adapter->allocate(total, alignof(std::max_align_t));
    if (raw == nullptr) return nullptr;
    auto* const header = ::new (raw) AllocationHeader{raw, bytes};
    g_state.allocations.fetch_add(1, std::memory_order_relaxed);
    return header + 1;
}

[[nodiscard]] AllocationHeader* header_for(void* const pointer) noexcept {
    return pointer == nullptr ? nullptr : static_cast<AllocationHeader*>(pointer) - 1;
}

void sqlite_release(void* const pointer) noexcept {
    if (pointer == nullptr) return;
    auto* const header = header_for(pointer);
    const auto* const adapter = g_state.adapter;
    if (adapter != nullptr && adapter->deallocate) {
        const bool released = adapter->deallocate(header->raw,
            sizeof(AllocationHeader) + header->requested, alignof(std::max_align_t));
        if (!released) g_state.healthy.store(false, std::memory_order_relaxed);
    }
}

void* sqlite_xmalloc(const int bytes) noexcept { return sqlite_allocate(bytes); }
void sqlite_xfree(void* const pointer) noexcept { sqlite_release(pointer); }

void* sqlite_xrealloc(void* const pointer, const int new_size) noexcept {
    if (pointer == nullptr) return sqlite_allocate(new_size);
    if (new_size <= 0) {
        sqlite_release(pointer);
        return nullptr;
    }
    auto* const old_header = header_for(pointer);
    const auto old_size = old_header->requested;
    const auto* const adapter = g_state.adapter;
    if (adapter != nullptr && adapter->reallocate != nullptr) {
        if (static_cast<std::size_t>(new_size) >
            std::numeric_limits<std::size_t>::max() - sizeof(AllocationHeader)) return nullptr;
        const auto old_total = sizeof(AllocationHeader) + old_size;
        const auto new_total = sizeof(AllocationHeader) + static_cast<std::size_t>(new_size);
        void* const raw = adapter->reallocate(old_header->raw, old_total, new_total,
                                              alignof(std::max_align_t));
        if (raw == nullptr) return nullptr;
        auto* const new_header = ::new (raw) AllocationHeader{raw, static_cast<std::size_t>(new_size)};
        g_state.allocations.fetch_add(1, std::memory_order_relaxed);
        return new_header + 1;
    }
    void* const replacement = sqlite_allocate(new_size);
    if (replacement == nullptr) return nullptr;
    std::memcpy(replacement, pointer, std::min(old_size, static_cast<std::size_t>(new_size)));
    sqlite_release(pointer);
    return replacement;
}

int sqlite_xsize(void* const pointer) noexcept {
    const auto* const header = header_for(pointer);
    if (header == nullptr || header->requested > static_cast<std::size_t>(std::numeric_limits<int>::max())) return 0;
    return static_cast<int>(header->requested);
}

int sqlite_xroundup(const int bytes) noexcept {
    constexpr int alignment = 8;
    if (bytes <= 0) return 0;
    if (bytes > std::numeric_limits<int>::max() - (alignment - 1)) return 0;
    return (bytes + alignment - 1) & ~(alignment - 1);
}

int sqlite_xinit(void*) noexcept { return SQLITE_OK; }
void sqlite_xshutdown(void*) noexcept {}

int sqlite_initialize_with_adapter(const AllocatorAdapter& adapter) noexcept {
    if (g_state.configured || g_state.adapter != nullptr) return SQLITE_MISUSE;
    g_state.adapter = &adapter;
    g_state.allocations.store(0, std::memory_order_relaxed);
    g_state.healthy.store(true, std::memory_order_relaxed);
    sqlite3_mem_methods methods{};
    methods.xMalloc = sqlite_xmalloc;
    methods.xFree = sqlite_xfree;
    methods.xRealloc = sqlite_xrealloc;
    methods.xSize = sqlite_xsize;
    methods.xRoundup = sqlite_xroundup;
    methods.xInit = sqlite_xinit;
    methods.xShutdown = sqlite_xshutdown;
    methods.pAppData = &g_state;
    const int configured = sqlite3_config(SQLITE_CONFIG_MALLOC, &methods);
    if (configured != SQLITE_OK) {
        g_state.adapter = nullptr;
        return configured;
    }
    g_state.configured = true;
    const int initialized = sqlite3_initialize();
    if (initialized != SQLITE_OK) {
        static_cast<void>(sqlite3_shutdown());
        g_state.configured = false;
        g_state.adapter = nullptr;
        return initialized;
    }
    g_sqlite_started.store(true, std::memory_order_release);
    return SQLITE_OK;
}

class Database final {
public:
    ~Database() { if (handle_ != nullptr) static_cast<void>(sqlite3_close_v2(handle_)); }
    [[nodiscard]] bool open() noexcept {
        return sqlite3_open_v2(":memory:", &handle_, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr) == SQLITE_OK;
    }
    [[nodiscard]] sqlite3* get() const noexcept { return handle_; }
private:
    sqlite3* handle_{nullptr};
};

class Statement final {
public:
    Statement(sqlite3* const database, const char* const sql) noexcept {
        if (database == nullptr || sqlite3_prepare_v2(database, sql, -1, &statement_, nullptr) != SQLITE_OK)
            statement_ = nullptr;
    }
    ~Statement() { if (statement_ != nullptr) static_cast<void>(sqlite3_finalize(statement_)); }
    [[nodiscard]] sqlite3_stmt* get() const noexcept { return statement_; }
private:
    sqlite3_stmt* statement_{nullptr};
};

[[nodiscard]] bool execute(sqlite3* const database, const char* const sql) noexcept {
    return sqlite3_exec(database, sql, nullptr, nullptr, nullptr) == SQLITE_OK;
}

[[nodiscard]] std::uint64_t mix(std::uint64_t value) noexcept {
    value += 0x9e3779b97f4a7c15ULL;
    value = (value ^ (value >> 30U)) * 0xbf58476d1ce4e5b9ULL;
    value = (value ^ (value >> 27U)) * 0x94d049bb133111ebULL;
    return value ^ (value >> 31U);
}

[[nodiscard]] std::uint64_t duration_ns(const Clock::time_point start,
                                        const Clock::time_point finish) noexcept {
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(finish - start).count());
}

[[nodiscard]] bool step_done(sqlite3_stmt* const statement) noexcept {
    return sqlite3_step(statement) == SQLITE_DONE && sqlite3_reset(statement) == SQLITE_OK &&
        sqlite3_clear_bindings(statement) == SQLITE_OK;
}

} // namespace

bool run_sqlite_workload(const AllocatorAdapter& adapter, const std::uint64_t iterations,
                         const std::uint64_t seed, const std::span<std::uint64_t> latency_samples,
                         SqliteWorkloadResult* const result) noexcept {
    if (result == nullptr || iterations == 0 || !adapter.allocate || !adapter.deallocate ||
        g_state.configured || g_state.adapter != nullptr) return false;
    *result = {};
    if (sqlite_initialize_with_adapter(adapter) != SQLITE_OK) return false;

    bool succeeded = false;
    {
        Database database;
        const bool opened = database.open();
        sqlite3* const db = database.get();
        bool ok = opened && execute(db,
            "PRAGMA temp_store=MEMORY;"
            "CREATE TABLE records(id INTEGER PRIMARY KEY, bucket INTEGER NOT NULL, value INTEGER NOT NULL, payload TEXT NOT NULL);"
            "CREATE INDEX records_bucket_id ON records(bucket,id);"
            "BEGIN;");
        Statement insert(db, "INSERT OR REPLACE INTO records(id,bucket,value,payload) VALUES(?1,?2,?3,?4)");
        Statement select(db, "SELECT value,payload FROM records WHERE id=?1");
        Statement indexed(db, "SELECT id FROM records WHERE bucket=?1 ORDER BY id LIMIT 8");
        Statement update(db, "UPDATE records SET value=?1,payload=?2 WHERE id=?3");
        Statement remove(db, "DELETE FROM records WHERE id=?1");
        ok = ok && insert.get() != nullptr && select.get() != nullptr && indexed.get() != nullptr &&
             update.get() != nullptr && remove.get() != nullptr;

        constexpr std::uint64_t row_capacity = 1024;
        const std::size_t wanted_samples = std::min<std::size_t>(latency_samples.size(),
            static_cast<std::size_t>(std::min<std::uint64_t>(iterations, 1024)));
        const std::uint64_t sample_stride = wanted_samples == 0 ? iterations + 1 :
            std::max<std::uint64_t>(1, (iterations + wanted_samples - 1) / wanted_samples);
        std::uint64_t checksum = 0xcbf29ce484222325ULL;
        std::uint64_t updates = 0;
        std::size_t sample_index = 0;
        for (std::uint64_t request = 0; ok && request < iterations; ++request) {
            const bool sample = wanted_samples != 0 && request % sample_stride == 0 && sample_index < wanted_samples;
            const auto start = sample ? Clock::now() : Clock::time_point{};
            const auto id = request % row_capacity;
            const auto value = mix(seed ^ request) & 0x7fffffffffffffffULL;
            const auto bucket = static_cast<int>((id + seed) % 32);
            std::array<char, 40> payload{};
            const auto payload_value = mix(value ^ id);
            const int payload_size = std::snprintf(payload.data(), payload.size(), "v%016llx-%08llx",
                static_cast<unsigned long long>(payload_value), static_cast<unsigned long long>(request));
            if (payload_size <= 0 || static_cast<std::size_t>(payload_size) >= payload.size()) { ok = false; break; }

            ok = sqlite3_bind_int64(insert.get(), 1, static_cast<sqlite3_int64>(id)) == SQLITE_OK &&
                 sqlite3_bind_int(insert.get(), 2, bucket) == SQLITE_OK &&
                 sqlite3_bind_int64(insert.get(), 3, static_cast<sqlite3_int64>(value)) == SQLITE_OK &&
                 sqlite3_bind_text(insert.get(), 4, payload.data(), payload_size, SQLITE_TRANSIENT) == SQLITE_OK &&
                 step_done(insert.get());
            if (!ok) break;

            ok = sqlite3_bind_int64(select.get(), 1, static_cast<sqlite3_int64>(id)) == SQLITE_OK;
            if (!ok || sqlite3_step(select.get()) != SQLITE_ROW) { ok = false; break; }
            const auto read_value = sqlite3_column_int64(select.get(), 0);
            const auto* const read_payload = reinterpret_cast<const char*>(sqlite3_column_text(select.get(), 1));
            const int read_payload_size = sqlite3_column_bytes(select.get(), 1);
            if (read_value != static_cast<sqlite3_int64>(value) || read_payload == nullptr ||
                read_payload_size != payload_size ||
                std::memcmp(read_payload, payload.data(), static_cast<std::size_t>(payload_size)) != 0 ||
                sqlite3_step(select.get()) != SQLITE_DONE || sqlite3_reset(select.get()) != SQLITE_OK ||
                sqlite3_clear_bindings(select.get()) != SQLITE_OK) { ok = false; break; }
            checksum = (checksum ^ mix(id ^ value ^ static_cast<std::uint64_t>(read_payload_size))) *
                1099511628211ULL;

            ok = sqlite3_bind_int(indexed.get(), 1, bucket) == SQLITE_OK;
            if (!ok) break;
            std::uint64_t indexed_checksum = 0;
            int indexed_count = 0;
            int step = SQLITE_ROW;
            while ((step = sqlite3_step(indexed.get())) == SQLITE_ROW) {
                indexed_checksum ^= mix(static_cast<std::uint64_t>(sqlite3_column_int64(indexed.get(), 0)));
                ++indexed_count;
            }
            ok = step == SQLITE_DONE && indexed_count > 0 && sqlite3_reset(indexed.get()) == SQLITE_OK &&
                 sqlite3_clear_bindings(indexed.get()) == SQLITE_OK;
            if (!ok) break;
            checksum = (checksum ^ indexed_checksum ^ static_cast<std::uint64_t>(indexed_count)) *
                1099511628211ULL;

            if (request % 5 == 0) {
                const auto changed = mix(value ^ 0xa0761d6478bd642fULL);
                ok = sqlite3_bind_int64(update.get(), 1, static_cast<sqlite3_int64>(changed)) == SQLITE_OK &&
                     sqlite3_bind_text(update.get(), 2, "updated", 7, SQLITE_STATIC) == SQLITE_OK &&
                     sqlite3_bind_int64(update.get(), 3, static_cast<sqlite3_int64>(id)) == SQLITE_OK &&
                     step_done(update.get());
                if (!ok) break;
                ++updates;
                checksum = (checksum ^ mix(changed ^ request)) * 1099511628211ULL;
            }
            if (request % 7 == 0) {
                ok = sqlite3_bind_int64(remove.get(), 1, static_cast<sqlite3_int64>(id)) == SQLITE_OK &&
                     step_done(remove.get());
                if (!ok) break;
                checksum = (checksum ^ mix(id ^ request ^ 0xd1b54a32d192ed03ULL)) * 1099511628211ULL;
            }
            if (sample) latency_samples[sample_index++] = duration_ns(start, Clock::now());
        }
        if (ok) ok = execute(db, "COMMIT;");
        else if (opened) static_cast<void>(execute(db, "ROLLBACK;"));
        succeeded = ok;
        result->request_count = succeeded ? iterations : 0;
        result->allocation_count = g_state.allocations.load(std::memory_order_relaxed);
        result->update_count = updates;
        result->checksum = checksum;
        result->sample_count = sample_index;
    }
    return shutdown_sqlite_workload() && succeeded;
}

bool shutdown_sqlite_workload() noexcept {
    if (!g_sqlite_started.exchange(false, std::memory_order_acq_rel)) {
        g_state.configured = false;
        g_state.adapter = nullptr;
        return true;
    }
    const int status = sqlite3_shutdown();
    const bool healthy = g_state.healthy.load(std::memory_order_relaxed);
    g_state.configured = false;
    g_state.adapter = nullptr;
    return status == SQLITE_OK && healthy;
}

} // namespace memguard::benchmark
