#pragma once

#include <cstddef>

#include "memguard/platform/virtual_memory.hpp"

namespace memguard::platform::testing {

enum class Operation { reserve, commit, protect, release };

// Fails the next count calls to the selected OS virtual-memory operation.
void fail_next(Operation operation, std::size_t count = 1) noexcept;
void clear_failures() noexcept;
void override_capabilities(MemoryCapabilities capabilities) noexcept;
void clear_capabilities_override() noexcept;
void fail_next_fault_notification_install() noexcept;

} // namespace memguard::platform::testing
