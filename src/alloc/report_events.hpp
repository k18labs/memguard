#pragma once

#include "memguard/trace/event_buffer.hpp"

namespace memguard::alloc {

// Report collection can drain under the lifecycle lock and enrich after unlocking.
[[nodiscard]] bool try_read_raw_event(trace::Event* event) noexcept;
void resolve_event_module_bases(trace::Event& event) noexcept;

} // namespace memguard::alloc
