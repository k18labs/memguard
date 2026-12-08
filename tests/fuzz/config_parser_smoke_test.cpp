#include "memguard/policy/config.hpp"

#include <cstddef>
#include <cstdint>
#include <iostream>
#include <string>
#include <string_view>

namespace {

constexpr std::string_view seed = R"toml(schema_version = 1
[runtime]
profile = "balanced"
strict = true
[allocator]
thread_cache = false
metadata_validation = true
[protection]
guard_pages = "sampled"
redzones = true
quarantine = true
[quarantine]
max_bytes = 67108864
[diagnostics]
enabled = true
allocation_tracking = true
stack_traces = "sampled"
format = "json"
output = "./memguard-reports"
max_report_bytes = 1048576
[privacy]
include_memory_contents = false
include_environment = false
include_absolute_paths = false
[limits]
max_tracked_bytes = 1073741824
)toml";

bool exercise(std::string_view input) {
    memguard::policy::RuntimeConfig config{};
    memguard::policy::ConfigError error{};
    if (!memguard::policy::parse_config(input, &config, &error)) return true;
    return memguard::policy::validate_config(config, nullptr);
}

std::uint32_t next_random(std::uint32_t* state) {
    *state ^= *state << 13;
    *state ^= *state >> 17;
    *state ^= *state << 5;
    return *state;
}

} // namespace

int main() {
    std::size_t cases = 0;
    std::string mutated(seed);
    for (std::size_t index = 0; index < seed.size(); ++index) {
        mutated.assign(seed);
        mutated[index] = mutated[index] == 'x' ? 'y' : 'x';
        if (!exercise(mutated)) return 1;
        ++cases;
    }

    for (std::size_t length = 0; length <= seed.size(); ++length) {
        if (!exercise(seed.substr(0, length))) return 1;
        ++cases;
    }

    std::uint32_t state = 0x6d656d67U;
    for (std::size_t iteration = 0; iteration < 2048; ++iteration) {
        const auto length = static_cast<std::size_t>(next_random(&state) % 512);
        std::string input(length, '\0');
        for (char& byte : input) byte = static_cast<char>(next_random(&state) & 0xffU);
        if (!exercise(input)) return 1;
        ++cases;
    }

    std::cout << "configuration parser fuzz smoke passed " << cases << " inputs\n";
    return 0;
}
