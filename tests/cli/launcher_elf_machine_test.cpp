#include "elf_machine.hpp"

#include <iostream>

int main() {
    bool ok = true;
    const auto check = [&ok](const bool condition, const char* const description) {
        if (!condition) {
            std::cerr << "FAIL: " << description << '\n';
            ok = false;
        }
    };
    check(memguard::cli::detail::supports_elf_machine(EM_X86_64), "x86-64 ELF remains supported");
    check(memguard::cli::detail::supports_elf_machine(EM_AARCH64), "AArch64 ELF is supported");
    check(!memguard::cli::detail::supports_elf_machine(EM_386), "i386 ELF remains rejected");
    check(!memguard::cli::detail::supports_elf_machine(EM_ARM), "32-bit ARM ELF remains rejected");
    return ok ? 0 : 1;
}
