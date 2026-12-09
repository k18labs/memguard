#include "pe_machine.hpp"

#include <iostream>

int main() {
    bool ok = true;
    const auto check = [&ok](const bool condition, const char* const description) {
        if (!condition) {
            std::cerr << "FAIL: " << description << '\n';
            ok = false;
        }
    };
    check(memguard::cli::detail::supports_pe_machine(IMAGE_FILE_MACHINE_AMD64),
          "x64 PE remains supported");
    check(memguard::cli::detail::supports_pe_machine(IMAGE_FILE_MACHINE_ARM64),
          "ARM64 PE is supported");
    check(!memguard::cli::detail::supports_pe_machine(IMAGE_FILE_MACHINE_I386),
          "i386 PE remains rejected");
    check(!memguard::cli::detail::supports_pe_machine(IMAGE_FILE_MACHINE_ARMNT),
          "32-bit ARM PE remains rejected");
    return ok ? 0 : 1;
}
