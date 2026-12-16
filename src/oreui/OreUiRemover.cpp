#include "oreui/OreUiRemover.h"

#include <array>
#include <cstdint>
#include <string>

#include "core/Log.h"
#include "core/Strings.h"
#include "game/Engine.h"
#include "oreui/OreUiConfigModel.h"

namespace caramel::oreui {
namespace {

constexpr std::string_view kTag = "oreui";

// Prologues of the function that populates the OreUI switch map. Same shapes as
// ForceCloseOreUI's table: a large stack frame, several callee-saved pushes and
// the OreUI object kept in x19..x23, with the argument count distinguishing the
// 1.20.x family (5) from the 1.21.x family (6). All of them start with a
// non-PC-relative instruction, so the inline hook can copy the prologue.
struct InitPattern {
    const char* signature;
    unsigned argumentCount;
};

constexpr std::array<InitPattern, 6> kInitPatterns{{
    {"? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 ? ? ? D1 ? ? ? B9 "
     "? ? ? D5 F7 03 04 AA ? ? ? F9 F6 03 02 2A",
     5},
    {"? ? ? D1 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 ? ? ? B9 "
     "? ? ? D5 F9 03 03 2A ? ? ? F9 F4 03 01 AA",
     5},
    {"? ? ? D1 ? ? ? A9 ? ? ? F9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 ? ? ? D5 "
     "F5 03 03 2A F6 03 02 2A ? ? ? F9 F4 03 01 AA",
     6},
    {"? ? ? D1 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 ? ? ? D5 "
     "FA 03 03 2A F7 03 02 2A ? ? ? F9 F4 03 01 AA",
     6},
    {"? ? ? D1 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 ? ? ? D5 "
     "F7 03 05 AA FB 03 03 2A",
     6},
    {"? ? ? D1 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 ? ? ? B9 "
     "? ? ? D5 F9 03 03 2A",
     6},
}};

using InitFunction = void (*)(void*, void*, void*, void*, void*, void*);

void* g_original = nullptr;

void oreUiInitDetour(void* oreUi, void* a2, void* a3, void* a4, void* a5, void* a6) {
    auto original = reinterpret_cast<InitFunction>(g_original);
    if (original != nullptr) {
        original(oreUi, a2, a3, a4, a5, a6);
    }
    OreUiRemover::instance().onOreUiInitialised(oreUi);
}

/// A misidentified object must never be iterated. These are cheap sanity checks
/// on data the standard library itself produced, not guesses about layout.
bool looksLikeSwitchMap(abi::OreUi& oreUi, std::size_t* entries) {
    const std::size_t size = oreUi.configs.size();
    if (size == 0 || size > 4096) {
        return false;
    }
    std::size_t seen = 0;
    for (const auto& entry : oreUi.configs) {
        const std::string& key = entry.first;
        if (key.empty() || key.size() > 96) {
            return false;
        }
        for (char c : key) {
            const auto byte = static_cast<unsigned char>(c);
            if (byte < 0x20 || byte > 0x7E) {
                return false;
            }
        }
        if (++seen > size) {
            return false;  // a cycle: this is not a valid container
        }
    }
    if (entries != nullptr) {
        *entries = seen;
    }
    return true;
}

}  // namespace

OreUiRemover& OreUiRemover::instance() {
    static OreUiRemover remover;
    return remover;
}

bool OreUiRemover::install(const Policy& policy) {
    policy_ = policy;
    report_ = {};
    report_.mechanism = "config-map";

    if (!policy.removeMenus && !policy.removeGameplayOverlays) {
        report_.state = RemovalState::Inactive;
        report_.reason = "OreUI removal disabled in config";
        return true;
    }

    auto& engine = game::Engine::instance();
    if (!engine.attached() && !engine.attach()) {
        report_.state = RemovalState::Degraded;
        report_.reason = "game library not attached";
        log::warn(kTag, report_.reason);
        return false;
    }

    std::string lastRefusal;
    for (const auto& pattern : kInitPatterns) {
        const auto address = engine.resolveSignature(pattern.signature);
        if (!address) {
            continue;
        }
        void* detour = reinterpret_cast<void*>(&oreUiInitDetour);
        if (hook_.install(reinterpret_cast<void*>(*address), detour, &original_)) {
            g_original = original_;
            report_.state = RemovalState::Active;
            report_.signature = pattern.signature;
            report_.reason = "OreUI switch map hook installed";
            log::infof(kTag, "OreUI init hook installed (", pattern.argumentCount, " args)");
            return true;
        }
        lastRefusal = hook_.refusal();
        log::warnf(kTag, "pattern matched at ", strings::hex(*address), " but hook refused: ",
                   lastRefusal);
    }

    report_.state = RemovalState::Degraded;
    report_.reason = lastRefusal.empty() ? "no OreUI init signature matched this build"
                                         : "hook refused: " + lastRefusal;
    log::warnf(kTag, "OreUI removal degraded: ", report_.reason);
    return false;
}

void OreUiRemover::shutdown() {
    hook_.remove();
    g_original = nullptr;
    appliedObject_ = nullptr;
    report_ = {};
}

void OreUiRemover::setPolicy(const Policy& policy) {
    policy_ = policy;
    if (appliedObject_ != nullptr) {
        std::size_t seen = 0;
        applyToConfigs(appliedObject_, policy_, &seen);
    }
}

void OreUiRemover::onOreUiInitialised(void* oreUi) {
    if (oreUi == nullptr || oreUi == appliedObject_) {
        return;
    }
    std::size_t seen = 0;
    const RemovalReport applied = applyToConfigs(oreUi, policy_, &seen);
    if (!applied.applied) {
        // The original ran, so the map exists; a validation failure here means
        // the ABI moved. Record it and leave the object untouched.
        report_.reason = applied.reason;
        report_.state = RemovalState::Degraded;
        log::errorf(kTag, "refusing to rewrite OreUI config map: ", applied.reason);
        return;
    }
    appliedObject_ = oreUi;
    report_.entriesSeen = seen;
    report_.entriesRemoved = applied.entriesRemoved;
    report_.applied = true;
    log::infof(kTag, "OreUI switch map rewritten: ", applied.entriesRemoved, "/", seen,
               " screens removed");
}

RemovalReport OreUiRemover::applyToConfigs(void* oreUiPtr, const Policy& policy,
                                           std::size_t* entriesSeen) {
    RemovalReport report;
    report.mechanism = "config-map";
    if (oreUiPtr == nullptr) {
        report.reason = "null OreUi instance";
        return report;
    }
    auto& oreUi = *static_cast<abi::OreUi*>(oreUiPtr);
    std::size_t seen = 0;
    if (!looksLikeSwitchMap(oreUi, &seen)) {
        report.reason = "switch map failed validation";
        return report;
    }
    std::size_t removed = 0;
    for (auto& entry : oreUi.configs) {
        if (ScreenGate::keepConfigEntry(entry.first, policy)) {
            continue;
        }
        // The capture is one byte, so libc++ keeps it in the inline buffer and
        // the assignment cannot allocate.
        entry.second.gateA = [] { return false; };
        entry.second.gateB = [] { return false; };
        ++removed;
    }
    report.applied = true;
    report.entriesRemoved = removed;
    report.state = RemovalState::Active;
    report.reason = "switch map rewritten";
    if (entriesSeen != nullptr) {
        *entriesSeen = seen;
    }
    return report;
}

}  // namespace caramel::oreui
