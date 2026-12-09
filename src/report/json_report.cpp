#include "memguard/report/json_report.hpp"
#include "json_encoding.hpp"

#include <array>
#include <cstdint>
#include <limits>
#include <span>
#include <string>

namespace memguard::report {
namespace {

using json::append_escaped;
using json::append_hex_address;
using json::append_limited;
using json::append_number;
using json::valid_utf8;
using trace::Event;
using trace::EventAction;
using trace::EventConfidence;
using trace::EventSeverity;
using trace::EventType;

// Include one full-width quoted hex value and delimiter per module base.
constexpr std::size_t kEventTextCapacity = 512 + sizeof(",\"stack_module_bases\":[]") +
    Event{}.stack_module_bases.size() * sizeof("\"0x0123456789abcdef\"");

const char* event_name(const EventType type) noexcept {
    switch (type) {
    case EventType::ALLOC: return "ALLOC";
    case EventType::FREE: return "FREE";
    case EventType::REALLOC: return "REALLOC";
    case EventType::INVALID_FREE: return "INVALID_FREE";
    case EventType::DOUBLE_FREE: return "DOUBLE_FREE";
    case EventType::MEMORY_FAULT: return "MEMORY_FAULT";
    case EventType::METADATA_CORRUPTION: return "METADATA_CORRUPTION";
    case EventType::OUTSTANDING_ALLOCATION: return "OUTSTANDING_ALLOCATION";
    case EventType::LIMIT_EXCEEDED: return "LIMIT_EXCEEDED";
    case EventType::PROTECTION_DEGRADED: return "PROTECTION_DEGRADED";
    case EventType::EVENT_LOSS: return "EVENT_LOSS";
    }
    return nullptr;
}

const char* severity_name(const EventSeverity severity) noexcept {
    switch (severity) {
    case EventSeverity::info: return "info";
    case EventSeverity::warning: return "warning";
    case EventSeverity::error: return "error";
    case EventSeverity::critical: return "critical";
    }
    return nullptr;
}

const char* confidence_name(const EventConfidence confidence) noexcept {
    switch (confidence) {
    case EventConfidence::observed: return "observed";
    case EventConfidence::suspected: return "suspected";
    case EventConfidence::confirmed: return "confirmed";
    }
    return nullptr;
}

const char* action_name(const EventAction action) noexcept {
    switch (action) {
    case EventAction::none: return "none";
    case EventAction::record: return "record";
    case EventAction::continue_execution: return "continue";
    case EventAction::terminate: return "terminate";
    }
    return nullptr;
}

bool valid_event(const Event& event) noexcept {
    if (event_name(event.type) == nullptr || severity_name(event.severity) == nullptr ||
        confidence_name(event.confidence) == nullptr || action_name(event.action) == nullptr ||
        event.stack_depth > event.stack_trace.size()) return false;
    for (std::size_t index = 0; index < event.stack_depth; ++index) {
        if (event.stack_trace[index] == 0 || event.stack_module_bases[index] > event.stack_trace[index]) {
            return false;
        }
    }
    return true;
}

bool valid_profile(const std::string_view profile) noexcept {
    if (profile.empty() || !valid_utf8(profile)) {
        return false;
    }
    // Profile names are labels. Reject path-like separators and drive syntax so a path
    // cannot be smuggled into the report through this otherwise free-form field.
    for (const char character : profile) {
        if (character == '/' || character == '\\' || character == ':') {
            return false;
        }
    }
    return true;
}

bool append_hex_array(std::string* const output, const std::string_view field_prefix,
                      const std::span<const std::uint64_t> values, const std::size_t max_bytes) {
    if (!append_limited(output, field_prefix, max_bytes)) return false;
    for (std::size_t index = 0; index < values.size(); ++index) {
        if ((index != 0 && !append_limited(output, ",", max_bytes)) ||
            !append_hex_address(output, values[index], max_bytes)) return false;
    }
    return append_limited(output, "]", max_bytes);
}

bool append_stack_fields(std::string* const output, const Event& event,
                         const std::size_t max_bytes) {
    if (event.stack_depth == 0) return true;
    return append_hex_array(output, ",\"stack_trace\":[",
                            std::span(event.stack_trace).first(event.stack_depth), max_bytes) &&
           append_hex_array(output, ",\"stack_module_bases\":[",
                            std::span(event.stack_module_bases).first(event.stack_depth), max_bytes);
}

bool append_event_text(std::array<char, kEventTextCapacity>* const buffer,
                       std::size_t* const length,
                       const Event& event) noexcept {
    if (buffer == nullptr || length == nullptr || !valid_event(event)) {
        return false;
    }
    std::string text;
    text.reserve(256);
    text.append("{\"event\":\"").append(event_name(event.type));
    text.append("\",\"severity\":\"").append(severity_name(event.severity));
    text.append("\",\"confidence\":\"").append(confidence_name(event.confidence));
    text.append("\",\"action\":\"").append(action_name(event.action));
    text.append("\",\"timestamp_ns\":");
    if (!append_number(&text, event.timestamp_ns, text.max_size())) return false;
    text.append(",\"allocation_id\":");
    if (!append_number(&text, event.allocation_id, text.max_size())) return false;
    text.append(",\"value0\":");
    if (!append_number(&text, event.value0, text.max_size())) return false;
    text.append(",\"value1\":");
    if (!append_number(&text, event.value1, text.max_size())) return false;
    if (!append_stack_fields(&text, event, text.max_size())) return false;
    text.push_back('}');
    if (text.size() > buffer->size()) {
        return false;
    }
    *length = text.size();
    for (std::size_t index = 0; index < text.size(); ++index) {
        (*buffer)[index] = text[index];
    }
    return true;
}

bool append_loss_event(std::string* const output,
                       const std::size_t dropped,
                       const std::size_t omitted,
                       const std::size_t max_bytes) {
    if (!append_limited(output,
                        "{\"event\":\"EVENT_LOSS\",\"severity\":\"warning\","
                        "\"confidence\":\"confirmed\",\"action\":\"record\","
                        "\"timestamp_ns\":0,\"allocation_id\":0,\"value0\":",
                        max_bytes) ||
        !append_number(output, static_cast<std::uint64_t>(dropped), max_bytes) ||
        !append_limited(output, ",\"value1\":", max_bytes) ||
        !append_number(output, static_cast<std::uint64_t>(omitted), max_bytes) ||
        !append_limited(output, "}", max_bytes)) {
        return false;
    }
    return true;
}

bool append_allocator_statistics(std::string* const output,
                                 const alloc::Statistics& statistics,
                                 const std::size_t max_bytes) {
    return append_limited(output, ",\"allocator_statistics\":{\"live_allocations\":", max_bytes) &&
           append_number(output, static_cast<std::uint64_t>(statistics.live_allocations), max_bytes) &&
           append_limited(output, ",\"live_bytes\":", max_bytes) &&
           append_number(output, static_cast<std::uint64_t>(statistics.live_bytes), max_bytes) &&
           append_limited(output, ",\"peak_live_bytes\":", max_bytes) &&
           append_number(output, static_cast<std::uint64_t>(statistics.peak_live_bytes), max_bytes) &&
           append_limited(output, ",\"failed_allocations\":", max_bytes) &&
           append_number(output, static_cast<std::uint64_t>(statistics.failed_allocations), max_bytes) &&
           append_limited(output, ",\"quarantined_bytes\":", max_bytes) &&
           append_number(output, static_cast<std::uint64_t>(statistics.quarantined_bytes), max_bytes) &&
           append_limited(output, ",\"guarded_allocations\":", max_bytes) &&
           append_number(output, static_cast<std::uint64_t>(statistics.guarded_allocations), max_bytes) &&
           append_limited(output, ",\"span_free_bytes\":", max_bytes) &&
           append_number(output, static_cast<std::uint64_t>(statistics.span_free_bytes), max_bytes) &&
           append_limited(output, ",\"span_largest_free_range_bytes\":", max_bytes) &&
           append_number(output, static_cast<std::uint64_t>(statistics.span_largest_free_range_bytes), max_bytes) &&
           append_limited(output, ",\"span_fragmented_free_bytes\":", max_bytes) &&
           append_number(output, static_cast<std::uint64_t>(statistics.span_fragmented_free_bytes), max_bytes) &&
           append_limited(output, ",\"reserved_virtual_bytes\":", max_bytes) &&
           append_number(output, static_cast<std::uint64_t>(statistics.reserved_virtual_bytes), max_bytes) &&
           append_limited(output, ",\"reserved_overhead_and_free_estimate_bytes\":", max_bytes) &&
           append_number(output, static_cast<std::uint64_t>(statistics.reserved_overhead_and_free_estimate_bytes), max_bytes) &&
           append_limited(output, "}", max_bytes);
}

bool append_tail(std::string* const output,
                 const std::size_t dropped,
                 const std::size_t omitted,
                 const bool has_events,
                 const std::size_t max_bytes,
                 const alloc::Statistics* const statistics,
                 const bool stack_trace_available) {
    const bool has_loss = dropped != 0 || omitted != 0;
    if (has_loss) {
        if (has_events && !append_limited(output, ",", max_bytes)) return false;
        if (!append_loss_event(output, dropped, omitted, max_bytes)) return false;
    }

    if (!append_limited(output, "],\"event_loss\":{\"dropped\":", max_bytes) ||
        !append_number(output, static_cast<std::uint64_t>(dropped), max_bytes) ||
        !append_limited(output, ",\"omitted\":", max_bytes) ||
        !append_number(output, static_cast<std::uint64_t>(omitted), max_bytes) ||
        !append_limited(output,
            stack_trace_available
                ? "},\"diagnostics\":{\"stack_trace_available\":true"
                : "},\"diagnostics\":{\"stack_trace_available\":false",
            max_bytes)) {
        return false;
    }
    return (statistics == nullptr || append_allocator_statistics(output, *statistics, max_bytes)) &&
           append_limited(output, "}}", max_bytes);
}

const char* sarif_rule_id(const EventType type) noexcept {
    switch (type) {
    case EventType::ALLOC: return "MG001";
    case EventType::FREE: return "MG002";
    case EventType::REALLOC: return "MG003";
    case EventType::INVALID_FREE: return "MG004";
    case EventType::DOUBLE_FREE: return "MG005";
    case EventType::MEMORY_FAULT: return "MG006";
    case EventType::METADATA_CORRUPTION: return "MG007";
    case EventType::OUTSTANDING_ALLOCATION: return "MG008";
    case EventType::LIMIT_EXCEEDED: return "MG009";
    case EventType::PROTECTION_DEGRADED: return "MG010";
    case EventType::EVENT_LOSS: return "MG011";
    }
    return nullptr;
}

const char* sarif_level(const EventSeverity severity) noexcept {
    switch (severity) {
    case EventSeverity::info: return "note";
    case EventSeverity::warning: return "warning";
    case EventSeverity::error:
    case EventSeverity::critical: return "error";
    }
    return nullptr;
}

bool append_sarif_result(std::string* const output,
                         const Event& event,
                         const std::size_t max_bytes) {
    const auto* const id = sarif_rule_id(event.type);
    const auto* const name = event_name(event.type);
    const auto* const level = sarif_level(event.severity);
    const auto* const confidence = confidence_name(event.confidence);
    const auto* const action = action_name(event.action);
    return id != nullptr && name != nullptr && level != nullptr && confidence != nullptr &&
        action != nullptr &&
        append_limited(output, "{\"ruleId\":\"", max_bytes) &&
        append_limited(output, id, max_bytes) &&
        append_limited(output, "\",\"level\":\"", max_bytes) &&
        append_limited(output, level, max_bytes) &&
        append_limited(output, "\",\"message\":{\"text\":\"memguard recorded ", max_bytes) &&
        append_limited(output, name, max_bytes) &&
        append_limited(output, "\"},\"properties\":{\"event\":\"", max_bytes) &&
        append_limited(output, name, max_bytes) &&
        append_limited(output, "\",\"confidence\":\"", max_bytes) &&
        append_limited(output, confidence, max_bytes) &&
        append_limited(output, "\",\"action\":\"", max_bytes) &&
        append_limited(output, action, max_bytes) &&
        append_limited(output, "\",\"timestamp_ns\":", max_bytes) &&
        append_number(output, event.timestamp_ns, max_bytes) &&
        append_limited(output, ",\"allocation_id\":", max_bytes) &&
        append_number(output, event.allocation_id, max_bytes) &&
        append_limited(output, ",\"value0\":", max_bytes) &&
        append_number(output, event.value0, max_bytes) &&
        append_limited(output, ",\"value1\":", max_bytes) &&
        append_number(output, event.value1, max_bytes) &&
        append_stack_fields(output, event, max_bytes) &&
        append_limited(output, "}}", max_bytes);
}

} // namespace

bool build_json_report(const std::span<const Event> events,
                       const std::string_view profile,
                       const std::size_t dropped_event_count,
                       const std::size_t max_report_bytes,
                       std::string* const output,
                       const alloc::Statistics* const statistics) noexcept {
    if (output == nullptr || max_report_bytes == 0 || !valid_profile(profile) ||
        (events.size() != 0 && events.data() == nullptr)) {
        return false;
    }
    for (const auto& event : events) {
        if (!valid_event(event)) {
            return false;
        }
    }

    try {
        std::string report;
        report.reserve(max_report_bytes < 512 ? max_report_bytes : 512);
        if (!append_limited(&report, "{\"schema_version\":1,\"profile\":\"", max_report_bytes) ||
            !append_escaped(&report, profile, max_report_bytes) ||
            !append_limited(&report, "\",\"events\":[", max_report_bytes)) {
            return false;
        }

        std::array<char, kEventTextCapacity> event_text{};
        std::size_t included_count = 0;
        bool included_stack_trace = false;
        for (const auto& event : events) {
            std::size_t event_length = 0;
            if (!append_event_text(&event_text, &event_length, event)) {
                return false;
            }

            const std::size_t candidate_included = included_count + 1;
            const std::size_t candidate_omitted = events.size() - candidate_included;
            std::string tail;
            tail.reserve(256);
            if (!append_tail(&tail, dropped_event_count, candidate_omitted,
                             true, std::numeric_limits<std::size_t>::max(), statistics,
                             included_stack_trace || event.stack_depth != 0)) {
                return false;
            }

            const std::size_t separator_size = included_count == 0 ? 0 : 1;
            if (separator_size > max_report_bytes - report.size() ||
                event_length > max_report_bytes - report.size() - separator_size ||
                tail.size() > max_report_bytes - report.size() - separator_size - event_length) {
                break;
            }

            if (separator_size != 0 && !append_limited(&report, ",", max_report_bytes)) {
                return false;
            }
            if (!append_limited(&report, std::string_view(event_text.data(), event_length),
                                max_report_bytes)) {
                return false;
            }
            ++included_count;
            included_stack_trace = included_stack_trace || event.stack_depth != 0;
        }

        const std::size_t omitted_count = events.size() - included_count;
        if (!append_tail(&report, dropped_event_count, omitted_count,
                         included_count != 0, max_report_bytes, statistics,
                         included_stack_trace)) {
            return false;
        }

        output->swap(report);
        return true;
    } catch (...) {
        return false;
    }
}

bool build_sarif_report(const std::span<const Event> events,
                        const std::string_view profile,
                        const std::size_t dropped_event_count,
                        const std::size_t max_report_bytes,
                        std::string* const output,
                        const alloc::Statistics* const statistics) noexcept {
    if (output == nullptr || max_report_bytes == 0 || !valid_profile(profile) ||
        (events.size() != 0 && events.data() == nullptr)) {
        return false;
    }
    for (const auto& event : events) {
        if (!valid_event(event)) return false;
    }

    try {
        std::array<EventType, 12> rule_types{};
        std::size_t rule_count = 0;
        bool stack_trace_available = false;
        const auto add_rule = [&](const EventType type) {
            for (std::size_t index = 0; index < rule_count; ++index) {
                if (rule_types[index] == type) return;
            }
            rule_types[rule_count++] = type;
        };
        for (const auto& event : events) {
            add_rule(event.type);
            stack_trace_available = stack_trace_available || event.stack_depth != 0;
        }
        if (dropped_event_count != 0) add_rule(EventType::EVENT_LOSS);

        std::string report;
        report.reserve(std::min<std::size_t>(max_report_bytes, 1024));
        if (!append_limited(&report,
                            "{\"$schema\":\"https://json.schemastore.org/sarif-2.1.0.json\","
                            "\"version\":\"2.1.0\",\"runs\":[{\"tool\":{\"driver\":{"
                            "\"name\":\"memguard\",\"rules\":[",
                            max_report_bytes)) {
            return false;
        }
        for (std::size_t index = 0; index < rule_count; ++index) {
            const auto* const id = sarif_rule_id(rule_types[index]);
            const auto* const name = event_name(rule_types[index]);
            if (id == nullptr || name == nullptr ||
                (index != 0 && !append_limited(&report, ",", max_report_bytes)) ||
                !append_limited(&report, "{\"id\":\"", max_report_bytes) ||
                !append_limited(&report, id, max_report_bytes) ||
                !append_limited(&report, "\",\"name\":\"", max_report_bytes) ||
                !append_limited(&report, name, max_report_bytes) ||
                !append_limited(&report, "\"}", max_report_bytes)) {
                return false;
            }
        }
        if (!append_limited(&report,
                            "]}},\"results\":[",
                            max_report_bytes)) {
            return false;
        }
        bool has_result = false;
        for (const auto& event : events) {
            if ((has_result && !append_limited(&report, ",", max_report_bytes)) ||
                !append_sarif_result(&report, event, max_report_bytes)) {
                return false;
            }
            has_result = true;
        }
        if (dropped_event_count != 0) {
            if ((has_result && !append_limited(&report, ",", max_report_bytes)) ||
                !append_sarif_result(&report,
                                     Event{EventType::EVENT_LOSS,
                                           EventSeverity::warning,
                                           EventConfidence::confirmed,
                                           EventAction::record,
                                           0, 0, static_cast<std::uint64_t>(dropped_event_count), 0},
                                     max_report_bytes)) {
                return false;
            }
        }
        if (!append_limited(&report, "],\"properties\":{\"schema_version\":1,\"profile\":\"",
                            max_report_bytes) ||
            !append_escaped(&report, profile, max_report_bytes) ||
            !append_limited(&report, "\",\"dropped_events\":", max_report_bytes) ||
            !append_number(&report, static_cast<std::uint64_t>(dropped_event_count),
                           max_report_bytes) ||
            !append_limited(&report, ",\"omitted_events\":0,\"stack_trace_available\":", max_report_bytes) ||
            !append_limited(&report, stack_trace_available ? "true" : "false", max_report_bytes)) {
            return false;
        }
        if (statistics != nullptr &&
            !append_allocator_statistics(&report, *statistics, max_report_bytes)) return false;
        if (!append_limited(&report, "}}]}", max_report_bytes)) return false;
        output->swap(report);
        return true;
    } catch (...) {
        return false;
    }
}

} // namespace memguard::report
