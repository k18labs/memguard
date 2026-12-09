#include "../../src/cli/symbolization_report.hpp"

#include <array>
#include <iostream>

namespace {

using namespace memguard::cli;

int failures = 0;

void expect(const bool condition, const char* const message) {
    if (!condition) {
        std::cerr << message << '\n';
        ++failures;
    }
}

void test_json_frames() {
    std::vector<ReportedFrame> frames;
    std::string format;
    expect(parse_symbolization_report(R"({"schema_version":1,"events":[{},
        {"stack_module_bases":["0x1000","0x0"],"stack_trace":["0X1040","0xffffffffffffffff"],
         "module_path":"/private/image"}, {"stack_trace":["0x22"]}]})", &frames, &format),
        "JSON accepts legacy stacks alongside stacks with module bases");
    expect(format == "json" && frames.size() == 3, "JSON identifies itself and yields three frames");
    if (frames.size() == 3) {
        expect(frames[0].event_index == 1 && frames[0].frame_index == 0 &&
               frames[0].address == 0x1040 && frames[0].module_base == 0x1000,
               "JSON preserves the event index, frame index, address and base");
        expect(frames[1].event_index == 1 && frames[1].frame_index == 1 &&
               frames[1].address == 0xffffffffffffffffULL && frames[1].module_base == 0,
               "JSON accepts the full uint64 range and zero base placeholders");
        expect(frames[2].event_index == 2 && frames[2].frame_index == 0 &&
               frames[2].address == 0x22 && frames[2].module_base == 0,
               "JSON treats absent module bases as unresolved");
    }
}

void test_sarif_frames() {
    std::vector<ReportedFrame> frames;
    std::string format;
    expect(parse_symbolization_report(R"({"runs":[{"results":[{},{"properties":
        {"stack_trace":["0x123"],"stack_module_bases":["0x100"]}}]},
        {"results":[{"properties":{"stack_trace":["0x345"]}}],
         "properties":{"schema_version":1}}],"version":"2.1.0"})", &frames, &format),
        "SARIF accepts stack properties with and without module bases");
    expect(format == "sarif" && frames.size() == 2, "SARIF identifies itself and yields two frames");
    if (frames.size() == 2) {
        expect(frames[0].event_index == 1 && frames[0].frame_index == 0 &&
               frames[0].address == 0x123 && frames[0].module_base == 0x100,
               "SARIF extracts bases from result properties");
        expect(frames[1].event_index == 2 && frames[1].frame_index == 0 &&
               frames[1].address == 0x345 && frames[1].module_base == 0,
               "SARIF indexes results across runs and handles absent bases");
    }
}

void test_invalid_frame_arrays() {
    constexpr std::array invalid{
        R"("stack_trace":null)",
        R"("stack_trace":[42])",
        R"("stack_trace":["0x0"])",
        R"("stack_trace":["0x"])",
        R"("stack_trace":["0x-1"])",
        R"("stack_trace":["0x10000000000000000"])",
        R"("stack_trace":["0x1","0x2","0x3","0x4","0x5","0x6","0x7","0x8","0x9"])",
        R"("stack_module_bases":[])",
        R"("stack_trace":["0x1"],"stack_module_bases":{})",
        R"("stack_trace":["0x1"],"stack_module_bases":[0])",
        R"("stack_trace":["0x1"],"stack_module_bases":[])",
        R"("stack_trace":[],"stack_module_bases":["0x1"])",
        R"("stack_trace":["0x1"],"stack_module_bases":["0x2"])",
        R"("stack_trace":[],"stack_\u0074race":[])"
    };
    std::vector<ReportedFrame> frames{{12, 0, 0x44, 0}};
    std::string format = "unchanged";
    for (const std::string_view fields : invalid) {
        const std::string json = R"({"schema_version":1,"events":[{)" + std::string(fields) + "}]}";
        expect(!parse_symbolization_report(json, &frames, &format), json.c_str());
        const std::string sarif = R"({"version":"2.1.0","runs":[{"results":[{"properties":{)" +
                                  std::string(fields) + "}}]}]}";
        expect(!parse_symbolization_report(sarif, &frames, &format), sarif.c_str());
    }
    expect(frames.size() == 1 && frames[0].event_index == 12 && format == "unchanged",
           "invalid reports leave both outputs unchanged");
}

void test_invalid_documents() {
    constexpr std::array invalid{
        R"({"schema_version":2,"events":[]})",
        R"({"schema_version":1,"events":[],"events":[]})",
        R"({"schema_version":1,"events":[],"version":"2.1.0","runs":[]})",
        R"({"schema_version":1,"events":[[]]})",
        R"({"schema_version":1,"events":[],"ignored":{"a":1,"a":2}})",
        R"({"schema_version":1,"events":[]} {})",
        R"({"version":"2.0","runs":[]})",
        R"({"version":"2.1.0","runs":{}})",
        R"({"version":"2.1.0","runs":[{"results":[{"properties":[]}]}]})",
        R"({"version":"2.1.0","runs":[{"properties":{"schema_version":2},"results":[]}]})"
    };
    std::vector<ReportedFrame> frames;
    std::string format;
    for (const auto input : invalid) {
        expect(!parse_symbolization_report(input, &frames, &format), input);
    }
}

void test_input_bounds() {
    std::vector<ReportedFrame> frames;
    std::string format;
    constexpr std::size_t limit = 1024 * 1024;
    std::string document = R"({"schema_version":1,"events":[],"ignored":")";
    document.resize(limit - 2, 'x');
    document += "\"}";
    expect(parse_symbolization_report(document, &frames, &format), "accepts exactly 1 MiB");
    document += ' ';
    expect(!parse_symbolization_report(document, &frames, &format), "rejects more than 1 MiB");

    const std::string nested = R"({"schema_version":1,"events":[],"ignored":)" +
                               std::string(65, '[') + "0" + std::string(65, ']') + "}";
    expect(!parse_symbolization_report(nested, &frames, &format), "rejects nested metadata beyond the depth limit");
}

void test_unresolved_frames_are_preserved() {
    const std::array results{
        SymbolizedFrame{{2, 0, 0xffffffffffffffffULL, 0}},
        SymbolizedFrame{{2, 1, 0x1123, 0x1000}}
    };
    std::string output;
    expect(build_symbolization_report("sarif", results, &output), "serializes unresolved frames");
    expect(output.find(R"("schema_version":1,"source_format":"sarif")") != std::string::npos,
           "output has a fixed version and source format");
    expect(output.find(R"({"event_index":2,"frame_index":0,"address":"0xffffffffffffffff","module_base":"0x0","module_offset":null,"status":"unresolved"})")
                   != std::string::npos,
           "an unknown module preserves the exact raw address and emits a null offset");
    expect(output.find(R"({"event_index":2,"frame_index":1,"address":"0x1123","module_base":"0x1000","module_offset":"0x123","status":"unresolved"})")
                   != std::string::npos,
           "an unresolved symbol with a known module still includes its checked offset");
}

void test_source_paths_are_reduced_to_basenames() {
    const std::array results{
        SymbolizedFrame{{0, 0, 0x123, 0x100}, SymbolizationStatus::resolved,
                       "symbol\"\n", "/secret/project/main.cpp", 42},
        SymbolizedFrame{{0, 1, 0x456, 0x100}, SymbolizationStatus::resolved,
                       "worker", "C:\\secret\\project\\worker.cpp", 10},
        SymbolizedFrame{{0, 2, 0x100, 0x100}, SymbolizationStatus::resolved,
                       "main", "C:local.cpp", 30}
    };
    std::string output;
    expect(build_symbolization_report("json", results, &output), "serializes resolved frames");
    expect(output.find("secret") == std::string::npos, "source directories are omitted");
    expect(output.find(R"("status":"resolved","function":"symbol\"\n","file":"main.cpp","line":42)") != std::string::npos,
           "function is escaped and POSIX source path is reduced to its basename");
    expect(output.find(R"("file":"worker.cpp","line":10)") != std::string::npos,
           "Windows source path is reduced to its basename on every host");
    expect(output.find(R"("module_offset":"0x0","status":"resolved","function":"main","file":"local.cpp")")
               != std::string::npos, "zero is a valid offset and the drive prefix is omitted");
}

void test_function_names_do_not_expose_paths() {
    const std::array results{
        SymbolizedFrame{{0, 0, 0x123, 0x100}, SymbolizationStatus::resolved,
                       "worker(lambda at /private-posix/build/main.cpp:42)",
                       "/private-posix/build/main.cpp", 42},
        SymbolizedFrame{{0, 1, 0x456, 0x100}, SymbolizationStatus::resolved,
                       R"(worker(lambda at C:\private-windows\build\worker.cpp:10))",
                       R"(C:\private-windows\build\worker.cpp)", 10},
        SymbolizedFrame{{0, 2, 0x789, 0x100}, SymbolizationStatus::resolved, "fixture::operator/"},
        SymbolizedFrame{{0, 3, 0x890, 0x100}, SymbolizationStatus::resolved, "fixture::operator/="}
    };
    std::string output;
    expect(build_symbolization_report("json", results, &output), "serializes frames with path-bearing symbols");
    expect(output.find("private-posix") == std::string::npos,
           "POSIX directories in function names are absent from the entire result");
    expect(output.find("private-windows") == std::string::npos,
           "Windows directories in function names are absent from the entire result");
    expect(output.find(R"("status":"resolved","file":"main.cpp","line":42)") != std::string::npos &&
               output.find(R"("status":"resolved","file":"worker.cpp","line":10)") != std::string::npos,
           "both resolved frames retain their source basenames and line numbers");
    expect(output.find(R"("function":"fixture::operator/")") != std::string::npos &&
               output.find(R"("function":"fixture::operator/=")") != std::string::npos,
           "division operator names are preserved");
}

void test_output_bounds_and_invalid_ordering() {
    std::string output = "unchanged";
    const std::array huge{
        SymbolizedFrame{{0, 0, 0x123, 0x100}, SymbolizationStatus::resolved,
                       std::string(180'000, '\x01')}
    };
    expect(!build_symbolization_report("json", huge, &output) && output == "unchanged",
           "the output limit includes bytes introduced by JSON escaping");
    const std::array underflow{SymbolizedFrame{{0, 0, 0x100, 0x123}}};
    expect(!build_symbolization_report("json", underflow, &output) && output == "unchanged",
           "the output writer rejects offset underflow");
    const std::array duplicate{
        SymbolizedFrame{{0, 0, 0x123, 0x100}},
        SymbolizedFrame{{0, 0, 0x124, 0x100}}
    };
    expect(!build_symbolization_report("json", duplicate, &output) && output == "unchanged",
           "the output cannot serialize duplicate frame positions");
    const std::array out_of_bounds{SymbolizedFrame{{0, 8, 0x123, 0x100}}};
    expect(!build_symbolization_report("json", out_of_bounds, &output) && output == "unchanged",
           "the output writer enforces at most eight frame positions per event");
}

} // namespace

int main() {
    test_json_frames();
    test_sarif_frames();
    test_invalid_frame_arrays();
    test_invalid_documents();
    test_input_bounds();
    test_unresolved_frames_are_preserved();
    test_source_paths_are_reduced_to_basenames();
    test_function_names_do_not_expose_paths();
    test_output_bounds_and_invalid_ordering();
    return failures == 0 ? 0 : 1;
}
