#include "game/Offsets.h"

namespace caramel::game::offsets {

const offsets_data::VersionRecord* forBuildId(std::string_view buildId) {
    if (buildId.empty()) {
        return nullptr;
    }
    const auto& version = offsets_data::kVersion;
    if (buildId == version.buildId) {
        return &version;
    }
    return nullptr;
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
    return {&offsets_data::kVersion};
}

}  // namespace caramel::game::offsets
