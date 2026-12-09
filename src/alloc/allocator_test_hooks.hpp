#pragma once

#include <cstddef>

namespace memguard::alloc::testing {

// Toggles a metadata/slot mapping mismatch for an allocation owned by the test runtime.
[[nodiscard]] bool toggle_slot_mapping_size(void* pointer) noexcept;
[[nodiscard]] std::size_t quarantine_entry_count() noexcept;
[[nodiscard]] std::size_t cached_slab_token_count() noexcept;
[[nodiscard]] std::size_t thread_cache_lane_index() noexcept;

} // namespace memguard::alloc::testing
