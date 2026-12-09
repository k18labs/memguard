#include "memguard/report/json_report.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <limits>
#include <span>
#include <string>
#include <string_view>

namespace {

int failures = 0;

void expect(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        ++failures;
    }
}

memguard::trace::Event sample_event() {
    return memguard::trace::Event{
        memguard::trace::EventType::INVALID_FREE,
        memguard::trace::EventSeverity::critical,
        memguard::trace::EventConfidence::confirmed,
        memguard::trace::EventAction::terminate,
        123,
        7,
        8,
        9,
    };
}

std::size_t occurrences(std::string_view text, std::string_view needle) {
    std::size_t result = 0;
    std::size_t offset = 0;
    while ((offset = text.find(needle, offset)) != std::string_view::npos) {
        ++result;
        offset += needle.size();
    }
    return result;
}

void test_schema_fields_and_values() {
    const std::array events{sample_event()};
    std::string report;
    expect(memguard::report::build_json_report(events, "hardened", 0, 4096, &report),
           "valid event report can be built");
    const std::string expected =
        "{\"schema_version\":1,\"profile\":\"hardened\",\"events\":["
        "{\"event\":\"INVALID_FREE\",\"severity\":\"critical\","
        "\"confidence\":\"confirmed\",\"action\":\"terminate\","
        "\"timestamp_ns\":123,\"allocation_id\":7,\"value0\":8,\"value1\":9}"
        "],\"event_loss\":{\"dropped\":0,\"omitted\":0},"
        "\"diagnostics\":{\"stack_trace_available\":false}}";
    expect(report == expected, "schema version, profile, event, loss, and diagnostic fields match");

    std::string exact_limit_report;
    expect(memguard::report::build_json_report(events, "hardened", 0, expected.size(),
                                               &exact_limit_report),
           "exact max_report_bytes boundary is accepted");
    expect(exact_limit_report == expected && exact_limit_report.size() == expected.size(),
           "report uses exactly the available byte limit without truncation");
}

void test_allocator_statistics_are_included_when_available() {
    memguard::alloc::Statistics statistics{};
    statistics.live_allocations = 3;
    statistics.live_bytes = 128;
    statistics.peak_live_bytes = 256;
    statistics.failed_allocations = 2;
    statistics.quarantined_bytes = 512;
    statistics.guarded_allocations = 1;
    statistics.span_free_bytes = 4096;
    statistics.span_largest_free_range_bytes = 3072;
    statistics.span_fragmented_free_bytes = 1024;
    statistics.reserved_virtual_bytes = 2 * 1024 * 1024;
    statistics.reserved_overhead_and_free_estimate_bytes = 2 * 1024 * 1024 - 640;

    std::string report;
    expect(memguard::report::build_json_report({}, "balanced", 0, 4096, &report, &statistics),
           "JSON report can include allocator statistics");
    expect(report.find("\"allocator_statistics\":{\"live_allocations\":3,\"live_bytes\":128,") !=
               std::string::npos,
           "report includes current and peak allocation counters");
    expect(report.find("\"span_free_bytes\":4096,\"span_largest_free_range_bytes\":3072,"
                       "\"span_fragmented_free_bytes\":1024,\"reserved_virtual_bytes\":2097152,"
                       "\"reserved_overhead_and_free_estimate_bytes\":2096512}") != std::string::npos,
           "report includes explicitly scoped span fragmentation counters");

    std::string exact_limit_report;
    expect(memguard::report::build_json_report({}, "balanced", 0, report.size(),
                                               &exact_limit_report, &statistics),
           "statistics report fits its exact byte limit");
    expect(exact_limit_report == report, "exact-limit statistics report is complete");
    std::string unchanged = "preserve me";
    expect(!memguard::report::build_json_report({}, "balanced", 0, report.size() - 1,
                                                &unchanged, &statistics),
           "statistics report fails when the complete summary cannot fit");
    expect(unchanged == "preserve me", "failed statistics report leaves output unchanged");

    std::string sarif;
    expect(memguard::report::build_sarif_report({}, "balanced", 0, 4096, &sarif, &statistics),
           "SARIF report can include allocator statistics");
    expect(sarif.find("\"allocator_statistics\":{\"live_allocations\":3") !=
               std::string::npos,
           "SARIF run properties include allocator statistics");
}

void test_stack_frames_are_serialized_as_exact_hex_addresses() {
    auto event = sample_event();
    event.stack_depth = 2;
    event.stack_trace[0] = 0x1234;
    event.stack_trace[1] = 0xabcdef;
    std::string report;
    expect(memguard::report::build_json_report(std::span(&event, 1), "balanced", 0, 4096, &report),
           "event with captured stack frames can be reported");
    expect(report.find("\"stack_trace\":[\"0x1234\",\"0xabcdef\"]") != std::string::npos,
           "stack addresses retain exact hexadecimal values");
    expect(report.find("\"stack_module_bases\":[\"0x0\",\"0x0\"]") != std::string::npos,
           "all captured frames without a module retain zero placeholders");
    expect(report.find("\"stack_trace_available\":true") != std::string::npos,
           "diagnostics mark included stack frames available");

    std::string bounded_report = "preserve me";
    expect(!memguard::report::build_json_report(std::span(&event, 1), "balanced", 0, 32,
                                                &bounded_report),
           "stack-bearing report fails when a complete event cannot fit");
    expect(bounded_report == "preserve me", "failed stack-bearing report preserves output");

    std::string sarif;
    expect(memguard::report::build_sarif_report(std::span(&event, 1), "balanced", 0, 4096, &sarif),
           "SARIF can report captured stack frames");
    expect(sarif.find("\"stack_trace\":[\"0x1234\",\"0xabcdef\"]") != std::string::npos,
           "SARIF properties preserve exact stack addresses");
}

void test_full_stack_with_module_bases_fits_report() {
    auto event = sample_event();
    event.type = memguard::trace::EventType::OUTSTANDING_ALLOCATION;
    event.timestamp_ns = event.allocation_id = event.value0 = event.value1 =
        std::numeric_limits<std::uint64_t>::max();
    event.stack_depth = 8;
    event.stack_trace.fill(0xfedcba9876543210ULL);
    event.stack_module_bases.fill(0xfedcba9800000000ULL);
    event.stack_module_bases[1] = 0;

    const std::array events{event};
    std::string report;
    expect(memguard::report::build_json_report(events, "balanced", 0, 4096, &report),
           "a complete eight-frame JSON event with full-width addresses and bases fits");
    expect(report.find("\"stack_trace\":[\"0xfedcba9876543210\",\"0xfedcba9876543210\","
                       "\"0xfedcba9876543210\",\"0xfedcba9876543210\",\"0xfedcba9876543210\","
                       "\"0xfedcba9876543210\",\"0xfedcba9876543210\",\"0xfedcba9876543210\"]") !=
               std::string::npos,
           "JSON preserves all eight raw addresses");
    expect(report.find("\"stack_module_bases\":[\"0xfedcba9800000000\",\"0x0\","
                       "\"0xfedcba9800000000\",\"0xfedcba9800000000\",\"0xfedcba9800000000\","
                       "\"0xfedcba9800000000\",\"0xfedcba9800000000\",\"0xfedcba9800000000\"]") !=
               std::string::npos,
           "JSON preserves the full-width module bases and the unresolved frame position");

    std::string exact_limit_report;
    expect(memguard::report::build_json_report(events, "balanced", 0, report.size(),
                                               &exact_limit_report) &&
               exact_limit_report == report,
           "a stack-bearing JSON report fits its exact byte limit");
}

void test_event_names_and_enum_values() {
    using memguard::trace::EventType;
    constexpr std::array<std::string_view, 11> names{
        "ALLOC", "FREE", "REALLOC", "INVALID_FREE", "DOUBLE_FREE", "MEMORY_FAULT",
        "METADATA_CORRUPTION", "OUTSTANDING_ALLOCATION", "LIMIT_EXCEEDED",
        "PROTECTION_DEGRADED", "EVENT_LOSS"};
    std::array<memguard::trace::Event, names.size()> events{};
    for (std::size_t index = 0; index < names.size(); ++index) {
        events[index] = sample_event();
        events[index].type = static_cast<EventType>(index);
        events[index].severity = static_cast<memguard::trace::EventSeverity>(index % 4);
        events[index].confidence = static_cast<memguard::trace::EventConfidence>(index % 3);
        events[index].action = static_cast<memguard::trace::EventAction>(index % 4);
    }

    std::string report;
    expect(memguard::report::build_json_report(events, "balanced", 0, 8192, &report),
           "every design event can be serialized");
    for (const auto name : names) {
        expect(report.find(std::string("\"event\":\"") + std::string(name) + "\"") !=
                   std::string::npos,
               "report contains the stable event name");
    }
    expect(report.find("\"severity\":\"info\"") != std::string::npos &&
               report.find("\"severity\":\"warning\"") != std::string::npos &&
               report.find("\"severity\":\"error\"") != std::string::npos &&
               report.find("\"severity\":\"critical\"") != std::string::npos,
           "all severity values are represented");
    expect(report.find("\"confidence\":\"observed\"") != std::string::npos &&
               report.find("\"confidence\":\"suspected\"") != std::string::npos &&
               report.find("\"confidence\":\"confirmed\"") != std::string::npos,
           "all confidence values are represented");
    expect(report.find("\"action\":\"none\"") != std::string::npos &&
               report.find("\"action\":\"record\"") != std::string::npos &&
               report.find("\"action\":\"continue\"") != std::string::npos &&
               report.find("\"action\":\"terminate\"") != std::string::npos,
           "all action values are represented");
}

void test_profile_json_escaping() {
    std::string profile = "dev\"line\nnext\t";
    profile.push_back('\x01');
    std::string report;
    expect(memguard::report::build_json_report({}, profile, 0, 4096, &report),
           "UTF-8 profile with JSON control characters can be serialized");
    expect(report.find("\"profile\":\"dev\\\"line\\nnext\\t\\u0001\"") !=
               std::string::npos,
           "quotes, line breaks, tabs, and control bytes are escaped");
    expect(report.front() == '{' && report.back() == '}',
           "escaped profile report is a complete JSON object");
}

void test_dropped_events_are_reported() {
    std::string report;
    expect(memguard::report::build_json_report({}, "balanced", 17, 4096, &report),
           "report with prior event loss can be built");
    expect(report.find("\"event\":\"EVENT_LOSS\"") != std::string::npos,
           "dropped events create an EVENT_LOSS record");
    expect(report.find("\"value0\":17,\"value1\":0") != std::string::npos,
           "loss event contains dropped and omitted counts");
    expect(report.find("\"event_loss\":{\"dropped\":17,\"omitted\":0}") !=
               std::string::npos,
           "top-level loss counters are explicit");
}

void test_omitted_events_are_reported_within_limit() {
    std::array<memguard::trace::Event, 6> events{};
    for (std::size_t index = 0; index < events.size(); ++index) {
        events[index] = sample_event();
        events[index].type = memguard::trace::EventType::ALLOC;
        events[index].timestamp_ns = std::numeric_limits<std::uint64_t>::max() - index;
        events[index].allocation_id = index;
        events[index].value0 = std::numeric_limits<std::uint64_t>::max();
        events[index].value1 = std::numeric_limits<std::uint64_t>::max();
    }

    std::string full_report;
    expect(memguard::report::build_json_report(events, "diagnostic", 0, 8192, &full_report),
           "complete input report can be built");
    expect(occurrences(full_report, "\"event\":\"ALLOC\"") == events.size(),
           "unbounded report includes all events");

    const std::size_t byte_limit = full_report.size() - 1;
    std::string bounded_report;
    const bool built = memguard::report::build_json_report(
        events, "diagnostic", 0, byte_limit, &bounded_report);
    expect(built, "bounded writer fits a complete report by omitting events");
    if (built) {
        expect(bounded_report.size() <= byte_limit,
               "bounded report does not exceed max_report_bytes");
        expect(bounded_report.front() == '{' && bounded_report.back() == '}',
               "bounded report is not a partial JSON fragment");
        expect(bounded_report.find("\"event\":\"EVENT_LOSS\"") != std::string::npos,
               "omitted events are represented by EVENT_LOSS");
        expect(occurrences(bounded_report, "\"event\":\"ALLOC\"") < events.size(),
               "bounded report omits at least one input event");
        expect(bounded_report.find("\"omitted\":0") == std::string::npos,
               "omitted event count is nonzero");
    }
}

void test_rejects_too_small_limit_without_changing_output() {
    std::string minimum;
    expect(memguard::report::build_json_report({}, "balanced", 0, 1024, &minimum),
           "minimum report can be measured");
    std::string output = "preserve this output";
    expect(!memguard::report::build_json_report({}, "balanced", 0,
                                                minimum.size() - 1, &output),
           "too-small report limit is rejected");
    expect(output == "preserve this output", "too-small report leaves output unchanged");
}

void test_privacy_and_invalid_arguments() {
    const std::array events{sample_event()};
    std::string output = "unchanged";
    expect(!memguard::report::build_json_report(events, "C:\\private\\file", 0, 4096,
                                                &output),
           "path-like profile is rejected");
    expect(output == "unchanged", "path rejection preserves output");

    const char invalid_utf8[] = {static_cast<char>(0xc0), static_cast<char>(0xaf)};
    expect(!memguard::report::build_json_report(events,
                                                std::string_view(invalid_utf8, sizeof(invalid_utf8)),
                                                0, 4096, &output),
           "invalid UTF-8 profile is rejected");
    expect(!memguard::report::build_json_report(events, "", 0, 4096, &output),
           "empty profile is rejected");
    expect(!memguard::report::build_json_report(events, "balanced", 0, 0, &output),
           "zero byte limit is rejected");
    expect(!memguard::report::build_json_report(events, "balanced", 0, 4096, nullptr),
           "null output is rejected");

    memguard::trace::Event invalid_frame{};
    invalid_frame.stack_depth = 1;
    invalid_frame.stack_trace[0] = 0x100;
    invalid_frame.stack_module_bases[0] = 0x101;
    std::string prior_report = "keep";
    expect(!memguard::report::build_json_report(std::span(&invalid_frame, 1), "balanced", 0, 4096,
                                               &prior_report) && prior_report == "keep",
           "a module base above a raw frame is rejected without replacing the output");

    auto invalid_event = sample_event();
    invalid_event.type = static_cast<memguard::trace::EventType>(255);
    const std::array invalid_events{invalid_event};
    expect(!memguard::report::build_json_report(invalid_events, "balanced", 0, 4096,
                                                &output),
           "unknown event kinds are rejected");
    expect(output == "unchanged", "invalid inputs leave output unchanged");

    std::string privacy_report;
    expect(memguard::report::build_json_report(events, "balanced", 0, 4096,
                                               &privacy_report),
           "privacy-safe event report is built");
    expect(privacy_report.find("memory_contents") == std::string::npos &&
               privacy_report.find("environment") == std::string::npos &&
               privacy_report.find("absolute_path") == std::string::npos,
           "report does not include memory contents, environment, or path fields");
}

} // namespace

int main() {
    test_schema_fields_and_values();
    test_allocator_statistics_are_included_when_available();
    test_stack_frames_are_serialized_as_exact_hex_addresses();
    test_full_stack_with_module_bases_fits_report();
    test_event_names_and_enum_values();
    test_profile_json_escaping();
    test_dropped_events_are_reported();
    test_omitted_events_are_reported_within_limit();
    test_rejects_too_small_limit_without_changing_output();
    test_privacy_and_invalid_arguments();
    if (failures != 0) {
        std::cerr << failures << " JSON report assertion(s) failed\n";
        return 1;
    }
    std::cout << "JSON report tests passed\n";
    return 0;
}
