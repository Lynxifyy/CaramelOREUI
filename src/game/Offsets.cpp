#include "game/Offsets.h"

namespace caramel::game::offsets {

namespace {

constexpr std::size_t kVersionCount =
    sizeof(offsets_data::kVersions) / sizeof(offsets_data::kVersions[0]);

}  // namespace

const offsets_data::VersionRecord* forBuildId(std::string_view buildId) {
    if (buildId.empty()) {
        return nullptr;
    }
    for (std::size_t i = 0; i < kVersionCount; ++i) {
        const auto& version = offsets_data::kVersions[i];
        if (version.buildId != nullptr && buildId == version.buildId) {
            return &version;
        }
    }
    return nullptr;
}

const offsets_data::VersionRecord* byVersion(std::string_view version) {
    if (version.empty()) {
        return nullptr;
    }
    for (std::size_t i = 0; i < kVersionCount; ++i) {
        const auto& record = offsets_data::kVersions[i];
        if (record.version != nullptr && version == record.version) {
            return &record;
        }
    }
    return nullptr;
}

const offsets_data::VersionRecord* newest() {
    return kVersionCount == 0 ? nullptr : &offsets_data::kVersions[0];
}

const offsets_data::ClassRecord* findClass(const offsets_data::VersionRecord& version,
                                           std::string_view name) {
    for (std::size_t i = 0; i < version.classCount; ++i) {
        const auto& record = version.classes[i];
        if (record.name != nullptr && name == record.name) {
            return &record;
        }
    }
    return nullptr;
}

const offsets_data::SlotRecord* findSlot(const offsets_data::ClassRecord& record,
                                         std::uint16_t index) {
    if (record.slots == nullptr) {
        return nullptr;
    }
    for (std::uint16_t i = 0; i < record.slotCount; ++i) {
        if (record.slots[i].index == index) {
            return &record.slots[i];
        }
    }
    return nullptr;
}

std::vector<const offsets_data::VersionRecord*> allVersions() {
    std::vector<const offsets_data::VersionRecord*> versions;
    versions.reserve(kVersionCount);
    for (std::size_t i = 0; i < kVersionCount; ++i) {
        versions.push_back(&offsets_data::kVersions[i]);
    }
    return versions;
}

}  // namespace caramel::game::offsets
