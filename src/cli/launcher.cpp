#include "launcher.hpp"

#include "memguard/policy/config.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <winnt.h>
#include "pe_machine.hpp"
#else
#include "elf_machine.hpp"
#include <elf.h>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace memguard::cli {
namespace {

constexpr int kUsageError = 2;
constexpr int kConfigError = 64;
constexpr int kUnsupportedIntegration = 65;
constexpr int kLaunchError = 66;
constexpr std::size_t kMaximumConfigBytes = 64 * 1024;

class BinaryReader final {
public:
    static constexpr std::uint64_t kMaximumStringBytes = 4096;

    explicit BinaryReader(const std::filesystem::path& path) : file_(path, std::ios::binary) {
        if (!file_) return;
        file_.seekg(0, std::ios::end);
        const auto end = file_.tellg();
        if (end < 0) return;
        size_ = static_cast<std::uint64_t>(end);
        file_.seekg(0, std::ios::beg);
        valid_ = static_cast<bool>(file_);
    }

    [[nodiscard]] bool valid() const noexcept { return valid_; }
    [[nodiscard]] std::uint64_t size() const noexcept { return size_; }

    template <class T>
    [[nodiscard]] bool read(const std::uint64_t offset, T* const output) {
        if (!valid_ || output == nullptr || offset > size_ || sizeof(T) > size_ - offset ||
            offset > static_cast<std::uint64_t>(std::numeric_limits<std::streamoff>::max())) {
            return false;
        }
        file_.clear();
        file_.seekg(static_cast<std::streamoff>(offset), std::ios::beg);
        return static_cast<bool>(file_.read(reinterpret_cast<char*>(output), sizeof(T)));
    }

    [[nodiscard]] bool read_string(const std::uint64_t offset,
                                   const std::uint64_t limit,
                                   std::string* const output) {
        if (!valid_ || output == nullptr || offset >= size_ || limit > size_ - offset) return false;
        output->clear();
        file_.clear();
        file_.seekg(static_cast<std::streamoff>(offset), std::ios::beg);
        const auto bounded_limit = std::min(limit, kMaximumStringBytes);
        for (std::uint64_t index = 0; index < bounded_limit; ++index) {
            char character = 0;
            if (!file_.get(character)) return false;
            if (character == '\0') return true;
            output->push_back(character);
        }
        return false;
    }

private:
    std::ifstream file_;
    std::uint64_t size_{0};
    bool valid_{false};
};

bool has_memguard_dependency(const std::filesystem::path& executable) {
    BinaryReader reader(executable);
    if (!reader.valid()) return false;
#ifdef _WIN32
    IMAGE_DOS_HEADER dos{};
    if (!reader.read(0, &dos) || dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew < 0) return false;
    const auto nt_offset = static_cast<std::uint64_t>(dos.e_lfanew);
    DWORD signature = 0;
    IMAGE_FILE_HEADER file_header{};
    IMAGE_OPTIONAL_HEADER64 optional_header{};
    if (!reader.read(nt_offset, &signature) || signature != IMAGE_NT_SIGNATURE ||
        !reader.read(nt_offset + sizeof(signature), &file_header) ||
        !detail::supports_pe_machine(file_header.Machine) ||
        !reader.read(nt_offset + sizeof(signature) + sizeof(file_header), &optional_header) ||
        optional_header.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
        file_header.SizeOfOptionalHeader <
            offsetof(IMAGE_OPTIONAL_HEADER64, DataDirectory) +
                (IMAGE_DIRECTORY_ENTRY_IMPORT + 1) * sizeof(IMAGE_DATA_DIRECTORY) ||
        optional_header.NumberOfRvaAndSizes <= IMAGE_DIRECTORY_ENTRY_IMPORT) return false;
    const auto import_directory = optional_header.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (import_directory.VirtualAddress == 0 || import_directory.Size < sizeof(IMAGE_IMPORT_DESCRIPTOR))
        return false;

    std::vector<IMAGE_SECTION_HEADER> sections(file_header.NumberOfSections);
    const auto section_offset = nt_offset + sizeof(signature) + sizeof(file_header) +
        file_header.SizeOfOptionalHeader;
    if (sections.empty() || section_offset > reader.size() ||
        sections.size() > (reader.size() - section_offset) / sizeof(IMAGE_SECTION_HEADER)) return false;
    for (std::size_t index = 0; index < sections.size(); ++index) {
        if (!reader.read(section_offset + index * sizeof(IMAGE_SECTION_HEADER), &sections[index]))
            return false;
    }
    auto rva_to_offset = [&sections, &reader](const std::uint32_t rva,
                                               std::uint64_t* const offset) {
        for (const auto& section : sections) {
            if (rva >= section.VirtualAddress &&
                rva - section.VirtualAddress < section.SizeOfRawData) {
                const std::uint64_t raw = static_cast<std::uint64_t>(section.PointerToRawData) +
                    (rva - section.VirtualAddress);
                if (raw >= reader.size()) return false;
                *offset = raw;
                return true;
            }
        }
        return false;
    };
    std::uint64_t import_offset = 0;
    if (!rva_to_offset(import_directory.VirtualAddress, &import_offset)) return false;
    const std::size_t maximum_descriptors = import_directory.Size / sizeof(IMAGE_IMPORT_DESCRIPTOR);
    for (std::size_t index = 0; index < maximum_descriptors; ++index) {
        IMAGE_IMPORT_DESCRIPTOR descriptor{};
        if (!reader.read(import_offset + index * sizeof(descriptor), &descriptor)) return false;
        if (descriptor.Name == 0) break;
        std::uint64_t name_offset = 0;
        std::string library;
        if (!rva_to_offset(descriptor.Name, &name_offset) ||
            !reader.read_string(name_offset, std::min<std::uint64_t>(reader.size() - name_offset, 512),
                                &library)) return false;
        std::transform(library.begin(), library.end(), library.begin(),
                       [](unsigned char value) { return static_cast<char>(std::tolower(value)); });
        if (library == "memguard.dll") return true;
    }
    return false;
#else
    Elf64_Ehdr header{};
    if (!reader.read(0, &header) || std::memcmp(header.e_ident, ELFMAG, SELFMAG) != 0 ||
        header.e_ident[EI_CLASS] != ELFCLASS64 || header.e_ident[EI_DATA] != ELFDATA2LSB ||
        !detail::supports_elf_machine(header.e_machine) || header.e_phentsize != sizeof(Elf64_Phdr) ||
        header.e_phnum == 0 || header.e_phnum > 4096 || header.e_phoff > reader.size() ||
        header.e_phnum > (reader.size() - header.e_phoff) / sizeof(Elf64_Phdr)) return false;
    std::vector<Elf64_Phdr> headers(header.e_phnum);
    for (std::size_t index = 0; index < headers.size(); ++index) {
        if (!reader.read(header.e_phoff + index * sizeof(Elf64_Phdr), &headers[index])) return false;
    }
    const Elf64_Phdr* dynamic = nullptr;
    for (const auto& program : headers) {
        if (program.p_type == PT_DYNAMIC) {
            dynamic = &program;
            break;
        }
    }
    if (dynamic == nullptr || dynamic->p_offset > reader.size() || dynamic->p_filesz > reader.size() - dynamic->p_offset)
        return false;
    std::uint64_t string_table_address = 0;
    std::uint64_t string_table_size = 0;
    std::vector<std::uint64_t> needed_strings;
    const auto dynamic_count = dynamic->p_filesz / sizeof(Elf64_Dyn);
    if (dynamic_count > 65536) return false;
    bool terminated = false;
    for (std::uint64_t index = 0; index < dynamic_count; ++index) {
        Elf64_Dyn entry{};
        if (!reader.read(dynamic->p_offset + index * sizeof(entry), &entry)) return false;
        if (entry.d_tag == DT_NULL) {
            terminated = true;
            break;
        }
        if (entry.d_tag == DT_STRTAB) string_table_address = entry.d_un.d_ptr;
        else if (entry.d_tag == DT_STRSZ) string_table_size = entry.d_un.d_val;
        else if (entry.d_tag == DT_NEEDED) needed_strings.push_back(entry.d_un.d_val);
    }
    if (!terminated || string_table_address == 0 || string_table_size == 0) return false;
    std::uint64_t string_table_offset = 0;
    bool mapped = false;
    for (const auto& program : headers) {
        if (program.p_type == PT_LOAD && string_table_address >= program.p_vaddr &&
            string_table_address - program.p_vaddr < program.p_filesz) {
            string_table_offset = program.p_offset + (string_table_address - program.p_vaddr);
            mapped = string_table_offset <= reader.size() &&
                string_table_size <= reader.size() - string_table_offset;
            break;
        }
    }
    if (!mapped) return false;
    for (const auto offset : needed_strings) {
        if (offset >= string_table_size) return false;
        std::string library;
        if (!reader.read_string(string_table_offset + offset, string_table_size - offset, &library))
            return false;
        if (library == "libmemguard.so" || library == "libmemguard.so.0") return true;
    }
    return false;
#endif
}

bool validate_config_file(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return false;
    std::array<char, kMaximumConfigBytes + 1> contents{};
    file.read(contents.data(), static_cast<std::streamsize>(contents.size()));
    const auto size = file.gcount();
    if (size < 0 || static_cast<std::uint64_t>(size) > kMaximumConfigBytes ||
        file.bad() || (file.fail() && !file.eof())) return false;
    memguard::policy::RuntimeConfig config{};
    memguard::policy::ConfigError error{};
    return memguard::policy::parse_config(
        std::string_view(contents.data(), static_cast<std::size_t>(size)), &config, &error);
}

#ifdef _WIN32
std::wstring widen(const std::string_view input) {
    if (input.empty()) return {};
    const int required = MultiByteToWideChar(CP_ACP, 0, input.data(),
        static_cast<int>(input.size()), nullptr, 0);
    if (required <= 0) return {};
    std::wstring result(static_cast<std::size_t>(required), L'\0');
    if (MultiByteToWideChar(CP_ACP, 0, input.data(), static_cast<int>(input.size()),
                            result.data(), required) != required) return {};
    return result;
}

std::wstring quote_windows_argument(const std::wstring& argument) {
    std::wstring result(1, L'"');
    std::size_t slashes = 0;
    for (const wchar_t character : argument) {
        if (character == L'\\') {
            ++slashes;
        } else if (character == L'"') {
            result.append(slashes * 2 + 1, L'\\');
            result.push_back(L'"');
            slashes = 0;
        } else {
            result.append(slashes, L'\\');
            slashes = 0;
            result.push_back(character);
        }
    }
    result.append(slashes * 2, L'\\');
    result.push_back(L'"');
    return result;
}

bool starts_with_environment_name(std::wstring_view entry, std::wstring_view name) {
    return entry.size() > name.size() && entry[name.size()] == L'=' &&
        CompareStringOrdinal(entry.data(), static_cast<int>(name.size()), name.data(),
                             static_cast<int>(name.size()), TRUE) == CSTR_EQUAL;
}

int spawn_child(const std::filesystem::path& executable,
                const int argc, char** argv, const int command_index,
                const std::filesystem::path& config_path, const std::string& profile) {
    std::vector<std::wstring> arguments;
    arguments.reserve(static_cast<std::size_t>(argc - command_index));
    arguments.push_back(executable.wstring());
    for (int index = command_index + 1; index < argc; ++index) {
        auto argument = widen(argv[index]);
        if (argument.empty() && argv[index][0] != '\0') return kLaunchError;
        arguments.push_back(std::move(argument));
    }
    std::wstring command_line;
    for (const auto& argument : arguments) {
        if (!command_line.empty()) command_line.push_back(L' ');
        command_line += quote_windows_argument(argument);
    }
    std::vector<std::wstring> environment;
    LPWCH source = GetEnvironmentStringsW();
    if (source == nullptr) return kLaunchError;
    for (const wchar_t* item = source; *item != L'\0'; item += std::wcslen(item) + 1) {
        std::wstring entry(item);
        if (!starts_with_environment_name(entry, L"MEMGUARD_CONFIG") &&
            !starts_with_environment_name(entry, L"MEMGUARD_PROFILE")) environment.push_back(std::move(entry));
    }
    FreeEnvironmentStringsW(source);
    if (!config_path.empty()) environment.push_back(L"MEMGUARD_CONFIG=" + config_path.wstring());
    if (!profile.empty()) environment.push_back(L"MEMGUARD_PROFILE=" + widen(profile));
    std::sort(environment.begin(), environment.end(), [](const auto& left, const auto& right) {
        return CompareStringOrdinal(left.c_str(), -1, right.c_str(), -1, TRUE) == CSTR_LESS_THAN;
    });
    std::vector<wchar_t> block;
    for (const auto& entry : environment) {
        block.insert(block.end(), entry.begin(), entry.end());
        block.push_back(L'\0');
    }
    block.push_back(L'\0');
    if (environment.empty()) block.push_back(L'\0');
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(executable.c_str(), command_line.data(), nullptr, nullptr, FALSE,
                        CREATE_UNICODE_ENVIRONMENT, block.data(), nullptr, &startup, &process)) {
        std::cerr << "run: could not start child process (Windows error " << GetLastError() << ")\n";
        return kLaunchError;
    }
    CloseHandle(process.hThread);
    const DWORD wait_status = WaitForSingleObject(process.hProcess, INFINITE);
    DWORD child_status = 0;
    const bool read_status = wait_status == WAIT_OBJECT_0 && GetExitCodeProcess(process.hProcess, &child_status);
    CloseHandle(process.hProcess);
    if (!read_status) {
        std::cerr << "run: could not collect child exit status\n";
        return kLaunchError;
    }
    return static_cast<int>(child_status);
}
#else
int spawn_child(const std::filesystem::path& executable,
                const int argc, char** argv, const int command_index,
                const std::filesystem::path& config_path, const std::string& profile) {
    int error_pipe[2]{};
    if (pipe(error_pipe) != 0) return kLaunchError;
    if (fcntl(error_pipe[1], F_SETFD, FD_CLOEXEC) != 0) {
        close(error_pipe[0]); close(error_pipe[1]);
        return kLaunchError;
    }
    const pid_t child = fork();
    if (child < 0) {
        close(error_pipe[0]); close(error_pipe[1]);
        return kLaunchError;
    }
    if (child == 0) {
        close(error_pipe[0]);
        unsetenv("MEMGUARD_CONFIG");
        unsetenv("MEMGUARD_PROFILE");
        if ((!config_path.empty() && setenv("MEMGUARD_CONFIG", config_path.string().c_str(), 1) != 0) ||
            (!profile.empty() && setenv("MEMGUARD_PROFILE", profile.c_str(), 1) != 0)) {
            const int error = errno;
            static_cast<void>(write(error_pipe[1], &error, sizeof(error)));
            _exit(127);
        }
        std::vector<char*> child_arguments;
        child_arguments.reserve(static_cast<std::size_t>(argc - command_index + 1));
        child_arguments.push_back(const_cast<char*>(executable.c_str()));
        for (int index = command_index + 1; index < argc; ++index) child_arguments.push_back(argv[index]);
        child_arguments.push_back(nullptr);
        execv(executable.c_str(), child_arguments.data());
        const int error = errno;
        static_cast<void>(write(error_pipe[1], &error, sizeof(error)));
        _exit(127);
    }
    close(error_pipe[1]);
    int exec_error = 0;
    ssize_t error_bytes = 0;
    do { error_bytes = read(error_pipe[0], &exec_error, sizeof(exec_error)); }
    while (error_bytes < 0 && errno == EINTR);
    close(error_pipe[0]);
    int status = 0;
    while (waitpid(child, &status, 0) < 0) {
        if (errno != EINTR) return kLaunchError;
    }
    if (error_bytes < 0) {
        std::cerr << "run: could not verify child process startup\n";
        return kLaunchError;
    }
    if (error_bytes > 0) {
        std::cerr << "run: could not execute child: " << std::strerror(exec_error) << '\n';
        return kLaunchError;
    }
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    if (WIFSIGNALED(status)) return 128 + WTERMSIG(status);
    return kLaunchError;
}
#endif

} // namespace

int run_command(const int argc, char** argv) {
    std::filesystem::path config_path;
    std::string profile;
    int command_index = -1;
    for (int index = 2; index < argc; ++index) {
        const std::string_view argument(argv[index]);
        if (argument == "--") {
            command_index = index + 1;
            break;
        }
        if ((argument == "--profile" || argument == "--config") && index + 1 < argc) {
            const std::string_view value(argv[++index]);
            if (argument == "--profile") {
                if (!profile.empty() || !config_path.empty() ||
                    (value != "performance" && value != "balanced" && value != "hardened" &&
                     value != "diagnostic")) {
                    std::cerr << "run: provide at most one valid --profile or --config option\n";
                    return kUsageError;
                }
                profile = value;
            } else {
                if (!profile.empty() || !config_path.empty() || value.empty()) {
                    std::cerr << "run: provide at most one valid --profile or --config option\n";
                    return kUsageError;
                }
                config_path = value;
            }
        } else {
            std::cerr << "run: expected --profile PROFILE, --config FILE, or -- before the application\n";
            return kUsageError;
        }
    }
    if (command_index < 0 || command_index >= argc) {
        std::cerr << "run: missing application after --\n";
        return kUsageError;
    }

    std::error_code error;
    auto executable = std::filesystem::absolute(argv[command_index], error);
    if (error || !std::filesystem::is_regular_file(executable, error) || error) {
        std::cerr << "run: application path is not a regular file\n";
        return kLaunchError;
    }
#ifndef _WIN32
    if (access(executable.c_str(), X_OK) != 0) {
        std::cerr << "run: application is not executable\n";
        return kLaunchError;
    }
#endif
    if (!has_memguard_dependency(executable)) {
        std::cerr << "run: application is not dynamically linked to the memguard shared library; "
                     "link it explicitly and call mg_initialize before using the C ABI\n";
        return kUnsupportedIntegration;
    }
    if (!config_path.empty()) {
        config_path = std::filesystem::absolute(config_path, error);
        if (error || !validate_config_file(config_path)) {
            std::cerr << "run: configuration file is missing, oversized, or invalid\n";
            return kConfigError;
        }
    }
    return spawn_child(executable, argc, argv, command_index, config_path, profile);
}

} // namespace memguard::cli
