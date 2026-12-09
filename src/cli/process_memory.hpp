#pragma once

#include <cstdint>

namespace memguard::cli {

struct ProcessMemorySnapshot {
    std::uint64_t resident_bytes{0};
    std::uint64_t peak_resident_bytes{0};
    bool available{false};
};

[[nodiscard]] ProcessMemorySnapshot process_memory_snapshot() noexcept;

} // namespace memguard::cli
