#include "fault_region_registry.hpp"

#ifdef MEMGUARD_ENABLE_TEST_HOOKS
#include "fault_region_registry_test_hooks.hpp"
#endif

#include <array>
#include <atomic>
#include <mutex>

namespace memguard::platform {
namespace {

using AtomicWord = std::uintptr_t;

static_assert(std::atomic<AtomicWord>::is_always_lock_free,
              "fault handler registry requires lock-free pointer-sized atomics");

struct FaultRegionEntry {
    std::atomic<AtomicWord> mapping_begin{0};
    std::atomic<AtomicWord> mapping_end{0};
    std::atomic<AtomicWord> accessible_begin{0};
    std::atomic<AtomicWord> accessible_end{0};
    std::atomic<AtomicWord> kind{static_cast<AtomicWord>(FaultRegionKind::none)};
};

constinit std::array<FaultRegionEntry, kFaultRegionRegistryCapacity> entries{};
constinit std::atomic<AtomicWord> registry_version{0};
std::mutex registry_writer_mutex;

#ifdef MEMGUARD_ENABLE_TEST_HOOKS
std::atomic<testing::FaultRegistryUpdateHook> update_hook{nullptr};
std::atomic<void*> update_hook_context{nullptr};
#endif

bool valid_region(const std::uintptr_t mapping_begin,
                  const std::uintptr_t mapping_end,
                  const std::uintptr_t accessible_begin,
                  const std::uintptr_t accessible_end,
                  const FaultRegionKind kind) noexcept {
    if (mapping_begin == 0 || mapping_end <= mapping_begin) return false;
    switch (kind) {
    case FaultRegionKind::guarded:
        return accessible_begin >= mapping_begin && accessible_end <= mapping_end &&
               accessible_begin < accessible_end &&
               (accessible_begin != mapping_begin || accessible_end != mapping_end);
    case FaultRegionKind::quarantined:
        return accessible_begin == 0 && accessible_end == 0;
    case FaultRegionKind::none:
        return false;
    }
    return false;
}

void begin_update() noexcept {
    static_cast<void>(registry_version.fetch_add(1, std::memory_order_seq_cst));
#ifdef MEMGUARD_ENABLE_TEST_HOOKS
    const auto hook = update_hook.load(std::memory_order_acquire);
    if (hook != nullptr) {
        hook(update_hook_context.load(std::memory_order_acquire));
    }
#endif
}

void end_update() noexcept {
    static_cast<void>(registry_version.fetch_add(1, std::memory_order_seq_cst));
}

void clear_entry(FaultRegionEntry& entry) noexcept {
    entry.mapping_begin.store(0, std::memory_order_seq_cst);
    entry.mapping_end.store(0, std::memory_order_seq_cst);
    entry.accessible_begin.store(0, std::memory_order_seq_cst);
    entry.accessible_end.store(0, std::memory_order_seq_cst);
    entry.kind.store(static_cast<AtomicWord>(FaultRegionKind::none),
                     std::memory_order_seq_cst);
}

} // namespace

bool publish_fault_region(const std::size_t owner_index,
                          const std::uintptr_t mapping_begin,
                          const std::uintptr_t mapping_end,
                          const std::uintptr_t accessible_begin,
                          const std::uintptr_t accessible_end,
                          const FaultRegionKind kind) noexcept {
    if (owner_index >= entries.size() ||
        !valid_region(mapping_begin, mapping_end, accessible_begin, accessible_end, kind)) {
        return false;
    }

    const std::lock_guard<std::mutex> writer_lock(registry_writer_mutex);
    auto& entry = entries[owner_index];
    begin_update();
    entry.mapping_begin.store(mapping_begin, std::memory_order_seq_cst);
    entry.mapping_end.store(mapping_end, std::memory_order_seq_cst);
    entry.accessible_begin.store(accessible_begin, std::memory_order_seq_cst);
    entry.accessible_end.store(accessible_end, std::memory_order_seq_cst);
    entry.kind.store(static_cast<AtomicWord>(kind), std::memory_order_seq_cst);
    end_update();
    return true;
}

bool clear_fault_region(const std::size_t owner_index) noexcept {
    if (owner_index >= entries.size()) return false;
    const std::lock_guard<std::mutex> writer_lock(registry_writer_mutex);
    auto& entry = entries[owner_index];
    if (entry.kind.load(std::memory_order_seq_cst) ==
        static_cast<AtomicWord>(FaultRegionKind::none)) {
        return true;
    }
    begin_update();
    clear_entry(entry);
    end_update();
    return true;
}

FaultClassification classify_fault_address(const std::uintptr_t address) noexcept {
    const AtomicWord before = registry_version.load(std::memory_order_seq_cst);
    if ((before & AtomicWord{1}) != 0) return FaultClassification::suspected;

    FaultClassification classification = FaultClassification::suspected;
    for (const auto& entry : entries) {
        const auto kind = static_cast<FaultRegionKind>(
            entry.kind.load(std::memory_order_seq_cst));
        if (kind == FaultRegionKind::none) continue;
        const auto mapping_begin = entry.mapping_begin.load(std::memory_order_seq_cst);
        const auto mapping_end = entry.mapping_end.load(std::memory_order_seq_cst);
        if (address < mapping_begin || address >= mapping_end) continue;

        if (kind == FaultRegionKind::quarantined) {
            classification = FaultClassification::quarantined_mapping_access;
        } else if (kind == FaultRegionKind::guarded) {
            const auto accessible_begin = entry.accessible_begin.load(std::memory_order_seq_cst);
            const auto accessible_end = entry.accessible_end.load(std::memory_order_seq_cst);
            if (address < accessible_begin || address >= accessible_end) {
                classification = FaultClassification::guard_page_access;
            }
        }
        break;
    }

    const AtomicWord after = registry_version.load(std::memory_order_seq_cst);
    if (before != after || (after & AtomicWord{1}) != 0) {
        return FaultClassification::suspected;
    }
    return classification;
}

#ifdef MEMGUARD_ENABLE_TEST_HOOKS
namespace testing {
void set_fault_registry_update_hook(const FaultRegistryUpdateHook hook,
                                    void* const context) noexcept {
    update_hook_context.store(context, std::memory_order_release);
    update_hook.store(hook, std::memory_order_release);
}
} // namespace testing
#endif

} // namespace memguard::platform
