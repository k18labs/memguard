#include "memguard/platform/virtual_memory.hpp"

#include <cstddef>
#include <cstdint>
#include <iostream>
#include <type_traits>
#include <utility>

static_assert(!std::is_copy_constructible_v<memguard::platform::VirtualRegion>);
static_assert(!std::is_copy_assignable_v<memguard::platform::VirtualRegion>);
static_assert(std::is_move_constructible_v<memguard::platform::VirtualRegion>);

namespace {

int failures = 0;

void expect(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        ++failures;
    }
}

void test_page_capabilities() {
    const auto capabilities = memguard::platform::memory_capabilities();
    expect(capabilities.page_size >= 4096, "page size is reported");
    expect(capabilities.allocation_granularity >= capabilities.page_size,
           "allocation granularity is at least one page");
    expect(capabilities.non_executable_pages, "non-executable page access is supported");
}

void test_region_lifecycle() {
    using memguard::platform::PageAccess;
    using memguard::platform::VirtualRegion;
    const auto page_size = memguard::platform::memory_capabilities().page_size;
    VirtualRegion region{};
    expect(memguard::platform::reserve(page_size * 2, &region),
           "two pages can be reserved");
    if (region.data() == nullptr) {
        return;
    }

    expect(region.size() >= page_size * 2, "region covers requested pages");
    expect(reinterpret_cast<std::uintptr_t>(region.data()) % page_size == 0,
           "region is page aligned");
    expect(!memguard::platform::reserve(page_size, &region),
           "reserve cannot overwrite an owned region");
    expect(region.size() >= page_size * 2, "failed reserve preserves the owned region");
    expect(!memguard::platform::commit(region, region.size(), page_size),
           "commit rejects a range outside the region");
    expect(!memguard::platform::commit(region, 1, page_size),
           "commit rejects an unaligned range");
    expect(memguard::platform::commit(region, 0, page_size), "first page can be committed");

    auto* bytes = static_cast<unsigned char*>(region.data());
    bytes[0] = 0x5a;
    expect(memguard::platform::protect(region, 0, page_size, PageAccess::read_only),
           "committed page can be made read-only");
    expect(memguard::platform::protect(region, 0, page_size, PageAccess::read_write),
           "read-only page can be made read-write");
    bytes[1] = 0xa5;
    expect(bytes[0] == 0x5a && bytes[1] == 0xa5,
           "committed data survives protection changes");

    auto* original_base = region.data();
    memguard::platform::VirtualRegion moved(std::move(region));
    expect(!region && moved.data() == original_base,
           "moving transfers the only owned region handle");
    expect(memguard::platform::release(&moved), "region can be released");
    expect(!moved && moved.size() == 0,
           "released region is cleared");
    expect(!memguard::platform::release(&moved), "empty region cannot be released twice");
}

void test_invalid_requests() {
    expect(!memguard::platform::reserve(4096, nullptr),
           "reserve rejects a null output pointer");

    memguard::platform::VirtualRegion region{};
    expect(!memguard::platform::reserve(0, &region), "reserve rejects zero bytes");
    expect(!memguard::platform::reserve(static_cast<std::size_t>(-1), &region),
           "reserve rejects an overflowing size");
    expect(!memguard::platform::release(&region), "release rejects an empty region");
}

} // namespace

int main() {
    test_page_capabilities();
    test_region_lifecycle();
    test_invalid_requests();
    if (failures != 0) {
        std::cerr << failures << " virtual memory assertion(s) failed\n";
        return 1;
    }
    std::cout << "virtual memory tests passed\n";
    return 0;
}
