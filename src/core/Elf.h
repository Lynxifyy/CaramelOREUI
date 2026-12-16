#pragma once

#include <elf.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace caramel::elf {

/// A read-only view over an ELF image, either a file loaded into memory or a
/// library mapped into the process. Everything is derived from program headers
/// and the dynamic segment, because an Android APK maps a shared object without
/// section headers.
class ElfView {
public:
    enum class Mode {
        File,    ///< p_offset addresses the buffer directly (used by tests/tools).
        Memory,  ///< p_vaddr is relative to the load bias of the mapped image.
    };

    struct Relocation {
        std::string name;          ///< dynamic symbol name ("" when unnamed)
        std::uintptr_t slot{};     ///< absolute address of the GOT entry (Memory mode)
        std::uint32_t type{};
        std::uint64_t addend{};
    };

    static std::optional<ElfView> parse(const std::uint8_t* data, std::size_t size, Mode mode);

    bool is64() const noexcept { return is64_; }
    std::uintptr_t base() const noexcept { return base_; }
    std::string_view buildId() const noexcept { return buildId_; }

    /// PLT jump slots: the entries an imported function such as `eglSwapBuffers`
    /// is called through. Patching one changes a call site without touching code.
    std::vector<Relocation> jumpSlots() const;

    /// All RELA/REL relocations (PLT included).
    std::vector<Relocation> relocations() const;

    /// Address of a defined dynamic symbol, or nullopt when it is not exported.
    std::optional<std::uintptr_t> symbolAddress(std::string_view name) const;

    /// Names of dynamic symbols imported by this image.
    std::vector<std::string> importedSymbols() const;

private:
    ElfView() = default;

    const std::uint8_t* vaddrToPointer(std::uint64_t vaddr) const;
    std::string_view dynamicString(std::uint64_t offset) const;
    std::vector<Relocation> readRelocations(std::uint64_t table, std::uint64_t tableSize,
                                            bool withAddend) const;
    std::size_t symbolCount() const;
    std::size_t symbolTableAvailable() const;
    std::string symbolName(std::uint32_t index) const;
    std::uint64_t symbolValue(std::uint32_t index) const;
    std::uint32_t symbolShndx(std::uint32_t index) const;

    const std::uint8_t* data_{nullptr};
    std::size_t size_{0};
    Mode mode_{Mode::Memory};
    bool is64_{true};
    std::uintptr_t base_{0};
    std::string buildId_;
    Elf32_Ehdr header32_{};
    Elf64_Ehdr header64_{};

    std::uint64_t strtab_{0};
    std::uint64_t strtabSize_{0};
    std::uint64_t symtab_{0};
    std::uint64_t jmprel_{0};
    std::uint64_t pltrelSize_{0};
    std::uint64_t pltrelType_{0};
    std::uint64_t rela_{0};
    std::uint64_t relaSize_{0};
    std::uint64_t rel_{0};
    std::uint64_t relSize_{0};
    std::uint64_t hash_{0};
    std::uint64_t gnuHash_{0};
};

}  // namespace caramel::elf
