#pragma once

#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace memguard::report::json {

inline bool valid_utf8(const std::string_view value) noexcept {
    std::size_t index = 0;
    while (index < value.size()) {
        const auto first = static_cast<unsigned char>(value[index]);
        if (first <= 0x7f) {
            ++index;
            continue;
        }

        std::size_t continuation_count = 0;
        unsigned char second_min = 0x80;
        unsigned char second_max = 0xbf;
        if (first >= 0xc2 && first <= 0xdf) {
            continuation_count = 1;
        } else if (first >= 0xe0 && first <= 0xef) {
            continuation_count = 2;
            if (first == 0xe0) second_min = 0xa0;
            if (first == 0xed) second_max = 0x9f;
        } else if (first >= 0xf0 && first <= 0xf4) {
            continuation_count = 3;
            if (first == 0xf0) second_min = 0x90;
            if (first == 0xf4) second_max = 0x8f;
        } else {
            return false;
        }

        if (continuation_count > value.size() - index - 1) {
            return false;
        }
        const auto second = static_cast<unsigned char>(value[index + 1]);
        if (second < second_min || second > second_max) {
            return false;
        }
        for (std::size_t offset = 2; offset <= continuation_count; ++offset) {
            const auto byte = static_cast<unsigned char>(value[index + offset]);
            if (byte < 0x80 || byte > 0xbf) {
                return false;
            }
        }
        index += continuation_count + 1;
    }
    return true;
}

inline bool append_limited(std::string* const output,
                    const std::string_view text,
                    const std::size_t max_bytes) {
    if (output->size() > max_bytes || text.size() > max_bytes - output->size() ||
        text.size() > output->max_size() - output->size()) {
        return false;
    }
    output->append(text.data(), text.size());
    return true;
}

inline bool append_escaped(std::string* const output,
                    const std::string_view value,
                    const std::size_t max_bytes) {
    constexpr char hex[] = "0123456789abcdef";
    for (const char raw_character : value) {
        const auto character = static_cast<unsigned char>(raw_character);
        const char* replacement = nullptr;
        switch (character) {
        case '"': replacement = "\\\""; break;
        case '\\': replacement = "\\\\"; break;
        case '\b': replacement = "\\b"; break;
        case '\f': replacement = "\\f"; break;
        case '\n': replacement = "\\n"; break;
        case '\r': replacement = "\\r"; break;
        case '\t': replacement = "\\t"; break;
        default: break;
        }
        if (replacement != nullptr) {
            if (!append_limited(output, replacement, max_bytes)) {
                return false;
            }
        } else if (character < 0x20) {
            const char escape[] = {'\\', 'u', '0', '0', hex[character >> 4],
                                   hex[character & 0x0f]};
            if (!append_limited(output, std::string_view(escape, sizeof(escape)), max_bytes)) {
                return false;
            }
        } else if (!append_limited(output, std::string_view(&raw_character, 1), max_bytes)) {
            return false;
        }
    }
    return true;
}

inline bool append_number(std::string* const output,
                   const std::uint64_t value,
                   const std::size_t max_bytes) {
    std::array<char, 20> buffer{};
    const auto converted = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value);
    if (converted.ec != std::errc{}) {
        return false;
    }
    return append_limited(output,
                          std::string_view(buffer.data(),
                                           static_cast<std::size_t>(converted.ptr - buffer.data())),
                          max_bytes);
}

inline bool append_hex_address(std::string* const output, const std::uint64_t address,
                        const std::size_t max_bytes) {
    std::array<char, 16> buffer{};
    const auto converted = std::to_chars(buffer.data(), buffer.data() + buffer.size(), address, 16);
    return converted.ec == std::errc{} && append_limited(output, "\"0x", max_bytes) &&
           append_limited(output,
               std::string_view(buffer.data(), static_cast<std::size_t>(converted.ptr - buffer.data())),
               max_bytes) && append_limited(output, "\"", max_bytes);
}

} // namespace memguard::report::json
