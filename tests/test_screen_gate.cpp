#include <string>

#include "harness.h"
#include "oreui/ScreenGate.h"

using namespace caramel::oreui;

TEST(GateRecognisesOreUiNames) {
    CHECK(ScreenGate::isOreUi("OreUI::EntryPoints::MainMenuScreen"));
    CHECK(ScreenGate::isOreUi("OreUI::Scene"));
    CHECK(!ScreenGate::isOreUi("MainMenuScreenController"));
    CHECK(!ScreenGate::isOreUi(""));
}

TEST(GateClassifiesEntryPoints) {
    CHECK(ScreenGate::classify("OreUI::EntryPoints::MainMenuScreen") == ScreenId::Home);
    CHECK(ScreenGate::classify("OreUI::EntryPoints::PlayScreen") == ScreenId::Play);
    CHECK(ScreenGate::classify("OreUI::EntryPoints::CreateNewWorld") == ScreenId::Worlds);
    CHECK(ScreenGate::classify("OreUI::EntryPoints::StartFromTemplate") == ScreenId::Worlds);
    CHECK(ScreenGate::classify("OreUI::EntryPoints::RealmsCreateScreen") == ScreenId::Servers);
    CHECK(ScreenGate::classify("OreUI::EntryPoints::Settings") == ScreenId::Settings);
    CHECK(ScreenGate::classify("OreUI::EntryPoints::InGameSettings") == ScreenId::Settings);
    CHECK(ScreenGate::classify("OreUI::EntryPoints::GameMenu") == ScreenId::Pause);
    CHECK(ScreenGate::classify("OreUI::EntryPoints::Marketplace") == ScreenId::Marketplace);
    CHECK(ScreenGate::classify("OreUI::EntryPoints::Persona") == ScreenId::Persona);
    CHECK(ScreenGate::classify("OreUI::EntryPoints::DeathScreen") == ScreenId::Modal);
    CHECK(ScreenGate::classify("OreUI::EntryPoints::PreStartScreen") == ScreenId::Progress);
    CHECK(ScreenGate::classify("OreUI::SomeUnknownThing") == ScreenId::Other);
    CHECK(ScreenGate::classify("LegacyScreen") == ScreenId::None);
}

TEST(GateSuppressesMenusByDefault) {
    ScreenGate gate;
    const auto decision = gate.decide("OreUI::EntryPoints::MainMenuScreen");
    CHECK(decision.suppress);
    CHECK(decision.screen == ScreenId::Home);
    CHECK(!decision.reason.empty());
}

TEST(GateKeepsGameplayOverlaysByDefault) {
    ScreenGate gate;
    for (const char* name : {"OreUI::EntryPoints::GameChat", "OreUI::EntryPoints::DeathScreen",
                             "OreUI::EntryPoints::SafeZoneScreen"}) {
        const auto decision = gate.decide(name);
        CHECK(!decision.suppress);
        CHECK_EQ(decision.reason, std::string("gameplay overlay kept"));
    }
}

TEST(GateCanRemoveGameplayOverlaysWhenAsked) {
    Policy policy;
    policy.removeGameplayOverlays = true;
    ScreenGate gate;
    gate.setPolicy(policy);
    const auto decision = gate.decide("OreUI::EntryPoints::GameChat");
    CHECK(decision.suppress);
}

TEST(GateHonoursAllowlist) {
    Policy policy;
    policy.keep = {"Persona", "Marketplace"};
    ScreenGate gate;
    gate.setPolicy(policy);
    CHECK(!gate.decide("OreUI::EntryPoints::Persona").suppress);
    CHECK(!gate.decide("OreUI::EntryPoints::Marketplace").suppress);
    CHECK(gate.decide("OreUI::EntryPoints::MainMenuScreen").suppress);
}

TEST(GateHonoursDisableSwitch) {
    Policy policy;
    policy.removeMenus = false;
    ScreenGate gate;
    gate.setPolicy(policy);
    const auto decision = gate.decide("OreUI::EntryPoints::MainMenuScreen");
    CHECK(!decision.suppress);
    CHECK_EQ(decision.reason, std::string("menu removal disabled"));
}

TEST(GateNeverSuppressesUnknownOrLegacy) {
    ScreenGate gate;
    CHECK(!gate.decide("").suppress);
    CHECK(!gate.decide("MainMenuScreenController").suppress);
}

TEST(GateScreenIdsHaveNames) {
    for (auto id : {ScreenId::None, ScreenId::Home, ScreenId::Play, ScreenId::Worlds,
                    ScreenId::Servers, ScreenId::Settings, ScreenId::Mods, ScreenId::Pause,
                    ScreenId::Diagnostics, ScreenId::Progress, ScreenId::Marketplace,
                    ScreenId::Persona, ScreenId::Modal, ScreenId::Other}) {
        CHECK(!ScreenGate::idName(id).empty());
    }
    CHECK_EQ(std::string(ScreenGate::idName(ScreenId::Diagnostics)), std::string("diagnostics"));
}
