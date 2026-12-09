#pragma once

#include <cstddef>

namespace memguard::platform::testing {

[[nodiscard]] std::size_t module_base_lookup_count() noexcept;
void set_module_base_lookup_hook(void (*hook)() noexcept) noexcept;
void fail_next_stack_trace_capture() noexcept;

} // namespace memguard::platform::testing
