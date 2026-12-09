#include "symbolization_report.hpp"
#include "../symbol/symbolizer.hpp"

#include "../report/json_encoding.hpp"
#include "memguard/trace/event_buffer.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <limits>
#include <unordered_set>
#include <utility>

namespace memguard::cli {
namespace {

constexpr auto kMaximumFrames = trace::Event{}.stack_trace.size();

class JsonReportParser final {
public:
    explicit JsonReportParser(const std::string_view input) noexcept : input_(input) {}

    bool parse_inspect_json(std::uint64_t* schema_version, std::string* profile,
               std::uint64_t* dropped, std::uint64_t* omitted,
               std::size_t* event_count) {
        if (schema_version == nullptr || profile == nullptr || dropped == nullptr ||
            omitted == nullptr || event_count == nullptr || !consume('{')) return false;
        bool have_schema = false, have_profile = false, have_events = false,
             have_loss = false, have_diagnostics = false;
        std::unordered_set<std::string> keys;
        skip_space();
        if (consume('}')) return false;
        for (;;) {
            std::string key;
            if (!parse_string(&key) || !add_key(keys, key) || !consume(':')) return false;
            if (key == "schema_version") {
                if (!parse_uint64(schema_version)) return false;
                have_schema = true;
            } else if (key == "profile") {
                if (!parse_string(profile)) return false;
                have_profile = true;
            } else if (key == "events") {
                if (!parse_events(event_count)) return false;
                have_events = true;
            } else if (key == "event_loss") {
                if (!parse_event_loss(dropped, omitted)) return false;
                have_loss = true;
            } else if (key == "diagnostics") {
                if (!parse_diagnostics()) return false;
                have_diagnostics = true;
            } else if (!skip_value(1)) return false;
            skip_space();
            if (consume('}')) break;
            if (!consume(',')) return false;
        }
        skip_space();
        return position_ == input_.size() && have_schema && have_profile && have_events &&
               have_loss && have_diagnostics && *schema_version == 1;
    }

    bool parse_inspect_sarif(InspectReportSummary& summary) {
        std::string version;
        std::uint64_t event_index = 0;
        if (!parse_fields(0, [&](const std::string& key, const std::size_t depth) {
            if (key == "version") return parse_string(&version);
            if (key == "events") return false;
            if (key == "runs") {
                return parse_items(depth, [&](const std::size_t run_depth) {
                    return parse_sarif_run(run_depth, event_index, nullptr, &summary);
                });
            }
            return skip_value(depth);
        })) return false;
        skip_space();
        if (position_ != input_.size() || version != "2.1.0" || summary.profile.empty()) return false;
        summary.event_count = static_cast<std::size_t>(event_index);
        return true;
    }

    bool parse_symbols(std::vector<ReportedFrame>& frames, std::string& format) {
        bool have_events = false, have_runs = false;
        std::uint64_t schema_version = 0;
        std::string sarif_version;
        std::uint64_t event_index = 0;
        if (!parse_fields(0, [&](const std::string& key, const std::size_t depth) {
            if (key == "schema_version") return parse_uint64(&schema_version);
            if (key == "version") return parse_string(&sarif_version);
            if (key == "events") {
                have_events = true;
                return parse_items(depth, [&](const std::size_t entry_depth) {
                    return parse_frame_fields(entry_depth, event_index++, &frames);
                });
            }
            if (key == "runs") {
                have_runs = true;
                return parse_items(depth, [&](const std::size_t run_depth) {
                    return parse_sarif_run(run_depth, event_index, &frames, nullptr);
                });
            }
            return skip_value(depth);
        })) return false;
        skip_space();
        if (position_ != input_.size() || have_events == have_runs) return false;
        if (have_events && schema_version == 1) {
            format = "json";
            return true;
        }
        if (have_runs && sarif_version == "2.1.0") {
            format = "sarif";
            return true;
        }
        return false;
    }

private:
    static constexpr std::size_t kMaximumDepth = 64;
    static constexpr std::size_t kMaximumObjectMembers = 65'536;

    bool add_key(std::unordered_set<std::string>& keys, const std::string& key) {
        if (member_count_ == kMaximumObjectMembers || !keys.insert(key).second) return false;
        ++member_count_;
        return true;
    }
    void skip_space() noexcept {
        while (position_ < input_.size() &&
               (input_[position_] == ' ' || input_[position_] == '\t' ||
                input_[position_] == '\r' || input_[position_] == '\n')) ++position_;
    }
    bool consume(const char character) noexcept {
        skip_space();
        if (position_ >= input_.size() || input_[position_] != character) return false;
        ++position_;
        return true;
    }
    bool append_utf8(std::string* output, const std::uint32_t cp) {
        if (cp <= 0x7f) output->push_back(static_cast<char>(cp));
        else if (cp <= 0x7ff) {
            output->push_back(static_cast<char>(0xc0 | (cp >> 6)));
            output->push_back(static_cast<char>(0x80 | (cp & 0x3f)));
        } else if (cp <= 0xffff) {
            output->push_back(static_cast<char>(0xe0 | (cp >> 12)));
            output->push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3f)));
            output->push_back(static_cast<char>(0x80 | (cp & 0x3f)));
        } else if (cp <= 0x10ffff) {
            output->push_back(static_cast<char>(0xf0 | (cp >> 18)));
            output->push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3f)));
            output->push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3f)));
            output->push_back(static_cast<char>(0x80 | (cp & 0x3f)));
        } else return false;
        return true;
    }
    bool parse_hex4(std::uint32_t* value) noexcept {
        if (value == nullptr || input_.size() - position_ < 4) return false;
        std::uint32_t result = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = input_[position_++];
            const unsigned digit = c >= '0' && c <= '9' ? static_cast<unsigned>(c - '0') :
                c >= 'a' && c <= 'f' ? static_cast<unsigned>(c - 'a' + 10) :
                c >= 'A' && c <= 'F' ? static_cast<unsigned>(c - 'A' + 10) : 16U;
            if (digit > 15) return false;
            result = (result << 4) | digit;
        }
        *value = result;
        return true;
    }
    bool parse_string(std::string* output) {
        skip_space();
        if (position_ >= input_.size() || input_[position_++] != '"') return false;
        std::string result;
        while (position_ < input_.size()) {
            const unsigned char c = static_cast<unsigned char>(input_[position_++]);
            if (c == '"') {
                if (output != nullptr) *output = std::move(result);
                return true;
            }
            if (c < 0x20) return false;
            if (c != '\\') {
                if (c < 0x80) {
                    result.push_back(static_cast<char>(c));
                    continue;
                }
                const std::size_t sequence_start = position_ - 1;
                std::uint32_t codepoint = 0;
                std::uint32_t minimum = 0;
                std::size_t continuation_count = 0;
                if (c >= 0xc2 && c <= 0xdf) {
                    codepoint = c & 0x1f; minimum = 0x80; continuation_count = 1;
                } else if (c >= 0xe0 && c <= 0xef) {
                    codepoint = c & 0x0f; minimum = 0x800; continuation_count = 2;
                } else if (c >= 0xf0 && c <= 0xf4) {
                    codepoint = c & 0x07; minimum = 0x10000; continuation_count = 3;
                } else return false;
                if (input_.size() - position_ < continuation_count) return false;
                for (std::size_t i = 0; i < continuation_count; ++i) {
                    const unsigned char next = static_cast<unsigned char>(input_[position_++]);
                    if ((next & 0xc0) != 0x80) return false;
                    codepoint = (codepoint << 6) | (next & 0x3f);
                }
                if (codepoint < minimum || codepoint > 0x10ffff ||
                    (codepoint >= 0xd800 && codepoint <= 0xdfff)) return false;
                result.append(input_.substr(sequence_start, continuation_count + 1));
                continue;
            }
            if (position_ >= input_.size()) return false;
            const char escaped = input_[position_++];
            switch (escaped) {
            case '"': result.push_back('"'); break;
            case '\\': result.push_back('\\'); break;
            case '/': result.push_back('/'); break;
            case 'b': result.push_back('\b'); break;
            case 'f': result.push_back('\f'); break;
            case 'n': result.push_back('\n'); break;
            case 'r': result.push_back('\r'); break;
            case 't': result.push_back('\t'); break;
            case 'u': {
                std::uint32_t cp = 0;
                if (!parse_hex4(&cp)) return false;
                if (cp >= 0xd800 && cp <= 0xdbff) {
                    if (input_.size() - position_ < 6 || input_[position_] != '\\' ||
                        input_[position_ + 1] != 'u') return false;
                    position_ += 2;
                    std::uint32_t low = 0;
                    if (!parse_hex4(&low) || low < 0xdc00 || low > 0xdfff) return false;
                    cp = 0x10000 + ((cp - 0xd800) << 10) + (low - 0xdc00);
                } else if (cp >= 0xdc00 && cp <= 0xdfff) return false;
                if (!append_utf8(&result, cp)) return false;
                break;
            }
            default: return false;
            }
        }
        return false;
    }
    bool parse_number(std::uint64_t* unsigned_integer) noexcept {
        skip_space();
        const std::size_t start = position_;
        bool negative = false;
        if (position_ < input_.size() && input_[position_] == '-') {
            negative = true;
            ++position_;
        }
        if (position_ >= input_.size()) return false;
        if (input_[position_] == '0') ++position_;
        else {
            if (input_[position_] < '1' || input_[position_] > '9') return false;
            do { ++position_; } while (position_ < input_.size() &&
                input_[position_] >= '0' && input_[position_] <= '9');
        }
        bool integral = true;
        if (position_ < input_.size() && input_[position_] == '.') {
            integral = false;
            ++position_;
            const std::size_t digits = position_;
            while (position_ < input_.size() && input_[position_] >= '0' && input_[position_] <= '9') ++position_;
            if (digits == position_) return false;
        }
        if (position_ < input_.size() && (input_[position_] == 'e' || input_[position_] == 'E')) {
            integral = false;
            ++position_;
            if (position_ < input_.size() && (input_[position_] == '+' || input_[position_] == '-')) ++position_;
            const std::size_t digits = position_;
            while (position_ < input_.size() && input_[position_] >= '0' && input_[position_] <= '9') ++position_;
            if (digits == position_) return false;
        }
        if (unsigned_integer != nullptr) {
            if (negative || !integral) return false;
            const auto parsed = std::from_chars(input_.data() + start,
                input_.data() + position_, *unsigned_integer);
            if (parsed.ec != std::errc{} || parsed.ptr != input_.data() + position_) return false;
        }
        return true;
    }
    bool literal(std::string_view text) noexcept {
        skip_space();
        if (input_.substr(position_, text.size()) != text) return false;
        position_ += text.size();
        return true;
    }
    bool parse_boolean() noexcept {
        skip_space();
        return literal("true") || literal("false");
    }
    template <typename ParseField>
    bool parse_fields(const std::size_t depth, ParseField parse_field) {
        if (depth > kMaximumDepth || !consume('{')) return false;
        std::unordered_set<std::string> keys;
        if (consume('}')) return true;
        for (;;) {
            std::string key;
            if (!parse_string(&key) || !add_key(keys, key) || !consume(':') ||
                !parse_field(key, depth + 1)) return false;
            if (consume('}')) return true;
            if (!consume(',')) return false;
        }
    }

    template <typename ParseItem>
    bool parse_items(const std::size_t depth, ParseItem parse_item) {
        if (depth > kMaximumDepth || !consume('[')) return false;
        if (consume(']')) return true;
        for (;;) {
            if (!parse_item(depth + 1)) return false;
            if (consume(']')) return true;
            if (!consume(',')) return false;
        }
    }

    bool skip_value(const std::size_t depth) {
        if (depth > kMaximumDepth) return false;
        skip_space();
        if (position_ >= input_.size()) return false;
        switch (input_[position_]) {
        case '{':
            return parse_fields(depth, [&](const std::string&, const std::size_t field_depth) {
                return skip_value(field_depth);
            });
        case '[':
            return parse_items(depth, [&](const std::size_t item_depth) {
                return skip_value(item_depth);
            });
        case '"': return parse_string(nullptr);
        case 't': return literal("true");
        case 'f': return literal("false");
        case 'n': return literal("null");
        default: return parse_number(nullptr);
        }
    }
    bool parse_uint64(std::uint64_t* value) noexcept {
        skip_space();
        if (position_ >= input_.size() || input_[position_] < '0' || input_[position_] > '9') return false;
        return parse_number(value);
    }
    using StackValues = std::array<std::uint64_t, kMaximumFrames>;

    bool parse_stack_array(StackValues& values, std::size_t& count, const bool allow_zero) {
        if (!consume('[')) return false;
        if (consume(']')) return true;
        for (;;) {
            std::string text;
            if (count == values.size() || !parse_string(&text)) return false;
            const auto value = parse_hex_address(text);
            if (!value || (!allow_zero && *value == 0)) return false;
            values[count++] = *value;
            if (consume(']')) return true;
            if (!consume(',')) return false;
        }
    }
    struct StackFields {
        StackValues addresses{}, module_bases{};
        std::size_t address_count = 0, base_count = 0;
        bool have_addresses = false, have_bases = false;

        bool valid() const noexcept {
            if (!have_bases) return true;
            if (!have_addresses || address_count != base_count) return false;
            for (std::size_t index = 0; index < address_count; ++index) {
                if (module_bases[index] > addresses[index]) return false;
            }
            return true;
        }
    };

    bool parse_stack_field(const std::string_view key, StackFields& stack) {
        if (key == "stack_trace") {
            stack.have_addresses = true;
            return parse_stack_array(stack.addresses, stack.address_count, false);
        }
        stack.have_bases = true;
        return parse_stack_array(stack.module_bases, stack.base_count, true);
    }

    bool parse_frame_fields(const std::size_t depth, const std::uint64_t event_index,
                            std::vector<ReportedFrame>* frames) {
        StackFields stack;
        if (!parse_fields(depth, [&](const std::string& key, const std::size_t field_depth) {
            if (key == "stack_trace" || key == "stack_module_bases") {
                return parse_stack_field(key, stack);
            }
            return skip_value(field_depth);
        }) || !stack.valid()) return false;
        if (frames != nullptr) {
            for (std::size_t index = 0; index < stack.address_count; ++index) {
                frames->push_back({event_index, index, stack.addresses[index], stack.module_bases[index]});
            }
        }
        return true;
    }

    bool parse_sarif_run_properties(const std::size_t depth, InspectReportSummary* run) {
        bool have_dropped = false, have_omitted = false;
        if (!parse_fields(depth, [&](const std::string& key, const std::size_t field_depth) {
            if (key == "schema_version") {
                std::uint64_t version = 0;
                return parse_uint64(&version) && version == 1;
            }
            if (run != nullptr) {
                if (key == "profile") return parse_string(&run->profile);
                if (key == "dropped_events") {
                    have_dropped = true;
                    return parse_uint64(&run->dropped);
                }
                if (key == "omitted_events") {
                    have_omitted = true;
                    return parse_uint64(&run->omitted);
                }
            }
            return skip_value(field_depth);
        })) return false;
        return run == nullptr || (!run->profile.empty() && have_dropped && have_omitted);
    }

    bool parse_sarif_run(const std::size_t depth, std::uint64_t& event_index,
                         std::vector<ReportedFrame>* frames, InspectReportSummary* summary) {
        InspectReportSummary run;
        bool have_results = false;
        if (!parse_fields(depth, [&](const std::string& key, const std::size_t field_depth) {
            if (key == "results") {
                have_results = true;
                return parse_items(field_depth, [&](const std::size_t result_depth) {
                    const auto result_index = event_index++;
                    return parse_fields(result_depth, [&](const std::string& result_key,
                                                          const std::size_t property_depth) {
                        if (result_key == "properties") {
                            return parse_frame_fields(property_depth, result_index, frames);
                        }
                        return skip_value(property_depth);
                    });
                });
            }
            if (key == "properties") {
                return parse_sarif_run_properties(field_depth, summary == nullptr ? nullptr : &run);
            }
            return skip_value(field_depth);
        })) return false;
        if (summary == nullptr) return true;

        constexpr auto max = std::numeric_limits<std::uint64_t>::max();
        if (!have_results || run.profile.empty() ||
            max - summary->dropped < run.dropped || max - summary->omitted < run.omitted) {
            return false;
        }
        if (summary->profile.empty()) summary->profile = std::move(run.profile);
        else if (summary->profile != run.profile) summary->profile = "custom";
        summary->dropped += run.dropped;
        summary->omitted += run.omitted;
        return true;
    }

    bool parse_events(std::size_t* count) {
        if (count == nullptr || !consume('[')) return false;
        std::size_t total = 0;
        skip_space();
        if (!consume(']')) {
            for (;;) {
                if (!parse_event() || total == std::numeric_limits<std::size_t>::max()) return false;
                ++total;
                skip_space();
                if (consume(']')) break;
                if (!consume(',')) return false;
            }
        }
        *count = total;
        return true;
    }
    bool parse_event() {
        if (!consume('{')) return false;
        std::unordered_set<std::string> keys;
        bool have_event = false, have_severity = false, have_confidence = false;
        bool have_action = false, have_timestamp = false, have_id = false;
        bool have_value0 = false, have_value1 = false;
        StackFields stack;
        skip_space();
        if (consume('}')) return false;
        for (;;) {
            std::string key;
            if (!parse_string(&key) || !add_key(keys, key) || !consume(':')) return false;
            if (key == "event" || key == "severity" || key == "confidence" || key == "action") {
                std::string value;
                if (!parse_string(&value)) return false;
                if (key == "event") {
                    static constexpr std::array<std::string_view, 11> valid{
                        "ALLOC", "FREE", "REALLOC", "INVALID_FREE", "DOUBLE_FREE",
                        "MEMORY_FAULT", "METADATA_CORRUPTION", "OUTSTANDING_ALLOCATION",
                        "LIMIT_EXCEEDED", "PROTECTION_DEGRADED", "EVENT_LOSS"};
                    if (std::find(valid.begin(), valid.end(), value) == valid.end()) return false;
                    have_event = true;
                } else if (key == "severity") {
                    if (value != "info" && value != "warning" && value != "error" &&
                        value != "critical") return false;
                    have_severity = true;
                } else if (key == "confidence") {
                    if (value != "observed" && value != "suspected" && value != "confirmed") {
                        return false;
                    }
                    have_confidence = true;
                } else {
                    if (value != "none" && value != "record" && value != "continue" &&
                        value != "terminate") return false;
                    have_action = true;
                }
            } else if (key == "timestamp_ns" || key == "allocation_id" ||
                       key == "value0" || key == "value1") {
                std::uint64_t value = 0;
                if (!parse_uint64(&value)) return false;
                if (key == "timestamp_ns") have_timestamp = true;
                else if (key == "allocation_id") have_id = true;
                else if (key == "value0") have_value0 = true;
                else have_value1 = true;
            } else if (key == "stack_trace" || key == "stack_module_bases") {
                if (!parse_stack_field(key, stack)) return false;
            } else if (!skip_value(1)) return false;
            skip_space();
            if (consume('}')) break;
            if (!consume(',')) return false;
        }
        return have_event && have_severity && have_confidence && have_action &&
               have_timestamp && have_id && have_value0 && have_value1 && stack.valid();
    }
    bool parse_diagnostics() {
        if (!consume('{')) return false;
        std::unordered_set<std::string> keys;
        bool have_stack_trace = false;
        skip_space();
        if (consume('}')) return false;
        for (;;) {
            std::string key;
            if (!parse_string(&key) || !add_key(keys, key) || !consume(':')) return false;
            if (key == "stack_trace_available") {
                if (!parse_boolean()) return false;
                have_stack_trace = true;
            } else if (!skip_value(1)) return false;
            skip_space();
            if (consume('}')) break;
            if (!consume(',')) return false;
        }
        return have_stack_trace;
    }
    bool parse_event_loss(std::uint64_t* dropped, std::uint64_t* omitted) {
        if (!consume('{')) return false;
        bool have_dropped = false, have_omitted = false;
        std::unordered_set<std::string> keys;
        skip_space();
        if (consume('}')) return false;
        for (;;) {
            std::string key;
            if (!parse_string(&key) || !add_key(keys, key) || !consume(':')) return false;
            if (key == "dropped") {
                if (!parse_uint64(dropped)) return false;
                have_dropped = true;
            } else if (key == "omitted") {
                if (!parse_uint64(omitted)) return false;
                have_omitted = true;
            } else if (!skip_value(1)) return false;
            skip_space();
            if (consume('}')) break;
            if (!consume(',')) return false;
        }
        return have_dropped && have_omitted;
    }

    std::string_view input_;
    std::size_t position_{0};
    std::size_t member_count_{0};
};

std::string_view source_basename(std::string_view path) noexcept {
    const auto separator = path.find_last_of("/\\");
    if (separator != std::string_view::npos) {
        path.remove_prefix(separator + 1);
    } else if (path.size() >= 2 && path[1] == ':' &&
               ((path[0] >= 'A' && path[0] <= 'Z') || (path[0] >= 'a' && path[0] <= 'z'))) {
        path.remove_prefix(2);
    }
    if (path == "." || path == "..") return {};
    return path;
}

std::string_view status_name(const SymbolizationStatus status) noexcept {
    switch (status) {
    case SymbolizationStatus::unresolved: return "unresolved";
    case SymbolizationStatus::resolved: return "resolved";
    case SymbolizationStatus::invalid: return "invalid";
    }
    return {};
}

bool append_symbolized_frame(std::string& output, const SymbolizedFrame& result) {
    using report::json::append_escaped;
    using report::json::append_hex_address;
    using report::json::append_limited;
    using report::json::append_number;
    using report::json::valid_utf8;
    constexpr auto limit = kMaximumSymbolizationReportBytes;
    const auto& frame = result.frame;
    const auto offset = checked_module_offset(frame);
    const auto status = status_name(result.status);
    if (status.empty() || frame.address == 0 || (frame.module_base != 0 && !offset) ||
        (result.status == SymbolizationStatus::resolved && !offset)) return false;
    if (!append_limited(&output, "{\"event_index\":", limit) ||
        !append_number(&output, frame.event_index, limit) ||
        !append_limited(&output, ",\"frame_index\":", limit) ||
        !append_number(&output, frame.frame_index, limit) ||
        !append_limited(&output, ",\"address\":", limit) ||
        !append_hex_address(&output, frame.address, limit) ||
        !append_limited(&output, ",\"module_base\":", limit) ||
        !append_hex_address(&output, frame.module_base, limit) ||
        !append_limited(&output, ",\"module_offset\":", limit) ||
        !(offset ? append_hex_address(&output, *offset, limit) :
                   append_limited(&output, "null", limit)) ||
        !append_limited(&output, ",\"status\":\"", limit) ||
        !append_limited(&output, status, limit) ||
        !append_limited(&output, "\"", limit)) return false;

    if (result.status == SymbolizationStatus::resolved) {
        if (result.function.size() > limit || result.file.size() > limit) return false;
        const auto file = source_basename(result.file);
        if (!result.function.empty() && symbol::is_path_free_function_name(result.function) &&
            valid_utf8(result.function) &&
            (!append_limited(&output, ",\"function\":\"", limit) ||
             !append_escaped(&output, result.function, limit) ||
             !append_limited(&output, "\"", limit))) return false;
        if (!file.empty() && valid_utf8(file)) {
            if (!append_limited(&output, ",\"file\":\"", limit) ||
                !append_escaped(&output, file, limit) ||
                !append_limited(&output, "\"", limit)) return false;
            if (result.line != 0 &&
                (!append_limited(&output, ",\"line\":", limit) ||
                 !append_number(&output, result.line, limit))) return false;
        }
    }
    return append_limited(&output, "}", limit);
}

} // namespace

std::optional<std::uint64_t> parse_hex_address(const std::string_view text) noexcept {
    if (text.size() <= 2 || (!text.starts_with("0x") && !text.starts_with("0X"))) return std::nullopt;
    std::uint64_t value = 0;
    const char* const end = text.data() + text.size();
    const auto parsed = std::from_chars(text.data() + 2, end, value, 16);
    if (parsed.ec != std::errc{} || parsed.ptr != end) return std::nullopt;
    return value;
}

bool parse_inspect_report(const std::string_view input, InspectReportSummary* const summary) noexcept {
    if (summary == nullptr || input.size() > kMaximumSymbolizationReportBytes) return false;
    try {
        std::uint64_t schema_version = 0;
        InspectReportSummary parsed;
        JsonReportParser parser(input);
        if (!parser.parse_inspect_json(&schema_version, &parsed.profile, &parsed.dropped,
                                       &parsed.omitted, &parsed.event_count)) {
            parsed = {};
            if (!JsonReportParser(input).parse_inspect_sarif(parsed)) return false;
        }
        *summary = std::move(parsed);
        return true;
    } catch (...) {
        return false;
    }
}

std::optional<std::uint64_t> checked_module_offset(const ReportedFrame& frame) noexcept {
    if (frame.module_base == 0 || frame.address < frame.module_base) return std::nullopt;
    return frame.address - frame.module_base;
}

bool parse_symbolization_report(const std::string_view input, std::vector<ReportedFrame>* const frames,
                                 std::string* const format) noexcept {
    if (frames == nullptr || format == nullptr || input.size() > kMaximumSymbolizationReportBytes) {
        return false;
    }
    try {
        std::vector<ReportedFrame> parsed_frames;
        std::string parsed_format;
        JsonReportParser parser(input);
        if (!parser.parse_symbols(parsed_frames, parsed_format)) return false;
        frames->swap(parsed_frames);
        format->swap(parsed_format);
        return true;
    } catch (...) {
        return false;
    }
}

bool build_symbolization_report(const std::string_view source_format,
                                 const std::span<const SymbolizedFrame> frames,
                                 std::string* const output) noexcept {
    if (output == nullptr || (source_format != "json" && source_format != "sarif")) return false;
    try {
        using report::json::append_limited;
        constexpr auto limit = kMaximumSymbolizationReportBytes;
        std::string report = "{\"schema_version\":1,\"source_format\":\"";
        if (!append_limited(&report, source_format, limit) ||
            !append_limited(&report, "\",\"frames\":[", limit)) return false;
        const ReportedFrame* previous = nullptr;
        for (const auto& result : frames) {
            const auto& frame = result.frame;
            if (frame.frame_index >= kMaximumFrames) return false;
            if (previous != nullptr) {
                if (frame.event_index < previous->event_index ||
                    (frame.event_index == previous->event_index &&
                     frame.frame_index <= previous->frame_index)) return false;
                if (!append_limited(&report, ",", limit)) return false;
            }
            if (!append_symbolized_frame(report, result)) return false;
            previous = &frame;
        }
        if (!append_limited(&report, "]}", limit)) return false;
        output->swap(report);
        return true;
    } catch (...) {
        return false;
    }
}

} // namespace memguard::cli
