#include "symbolizer.hpp"

#include <cstdlib>
#include <cstring>
#include <dwarf.h>
#include <elfutils/libdwfl.h>
#include <fcntl.h>
#include <limits>
#include <memory>
#include <string_view>
#include <sys/stat.h>
#include <unistd.h>

namespace memguard::symbol {
namespace {

constexpr std::size_t kMaximumSymbolTextBytes = 4096;

class ImageFile {
public:
    explicit ImageFile(const std::filesystem::path& image)
        : fd_(::open(image.c_str(), O_RDONLY | O_CLOEXEC | O_NONBLOCK)) {}

    ~ImageFile() {
        if (fd_ >= 0) ::close(fd_);
    }

    ImageFile(const ImageFile&) = delete;
    ImageFile& operator=(const ImageFile&) = delete;

    int get() const noexcept { return fd_; }
    void release() noexcept { fd_ = -1; }

private:
    int fd_;
};

int no_external_debuginfo(Dwfl_Module*, void**, const char*, Dwarf_Addr, const char*,
                          const char*, GElf_Word, char**) {
    return -1;
}

enum class AddressStatus { valid, outside_image, unreadable_image };

AddressStatus image_address(Elf* elf, const std::uint64_t offset, Dwarf_Addr& address) {
    GElf_Ehdr header{};
    std::size_t count = 0;
    const long page_size = ::sysconf(_SC_PAGESIZE);
    if (elf == nullptr || gelf_getehdr(elf, &header) == nullptr ||
        header.e_ident[EI_CLASS] != ELFCLASS64 ||
        (header.e_machine != EM_X86_64 && header.e_machine != EM_AARCH64) ||
        header.e_ident[EI_DATA] != ELFDATA2LSB ||
        (header.e_type != ET_EXEC && header.e_type != ET_DYN) || page_size <= 0 ||
        elf_getphdrnum(elf, &count) != 0 ||
        count > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
        return AddressStatus::unreadable_image;
    }

    const auto page_bytes = static_cast<Dwarf_Addr>(page_size);
    bool have_load = false;
    for (std::size_t index = 0; index < count; ++index) {
        GElf_Phdr segment{};
        if (gelf_getphdr(elf, static_cast<int>(index), &segment) == nullptr) {
            return AddressStatus::unreadable_image;
        }
        if (segment.p_type != PT_LOAD) continue;
        if (!have_load) {
            // dladdr reports the start of the image's mapping. The ELF file's
            // first load segment may have a nonzero linked virtual address.
            const auto image_base = segment.p_vaddr - segment.p_vaddr % page_bytes;
            if (offset > std::numeric_limits<Dwarf_Addr>::max() - image_base) {
                return AddressStatus::outside_image;
            }
            address = image_base + offset;
            have_load = true;
        }
        if ((segment.p_flags & PF_X) != 0 && address >= segment.p_vaddr &&
            address - segment.p_vaddr < segment.p_memsz) {
            return AddressStatus::valid;
        }
    }
    return have_load ? AddressStatus::outside_image : AddressStatus::unreadable_image;
}

bool uses_local_dwarf(Elf* elf) {
    // libdw may open supplemental files directly when interpreting a form
    // that references alternate data, independently of the libdwfl callback.
    std::size_t names = 0;
    if (elf_getshdrstrndx(elf, &names) != 0) return false;
    for (Elf_Scn* section = nullptr; (section = elf_nextscn(elf, section)) != nullptr;) {
        GElf_Shdr header{};
        if (gelf_getshdr(section, &header) == nullptr) return false;
        const char* name = elf_strptr(elf, names, header.sh_name);
        if (name == nullptr) return false;
        const std::string_view section_name(name);
        if (section_name == ".gnu_debugaltlink" || section_name == ".debug_sup" ||
            section_name == ".zdebug_sup") {
            return false;
        }
    }
    return true;
}

std::string_view bounded_text(const char* text) {
    if (text == nullptr) return {};
    const auto length = ::strnlen(text, kMaximumSymbolTextBytes + 1);
    return length <= kMaximumSymbolTextBytes ? std::string_view(text, length) : std::string_view{};
}

std::string_view usable_function_name(const char* text) {
    const auto name = bounded_text(text);
    return is_path_free_function_name(name) ? name : std::string_view{};
}

std::string_view dwarf_function_name(Dwfl_Module* module, const Dwarf_Addr address) {
    Dwarf_Addr bias = 0;
    auto* unit = dwfl_module_addrdie(module, address, &bias);
    if (unit == nullptr || address < bias) return {};

    std::uint8_t unit_type = 0;
    if (dwarf_cu_info(unit->cu, nullptr, &unit_type, nullptr, nullptr, nullptr, nullptr, nullptr) != 0 ||
        (unit_type != DW_UT_compile && unit_type != DW_UT_partial)) {
        return {};
    }

    Dwarf_Die* records = nullptr;
    const auto count = dwarf_getscopes(unit, address - bias, &records);
    const std::unique_ptr<Dwarf_Die[], decltype(&std::free)> scopes(records, std::free);
    for (int index = 0; index < count; ++index) {
        auto& scope = scopes[static_cast<std::size_t>(index)];
        if (dwarf_tag(&scope) == DW_TAG_subprogram) {
            return usable_function_name(dwarf_diename(&scope));
        }
    }
    return {};
}

} // namespace

SymbolizationResult symbolize_image(const std::filesystem::path& image,
                                     const std::uint64_t module_base,
                                     const std::uint64_t address) noexcept {
    if (module_base == 0) return {};
    if (address < module_base) return {SymbolizationStatus::invalid, {}, {}, 0};

    try {
        ImageFile file(image);
        struct stat stat_buffer{};
        if (file.get() < 0 || ::fstat(file.get(), &stat_buffer) != 0 ||
            !S_ISREG(stat_buffer.st_mode)) {
            return {};
        }

        // Never follow debuglink, build ID, or debuginfod lookups. The explicit
        // image descriptor is the only ELF input to this session.
        static constexpr Dwfl_Callbacks callbacks{nullptr, no_external_debuginfo, nullptr, nullptr};
        const std::unique_ptr<Dwfl, decltype(&dwfl_end)> session(dwfl_begin(&callbacks), dwfl_end);
        if (!session) return {};
        auto* module = dwfl_report_elf(session.get(), "image", image.c_str(), file.get(), 0, true);
        if (module == nullptr) return {};
        file.release();
        if (dwfl_report_end(session.get(), nullptr, nullptr) != 0) return {};

        Dwarf_Addr bias = 0;
        auto* elf = dwfl_module_getelf(module, &bias);
        Dwarf_Addr linked_address = 0;
        const auto check = image_address(elf, address - module_base, linked_address);
        if (check == AddressStatus::outside_image) return {SymbolizationStatus::invalid, {}, {}, 0};
        if (check != AddressStatus::valid) return {};

        SymbolizationResult result;
        GElf_Sym symbol{};
        GElf_Off symbol_offset = 0;
        const char* name = dwfl_module_addrinfo(module, linked_address, &symbol_offset, &symbol,
                                               nullptr, nullptr, nullptr);
        const auto type = GELF_ST_TYPE(symbol.st_info);
        const bool local_dwarf = uses_local_dwarf(elf);
        if (local_dwarf) {
            result.function = dwarf_function_name(module, linked_address);
        }
        if (result.function.empty() && (type == STT_FUNC || type == STT_GNU_IFUNC)) {
            result.function = usable_function_name(name);
        }
        auto* source = local_dwarf ? dwfl_module_getsrc(module, linked_address) : nullptr;
        if (source != nullptr) {
            int line = 0;
            auto file_name = bounded_text(dwfl_lineinfo(source, nullptr, &line, nullptr,
                                                       nullptr, nullptr));
            const auto separator = file_name.find_last_of("/\\");
            if (separator != std::string_view::npos) {
                file_name.remove_prefix(separator + 1);
            } else if (file_name.size() >= 2 && file_name[1] == ':') {
                file_name.remove_prefix(2);
            }
            if (!file_name.empty() && file_name != "." && file_name != ".." && line > 0) {
                result.file = file_name;
                result.line = static_cast<std::uint64_t>(line);
            }
        }
        if (!result.function.empty() || !result.file.empty()) {
            result.status = SymbolizationStatus::resolved;
        }
        return result;
    } catch (...) {
        return {};
    }
}

} // namespace memguard::symbol
