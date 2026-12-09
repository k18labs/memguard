#include "symbolizer.hpp"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <dbghelp.h>

#include <array>
#include <cstddef>
#include <cwchar>
#include <fstream>
#include <limits>
#include <mutex>
#include <string_view>
#include <utility>

namespace memguard::symbol {
namespace {

constexpr std::size_t kMaximumSymbolTextBytes = 4096;
constexpr std::size_t kMaximumSourcePath = 32767;
constexpr DWORD64 kSymbolBase = 0x100000000;
// CodeView's SymTagFunction value. Some Windows SDK headers omit the enum.
constexpr DWORD kFunctionTag = 5;
std::mutex dbghelp_mutex;

class SymbolSession {
public:
    SymbolSession() : previous_options_(SymGetOptions()) {
        SymSetOptions(SYMOPT_UNDNAME | SYMOPT_LOAD_LINES | SYMOPT_EXACT_SYMBOLS |
                      SYMOPT_NO_PROMPTS | SYMOPT_FAIL_CRITICAL_ERRORS | SYMOPT_NO_IMAGE_SEARCH |
                      SYMOPT_IGNORE_IMAGEDIR | SYMOPT_IGNORE_NT_SYMPATH |
                      SYMOPT_DISABLE_SYMSRV_AUTODETECT);
        initialized_ = SymInitializeW(handle(), L"", FALSE) != FALSE;
    }

    ~SymbolSession() {
        if (initialized_) SymCleanup(handle());
        SymSetOptions(previous_options_);
    }

    SymbolSession(const SymbolSession&) = delete;
    SymbolSession& operator=(const SymbolSession&) = delete;

    HANDLE handle() noexcept { return this; }
    bool initialized() const noexcept { return initialized_; }

private:
    DWORD previous_options_;
    bool initialized_;
};

bool is_local_file(const std::filesystem::path& path) {
    const auto root_name = path.root_name().native();
    if (root_name.size() != 2 || root_name[1] != L':') return false;
    auto prefix = path.root_path();
    const auto drive_type = GetDriveTypeW(prefix.c_str());
    if (drive_type != DRIVE_FIXED && drive_type != DRIVE_REMOVABLE &&
        drive_type != DRIVE_RAMDISK && drive_type != DRIVE_CDROM) {
        return false;
    }
    // Check each component before following it so a directory junction
    // cannot redirect the lookup to a remote share.
    DWORD attributes = FILE_ATTRIBUTE_DIRECTORY;
    for (const auto& component : path.relative_path()) {
        prefix /= component;
        attributes = GetFileAttributesW(prefix.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES ||
            (attributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_OFFLINE)) != 0) {
            return false;
        }
    }
    return (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

bool is_supported_pe(const std::filesystem::path& path) {
    std::ifstream image(path, std::ios::binary);
    IMAGE_DOS_HEADER dos{};
    if (!image.read(reinterpret_cast<char*>(&dos), sizeof(dos)) ||
        dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew < static_cast<LONG>(sizeof(dos))) {
        return false;
    }

    DWORD signature = 0;
    IMAGE_FILE_HEADER coff{};
    WORD magic = 0;
    return image.seekg(dos.e_lfanew) &&
           image.read(reinterpret_cast<char*>(&signature), sizeof(signature)) &&
           signature == IMAGE_NT_SIGNATURE &&
           image.read(reinterpret_cast<char*>(&coff), sizeof(coff)) &&
           (coff.Machine == IMAGE_FILE_MACHINE_AMD64 || coff.Machine == IMAGE_FILE_MACHINE_ARM64) &&
           coff.SizeOfOptionalHeader >= sizeof(magic) &&
           image.read(reinterpret_cast<char*>(&magic), sizeof(magic)) && magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC;
}

std::wstring_view basename(std::wstring_view path) noexcept {
    const auto separator = path.find_last_of(L"/\\");
    if (separator != std::wstring_view::npos) path.remove_prefix(separator + 1);
    else if (path.size() >= 2 && path[1] == L':') path.remove_prefix(2);
    return path;
}

std::string utf8(std::wstring_view text) {
    if (text.empty() || text.size() > kMaximumSymbolTextBytes) return {};
    const auto wide_length = static_cast<int>(text.size());
    const auto length = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), wide_length,
                                            nullptr, 0, nullptr, nullptr);
    if (length <= 0 || length > static_cast<int>(kMaximumSymbolTextBytes)) return {};
    std::string result(length, '\0');
    if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), wide_length,
                            result.data(), length, nullptr, nullptr) == 0) {
        return {};
    }
    return result;
}

} // namespace

SymbolizationResult symbolize_image(const std::filesystem::path& image,
                                     const std::uint64_t module_base,
                                     const std::uint64_t address) noexcept {
    if (module_base == 0) return {};
    if (address < module_base || address - module_base >= std::numeric_limits<DWORD>::max()) {
        return {SymbolizationStatus::invalid, {}, {}, 0};
    }
    const auto offset = address - module_base;

    try {
        auto pdb = std::filesystem::absolute(image).lexically_normal();
        if (!is_local_file(pdb)) return {};

        const std::lock_guard lock(dbghelp_mutex);
        SymbolSession session;
        if (!session.initialized()) return {};

        DWORD image_size = std::numeric_limits<DWORD>::max();
        const bool mapped_pe = _wcsicmp(pdb.extension().c_str(), L".pdb") != 0;
        SYMSRV_INDEX_INFOW image_index{};
        if (mapped_pe) {
            if (!is_supported_pe(pdb)) return {};
            image_index.sizeofstruct = sizeof(image_index);
            if (!SymSrvGetFileIndexInfoW(pdb.c_str(), &image_index, 0)) return {};
            image_size = image_index.size;
            if (image_size == 0) return {};
            if (offset >= image_size) return {SymbolizationStatus::invalid, {}, {}, 0};

            // Read the PE's CodeView identity, then load exactly its local
            // sidecar. Loading the PE itself lets DbgHelp follow build paths.
            const auto path_length = wcsnlen(image_index.pdbfile, std::size(image_index.pdbfile));
            if (path_length == std::size(image_index.pdbfile)) return {};
            const auto pdb_name = basename(std::wstring_view(image_index.pdbfile, path_length));
            if (pdb_name.empty() || pdb_name.find_first_of(L":*?\"<>|") != std::wstring_view::npos) return {};
            pdb.replace_filename(pdb_name);
            if (_wcsicmp(pdb.extension().c_str(), L".pdb") != 0 || !is_local_file(pdb)) return {};
        }

        if (SymLoadModuleExW(session.handle(), nullptr, pdb.c_str(), nullptr,
                             kSymbolBase, image_size, nullptr, 0) != kSymbolBase) {
            return {};
        }
        IMAGEHLP_MODULEW64 module{};
        module.SizeOfStruct = sizeof(module);
        if (!SymGetModuleInfoW64(session.handle(), kSymbolBase, &module) || module.SymType != SymPdb ||
            (module.MachineType != IMAGE_FILE_MACHINE_UNKNOWN &&
             module.MachineType != IMAGE_FILE_MACHINE_AMD64 &&
             module.MachineType != IMAGE_FILE_MACHINE_ARM64)) {
            return {};
        }
        // Compare the loaded PDB with the PE's recorded identity. A pathname
        // check before loading would miss a sidecar replaced during a rebuild.
        if (mapped_pe && (!IsEqualGUID(image_index.guid, module.PdbSig70) || image_index.age != module.PdbAge)) {
            return {};
        }

        const auto linked_address = kSymbolBase + offset;
        alignas(SYMBOL_INFOW) std::array<std::byte,
            sizeof(SYMBOL_INFOW) + (kMaximumSymbolTextBytes - 1) * sizeof(wchar_t)> storage{};
        auto* symbol = reinterpret_cast<SYMBOL_INFOW*>(storage.data());
        symbol->SizeOfStruct = sizeof(SYMBOL_INFOW);
        symbol->MaxNameLen = kMaximumSymbolTextBytes;
        DWORD64 displacement = 0;
        const bool have_function = SymFromAddrW(session.handle(), linked_address, &displacement, symbol) &&
                                   (symbol->Tag == kFunctionTag || (symbol->Flags & SYMFLAG_PUBLIC_CODE) != 0) &&
                                   (displacement == 0 || displacement < symbol->Size);

        SymbolizationResult result;
        if (have_function && symbol->NameLen < symbol->MaxNameLen) {
            auto name = utf8(std::wstring_view(symbol->Name, symbol->NameLen));
            if (is_path_free_function_name(name)) result.function = std::move(name);
        }
        IMAGEHLP_LINEW64 line{};
        line.SizeOfStruct = sizeof(line);
        DWORD line_displacement = 0;
        if (SymGetLineFromAddrW64(session.handle(), linked_address, &line_displacement, &line) &&
            (have_function || line_displacement == 0) && line.FileName != nullptr && line.LineNumber != 0) {
            const auto path_length = wcsnlen(line.FileName, kMaximumSourcePath + 1);
            if (path_length <= kMaximumSourcePath) {
                const auto name = basename(std::wstring_view(line.FileName, path_length));
                if (name != L"." && name != L"..") result.file = utf8(name);
                if (!result.file.empty()) result.line = line.LineNumber;
            }
        }
        if (!result.function.empty() || !result.file.empty()) result.status = SymbolizationStatus::resolved;
        return result;
    } catch (...) {
        return {};
    }
}

} // namespace memguard::symbol
