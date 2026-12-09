#include "memguard/policy/config.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, const std::size_t size) {
    memguard::policy::RuntimeConfig config{};
    memguard::policy::ConfigError error{};
    const auto* const text = reinterpret_cast<const char*>(data);
    if (memguard::policy::parse_config(std::string_view(text, size), &config, &error)) {
        (void)memguard::policy::validate_config(config, &error);
    }
    return 0;
}
