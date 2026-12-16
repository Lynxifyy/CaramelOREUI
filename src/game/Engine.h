#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/Elf.h"
#include "core/Image.h"
#include "core/Memory.h"
#include "game/Offsets.h"

namespace caramel::game {

struct BuildInfo {
    std::string path;
    std::string buildId;
    std::string version;      ///< pinned version string, or "unknown"
    std::uintptr_t base{};
    std::uintptr_t end{};
    bool pinned{false};       ///< true when a compiled-in table matches the build id
};

/// Owns the handle on `libminecraftpe.so`: module bounds, ELF view, build id and
/// every address resolution strategy the rest of the mod uses.
///
/// Resolution order is always the same:
///   1. the pinned table for this exact build id (fastest, exact);
///   2. a byte signature from the table (survives a relink);
///   3. an RTTI vtable walk by class name (survives an update).
/// Anything that resolves through 2 or 3 is reported as "unverified" so the UI
/// can say which path is live instead of implying a guarantee it does not have.
class Engine {
public:
    static Engine& instance();

    bool attach();
    [[nodiscard]] bool attached() const noexcept { return attached_; }

    /// The module's mapped regions as scanner ranges: code first, then data.
    [[nodiscard]] std::vector<image::Range> imageRanges() const;
    [[nodiscard]] const BuildInfo& build() const noexcept { return build_; }
    [[nodiscard]] const mem::Module& module() const noexcept { return module_; }
    [[nodiscard]] const elf::ElfView* image() const noexcept {
        return image_ ? &*image_ : nullptr;
    }

    /// Scans executable regions of the game library for a byte signature.
    std::optional<std::uintptr_t> resolveSignature(std::string_view signature) const;

    /// Finds a class vtable. Pinned builds use the stored offset; anything else
    /// walks RTTI from the mangled class name.
    std::optional<std::uintptr_t> resolveVtable(std::string_view className) const;

    /// Finds one virtual function of a class.
    std::optional<std::uintptr_t> resolveFunction(std::string_view className,
                                                  std::size_t slotIndex) const;

    /// Finds the vtable whose typeinfo names @p mangledName.
    std::optional<std::uintptr_t> vtableByTypeName(std::string_view mangledName) const;

    /// The pinned slot record for a class/slot, when this build is pinned.
    const offsets_data::SlotRecord* slotRecord(std::string_view className,
                                               std::size_t slotIndex) const;

    /// Human-readable resolution report for the diagnostics screen.
    std::string describe() const;

    /// Addresses in the image that hold @p value as a pointer. Used to follow a
    /// vtable to the tables that reference it.
    std::vector<std::uintptr_t> findPointersTo(std::uintptr_t value, bool executable,
                                               std::size_t limit) const;

    void detach();

private:
    Engine() = default;

    std::optional<std::uintptr_t> findPointerTo(std::uintptr_t value, bool executable) const;
    std::optional<std::uintptr_t> findString(std::string_view text) const;
    std::vector<mem::MapEntry> regions(bool executable) const;

    bool attached_{false};
    BuildInfo build_;
    mem::Module module_;
    std::optional<elf::ElfView> image_;
    const offsets_data::VersionRecord* version_{nullptr};
};

}  // namespace caramel::game
