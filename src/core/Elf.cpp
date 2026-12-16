#include "core/Elf.h"

#include <elf.h>

#include <algorithm>
#include <cstring>

namespace caramel::elf {
namespace {

template <typename T>
bool readStruct(const std::uint8_t* base, std::size_t size, std::size_t offset, T& out) {
    if (offset > size || size - offset < sizeof(T)) {
        return false;
    }
    std::memcpy(&out, base + offset, sizeof(T));
    return true;
}

std::string toHex(const std::uint8_t* bytes, std::size_t count) {
    static constexpr char kDigits[] = "0123456789abcdef";
    std::string out;
    out.reserve(count * 2);
    for (std::size_t i = 0; i < count; ++i) {
        out.push_back(kDigits[bytes[i] >> 4]);
        out.push_back(kDigits[bytes[i] & 0x0FU]);
    }
    return out;
}

/// Walks a note segment and returns the GNU build id, if one is present.
std::string readBuildId(const std::uint8_t* notes, std::size_t noteSize) {
    std::size_t cursor = 0;
    while (cursor + 12 <= noteSize) {
        std::uint32_t namesz = 0;
        std::uint32_t descsz = 0;
        std::uint32_t type = 0;
        std::memcpy(&namesz, notes + cursor, 4);
        std::memcpy(&descsz, notes + cursor + 4, 4);
        std::memcpy(&type, notes + cursor + 8, 4);
        cursor += 12;
        const std::size_t namePad = (static_cast<std::size_t>(namesz) + 3U) & ~std::size_t{3};
        const std::size_t descPad = (static_cast<std::size_t>(descsz) + 3U) & ~std::size_t{3};
        if (cursor + namePad > noteSize) break;
        const bool isGnu = namesz >= 4 && std::memcmp(notes + cursor, "GNU", 4) == 0;
        cursor += namePad;
        if (cursor + descPad > noteSize) break;
        if (isGnu && type == NT_GNU_BUILD_ID && descsz > 0) {
            return toHex(notes + cursor, descsz);
        }
        cursor += descPad;
    }
    return {};
}

}  // namespace

const std::uint8_t* ElfView::vaddrToPointer(std::uint64_t vaddr) const {
    if (mode_ == Mode::Memory) {
        const auto address = base_ + static_cast<std::uintptr_t>(vaddr);
        const auto start = reinterpret_cast<std::uintptr_t>(data_);
        if (address < start || address - start >= size_) {
            return nullptr;
        }
        return reinterpret_cast<const std::uint8_t*>(address);
    }

    const std::size_t phnum = is64_ ? header64_.e_phnum : header32_.e_phnum;
    const std::uint64_t phoff = is64_ ? header64_.e_phoff : header32_.e_phoff;
    for (std::size_t i = 0; i < phnum; ++i) {
        std::uint32_t type = 0;
        std::uint64_t offset = 0;
        std::uint64_t pvaddr = 0;
        std::uint64_t filesz = 0;
        if (is64_) {
            Elf64_Phdr ph{};
            if (!readStruct(data_, size_, static_cast<std::size_t>(phoff) + i * sizeof(Elf64_Phdr),
                            ph)) {
                continue;
            }
            type = ph.p_type;
            offset = ph.p_offset;
            pvaddr = ph.p_vaddr;
            filesz = ph.p_filesz;
        } else {
            Elf32_Phdr ph{};
            if (!readStruct(data_, size_, static_cast<std::size_t>(phoff) + i * sizeof(Elf32_Phdr),
                            ph)) {
                continue;
            }
            type = ph.p_type;
            offset = ph.p_offset;
            pvaddr = ph.p_vaddr;
            filesz = ph.p_filesz;
        }
        if (type != PT_LOAD || vaddr < pvaddr || vaddr >= pvaddr + filesz) {
            continue;
        }
        const auto fileOffset = static_cast<std::size_t>(offset + (vaddr - pvaddr));
        return fileOffset < size_ ? data_ + fileOffset : nullptr;
    }
    return nullptr;
}

std::optional<ElfView> ElfView::parse(const std::uint8_t* data, std::size_t size, Mode mode) {
    if (data == nullptr || size < 16 || std::memcmp(data, "\x7f" "ELF", 4) != 0) {
        return std::nullopt;
    }
    ElfView view;
    view.data_ = data;
    view.size_ = size;
    view.mode_ = mode;
    view.is64_ = data[4] == 2;

    if (view.is64_) {
        if (!readStruct(data, size, 0, view.header64_)) return std::nullopt;
    } else {
        if (!readStruct(data, size, 0, view.header32_)) return std::nullopt;
    }
    const std::size_t phnum = view.is64_ ? view.header64_.e_phnum : view.header32_.e_phnum;
    const std::uint64_t phoff = view.is64_ ? view.header64_.e_phoff : view.header32_.e_phoff;

    std::uint64_t firstLoadVaddr = 0;
    for (std::size_t i = 0; i < phnum; ++i) {
        std::uint32_t type = 0;
        std::uint64_t vaddr = 0;
        if (view.is64_) {
            Elf64_Phdr ph{};
            if (!readStruct(data, size,
                            static_cast<std::size_t>(phoff) + i * sizeof(Elf64_Phdr), ph)) {
                continue;
            }
            type = ph.p_type;
            vaddr = ph.p_vaddr;
        } else {
            Elf32_Phdr ph{};
            if (!readStruct(data, size,
                            static_cast<std::size_t>(phoff) + i * sizeof(Elf32_Phdr), ph)) {
                continue;
            }
            type = ph.p_type;
            vaddr = ph.p_vaddr;
        }
        if (type == PT_LOAD) {
            firstLoadVaddr = vaddr;
            break;
        }
    }
    view.base_ = mode == Mode::Memory
                     ? reinterpret_cast<std::uintptr_t>(data) -
                           static_cast<std::uintptr_t>(firstLoadVaddr)
                     : 0;

    for (std::size_t i = 0; i < phnum; ++i) {
        std::uint32_t type = 0;
        std::uint64_t vaddr = 0;
        std::uint64_t filesz = 0;
        if (view.is64_) {
            Elf64_Phdr ph{};
            if (!readStruct(data, size,
                            static_cast<std::size_t>(phoff) + i * sizeof(Elf64_Phdr), ph)) {
                continue;
            }
            type = ph.p_type;
            vaddr = ph.p_vaddr;
            filesz = ph.p_filesz;
        } else {
            Elf32_Phdr ph{};
            if (!readStruct(data, size,
                            static_cast<std::size_t>(phoff) + i * sizeof(Elf32_Phdr), ph)) {
                continue;
            }
            type = ph.p_type;
            vaddr = ph.p_vaddr;
            filesz = ph.p_filesz;
        }

        if (type == PT_NOTE) {
            const auto* notes = view.vaddrToPointer(vaddr);
            if (notes != nullptr) {
                view.buildId_ = readBuildId(notes, static_cast<std::size_t>(filesz));
            }
        } else if (type == PT_DYNAMIC) {
            const auto* dynamic = view.vaddrToPointer(vaddr);
            if (dynamic == nullptr) continue;
            const std::size_t entrySize = view.is64_ ? sizeof(Elf64_Dyn) : sizeof(Elf32_Dyn);
            const std::size_t count = static_cast<std::size_t>(filesz) / entrySize;
            for (std::size_t d = 0; d < count; ++d) {
                std::int64_t tag = 0;
                std::uint64_t value = 0;
                if (view.is64_) {
                    Elf64_Dyn entry{};
                    std::memcpy(&entry, dynamic + d * entrySize, entrySize);
                    tag = entry.d_tag;
                    value = entry.d_un.d_val;
                } else {
                    Elf32_Dyn entry{};
                    std::memcpy(&entry, dynamic + d * entrySize, entrySize);
                    tag = entry.d_tag;
                    value = entry.d_un.d_val;
                }
                if (tag == DT_NULL) break;
                switch (tag) {
                    case DT_STRTAB: view.strtab_ = value; break;
                    case DT_STRSZ: view.strtabSize_ = value; break;
                    case DT_SYMTAB: view.symtab_ = value; break;
                    case DT_JMPREL: view.jmprel_ = value; break;
                    case DT_PLTRELSZ: view.pltrelSize_ = value; break;
                    case DT_PLTREL: view.pltrelType_ = value; break;
                    case DT_RELA: view.rela_ = value; break;
                    case DT_RELASZ: view.relaSize_ = value; break;
                    case DT_REL: view.rel_ = value; break;
                    case DT_RELSZ: view.relSize_ = value; break;
                    case DT_HASH: view.hash_ = value; break;
                    case DT_GNU_HASH: view.gnuHash_ = value; break;
                    default: break;
                }
            }
        }
    }

    if (view.strtab_ == 0 || view.symtab_ == 0) {
        return std::nullopt;
    }
    return view;
}

std::string_view ElfView::dynamicString(std::uint64_t offset) const {
    if (offset >= strtabSize_) {
        return {};
    }
    const auto* table = vaddrToPointer(strtab_);
    if (table == nullptr) {
        return {};
    }
    const auto* start = table + offset;
    const std::size_t remaining = static_cast<std::size_t>(strtabSize_ - offset);
    const void* end = std::memchr(start, '\0', remaining);
    if (end == nullptr) {
        return {};
    }
    const auto* stop = static_cast<const char*>(end);
    return std::string_view(reinterpret_cast<const char*>(start),
                            static_cast<std::size_t>(stop - reinterpret_cast<const char*>(start)));
}

std::size_t ElfView::symbolCount() const {
    // Cheapest exact answer first: on every Android and desktop link order we
    // have seen, .dynsym is immediately followed by .dynstr.
    if (strtab_ > symtab_) {
        const std::uint64_t bytes = strtab_ - symtab_;
        const std::uint64_t entrySize = is64_ ? sizeof(Elf64_Sym) : sizeof(Elf32_Sym);
        if (bytes / entrySize < (1U << 20)) {
            return static_cast<std::size_t>(bytes / entrySize);
        }
    }
    if (hash_ != 0) {
        const auto* table = vaddrToPointer(hash_);
        if (table != nullptr) {
            std::uint32_t nchain = 0;
            std::memcpy(&nchain, table + 4, 4);
            if (nchain > 0) return nchain;
        }
    }
    if (gnuHash_ != 0) {
        const auto* table = vaddrToPointer(gnuHash_);
        if (table != nullptr) {
            std::uint32_t buckets = 0;
            std::uint32_t symOffset = 0;
            std::memcpy(&buckets, table, 4);
            std::memcpy(&symOffset, table + 4, 4);
            const auto tableStart = reinterpret_cast<std::uintptr_t>(table);
            const auto imageEnd = reinterpret_cast<std::uintptr_t>(data_) + size_;
            if (buckets > 0 && buckets < (1U << 22) &&
                tableStart + 16 + static_cast<std::uintptr_t>(buckets) * 4 <= imageEnd) {
                const auto* chain = table + 16 + static_cast<std::size_t>(buckets) * 4;
                std::uint32_t maxIndex = 0;
                // A corrupt table must not turn startup into an unbounded walk.
                std::size_t budget = 1U << 20;
                for (std::uint32_t i = 0; i < buckets && budget > 0; ++i) {
                    std::uint32_t value = 0;
                    std::memcpy(&value, table + 16 + static_cast<std::size_t>(i) * 4, 4);
                    if (value < symOffset) continue;
                    std::uint32_t index = value;
                    while (budget > 0) {
                        const auto* slot = chain + static_cast<std::size_t>(index - symOffset) * 4;
                        if (reinterpret_cast<std::uintptr_t>(slot) + 4 > imageEnd) break;
                        std::uint32_t entry = 0;
                        std::memcpy(&entry, slot, 4);
                        ++index;
                        --budget;
                        if ((entry & 1U) != 0U) break;
                    }
                    if (index > maxIndex) maxIndex = index;
                }
                if (maxIndex > 0) return static_cast<std::size_t>(maxIndex);
            }
        }
    }
    return 0;
}

std::size_t ElfView::symbolTableAvailable() const {
    const auto* table = vaddrToPointer(symtab_);
    if (table == nullptr) return 0;
    const auto start = reinterpret_cast<std::uintptr_t>(table);
    const auto imageStart = reinterpret_cast<std::uintptr_t>(data_);
    return start >= imageStart ? size_ - (start - imageStart) : 0;
}

std::string ElfView::symbolName(std::uint32_t index) const {
    const auto* table = vaddrToPointer(symtab_);
    if (table == nullptr) return {};
    const std::size_t available = symbolTableAvailable();
    std::uint32_t nameOffset = 0;
    if (is64_) {
        Elf64_Sym symbol{};
        if (!readStruct(table, available, static_cast<std::size_t>(index) * sizeof(Elf64_Sym),
                        symbol)) {
            return {};
        }
        nameOffset = symbol.st_name;
    } else {
        Elf32_Sym symbol{};
        if (!readStruct(table, available, static_cast<std::size_t>(index) * sizeof(Elf32_Sym),
                        symbol)) {
            return {};
        }
        nameOffset = symbol.st_name;
    }
    return std::string(dynamicString(nameOffset));
}

std::uint64_t ElfView::symbolValue(std::uint32_t index) const {
    const auto* table = vaddrToPointer(symtab_);
    if (table == nullptr) return 0;
    const std::size_t available = symbolTableAvailable();
    if (is64_) {
        Elf64_Sym symbol{};
        if (!readStruct(table, available, static_cast<std::size_t>(index) * sizeof(Elf64_Sym),
                        symbol)) {
            return 0;
        }
        return symbol.st_value;
    }
    Elf32_Sym symbol{};
    if (!readStruct(table, available, static_cast<std::size_t>(index) * sizeof(Elf32_Sym),
                    symbol)) {
        return 0;
    }
    return symbol.st_value;
}

std::uint32_t ElfView::symbolShndx(std::uint32_t index) const {
    const auto* table = vaddrToPointer(symtab_);
    if (table == nullptr) return 0;
    const std::size_t available = symbolTableAvailable();
    if (is64_) {
        Elf64_Sym symbol{};
        if (!readStruct(table, available, static_cast<std::size_t>(index) * sizeof(Elf64_Sym),
                        symbol)) {
            return 0;
        }
        return symbol.st_shndx;
    }
    Elf32_Sym symbol{};
    if (!readStruct(table, available, static_cast<std::size_t>(index) * sizeof(Elf32_Sym),
                    symbol)) {
        return 0;
    }
    return symbol.st_shndx;
}

std::vector<ElfView::Relocation> ElfView::readRelocations(std::uint64_t table,
                                                          std::uint64_t tableSize,
                                                          bool withAddend) const {
    std::vector<Relocation> out;
    if (table == 0 || tableSize == 0) {
        return out;
    }
    const auto* base = vaddrToPointer(table);
    if (base == nullptr) return out;
    const std::size_t entrySize =
        is64_ ? (withAddend ? sizeof(Elf64_Rela) : sizeof(Elf64_Rel))
              : (withAddend ? sizeof(Elf32_Rela) : sizeof(Elf32_Rel));
    const std::size_t count = static_cast<std::size_t>(tableSize / entrySize);
    out.reserve(std::min<std::size_t>(count, 4096));
    for (std::size_t i = 0; i < count; ++i) {
        Relocation relocation;
        std::uint64_t offset = 0;
        std::uint64_t info = 0;
        std::uint64_t addend = 0;
        if (is64_) {
            if (withAddend) {
                Elf64_Rela entry{};
                std::memcpy(&entry, base + i * entrySize, entrySize);
                offset = entry.r_offset;
                info = entry.r_info;
                addend = static_cast<std::uint64_t>(entry.r_addend);
            } else {
                Elf64_Rel entry{};
                std::memcpy(&entry, base + i * entrySize, entrySize);
                offset = entry.r_offset;
                info = entry.r_info;
            }
        } else {
            if (withAddend) {
                Elf32_Rela entry{};
                std::memcpy(&entry, base + i * entrySize, entrySize);
                offset = entry.r_offset;
                info = entry.r_info;
                addend = static_cast<std::uint64_t>(entry.r_addend);
            } else {
                Elf32_Rel entry{};
                std::memcpy(&entry, base + i * entrySize, entrySize);
                offset = entry.r_offset;
                info = entry.r_info;
            }
        }
        const auto symbolIndex = is64_ ? static_cast<std::uint32_t>(info >> 32)
                                       : static_cast<std::uint32_t>(info >> 8);
        relocation.name = symbolIndex != 0 ? symbolName(symbolIndex) : std::string();
        relocation.type = is64_ ? static_cast<std::uint32_t>(info & 0xFFFFFFFFULL)
                                : static_cast<std::uint32_t>(info & 0xFFU);
        relocation.addend = addend;
        relocation.slot = mode_ == Mode::Memory ? base_ + static_cast<std::uintptr_t>(offset)
                                                : static_cast<std::uintptr_t>(offset);
        out.push_back(std::move(relocation));
    }
    return out;
}

std::vector<ElfView::Relocation> ElfView::jumpSlots() const {
    const bool withAddend = is64_ || pltrelType_ == DT_RELA;
    return readRelocations(jmprel_, pltrelSize_, withAddend);
}

std::vector<ElfView::Relocation> ElfView::relocations() const {
    auto out = readRelocations(rela_, relaSize_, true);
    auto rel = readRelocations(rel_, relSize_, false);
    out.insert(out.end(), rel.begin(), rel.end());
    return out;
}

std::optional<std::uintptr_t> ElfView::symbolAddress(std::string_view name) const {
    const std::size_t count = symbolCount();
    for (std::size_t i = 1; i < count; ++i) {
        const auto index = static_cast<std::uint32_t>(i);
        if (symbolName(index) != name) {
            continue;
        }
        if (symbolShndx(index) == 0) {
            return std::nullopt;
        }
        const std::uint64_t value = symbolValue(index);
        return mode_ == Mode::Memory ? base_ + static_cast<std::uintptr_t>(value)
                                     : static_cast<std::uintptr_t>(value);
    }
    return std::nullopt;
}

std::vector<std::string> ElfView::importedSymbols() const {
    std::vector<std::string> out;
    const std::size_t count = symbolCount();
    for (std::size_t i = 1; i < count; ++i) {
        const auto index = static_cast<std::uint32_t>(i);
        if (symbolShndx(index) != 0) continue;
        std::string name = symbolName(index);
        if (!name.empty()) out.push_back(std::move(name));
    }
    return out;
}

}  // namespace caramel::elf
