#include "../../src/cli/symbolization_report.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, const std::size_t size) {
    const auto input = std::string_view(reinterpret_cast<const char*>(data), size);

    memguard::cli::InspectReportSummary summary{};
    static_cast<void>(memguard::cli::parse_inspect_report(input, &summary));

    std::vector<memguard::cli::ReportedFrame> frames;
    std::string format;
    static_cast<void>(memguard::cli::parse_symbolization_report(input, &frames, &format));
    return 0;
}
