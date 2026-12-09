#pragma once

#include <cstdint>

namespace memguard::cli {

struct ProcessMemorySnapshot {
    std::uint64_t resident_bytes{0};
    std::uint64_t peak_resident_bytes{0};
    bool available{false};
};

struct HostMetadata {
    char os_version[128]{};
    char cpu_model[256]{};
};

[[nodiscard]] ProcessMemorySnapshot process_memory_snapshot() noexcept;
[[nodiscard]] HostMetadata host_metadata() noexcept;

} // namespace memguard::cli
