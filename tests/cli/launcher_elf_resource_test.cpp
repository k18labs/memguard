#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

#include <elf.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

namespace {

constexpr std::uint64_t kImageBytes = 32ULL * 1024 * 1024;
constexpr std::uint64_t kStringTableOffset = 4096;
constexpr long kMaximumChildRssKiB = 24 * 1024;

bool write_fixture(const std::filesystem::path& path) {
    Elf64_Ehdr header{};
    std::memcpy(header.e_ident, ELFMAG, SELFMAG);
    header.e_ident[EI_CLASS] = ELFCLASS64;
    header.e_ident[EI_DATA] = ELFDATA2LSB;
    header.e_ident[EI_VERSION] = EV_CURRENT;
    header.e_type = ET_DYN;
    header.e_machine = EM_X86_64;
    header.e_version = EV_CURRENT;
    header.e_phoff = sizeof(Elf64_Ehdr);
    header.e_ehsize = sizeof(Elf64_Ehdr);
    header.e_phentsize = sizeof(Elf64_Phdr);
    header.e_phnum = 2;

    std::array<Elf64_Phdr, 2> programs{};
    programs[0].p_type = PT_LOAD;
    programs[0].p_offset = 0;
    programs[0].p_vaddr = 0;
    programs[0].p_filesz = kImageBytes;
    programs[0].p_memsz = kImageBytes;
    programs[1].p_type = PT_DYNAMIC;
    programs[1].p_offset = 256;
    programs[1].p_vaddr = 256;
    programs[1].p_filesz = 4 * sizeof(Elf64_Dyn);
    programs[1].p_memsz = programs[1].p_filesz;

    std::array<Elf64_Dyn, 4> dynamic{};
    dynamic[0].d_tag = DT_STRTAB;
    dynamic[0].d_un.d_ptr = kStringTableOffset;
    dynamic[1].d_tag = DT_STRSZ;
    dynamic[1].d_un.d_val = kImageBytes - kStringTableOffset;
    dynamic[2].d_tag = DT_NEEDED;
    dynamic[2].d_un.d_val = 0;
    dynamic[3].d_tag = DT_NULL;

    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file || !file.write(reinterpret_cast<const char*>(&header), sizeof(header)) ||
        !file.write(reinterpret_cast<const char*>(programs.data()), sizeof(programs))) {
        return false;
    }
    file.seekp(256);
    if (!file.write(reinterpret_cast<const char*>(dynamic.data()), sizeof(dynamic))) return false;
    file.seekp(static_cast<std::streamoff>(kStringTableOffset));
    std::array<char, 4096> nonzero{};
    nonzero.fill('A');
    std::uint64_t remaining = kImageBytes - kStringTableOffset;
    while (remaining != 0) {
        const auto chunk = static_cast<std::streamsize>(
            std::min<std::uint64_t>(remaining, nonzero.size()));
        if (!file.write(nonzero.data(), chunk)) return false;
        remaining -= static_cast<std::uint64_t>(chunk);
    }
    return static_cast<bool>(file);
}

} // namespace

int main(const int argc, char** argv) {
    if (argc != 2) return 2;
    const auto fixture = std::filesystem::temp_directory_path() /
        ("memguard-elf-resource-" + std::to_string(static_cast<long long>(getpid())));
    if (!write_fixture(fixture)) {
        std::cerr << "could not create synthetic ELF fixture\n";
        return 1;
    }
    if (chmod(fixture.c_str(), 0700) != 0) {
        std::filesystem::remove(fixture);
        std::cerr << "could not make ELF fixture executable\n";
        return 1;
    }

    const pid_t child = fork();
    if (child == 0) {
        char* const child_argv[] = {argv[1], const_cast<char*>("run"),
            const_cast<char*>("--"), const_cast<char*>(fixture.c_str()), nullptr};
        execv(argv[1], child_argv);
        _exit(127);
    }
    if (child < 0) {
        std::filesystem::remove(fixture);
        std::cerr << "could not launch CLI fixture\n";
        return 1;
    }

    int status = 0;
    struct rusage usage{};
    const auto waited = wait4(child, &status, 0, &usage);
    std::filesystem::remove(fixture);
    if (waited != child || !WIFEXITED(status) || WEXITSTATUS(status) != 65) {
        std::cerr << "launcher did not reject the malformed ELF dependency table\n";
        return 1;
    }
    if (usage.ru_maxrss >= kMaximumChildRssKiB) {
        std::cerr << "launcher exceeded the bounded-memory allowance while reading ELF names: "
                  << usage.ru_maxrss << " KiB\n";
        return 1;
    }
    return 0;
}
