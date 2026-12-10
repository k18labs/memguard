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
            ok &= check(adapter.usable_payload_capacity == nullptr ||
                            !adapter.usable_payload_capacity(nullptr, alignment, nullptr),
                        "usable-payload query rejects a null pointer");
            if (adapter.usable_payload_capacity != nullptr) {
                std::size_t usable = 0;
                ok &= check(adapter.usable_payload_capacity(allocation, alignment, &usable) && usable >= 127,
                            "usable-payload query reports capacity at least as large as the request");
                if (adapter.id == "memguard_balanced") {
                    ok &= check(usable == 127,
                                "Balanced redzone limits usable payload capacity to the request");
                }
            }
            ok &= check(adapter.deallocate(allocation, 127, alignment),
                        "adapter deallocation succeeds through the same adapter");
            if (adapter.usable_payload_capacity != nullptr && !adapter.protection_profile.empty()) {
                std::size_t usable = 0;
                ok &= check(!adapter.usable_payload_capacity(allocation, alignment, &usable),
                            "Memguard usable-payload query rejects a freed pointer");
                ok &= check(!adapter.usable_payload_capacity(reinterpret_cast<void*>(std::uintptr_t{1}),
                                                              alignment, &usable),
                            "Memguard usable-payload query rejects an unknown pointer");
            }
        }
    }
    ok &= check(adapter.reallocate != nullptr, "adapter exposes a native reallocation callback");
    if (adapter.reallocate != nullptr) {
        for (const auto alignment : alignments) {
            auto* allocation = static_cast<unsigned char*>(adapter.allocate(64, alignment));
            ok &= check(allocation != nullptr, "reallocation fixture allocation succeeds");
            if (allocation == nullptr) continue;
            for (std::size_t index = 0; index < 64; ++index) allocation[index] = static_cast<unsigned char>(index);
            auto* resized = static_cast<unsigned char*>(adapter.reallocate(allocation, 64, 257, alignment));
            ok &= check(resized != nullptr && reinterpret_cast<std::uintptr_t>(resized) % alignment == 0,
                        "native realloc preserves alignment");
            if (resized == nullptr) {
                ok &= check(adapter.deallocate(allocation, 64, alignment), "original survives realloc failure");
                continue;
            }
            for (std::size_t index = 0; index < 64; ++index) {
                ok &= check(resized[index] == static_cast<unsigned char>(index),
                            "native realloc preserves existing contents");
            }
            ok &= check(adapter.deallocate(resized, 257, alignment), "resized allocation frees through adapter");
        }
    }
    if (adapter.native_snapshot != nullptr) {
        AllocatorNativeStats native{};
        ok &= check(adapter.native_snapshot(&native), "native snapshot query completes without changing adapter operation");
        const bool unavailable = native.backend == AllocatorNativeBackend::none && native.available_fields == 0;
        const auto expected = adapter.id == "mimalloc" ? AllocatorNativeBackend::mimalloc : AllocatorNativeBackend::jemalloc;
        ok &= check(unavailable || native.backend == expected, "native snapshot is tagged or explicitly unavailable");
        ok &= check((native.available_fields & ~(expected == AllocatorNativeBackend::mimalloc ? 15U : 31U)) == 0,
                    "native snapshot exposes only known availability bits");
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
