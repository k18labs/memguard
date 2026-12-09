#include "symbolizer.hpp"

#include <cstddef>
#include <cstdint>
#include <elf.h>
#include <dlfcn.h>
#include <fstream>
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

    Elf64_Ehdr native_header{};
    std::ifstream native_image(argv[0], std::ios::binary);
    if (!native_image.read(reinterpret_cast<char*>(&native_header), sizeof(native_header))) {
        std::cerr << "could not read the native ELF fixture header\n";
        return 1;
    }
#if defined(__aarch64__)
    constexpr auto native_machine = EM_AARCH64;
#else
    constexpr auto native_machine = EM_X86_64;
#endif
    if (native_header.e_machine != native_machine) {
        std::cerr << "symbolizer fixture must be a native-architecture ELF image\n";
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

    // Preserve the real image layout and symbols while selecting a foreign machine.
    auto foreign_image = std::filesystem::path(argv[0]);
    foreign_image += ".foreign";
    std::filesystem::copy_file(argv[0], foreign_image, std::filesystem::copy_options::overwrite_existing);
    {
        std::fstream file(foreign_image, std::ios::binary | std::ios::in | std::ios::out);
        file.seekp(offsetof(Elf64_Ehdr, e_machine));
        const char machine[] = {EM_386, 0};
        file.write(machine, sizeof(machine));
        file.close();
        if (!file) return 1;
    }
    const auto wrong_machine = symbolize_image(foreign_image, reported_base, reported_address);
    std::filesystem::remove(foreign_image);
    if (wrong_machine.status != SymbolizationStatus::unresolved) {
        std::cerr << "an ELF image for another machine must stay unresolved\n";
        return 1;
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
