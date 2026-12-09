#pragma once

namespace memguard::alloc::testing {

// Toggles a metadata/slot mapping mismatch for an allocation owned by the test runtime.
[[nodiscard]] bool toggle_slot_mapping_size(void* pointer) noexcept;

} // namespace memguard::alloc::testing
