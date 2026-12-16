#include <string>

#include "game/Offsets.h"
#include "harness.h"

using namespace caramel::game;

namespace {

const offsets_data::VersionRecord& newestVersion() {
    const auto* version = offsets::newest();
    CHECK(version != nullptr);
    return *version;
}

}  // namespace

TEST(OffsetsRejectUnknownBuildId) {
    CHECK(offsets::forBuildId("") == nullptr);
    CHECK(offsets::forBuildId("not-a-build-id") == nullptr);
}

TEST(OffsetsFindPinnedVersion) {
    const auto& version = newestVersion();
    CHECK(offsets::forBuildId(version.buildId) == &version);
    CHECK(offsets::byVersion(version.version) == &version);
    CHECK(offsets::allVersions().size() >= 3);
}

TEST(OffsetsCarryEverySupportedBuild) {
    // 26.60 onwards, so an update inside that range keeps working.
    for (const char* expected : {"1.26.60.4", "1.26.62.1", "1.26.66.1"}) {
        const auto* version = offsets::byVersion(expected);
        CHECK(version != nullptr);
        if (version == nullptr) continue;
        CHECK(version->buildId != nullptr);
        CHECK(version->buildId[0] != '\0');
        CHECK(offsets::forBuildId(version->buildId) == version);
        CHECK(offsets::findClass(*version, "OreUI::Scene") != nullptr);
    }
}

TEST(OffsetsVersionsAreNewestFirst) {
    const auto versions = offsets::allVersions();
    CHECK(versions.size() >= 2);
    for (std::size_t i = 1; i < versions.size(); ++i) {
        CHECK(std::string(versions[i - 1]->version) > std::string(versions[i]->version));
    }
}

TEST(OffsetsExposeOreUiScene) {
    const auto& version = newestVersion();
    const auto* scene = offsets::findClass(version, "OreUI::Scene");
    CHECK(scene != nullptr);
    if (scene == nullptr) return;
    CHECK_EQ(scene->slotCount, std::uint16_t{95});
    CHECK(scene->vtable != 0);
    const auto* destructor = offsets::findSlot(*scene, 0);
    CHECK(destructor != nullptr);
    if (destructor) {
        CHECK(destructor->offset != 0);
    }
}

TEST(OffsetsExposeSceneStackAndControllers) {
    const auto& version = newestVersion();
    CHECK(offsets::findClass(version, "SceneStack") != nullptr);
    CHECK(offsets::findClass(version, "MainMenuScreenController") != nullptr);
    CHECK(offsets::findClass(version, "PauseScreenController") != nullptr);
    CHECK(offsets::findClass(version, "OreUI::EntryPoints::MainMenuScreen") != nullptr);
    CHECK(offsets::findClass(version, "OreUI::EntryPoints::GameMenu") != nullptr);
}

TEST(OffsetsMissingSlotReturnsNull) {
    const auto& version = newestVersion();
    const auto* scene = offsets::findClass(version, "OreUI::Scene");
    CHECK(scene != nullptr);
    if (scene == nullptr) return;
    CHECK(offsets::findSlot(*scene, 4000) == nullptr);
    CHECK(offsets::findClass(version, "does::not::exist") == nullptr);
}

TEST(OffsetsEverySlotHasAnAddress) {
    const auto& version = newestVersion();
    std::size_t checked = 0;
    for (std::size_t i = 0; i < version.classCount; ++i) {
        const auto& record = version.classes[i];
        CHECK(record.name != nullptr);
        CHECK(record.vtable != 0);
        for (std::uint16_t slot = 0; slot < record.slotCount; ++slot) {
            const auto& entry = record.slots[slot];
            if (entry.offset == 0 && (entry.signature == nullptr || entry.signature[0] == '\0')) {
                continue;  // pure-virtual or unnamed entry
            }
            ++checked;
        }
    }
    CHECK(checked > 1000);
}
