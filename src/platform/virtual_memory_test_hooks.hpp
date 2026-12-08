#pragma once

#include <cstddef>

namespace memguard::platform::testing {

enum class Operation { reserve, commit, protect, release };

// Fails the next count calls to the selected OS virtual-memory operation.
void fail_next(Operation operation, std::size_t count = 1) noexcept;
void clear_failures() noexcept;

} // namespace memguard::platform::testing
