#include "memguard/report/json_report.hpp"

#include <array>
#include <iostream>
#include <string>

namespace {
int failures = 0;
void expect(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        ++failures;
    }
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
