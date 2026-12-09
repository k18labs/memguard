#include "allocator_backend.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>
#include <string_view>
#include <vector>

namespace {

bool check(const bool condition, const std::string_view message) {
    if (!condition) std::cerr << "FAIL: " << message << '\n';
    return condition;
}

bool check_adapter(const memguard::benchmark::AllocatorAdapter& adapter) {
    using namespace memguard::benchmark;
    bool ok = check(!adapter.id.empty(), "adapter has an id");
    if (adapter.id != "system_malloc") {
        ok &= check(adapter.version != nullptr && adapter.version() != nullptr,
                    "adapter exposes a non-null version string");
    }
    const bool initialized = adapter.initialize();
    if (!initialized) std::cerr << "adapter initialization failed: " << adapter.id << '\n';
    ok &= check(initialized, "adapter initializes");
    constexpr std::array<std::size_t, 3> alignments{16, 64, 256};
    for (const auto alignment : alignments) {
        void* const allocation = adapter.allocate(127, alignment);
        ok &= check(allocation != nullptr, "adapter allocation succeeds");
        if (allocation != nullptr) {
            ok &= check(reinterpret_cast<std::uintptr_t>(allocation) % alignment == 0,
                        "adapter allocation honors alignment");
            ok &= check(adapter.deallocate(allocation, 127, alignment),
                        "adapter deallocation succeeds through the same adapter");
        }
    }
    AllocatorMemoryStats statistics{};
    ok &= check(adapter.shutdown(&statistics), "adapter shuts down");
    return ok;
}

} // namespace

int main() {
    using namespace memguard::benchmark;
    bool ok = true;
    std::vector<std::string_view> ids;
    const auto check_set = [&](const std::span<const AllocatorAdapter> adapters) {
        for (const auto& adapter : adapters) {
            ok &= check(std::find(ids.begin(), ids.end(), adapter.id) == ids.end(), "adapter ids are unique");
            ids.push_back(adapter.id);
            if (adapter.id == "jemalloc") {
                ok &= check(find_allocator_adapter(adapter.id) == &adapter,
                            "jemalloc lookup returns registered adapter");
                ok &= check(adapter.version != nullptr && adapter.version() != nullptr,
                            "jemalloc exposes a version string");
                continue; // The CLI smoke test exercises jemalloc in a fresh worker process.
            }
            ok &= check_adapter(adapter);
            ok &= check(find_allocator_adapter(adapter.id) == &adapter, "adapter lookup returns registered adapter");
        }
    };
    check_set(allocator_adapters());
    check_set(optional_allocator_adapters());
    ok &= check(find_allocator_adapter("missing_allocator") == nullptr, "unknown adapter is not registered");
    return ok ? 0 : 1;
}
