#include "memguard/memguard.h"
#include "memguard/platform/stack_trace.hpp"

#include <cstdint>
#include <iostream>
#include <string>
#include <string_view>

#if defined(_MSC_VER)
#define MEMGUARD_NOINLINE __declspec(noinline)
#else
#define MEMGUARD_NOINLINE [[gnu::noinline]]
#endif

extern "C" MEMGUARD_NOINLINE void* memguard_capture_fixture_frame() {
    void* const allocation = mg_malloc(128);
    return allocation;
}

int main(const int argc, char** const argv) {
    if (argc != 2 || (std::string_view(argv[1]) != "json" && std::string_view(argv[1]) != "sarif")) {
        return 1;
    }
    const auto config_text = std::string(
        "schema_version = 1\n[runtime]\nprofile = \"diagnostic\"\n"
        "[diagnostics]\noutput = \".\"\nstack_traces = \"all\"\nformat = \"") + argv[1] + "\"\n";
    auto* const config = mg_config_create();
    if (config == nullptr) return 1;
    const auto loaded = mg_config_load_toml(config, config_text.c_str());
    const auto initialized = loaded == MG_STATUS_OK ? mg_initialize(config) : loaded;
    mg_config_destroy(config);
    if (initialized != MG_STATUS_OK) {
        std::cerr << "Could not initialize capture fixture: " << initialized << '\n';
        return 1;
    }

    void* const allocation = memguard_capture_fixture_frame();
    if (allocation == nullptr) return 1;
#line 100 "capture_symbolization_fixture.cpp"
    mg_free(allocation);
    if (mg_flush_reports() != MG_STATUS_OK || mg_shutdown() != MG_STATUS_OK) return 1;
    const auto base = memguard::platform::module_base_for_address(
        reinterpret_cast<std::uintptr_t>(&memguard_capture_fixture_frame));
    if (base == 0) return 1;
    std::cout << "0x" << std::hex << base;
}