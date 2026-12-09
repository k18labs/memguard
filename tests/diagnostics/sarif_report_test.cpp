#include "memguard/report/json_report.hpp"

#include <array>
#include <iostream>
#include <span>
#include <string>

namespace {
int failures = 0;
void expect(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        ++failures;
    }
}
void test_stack_result_properties() {
    using namespace memguard::trace;
    Event event{EventType::INVALID_FREE, EventSeverity::critical,
                EventConfidence::confirmed, EventAction::terminate, 123, 8, 16, 32};
    event.stack_depth = 3;
    event.stack_trace = {0x1234, 0x5678, 0xabcdef};
    event.stack_module_bases = {0x1000, 0, 0xabc000, 0x7890};

    std::string sarif;
    expect(memguard::report::build_sarif_report(std::span(&event, 1), "balanced", 0, 16384,
                                                &sarif),
           "a SARIF result with stack frames and module bases can be built");
    expect(sarif.find("\"stack_trace\":[\"0x1234\",\"0x5678\",\"0xabcdef\"]") !=
               std::string::npos,
           "SARIF retains the raw stack trace");
    expect(sarif.find("\"stack_module_bases\":[\"0x1000\",\"0x0\",\"0xabc000\"]}}") !=
               std::string::npos,
           "SARIF result properties contain exactly one base per active frame");

    std::string exact_limit_report;
    expect(memguard::report::build_sarif_report(std::span(&event, 1), "balanced", 0,
                                                sarif.size(), &exact_limit_report) &&
               exact_limit_report == sarif,
           "a stack-bearing SARIF report fits its exact byte limit");

    event.stack_module_bases.fill(0);
    expect(memguard::report::build_sarif_report(std::span(&event, 1), "balanced", 0, 16384,
                                                &sarif),
           "SARIF can report captured frames without known module bases");
    expect(sarif.find("\"stack_module_bases\":[\"0x0\",\"0x0\",\"0x0\"]") != std::string::npos,
           "SARIF includes zero placeholders when every frame is unresolved");
}
}

int main() {
    using namespace memguard::trace;
    const std::array events{
        Event{EventType::INVALID_FREE, EventSeverity::critical,
              EventConfidence::confirmed, EventAction::terminate, 123, 8, 16, 32},
    };
    std::string sarif;
    expect(memguard::report::build_sarif_report(events, "balanced", 3, 16384, &sarif),
           "SARIF report can be built");
    expect(sarif.find("\"version\":\"2.1.0\"") != std::string::npos &&
               sarif.find("\"$schema\":") != std::string::npos,
           "report identifies SARIF 2.1.0");
    expect(sarif.find("\"id\":\"MG004\"") != std::string::npos &&
               sarif.find("\"ruleId\":\"MG004\"") != std::string::npos,
           "invalid free maps to a stable SARIF rule and result");
    expect(sarif.find("\"level\":\"error\"") != std::string::npos &&
               sarif.find("\"confidence\":\"confirmed\"") != std::string::npos &&
               sarif.find("\"action\":\"terminate\"") != std::string::npos,
           "severity, confidence, and action are retained");
    expect(sarif.find("\"dropped_events\":3") != std::string::npos &&
               sarif.find("\"event\":\"EVENT_LOSS\"") != std::string::npos,
           "event loss is explicit in properties and results");
    expect(sarif.find("absolute_path") == std::string::npos &&
               sarif.find("memory_contents") == std::string::npos,
           "SARIF excludes paths and memory contents");

    expect(sarif.find("\"stack_trace\":") == std::string::npos &&
               sarif.find("\"stack_module_bases\":") == std::string::npos,
           "SARIF results without captured frames omit both stack fields");

    test_stack_result_properties();

    memguard::trace::Event invalid_frame{};
    invalid_frame.stack_depth = 1;
    invalid_frame.stack_trace[0] = 0x100;
    invalid_frame.stack_module_bases[0] = 0x101;
    std::string prior_report = "keep";
    expect(!memguard::report::build_sarif_report(std::span(&invalid_frame, 1), "balanced", 0, 4096,
                                               &prior_report) && prior_report == "keep",
           "a module base above a raw frame is rejected without replacing the output");

    std::string unchanged = "keep";
    expect(!memguard::report::build_sarif_report(events, "balanced", 0, 1, &unchanged),
           "too-small byte limit is rejected");
    expect(unchanged == "keep", "failed SARIF write preserves caller output");

    if (failures != 0) {
        std::cerr << failures << " SARIF assertion(s) failed\n";
        return 1;
    }
    std::cout << "SARIF report tests passed\n";
    return 0;
}
