#include "symbolizer.hpp"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <fstream>
#include <iostream>
#include <limits>

int memguard_symbol_data_fixture = 9;

#ifdef MEMGUARD_MISMATCHED_PDB_FIXTURE
#define MEMGUARD_FIXTURE_SOURCE "C:/private/memguard-build/windows_mismatched_pdb_fixture.cpp"
#else
#define MEMGUARD_FIXTURE_SOURCE "C:/private/memguard-build/windows_symbolizer_fixture.cpp"
#endif
#line 200 MEMGUARD_FIXTURE_SOURCE
extern "C" __declspec(noinline) int memguard_symbol_fixture(int value) {
    return value + 1;
}

namespace fixture {

struct Fraction {
    int numerator;
};

__declspec(noinline) Fraction operator/(Fraction fraction, int divisor) {
    return {fraction.numerator / divisor};
}

} // namespace fixture
#line 15 "windows_symbolizer_test.cpp"

int main(int argc, char* argv[]) {
    using memguard::symbol::SymbolizationStatus;
    using memguard::symbol::symbolize_image;
    if (argc != 4 || !std::filesystem::is_regular_file(argv[2]) || !std::filesystem::is_regular_file(argv[3])) {
        std::cerr << "expected the fixture PE, its adjacent PDB, and an unrelated PDB\n";
        return 1;
    }

    std::ifstream native_image(argv[1], std::ios::binary);
    IMAGE_DOS_HEADER native_dos{};
    DWORD native_signature = 0;
    IMAGE_FILE_HEADER native_coff{};
    if (!native_image.read(reinterpret_cast<char*>(&native_dos), sizeof(native_dos)) ||
        native_dos.e_magic != IMAGE_DOS_SIGNATURE ||
        !native_image.seekg(native_dos.e_lfanew) ||
        !native_image.read(reinterpret_cast<char*>(&native_signature), sizeof(native_signature)) ||
        native_signature != IMAGE_NT_SIGNATURE ||
        !native_image.read(reinterpret_cast<char*>(&native_coff), sizeof(native_coff))) {
        std::cerr << "could not read the native PE fixture header\n";
        return 1;
    }
#if defined(_M_ARM64) || defined(__aarch64__)
    constexpr auto native_machine = IMAGE_FILE_MACHINE_ARM64;
#else
    constexpr auto native_machine = IMAGE_FILE_MACHINE_AMD64;
#endif
    if (native_coff.Machine != native_machine) {
        std::cerr << "symbolizer fixture must be a native-architecture PE image\n";
        return 1;
    }

    const auto runtime_base = reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));
    const auto runtime_address = reinterpret_cast<std::uintptr_t>(&memguard_symbol_fixture);
    if (runtime_base == 0 || runtime_address <= runtime_base ||
        memguard_symbol_fixture(memguard_symbol_data_fixture) != 10) {
        std::cerr << "could not identify the fixture's loaded module\n";
        return 1;
    }
    constexpr std::uint64_t reported_base = 0x700000000000;
    const auto reported_address = reported_base + (runtime_address - runtime_base);
    for (const char* image : {argv[1], argv[2]}) {
        const auto resolved = symbolize_image(image, reported_base, reported_address);
        if (resolved.status != SymbolizationStatus::resolved ||
            resolved.function != "memguard_symbol_fixture" ||
            resolved.file != "windows_symbolizer_fixture.cpp" || resolved.line < 200 || resolved.line > 201) {
            std::cerr << image << ": expected the fixture function and source basename at line 200 or 201; "
                      << "got status " << static_cast<int>(resolved.status) << ", function " << resolved.function
                      << ", file " << resolved.file << ", line " << resolved.line << '\n';
            return 1;
        }
    }
    const auto interior = symbolize_image(argv[2], reported_base, reported_address + 1);
    if (interior.status != SymbolizationStatus::resolved || interior.function != "memguard_symbol_fixture") {
        std::cerr << "an interior program counter must resolve to the containing function\n";
        return 1;
    }

    const auto wrong_pdb = symbolize_image(argv[3], reported_base, reported_address);
    if (wrong_pdb.status != SymbolizationStatus::resolved ||
        wrong_pdb.file != "windows_mismatched_pdb_fixture.cpp") {
        std::cerr << "the unrelated PDB must have different line data at the same offset\n";
        return 1;
    }

    const auto operator_offset = reinterpret_cast<std::uintptr_t>(&fixture::operator/) - runtime_base;
    const auto division = symbolize_image(argv[1], reported_base, reported_base + operator_offset);
    if ((fixture::Fraction{20} / 2).numerator != 10 ||
        division.status != SymbolizationStatus::resolved || division.function != "fixture::operator/") {
        std::cerr << "expected the fixture's division operator; got function " << division.function
                  << ", file " << division.file << ", line " << division.line << '\n';
        return 1;
    }

    // Keep the original PDB reachable at its embedded build path. A copy of
    // the PE without its sidecar must never inherit the original PDB.
    const auto isolated_directory = std::filesystem::path(argv[1]).parent_path() / L"fixture-without-pdb";
    std::filesystem::create_directories(isolated_directory);
    const auto isolated_image = isolated_directory / std::filesystem::path(argv[1]).filename();
    const auto isolated_pdb = isolated_directory / std::filesystem::path(argv[2]).filename();
    std::filesystem::remove(isolated_pdb);
    std::filesystem::copy_file(argv[1], isolated_image, std::filesystem::copy_options::overwrite_existing);
    const auto missing_pdb = symbolize_image(isolated_image, reported_base, reported_address);
    std::filesystem::copy_file(argv[3], isolated_pdb);
    const auto mismatched_pdb = symbolize_image(isolated_image, reported_base, reported_address);
    std::filesystem::copy_file(argv[2], isolated_pdb, std::filesystem::copy_options::overwrite_existing);
    {
        std::fstream file(isolated_image, std::ios::binary | std::ios::in | std::ios::out);
        IMAGE_DOS_HEADER dos{};
        file.read(reinterpret_cast<char*>(&dos), sizeof(dos));
        file.seekp(static_cast<std::streamoff>(dos.e_lfanew) + sizeof(DWORD));
        const WORD machine = IMAGE_FILE_MACHINE_I386;
        file.write(reinterpret_cast<const char*>(&machine), sizeof(machine));
        file.close();
        if (!file) return 1;
    }
    const auto wrong_machine = symbolize_image(isolated_image, reported_base, reported_address);
    std::filesystem::remove(isolated_pdb);
    std::filesystem::remove(isolated_image);
    if (wrong_machine.status != SymbolizationStatus::unresolved) {
        std::cerr << "a PE image for another machine must stay unresolved\n";
        return 1;
    }
    if (missing_pdb.status != SymbolizationStatus::unresolved ||
        !missing_pdb.function.empty() || !missing_pdb.file.empty() || missing_pdb.line != 0) {
        std::cerr << "the PE copy without an adjacent PDB must stay unresolved\n";
        return 1;
    }
    if (mismatched_pdb.status != SymbolizationStatus::unresolved ||
        !mismatched_pdb.function.empty() || !mismatched_pdb.file.empty() || mismatched_pdb.line != 0) {
        std::cerr << "the PE copy with an unrelated PDB under the expected filename must stay unresolved\n";
        return 1;
    }

    if (symbolize_image(argv[1], reported_base, reported_base - 1).status != SymbolizationStatus::invalid ||
        symbolize_image(argv[1], reported_base, reported_base + 0x40000000).status !=
            SymbolizationStatus::invalid ||
        symbolize_image(argv[1], reported_base, std::numeric_limits<std::uint64_t>::max()).status !=
            SymbolizationStatus::invalid) {
        std::cerr << "underflow and out-of-image offsets must be invalid\n";
        return 1;
    }
    if (symbolize_image(argv[1], 0, reported_address).status != SymbolizationStatus::unresolved) {
        std::cerr << "an unknown module must stay unresolved\n";
        return 1;
    }
    if (symbolize_image(isolated_image, reported_base, reported_address).status != SymbolizationStatus::unresolved) {
        std::cerr << "a missing image must stay unresolved\n";
        return 1;
    }
    const auto data_offset = reinterpret_cast<std::uintptr_t>(&memguard_symbol_data_fixture) - runtime_base;
    for (const auto offset : {std::uint64_t{0}, data_offset}) {
        const auto no_symbols = symbolize_image(argv[2], reported_base, reported_base + offset);
        if (no_symbols.status != SymbolizationStatus::unresolved) {
            std::cerr << "an address without code must stay unresolved; got function " << no_symbols.function
                      << ", file " << no_symbols.file << ", line " << no_symbols.line << '\n';
            return 1;
        }
    }
    return 0;
}
