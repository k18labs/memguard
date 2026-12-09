#pragma once

#include <cstddef>

namespace memguard::alloc::testing {

// Toggles a metadata/slot mapping mismatch for an allocation owned by the test runtime.
[[nodiscard]] bool toggle_slot_mapping_size(void* pointer) noexcept;
[[nodiscard]] std::size_t quarantine_entry_count() noexcept;

} // namespace memguard::alloc::testing
