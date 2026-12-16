#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

#include "game/OffsetsData.hpp"

namespace caramel::game::offsets {

/// The pinned table for an exact library build, or nullptr. A build-id match is
/// the only thing that counts as "supported": an APK version string can be
/// identical across two different native libraries.
const offsets_data::VersionRecord* forBuildId(std::string_view buildId);

/// The table whose version string matches exactly ("1.26.60.4"), or nullptr.
const offsets_data::VersionRecord* byVersion(std::string_view version);

/// The newest table. Used only to *report* what CaramelOREUI knows about, and as
/// the last-resort layout when a build id is unknown but signatures still hit.
const offsets_data::VersionRecord* newest();

const offsets_data::ClassRecord* findClass(const offsets_data::VersionRecord& version,
                                           std::string_view name);

const offsets_data::SlotRecord* findSlot(const offsets_data::ClassRecord& record,
                                         std::uint16_t index);

/// Every pinned version, newest first, for the diagnostics screen.
std::vector<const offsets_data::VersionRecord*> allVersions();

}  // namespace caramel::game::offsets
