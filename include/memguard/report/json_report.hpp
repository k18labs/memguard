#pragma once

#include "memguard/alloc/allocator.hpp"
#include "memguard/trace/event_buffer.hpp"

#include <cstddef>
#include <span>
#include <string>
#include <string_view>

namespace memguard::report {

// Builds one privacy-safe schema-version-1 JSON report. If the byte limit cannot fit a
// complete report, the function returns false and leaves output unchanged. Events omitted
// to meet the limit, along with prior buffer drops, are summarized by an EVENT_LOSS event.
// Profile values must be UTF-8 labels; path separators and drive-colon syntax are rejected.
[[nodiscard]] bool build_json_report(std::span<const trace::Event> events,
                                     std::string_view profile,
                                     std::size_t dropped_event_count,
                                     std::size_t max_report_bytes,
                                     std::string* output,
                                     const alloc::Statistics* statistics = nullptr) noexcept;

[[nodiscard]] bool build_sarif_report(std::span<const trace::Event> events,
                                      std::string_view profile,
                                      std::size_t dropped_event_count,
                                      std::size_t max_report_bytes,
                                      std::string* output,
                                      const alloc::Statistics* statistics = nullptr) noexcept;

} // namespace memguard::report
