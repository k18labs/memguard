#pragma once

#include <cstddef>

namespace memguard::platform::testing {

[[nodiscard]] std::size_t module_base_lookup_count() noexcept;

} // namespace memguard::platform::testing
