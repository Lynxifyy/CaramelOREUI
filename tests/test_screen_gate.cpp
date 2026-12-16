#include <string>

#include "harness.h"
#include "oreui/OreUiConfigModel.h"
#include "oreui/OreUiRemover.h"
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

TEST(GateKeepsGameplayOverlayConfigKeys) {
    Policy policy;
    CHECK(ScreenGate::keepConfigEntry("PlayScreen", policy) == false);
    CHECK(ScreenGate::keepConfigEntry("GameChat", policy) == true);
    CHECK(ScreenGate::keepConfigEntry("DeathScreen", policy) == true);
    CHECK(ScreenGate::keepConfigEntry("", policy) == true);
    policy.removeGameplayOverlays = true;
    CHECK(ScreenGate::keepConfigEntry("GameChat", policy) == false);
    policy.keep = {"Play"};
    CHECK(ScreenGate::keepConfigEntry("PlayScreen", policy) == true);
    policy.removeMenus = false;
    CHECK(ScreenGate::keepConfigEntry("Settings", policy) == true);
}

TEST(RemoverRewritesOnlyRemovedGates) {
    abi::OreUi oreUi;
    oreUi.configs["PlayScreen"].gateA = [] { return true; };
    oreUi.configs["PlayScreen"].gateB = [] { return true; };
    oreUi.configs["GameChat"].gateA = [] { return true; };
    oreUi.configs["Settings"].gateA = [] { return true; };
    oreUi.configs["DeathScreen"].gateA = [] { return true; };

    Policy policy;
    std::size_t seen = 0;
    const auto report = OreUiRemover::applyToConfigs(&oreUi, policy, &seen);
    CHECK(report.applied);
    CHECK_EQ(seen, std::size_t{4});
    CHECK_EQ(report.entriesRemoved, std::size_t{2});
    CHECK(!oreUi.configs["PlayScreen"].gateA());
    CHECK(!oreUi.configs["PlayScreen"].gateB());
    CHECK(!oreUi.configs["Settings"].gateA());
    CHECK(oreUi.configs["GameChat"].gateA());  // overlay untouched
}

TEST(RemoverRefusesImplausibleMaps) {
    abi::OreUi empty;
    std::size_t seen = 0;
    const auto report = OreUiRemover::applyToConfigs(&empty, Policy{}, &seen);
    CHECK(!report.applied);
    CHECK(!report.reason.empty());

    abi::OreUi garbage;
    garbage.configs[std::string(200, 'x')].gateA = [] { return true; };
    const auto refused = OreUiRemover::applyToConfigs(&garbage, Policy{}, &seen);
    CHECK(!refused.applied);
    CHECK(OreUiRemover::applyToConfigs(nullptr, Policy{}, &seen).applied == false);
}
