# C++ adapter

Include `memguard/memguard.hpp` and link `memguard::core` or `memguard::shared`. The adapter exposes move-only RAII handles, byte allocation helpers, a runtime owner, and a stateless `memguard::Allocator<T>` that meets the C++ standard allocator requirements used by C++20 containers.

```cpp
#include <list>
#include <memory>
#include <unordered_map>
#include <vector>

#include "memguard/memguard.hpp"

int main() {
    memguard::Config config;
    if (!config) return 1;
    memguard::Runtime runtime(config);
    if (!runtime) return 2;

    {
        std::vector<int, memguard::Allocator<int>> values;
        std::unordered_map<int, int, std::hash<int>, std::equal_to<int>,
                           memguard::Allocator<std::pair<const int, int>>> index;
        auto shared = std::allocate_shared<int>(memguard::Allocator<int>{}, 42);
        values.push_back(*shared);
        index.emplace(1, values.front());
    } // Containers and shared allocations are released before close().
    return runtime.close() == MG_STATUS_OK ? 0 : 3;
}
```

`memguard::Allocator<T>` supports allocator rebinding, allocator equality, zero-count allocation, over-aligned types, and the standard `allocate`/`deallocate` contracts. The compatibility suite exercises `std::vector`, copied node-based `std::map` and `std::unordered_map`, `std::list`, and `std::allocate_shared`, including 64-byte-aligned values. A zero-count allocator request returns a non-null, aligned, freeable block; byte helpers reject zero sizes with `std::bad_alloc`. Oversized element counts throw `std::bad_array_new_length`; allocation failures throw `std::bad_alloc`. Alignment-aware allocations round the byte count to the C ABI's aligned-allocation multiple and retain ownership in memguard metadata until `deallocate`.

The runtime must outlive every object and container that may allocate through `memguard::Allocator`. Destroy those objects before calling `Runtime::close()`. If allocations remain, `close()` returns the native `MG_STATUS_BUSY` status and may be retried after they are released. The destructor makes a best-effort shutdown; call `close()` when the caller needs to observe shutdown errors.

`allocate_bytes` and `allocate_zeroed_bytes` return move-only `UniqueAllocation` values. `UniqueAllocation::release()` transfers the raw pointer to the caller; after release, the caller must return it with `mg_free` while the same runtime is active.

See [the C ABI contract](c-abi.md) for allocation lifecycle, zero-size behavior, corruption enforcement, and report semantics.
