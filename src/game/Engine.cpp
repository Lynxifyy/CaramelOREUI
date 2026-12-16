#include "game/Engine.h"

#include <algorithm>
#include <cstring>

#include "core/Log.h"
#include "core/Pattern.h"
#include "core/Rtti.h"
#include "core/Strings.h"

namespace caramel::game {
namespace {

constexpr std::string_view kTag = "engine";
constexpr std::string_view kGameLibrary = "libminecraftpe.so";
constexpr std::size_t kScanWindow = 1U << 20;  // 1 MiB
constexpr std::size_t kScanOverlap = 64;

std::optional<std::uintptr_t> scanBuffer(const pattern::Signature& signature,
                                         const std::uint8_t* data, std::size_t size,
                                         std::uintptr_t baseAddress) {
    const std::size_t offset = signature.findIn(data, size);
    if (offset == pattern::Signature::npos) {
        return std::nullopt;
    }
    return baseAddress + offset;
}

}  // namespace

Engine& Engine::instance() {
    static Engine engine;
    return engine;
}

void Engine::detach() {
    attached_ = false;
    image_.reset();
    version_ = nullptr;
    module_ = {};
    build_ = {};
}

std::vector<image::Range> Engine::imageRanges() const {
    std::vector<image::Range> ranges;
    for (const bool executable : {true, false}) {
        for (const auto& region : regions(executable)) {
            ranges.push_back(image::Range{region.start,
                                          static_cast<std::size_t>(region.end - region.start),
                                          executable, region.writable});
        }
    }
    return ranges;
}

std::vector<mem::MapEntry> Engine::regions(bool executable) const {
    std::vector<mem::MapEntry> out;
    for (const auto& entry : module_.regions) {
        if (executable && !entry.executable) continue;
        if (!executable && (!entry.readable || entry.executable)) continue;
        out.push_back(entry);
    }
    return out;
}

bool Engine::attach() {
    detach();
    std::optional<mem::Module> module = mem::findModule(kGameLibrary);
    if (!module) {
        // The maps name is not always the file name (`/memfd:…`, an APK
        // sub-path, a deleted cache copy). The linker still knows the object.
        module = mem::findModuleByPhdr(kGameLibrary);
        if (module) {
            log::infof(kTag, "found the game library through the linker as ", module->path);
        }
    }
    if (!module) {
        log::warnf(kTag, "libminecraftpe.so is not mapped (process ",
                   mem::processName().empty() ? "unknown" : mem::processName(), ")");
        for (const auto& line : mem::sharedObjectPaths(16)) {
            log::warnf(kTag, "  mapped: ", line);
        }
        return false;
    }
    module_ = *module;
    build_.path = module->path;
    build_.base = module->base;
    build_.end = module->end;

    const auto size = static_cast<std::size_t>(module->end - module->base);
    image_ = elf::ElfView::parse(reinterpret_cast<const std::uint8_t*>(module->base), size,
                                 elf::ElfView::Mode::Memory);
    if (image_) {
        build_.buildId = std::string(image_->buildId());
    } else {
        log::warn(kTag, "ELF parse failed; signature scanning still works");
    }

    if (const auto* version = offsets::forBuildId(build_.buildId)) {
        version_ = version;
        build_.version = version->version;
        build_.pinned = true;
    } else {
        // Unknown build: keep the newest table for its vtable layouts and slot
        // signatures, but never trust a raw offset - those shift between builds.
        version_ = offsets::newest();
        build_.version = version_ != nullptr ? std::string(version_->version) + " (layout)"
                                             : std::string("unknown");
        build_.pinned = false;
        if (version_ != nullptr) {
            log::warnf(kTag, "unrecognised build id; using the ", version_->version,
                       " layout for signatures and RTTI only");
        }
    }

    attached_ = true;
    log::infof(kTag, "attached: version=", build_.version, " buildId=",
               build_.buildId.empty() ? "(none)" : build_.buildId,
               build_.pinned ? " (pinned table)" : " (signature/RTTI only)");
    return true;
}

std::optional<std::uintptr_t> Engine::resolveSignature(std::string_view text) const {
    if (!attached_) {
        return std::nullopt;
    }
    const auto parsed = pattern::Signature::parse(text);
    if (!parsed) {
        log::warn(kTag, "invalid signature text");
        return std::nullopt;
    }
    const std::size_t signatureSize = parsed->size();
    std::vector<std::uint8_t> buffer(kScanWindow + kScanOverlap + signatureSize);
    for (const auto& region : regions(true)) {
        const auto length = static_cast<std::size_t>(region.end - region.start);
        std::size_t cursor = 0;
        while (cursor < length) {
            const std::size_t chunk = std::min(kScanWindow + kScanOverlap, length - cursor);
            if (!mem::read(region.start + cursor, buffer.data(), chunk)) {
                break;
            }
            if (auto hit = scanBuffer(*parsed, buffer.data(), chunk, region.start + cursor)) {
                return hit;
            }
            if (chunk <= kScanOverlap) {
                break;
            }
            cursor += chunk - kScanOverlap;
        }
    }
    return std::nullopt;
}

const offsets_data::SlotRecord* Engine::slotRecord(std::string_view className,
                                                   std::size_t slotIndex) const {
    if (version_ == nullptr) {
        return nullptr;
    }
    const auto* record = offsets::findClass(*version_, className);
    if (record == nullptr) {
        return nullptr;
    }
    return offsets::findSlot(*record, static_cast<std::uint16_t>(slotIndex));
}

std::optional<std::uintptr_t> Engine::resolveFunction(std::string_view className,
                                                      std::size_t slotIndex) const {
    if (!attached_) {
        return std::nullopt;
    }
    if (const auto* slot = slotRecord(className, slotIndex)) {
        const bool hasSignature = slot->signature != nullptr && slot->signature[0] != '\0';
        if (build_.pinned && slot->offset != 0) {
            return build_.base + slot->offset;
        }
        if (hasSignature) {
            if (auto hit = resolveSignature(slot->signature)) {
                return hit;
            }
        }
        if (!build_.pinned && slot->offset != 0) {
            // Nothing verified this build, so an offset is a guess. Log it and
            // fall through to the RTTI path, which is checked before use.
            log::warnf(kTag, "unpinned build: ignoring offset for ", className, " slot ",
                       slotIndex);
        }
    }
    if (auto vtable = resolveVtable(className)) {
        std::uintptr_t function = 0;
        const auto slotAddress = *vtable + slotIndex * sizeof(std::uintptr_t);
        if (mem::read(slotAddress, &function, sizeof(function)) && function != 0) {
            return function;
        }
    }
    return std::nullopt;
}

std::optional<std::uintptr_t> Engine::vtableByTypeName(std::string_view mangledName) const {
    if (!attached_ || mangledName.empty()) {
        return std::nullopt;
    }
    const auto nameAddress = findString(mangledName);
    if (!nameAddress) {
        return std::nullopt;
    }
    // typeinfo { vptr; char* name; } - the name pointer sits one word in.
    for (const auto nameSlot : findPointersTo(*nameAddress, false, 8)) {
        const std::uintptr_t typeInfo = nameSlot - sizeof(std::uintptr_t);
        std::uintptr_t typeInfoVtable = 0;
        if (!mem::read(typeInfo - sizeof(std::uintptr_t), &typeInfoVtable,
                       sizeof(typeInfoVtable))) {
            continue;
        }
        if (typeInfoVtable < module_.base || typeInfoVtable >= module_.end) {
            continue;
        }
        // vtable[-1] holds the typeinfo pointer; vtable[0] the first function.
        for (const auto slot : findPointersTo(typeInfo, false, 16)) {
            std::uintptr_t firstEntry = 0;
            if (!mem::read(slot + sizeof(std::uintptr_t), &firstEntry, sizeof(firstEntry))) {
                continue;
            }
            if (firstEntry < module_.base || firstEntry >= module_.end) {
                continue;
            }
            std::intptr_t offsetToTop = 0;
            if (!mem::read(slot - sizeof(std::uintptr_t), &offsetToTop, sizeof(offsetToTop))) {
                continue;
            }
            if (offsetToTop < -0x100000 || offsetToTop > 0x100000) {
                continue;
            }
            return slot + sizeof(std::uintptr_t);
        }
    }
    return std::nullopt;
}

std::optional<std::uintptr_t> Engine::resolveVtable(std::string_view className) const {
    if (!attached_) {
        return std::nullopt;
    }
    if (version_ != nullptr) {
        if (const auto* record = offsets::findClass(*version_, className)) {
            const auto address = build_.base + record->vtable;
            if (address >= module_.base && address < module_.end) {
                return address;
            }
        }
    }
    const std::string mangled = rtti::mangle(className);
    if (mangled.empty()) {
        return std::nullopt;
    }
    return vtableByTypeName(mangled);
}

std::optional<std::uintptr_t> Engine::findString(std::string_view text) const {
    if (text.empty()) {
        return std::nullopt;
    }
    std::vector<std::uint8_t> buffer(kScanWindow + kScanOverlap + text.size() + 1);
    for (const auto& region : regions(false)) {
        const auto length = static_cast<std::size_t>(region.end - region.start);
        std::size_t cursor = 0;
        while (cursor < length) {
            const std::size_t chunk = std::min(kScanWindow + kScanOverlap, length - cursor);
            if (!mem::read(region.start + cursor, buffer.data(), chunk)) {
                break;
            }
            for (std::size_t i = 0; i + text.size() < chunk; ++i) {
                if (buffer[i] != static_cast<std::uint8_t>(text[0])) continue;
                if (std::memcmp(buffer.data() + i, text.data(), text.size()) != 0) continue;
                if (buffer[i + text.size()] != 0) continue;
                return region.start + cursor + i;
            }
            if (chunk <= kScanOverlap) {
                break;
            }
            cursor += chunk - kScanOverlap;
        }
    }
    return std::nullopt;
}

std::optional<std::uintptr_t> Engine::findPointerTo(std::uintptr_t value,
                                                    bool executable) const {
    const auto hits = findPointersTo(value, executable, 1);
    if (hits.empty()) {
        return std::nullopt;
    }
    return hits.front();
}

std::vector<std::uintptr_t> Engine::findPointersTo(std::uintptr_t value, bool executable,
                                                   std::size_t limit) const {
    std::vector<std::uintptr_t> hits;
    if (limit == 0) {
        return hits;
    }
    std::vector<std::uint8_t> buffer(kScanWindow + kScanOverlap + sizeof(value));
    for (const auto& region : regions(executable)) {
        const auto length = static_cast<std::size_t>(region.end - region.start);
        std::size_t cursor = 0;
        while (cursor < length) {
            const std::size_t chunk = std::min(kScanWindow + kScanOverlap, length - cursor);
            if (!mem::read(region.start + cursor, buffer.data(), chunk)) {
                break;
            }
            const std::size_t limitIndex = chunk >= sizeof(value) ? chunk - sizeof(value) : 0;
            for (std::size_t i = 0; i <= limitIndex; i += sizeof(value)) {
                std::uintptr_t candidate = 0;
                std::memcpy(&candidate, buffer.data() + i, sizeof(candidate));
                if (candidate != value) continue;
                hits.push_back(region.start + cursor + i);
                if (hits.size() >= limit) {
                    return hits;
                }
            }
            if (chunk <= kScanOverlap) {
                break;
            }
            cursor += chunk - kScanOverlap;
        }
    }
    return hits;
}

std::string Engine::describe() const {
    std::string out;
    out += "library: " + (build_.path.empty() ? std::string("(not mapped)") : build_.path) + "\n";
    out += "version: " + build_.version + (build_.pinned ? " (pinned)" : " (unpinned)") + "\n";
    out += "build id: " + (build_.buildId.empty() ? std::string("(unknown)") : build_.buildId) + "\n";
    out += "image: " + strings::hex(build_.base) + " .. " + strings::hex(build_.end) + "\n";
    out += "elf: " + std::string(image_ ? "parsed" : "unavailable") + "\n";
    if (version_ != nullptr) {
        out += "pinned classes: " + std::to_string(version_->classCount) + "\n";
    }
    return out;
}

}  // namespace caramel::game
