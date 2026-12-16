#include "oreui/OreUiRemover.h"

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <string>

#include <algorithm>
#include <cstring>

#include "core/Image.h"
#include "core/Log.h"
#include "core/Memory.h"
#include "core/Strings.h"
#include "game/Engine.h"
#include "oreui/OreUiConfigModel.h"
#include "oreui/OreUiLocator.h"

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

/// A discovered function has to name at least this many screens before it is
/// treated as the one that builds the map. A lookup helper names one at most.
constexpr std::size_t kMinDiscoveredKeys = 3;

using InitFunction = void (*)(void*, void*, void*, void*, void*, void*);

void* g_original = nullptr;

/// Fixed-capacity log of "which screen asked OreUI for a decision". Written from
/// whichever thread the engine queries the gate on, read once per frame.
struct RequestLog {
    std::array<std::array<char, 48>, 512> keys{};
    std::size_t count{0};
    std::atomic<std::int64_t> last{-1};
};
RequestLog& requestLog() {
    static RequestLog log;
    return log;
}

void oreUiInitDetour(void* oreUi, void* a2, void* a3, void* a4, void* a5, void* a6) {
    auto original = reinterpret_cast<InitFunction>(g_original);
    if (original != nullptr) {
        original(oreUi, a2, a3, a4, a5, a6);
    }
    // The hook can come from a pattern, so the argument is not proven to be a
    // map: a misidentified function must not be dereferenced.
    if (oreUi != nullptr && mem::readable(reinterpret_cast<std::uintptr_t>(oreUi), 4 * sizeof(void*))) {
        OreUiRemover::instance().onOreUiInitialised(oreUi);
    }
}

/// A misidentified object must never be iterated. These are cheap sanity checks
/// on data the standard library itself produced, not guesses about layout.
///
/// @p problem receives the first failed check, so a build whose ABI moved says
/// which part moved instead of only "validation failed".
bool looksLikeSwitchMap(abi::OreUi& oreUi, std::size_t* entries, std::string* problem) {
    const std::size_t size = oreUi.configs.size();
    if (size < 4 || size > 4096) {
        if (problem != nullptr) {
            *problem = "entry count " + std::to_string(size) + " is not a screen map";
        }
        return false;
    }
    std::size_t seen = 0;
    for (const auto& entry : oreUi.configs) {
        const std::string& key = entry.first;
        if (key.empty() || key.size() > 96) {
            if (problem != nullptr) {
                *problem = "key " + std::to_string(key.size()) + " bytes is not a screen name";
            }
            return false;
        }
        for (char c : key) {
            const auto byte = static_cast<unsigned char>(c);
            if (byte < 0x20 || byte > 0x7E) {
                if (problem != nullptr) {
                    *problem = "key holds a non-printable byte";
                }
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
    if (problem != nullptr) {
        problem->clear();
    }
    return true;
}

}  // namespace

void OreUiRemover::noteRequest(std::size_t index) {
    auto& requests = requestLog();
    if (index < requests.keys.size()) {
        requests.last.store(static_cast<std::int64_t>(index), std::memory_order_relaxed);
    }
}

ScreenId OreUiRemover::takeRequestedScreen() {
    auto& requests = requestLog();
    const std::int64_t index = requests.last.exchange(-1, std::memory_order_relaxed);
    if (index < 0 || static_cast<std::size_t>(index) >= requests.keys.size()) {
        return ScreenId::None;
    }
    return ScreenGate::classify(
        std::string_view(requests.keys[static_cast<std::size_t>(index)].data()));
}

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

    // Discovery first: it follows the screen-name literals the map builder
    // registers, which survive a rebuild that changes every prologue. The
    // patterns below are kept as a fallback for images the scan cannot read.
    const image::MappedReader reader;
    const auto scanStart = std::chrono::steady_clock::now();
    const Discovery discovery = discoverOreUiInit(reader, engine.imageRanges());
    const auto scanMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                            std::chrono::steady_clock::now() - scanStart)
                            .count();
    log::infof(kTag, "scan (", scanMs, " ms): ", discovery.strings, " OreUI screen names, ",
               discovery.references, " code references, ", discovery.functions, " functions",
               discovery.reason.empty() ? std::string() : " (" + discovery.reason + ")");
    for (const auto& hit : discovery.fanout) {
        log::infof(kTag, "fanout ", strings::hex(hit.start), ": ", hit.keys,
                   " literals - ", hit.sample);
    }
    for (const auto& hit : discovery.hits) {
        log::debugf(kTag, "  candidate ", strings::hex(hit.start), " names=", hit.keys, " ",
                    hit.sample);
    }

    std::string lastRefusal;
    for (const auto& hit : discovery.hits) {
        if (hit.keys < kMinDiscoveredKeys) {
            break;
        }
        void* detour = reinterpret_cast<void*>(&oreUiInitDetour);
        if (hook_.install(reinterpret_cast<void*>(hit.start), detour, &original_)) {
            g_original = original_;
            report_.state = RemovalState::Active;
            report_.mechanism = "discovered";
            report_.signature = hit.sample;
            report_.reason = "OreUI screen-map builder found by its screen names";
            log::infof(kTag, "OreUI init hook installed by discovery at ", strings::hex(hit.start),
                       " (", hit.keys, " screen names)");
            return true;
        }
        lastRefusal = hook_.refusal();
        log::warnf(kTag, "discovery candidate ", strings::hex(hit.start), " refused: ",
                   lastRefusal);
    }

    for (std::size_t index = 0; index < std::size(kInitPatterns); ++index) {
        const auto& pattern = kInitPatterns[index];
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
        log::warnf(kTag, "pattern ", index, " matched at ", strings::hex(*address),
                   " but hook refused: ", lastRefusal);
    }

    report_.state = RemovalState::Degraded;
    if (!lastRefusal.empty()) {
        report_.reason = "hook refused: " + lastRefusal;
    } else if (!discovery.reason.empty()) {
        report_.reason = "screen-map builder not found: " + discovery.reason;
    } else if (!discovery.hits.empty()) {
        report_.reason = "screen-map builder not confirmed (" +
                         std::to_string(discovery.hits.front().keys) + " screen names)";
    } else {
        report_.reason = "no OreUI init signature matched this build";
    }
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
    std::string problem;
    if (!looksLikeSwitchMap(oreUi, &seen, &problem)) {
        report.reason = "switch map failed validation: " + problem;
        return report;
    }
    auto& requests = requestLog();
    std::size_t removed = 0;
    for (auto& entry : oreUi.configs) {
        if (ScreenGate::keepConfigEntry(entry.first, policy)) {
            continue;
        }
        std::size_t index = 0;
        if (requests.count < requests.keys.size()) {
            index = requests.count++;
            const std::size_t length =
                std::min(entry.first.size(), requests.keys[index].size() - 1);
            std::memcpy(requests.keys[index].data(), entry.first.data(), length);
            requests.keys[index][length] = '\0';
        }
        // The capture is one small integer, so libc++ keeps it in the inline
        // buffer and the assignment cannot allocate.
        entry.second.gateA = [index] {
            noteRequest(index);
            return false;
        };
        entry.second.gateB = [index] {
            noteRequest(index);
            return false;
        };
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
