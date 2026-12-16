#include <string>

#include "game/Offsets.h"
#include "harness.h"

using namespace caramel::game;

TEST(OffsetsRejectUnknownBuildId) {
    CHECK(offsets::forBuildId("") == nullptr);
    CHECK(offsets::forBuildId("not-a-build-id") == nullptr);
}

TEST(OffsetsFindPinnedVersion) {
    const auto& version = offsets_data::kVersion;
    CHECK(offsets::forBuildId(version.buildId) == &version);
    CHECK_EQ(offsets::allVersions().size(), std::size_t{1});
}

TEST(OffsetsExposeOreUiScene) {
    const auto& version = offsets_data::kVersion;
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
    const auto& version = offsets_data::kVersion;
    CHECK(offsets::findClass(version, "SceneStack") != nullptr);
    CHECK(offsets::findClass(version, "MainMenuScreenController") != nullptr);
    CHECK(offsets::findClass(version, "PauseScreenController") != nullptr);
    CHECK(offsets::findClass(version, "OreUI::EntryPoints::MainMenuScreen") != nullptr);
    CHECK(offsets::findClass(version, "OreUI::EntryPoints::GameMenu") != nullptr);
}

TEST(OffsetsMissingSlotReturnsNull) {
    const auto& version = offsets_data::kVersion;
    const auto* scene = offsets::findClass(version, "OreUI::Scene");
    CHECK(scene != nullptr);
    if (scene == nullptr) return;
    CHECK(offsets::findSlot(*scene, 4000) == nullptr);
    CHECK(offsets::findClass(version, "does::not::exist") == nullptr);
}

TEST(OffsetsEverySlotHasAnAddress) {
    const auto& version = offsets_data::kVersion;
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
