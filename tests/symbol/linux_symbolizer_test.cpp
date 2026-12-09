#include "symbolizer.hpp"

#include <cstdint>
#include <dlfcn.h>
#include <iostream>
#include <limits>

#line 200 "/private/memguard-build/linux_symbolizer_fixture.cpp"
extern "C" [[gnu::noinline]] int memguard_symbol_fixture(int value) {
    return value + 1;
}
#line 15 "linux_symbolizer_test.cpp"

int main(int argc, char* argv[]) {
    using memguard::symbol::SymbolizationStatus;
    using memguard::symbol::symbolize_image;
    if (argc != 4) {
        std::cerr << "expected the stripped ELF and two separate debug file paths\n";
        return 1;
    }

    Dl_info module{};
    if (::dladdr(reinterpret_cast<const void*>(&memguard_symbol_fixture), &module) == 0 ||
        module.dli_fbase == nullptr || memguard_symbol_fixture(9) != 10) {
        std::cerr << "could not identify the fixture's loaded module\n";
        return 1;
    }
    const auto runtime_base = reinterpret_cast<std::uintptr_t>(module.dli_fbase);
    const auto runtime_address = reinterpret_cast<std::uintptr_t>(&memguard_symbol_fixture);
    constexpr std::uint64_t reported_base = 0x700000000000;
    const auto reported_address = reported_base + (runtime_address - runtime_base);
    for (const char* image : {argv[0], argv[2], argv[3]}) {
        const auto resolved = symbolize_image(image, reported_base, reported_address);
        if (resolved.status != SymbolizationStatus::resolved ||
            resolved.function != "memguard_symbol_fixture" ||
            resolved.file != "linux_symbolizer_fixture.cpp" || resolved.line != 200) {
            std::cerr << image << ": expected the fixture function and source basename at line 200; "
                      << "got status " << static_cast<int>(resolved.status) << ", function " << resolved.function
                      << ", file " << resolved.file << ", line " << resolved.line << '\n';
            return 1;
        }
    }

    const auto stripped = symbolize_image(argv[1], reported_base, reported_address);
    if (stripped.status != SymbolizationStatus::unresolved ||
        !stripped.function.empty() || !stripped.file.empty() || stripped.line != 0) {
        std::cerr << "a stripped image must stay unresolved even if its debuglink target exists\n";
        return 1;
    }
    if (symbolize_image(argv[0], reported_base, reported_base - 1).status !=
            SymbolizationStatus::invalid ||
        symbolize_image(argv[0], reported_base, std::numeric_limits<std::uint64_t>::max()).status !=
            SymbolizationStatus::invalid) {
        std::cerr << "underflow and out-of-image offsets must be invalid\n";
        return 1;
    }
    if (symbolize_image(argv[0], 0, reported_address).status != SymbolizationStatus::unresolved ||
        symbolize_image("missing-memguard-symbol-fixture", reported_base, reported_address).status !=
            SymbolizationStatus::unresolved) {
        std::cerr << "an unknown module or missing image must stay unresolved\n";
        return 1;
    }
    return 0;
}
