#include "oreui/OreUiRemover.h"

#include <array>
#include <atomic>
#include <chrono>
#include <thread>
#include <cstdint>
#include <string>

#include <algorithm>
#include <cstring>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "core/Image.h"
#include "core/Log.h"
#include "core/Memory.h"
#include "core/Strings.h"
#include "game/Engine.h"
#include "game/Offsets.h"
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

// Returning x0 rather than discarding it keeps a caller that reads a result
// working, whatever the target's real signature turns out to be.
using InitFunction = void* (*)(void*, void*, void*, void*, void*, void*);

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

void* oreUiInitDetour(void* oreUi, void* a2, void* a3, void* a4, void* a5, void* a6) {
    auto original = reinterpret_cast<InitFunction>(g_original);
    void* result = nullptr;
    if (original != nullptr) {
        result = original(oreUi, a2, a3, a4, a5, a6);
    }
    // The hook can come from a pattern, so the argument is not proven to be a
    // map: a misidentified function must not be dereferenced.
    OreUiRemover::instance().noteDetourCall(oreUi);
    if (oreUi != nullptr &&
        mem::readable(reinterpret_cast<std::uintptr_t>(oreUi), sizeof(abi::OreUi))) {
        // libc++ keeps the element count at +8. Reading it is one load; walking
        // the container is not, and a wrong object segfaults mid-iteration. The
        // count decides whether this can be a map at all.
        std::size_t count = 0;
        if (mem::read(reinterpret_cast<std::uintptr_t>(oreUi) + sizeof(std::uintptr_t), &count,
                      sizeof(count))) {
            if (count >= 4 && count <= 4096) {
                OreUiRemover::instance().onOreUiInitialised(oreUi);
            } else {
                OreUiRemover::instance().noteRejectedObject(oreUi, count);
            }
        }
    }
    return result;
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

namespace {

// 1.26.60 has no screen map to clear: the entry-point classes are dead code and
// the UI is a router plus 189 `*ScreenController` classes. The only honest way
// to learn what a build opens is to watch the heap for live controllers and read
// the type name behind their vptr.
struct HeapWatch {
    std::vector<mem::MapEntry> regions;
    std::unordered_set<std::string> seen;
    std::size_t index{};
    std::uintptr_t cursor{};
    int passes{};
    bool ready{};
};

HeapWatch g_watch;

std::string typeNameAt(std::uintptr_t object) {
    std::uintptr_t typeInfo = 0;
    if (!mem::read(object + sizeof(std::uintptr_t), &typeInfo, sizeof(typeInfo)) ||
        typeInfo == 0) {
        return {};
    }
    std::uintptr_t name = 0;
    if (!mem::read(typeInfo + sizeof(std::uintptr_t), &name, sizeof(name)) || name == 0) {
        return {};
    }
    char buffer[128]{};
    if (!mem::read(name, buffer, sizeof(buffer) - 1)) {
        return {};
    }
    std::string text(buffer);
    // Mangled names are length-prefixed: "25MinecraftScreenController".
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] >= '0' && text[i] <= '9') {
            continue;
        }
        out.push_back(text[i]);
    }
    return out;
}

/// The pinned table lists every `OreUI::EntryPoints::*` class for a build. The
/// function that registers them references several of those vtables, so ranking
/// by how many it touches finds the builder without reading a single string.
std::optional<VtableHit> locateByKnownVtables(game::Engine& engine) {
    static constexpr std::string_view kEntryPointPrefix = "OreUI::EntryPoints::";
    const auto& table = engine.build();
    if (!table.pinned) {
        log::infof(kTag, "no pinned table for build ", table.buildId, "; vtable search skipped");
        return std::nullopt;
    }

    std::unordered_map<std::uintptr_t, std::string> targets;
    for (const auto* version : game::offsets::allVersions()) {
        if (std::string_view(version->buildId) != table.buildId) {
            continue;
        }
        for (std::size_t index = 0; index < version->classCount; ++index) {
            const auto& record = version->classes[index];
            const std::string_view name = record.name;
            if (name.substr(0, kEntryPointPrefix.size()) != kEntryPointPrefix ||
                record.vtable == 0) {
                continue;
            }
            targets.emplace(table.base + record.vtable, std::string(name));
        }
        break;
    }
    if (targets.size() < 8) {
        log::warnf(kTag, "pinned table lists only ", targets.size(), " entry points");
        return std::nullopt;
    }

    // Prove the table matches the loaded library before trusting an address in
    // it: every vtable slot must point into the module's own code.
    const auto ranges = engine.imageRanges();
    const auto inCode = [&ranges](std::uintptr_t address) {
        for (const auto& range : ranges) {
            if (range.executable && address >= range.start && address < range.start + range.size) {
                return true;
            }
        }
        return false;
    };
    // The library can be mapped more than once - a client that extracts it, a
    // loader that maps it again - and `findModule` merges every mapping into one
    // span. An offset is only meaningful against the mapping the game runs, so
    // every candidate base is scored and the best one wins.
    std::vector<std::uintptr_t> bases{table.base};
    for (const auto& region : engine.module().regions) {
        if (region.offset == 0 && region.start != table.base) {
            bases.push_back(region.start);
        }
    }
    // An ARM64 vtable begins with offset-to-top (always 0) and a typeinfo
    // pointer, then the virtual functions. Checking slot 0 for code is what made
    // every one of these look wrong: the real shape is a zero, a pointer into
    // read-only data, and a run of code pointers.
    const auto inData = [&ranges](std::uintptr_t address) {
        for (const auto& range : ranges) {
            if (!range.executable && address >= range.start && address < range.start + range.size) {
                return true;
            }
        }
        return false;
    };
    const auto score = [&targets, &inCode, &inData, &table](std::uintptr_t base) {
        std::size_t hits = 0;
        for (const auto& [address, name] : targets) {
            std::uintptr_t words[8]{};
            if (!mem::read(base + (address - table.base), words, sizeof(words))) {
                continue;
            }
            std::size_t code = 0;
            for (const auto word : words) {
                code += inCode(word) ? 1 : 0;
            }
            if (code >= 4 && inData(words[1])) {
                ++hits;
            }
        }
        return hits;
    };
    std::size_t verified = 0;
    std::uintptr_t base = table.base;
    for (const auto candidate : bases) {
        const std::size_t hits = score(candidate);
        if (bases.size() > 1) {
            log::infof(kTag, "base ", strings::hex(candidate), ": ", hits, "/", targets.size(),
                       " verified");
        }
        if (hits > verified) {
            verified = hits;
            base = candidate;
        }
    }
    if (base != table.base) {
        log::infof(kTag, "using base ", strings::hex(base), " instead of ",
                   strings::hex(table.base));
        std::unordered_map<std::uintptr_t, std::string> rebased;
        for (auto& [address, name] : targets) {
            rebased.emplace(base + (address - table.base), std::move(name));
        }
        targets = std::move(rebased);
    }
    log::infof(kTag, "pinned table verified: ", verified, "/", targets.size(), " entry points");
    if (verified * 4 < targets.size() * 3) {
        const auto& module = engine.module();
        log::warnf(kTag, "pinned table does not match this library; not hooking");
        log::infof(kTag, "module ", strings::hex(module.base), " to ", strings::hex(module.end),
                   " (", (module.end - module.base) >> 20, " MB), ", module.regions.size(),
                   " regions");
        std::size_t shown = 0;
        for (const auto& region : module.regions) {
            if (shown++ >= 14) {
                break;
            }
            const char perms[4] = {region.readable ? 'r' : '-', region.writable ? 'w' : '-',
                                   region.executable ? 'x' : '-', '\0'};
            log::infof(kTag, "  ", strings::hex(region.start), " +",
                       (region.end - region.start) >> 10, " KiB ", perms);
        }
        const auto first = targets.begin();
        std::uintptr_t words[8]{};
        const bool read = mem::read(first->first, words, sizeof(words));
        std::size_t code = 0;
        for (const auto word : words) {
            code += inCode(word) ? 1 : 0;
        }
        log::infof(kTag, "probe ", first->second, " at ", strings::hex(first->first),
                   " readable=", read ? 1 : 0, " words=", strings::hex(words[0]), " ",
                   strings::hex(words[1]), " ", strings::hex(words[2]), " ",
                   strings::hex(words[3]), " inCode=", code);
        return std::nullopt;
    }

    // A build that registers its entry points from a table only names the table
    // in code, so the tables that hold these vtables count as targets too.
    std::vector<std::pair<std::uintptr_t, std::string>> tables;
    for (const auto& [address, name] : targets) {
        for (const auto slot : engine.findPointersTo(address, false, 2)) {
            tables.emplace_back(slot, name + " (table)");
        }
    }
    for (auto& [address, name] : tables) {
        targets.emplace(address, std::move(name));
    }
    log::infof(kTag, "entry-point tables: ", tables.size(), " pointers in data");

    const image::MappedReader reader;
    const auto ranked = rankByVtableFanout(reader, ranges, targets, 5);
    for (const auto& hit : ranked) {
        log::infof(kTag, "vtable fanout ", strings::hex(hit.start), ": ", hit.matches,
                   " entry points - ", hit.sample);
    }
    if (ranked.empty() || ranked.front().matches < 6) {
        log::warnf(kTag, "no function registers the entry points");
        return std::nullopt;
    }
    return ranked.front();
}

// A vtable slot is a pointer in writable data. Replacing it is one aligned
// 8-byte store - atomic, no icache, no thread freeze, nothing to crash. That is
// the only mechanism on this device that cannot fail the way code patching does:
// Android blocks SIGUSR1 in its own threads (0/64 acknowledged), and the module
// spans ~330 MB so no stub page exists within branch reach.
using SceneSlot = void* (*)(void*, void*, void*, void*, void*);

SceneSlot g_sceneOriginal{nullptr};
std::atomic<std::size_t> g_sceneCalls{};

void* sceneSlotTap(void* self, void* a1, void* a2, void* a3, void* a4) {
    const std::size_t call = g_sceneCalls.fetch_add(1);
    if (call < 20) {
        log::infof(kTag, "scene slot 20 call ", call, ": this=0x", std::hex,
                   reinterpret_cast<std::uintptr_t>(self), std::dec);
    }
    return g_sceneOriginal != nullptr ? g_sceneOriginal(self, a1, a2, a3, a4) : nullptr;
}

struct PatternHit {
    std::uintptr_t address{};
    std::size_t patternIndex{};
};

/// The prologue shape ForceCloseOreUI uses to reach the function that fills
/// `OreUi::mConfigs`. A prologue is a weak identifier - it matched a hot function
/// on this very build once and killed the game - so a hit is only acted on after
/// the object behind it passes the count probe in the detour.
std::optional<PatternHit> locateByPattern(game::Engine& engine) {
    std::optional<PatternHit> best;
    std::size_t bestLength = 0;
    std::unordered_set<std::uintptr_t> distinct;
    for (std::size_t index = 0; index < std::size(kInitPatterns); ++index) {
        const auto& pattern = kInitPatterns[index];
        const auto address = engine.resolveSignature(pattern.signature);
        if (!address) {
            continue;
        }
        distinct.insert(*address);
        log::infof(kTag, "pattern ", index, " matched at ", strings::hex(*address));
        const std::size_t length = std::strlen(pattern.signature);
        if (!best || length > bestLength) {
            best = PatternHit{*address, index};
            bestLength = length;
        }
    }
    if (best && distinct.size() > 1) {
        log::warnf(kTag, "patterns disagree: ", distinct.size(),
                   " functions; using the most specific (pattern ", best->patternIndex, ")");
    }
    return best;
}

}  // namespace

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

    // Whatever the removal path does, the screen watch runs: it is how this
    // build's UI gets identified at all.
    startHeapWatch();
    tapSceneSlot();

    // Pinned builds know where the entry-point vtables are, and the function
    // that registers them has to name each one. That is exact and it is cheap,
    // so it runs before the string scan, which costs seconds on a 300 MB image.
    if (const auto candidate = locateByKnownVtables(engine); candidate.has_value()) {
        void* detour = reinterpret_cast<void*>(&oreUiInitDetour);
        if (hook_.install(reinterpret_cast<void*>(candidate->start), detour, &original_)) {
            g_original = original_;
            report_.state = RemovalState::Active;
            report_.mechanism = "entry-point-vtables";
            report_.reason = "OreUI builder found by the entry-point vtables it registers";
            log::infof(kTag, "OreUI builder hook installed at ", strings::hex(candidate->start),
                       " (", candidate->matches, " entry points: ", candidate->sample, ")");
            return true;
        }
        log::warnf(kTag, "vtable candidate ", strings::hex(candidate->start), " refused: ",
                   hook_.refusal());
    }

    // A pinned build whose entry points nothing references has no map to find,
    // and the literal and pattern scans below cost ~9 seconds at startup proving
    // it again. They stay for unpinned builds, where they are the only lead.
    if (engine.build().pinned) {
        // Nothing references the entry-point vtables, but that only rules out a
        // map of *classes*. The config map is keyed on strings and filled by a
        // function with a stable prologue, so the prologue is the lead left.
        if (const auto hit = locateByPattern(engine); hit.has_value()) {
            void* detour = reinterpret_cast<void*>(&oreUiInitDetour);
            if (hook_.install(reinterpret_cast<void*>(hit->address), detour, &original_)) {
                g_original = original_;
                report_.state = RemovalState::Active;
                report_.mechanism = "pinned-pattern";
                report_.reason = "config builder found by prologue pattern";
                log::infof(kTag, "config builder hook installed at ",
                           strings::hex(hit->address), " (pattern ", hit->patternIndex, ")");
                return true;
            }
            log::warnf(kTag, "pattern hit ", strings::hex(hit->address), " refused: ",
                       hook_.refusal());
            report_.reason = "pattern hook refused: " + hook_.refusal();
        } else {
            report_.reason = "no prologue pattern matched this pinned build";
        }
        report_.state = RemovalState::Degraded;
        log::warnf(kTag, "OreUI removal degraded: ", report_.reason);
        return false;
    }

    // Discovery next: it follows the screen-name literals the map builder
    // registers, which survive a rebuild that changes every prologue.
    const image::MappedReader reader;
    const auto scanStart = std::chrono::steady_clock::now();
    const Discovery discovery = discoverOreUiInit(reader, engine.imageRanges());
    const auto scanMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                            std::chrono::steady_clock::now() - scanStart)
                            .count();
    log::infof(kTag, "scan (", scanMs, " ms): ", discovery.strings, " OreUI screen names, ",
               discovery.references, " code references, ", discovery.functions, " functions",
               discovery.reason.empty() ? std::string() : " (" + discovery.reason + ")");
    for (const auto& text : discovery.mentions) {
        log::infof(kTag, "mentions oreui: ", text);
    }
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

    // A pattern from another build is a guess about which function this is, and
    // guessing wrong patches code the game is running: 1.26.60 crashed on launch
    // exactly this way. A hit is reported as a candidate and never installed.
    for (std::size_t index = 0; index < std::size(kInitPatterns); ++index) {
        const auto& pattern = kInitPatterns[index];
        const auto address = engine.resolveSignature(pattern.signature);
        if (!address) {
            continue;
        }
        log::warnf(kTag, "pattern ", index, " matched at ", strings::hex(*address),
                   " (", pattern.argumentCount, " args) - not hooked, unproven");
    }

    report_.state = RemovalState::Degraded;
    if (engine.build().pinned) {
        // The table matched and the entry points verified, and nothing in the
        // image references them: this build has no screen map to clear. OreUI is
        // a router over the `*ScreenController` classes, so removal has to move
        // to that layer instead of hunting for a builder that does not exist.
        report_.reason =
            "1.26.60 has no OreUI screen map (entry points verified, none referenced); "
            "screens are router-driven";
    } else if (!lastRefusal.empty()) {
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

std::size_t OreUiRemover::noteDetourCall(void* oreUi) {
    const std::size_t index = detourCalls_.fetch_add(1);
    if (index < 12) {
        const auto address = reinterpret_cast<std::uintptr_t>(oreUi);
        std::uintptr_t words[4]{};
        mem::read(address, words, sizeof(words));
        log::infof(kTag, "detour call ", index, ": x0=", strings::hex(address), " readable=",
                   mem::readable(address, sizeof(abi::OreUi)) ? "yes" : "no", " words ",
                   strings::hex(words[0]), " ", strings::hex(words[1]), " ",
                   strings::hex(words[2]), " ", strings::hex(words[3]));
    }
    return index;
}

void OreUiRemover::noteRejectedObject(void* oreUi, std::size_t count) {
    if (rejected_.fetch_add(1) >= 6) {
        return;
    }
    log::warnf(kTag, "object ", strings::hex(reinterpret_cast<std::uintptr_t>(oreUi)),
               " holds ", count, " entries; not a config map, leaving it alone");
}

void OreUiRemover::onOreUiInitialised(void* oreUi) {
    if (oreUi == nullptr) {
        return;
    }
    // The init can run again on the same object - a resource or language reload -
    // and re-insert the entries with their original gates, so every call
    // re-applies. The rewrite is idempotent.
    const bool first = oreUi != appliedObject_;
    auto& map = *static_cast<abi::OreUi*>(oreUi);
    if (map.configs.empty()) {
        if (emptyLogged_.fetch_add(1) < 3) {
            log::infof(kTag, "config map at ", strings::hex(reinterpret_cast<std::uintptr_t>(oreUi)),
                       " is empty; waiting for the next init");
        }
        return;
    }
    if (first) {
        std::size_t shown = 0;
        for (const auto& entry : map.configs) {
            if (shown++ >= 48) {
                break;
            }
            log::infof(kTag, "config entry: ", entry.first);
        }
        log::infof(kTag, "config map at ", strings::hex(reinterpret_cast<std::uintptr_t>(oreUi)),
                   " holds ", map.configs.size(), " entries");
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

void OreUiRemover::tapSceneSlot() {
    auto& engine = game::Engine::instance();
    const auto vtable = engine.resolveVtable("OreUI::Scene");
    const auto target = engine.resolveFunction("OreUI::Scene", 20);
    if (!vtable || !target) {
        log::warnf(kTag, "OreUI::Scene slot 20 is not in the pinned table");
        return;
    }
    // vtable[0] is offset-to-top and vtable[1] the typeinfo, so slot N lives at
    // vtable + 8 * (N + 2).
    const auto slot = *vtable + sizeof(std::uintptr_t) * (20 + 2);
    std::uintptr_t current = 0;
    if (!mem::read(slot, &current, sizeof(current))) {
        log::warnf(kTag, "cannot read the scene vtable slot at 0x", std::hex, slot, std::dec);
        return;
    }
    // Only patch what the table says should be there. If it does not match, this
    // is not the vtable the table describes and the slot stays untouched.
    if (current != *target) {
        log::warnf(kTag, "scene slot 20 holds 0x", std::hex, current, std::dec,
                   " not the pinned 0x", std::hex, *target, std::dec, "; leaving it alone");
        return;
    }
    g_sceneOriginal = reinterpret_cast<SceneSlot>(current);
    auto tap = reinterpret_cast<std::uintptr_t>(&sceneSlotTap);
    if (!mem::write(slot, &tap, sizeof(tap))) {
        log::warnf(kTag, "cannot write the scene vtable slot");
        return;
    }
    log::infof(kTag, "scene slot 20 tapped: 0x", std::hex, current, std::dec, " -> our detour");
}

void OreUiRemover::startHeapWatch() {
    static bool started = false;
    if (started) {
        return;
    }
    started = true;
    std::thread([] {
        // Two passes with a pause between them, so a screen opened early is not
        // missed. Read-only: every chunk is bounds-checked against the maps
        // snapshot taken when the watch started.
        for (int round = 0; round < 10; ++round) {
            OreUiRemover::instance().sampleHeap();
            std::this_thread::sleep_for(std::chrono::seconds(2));
        }
        if (OreUiRemover::instance().detourCalls() == 0) {
            log::warnf(kTag, "the hooked function has not run in 20 s: it is not the config builder");
        } else {
            log::infof(kTag, "config builder ran ", OreUiRemover::instance().detourCalls(),
                       " times");
        }
    }).detach();
}

void OreUiRemover::sampleHeap() {
    auto& engine = game::Engine::instance();
    if (!engine.attached() || g_watch.passes >= 2) {
        return;
    }
    if (!g_watch.ready) {
        for (const auto& entry : mem::maps()) {
            if (entry.readable && entry.writable && entry.path.empty() &&
                entry.end - entry.start <= (256U << 20)) {
                g_watch.regions.push_back(entry);
            }
        }
        g_watch.ready = true;
        log::infof(kTag, "watching ", g_watch.regions.size(),
                   " heap regions for live screen controllers");
    }
    const auto target = engine.build().base + 0x139b2ec0;  // MinecraftScreenController
    std::size_t budget = 24U << 20;
    std::vector<std::uintptr_t> words(4096);
    while (budget > 0 && g_watch.passes < 2) {
        if (g_watch.index >= g_watch.regions.size()) {
            g_watch.index = 0;
            g_watch.cursor = 0;
            ++g_watch.passes;
            continue;
        }
        const auto& region = g_watch.regions[g_watch.index];
        const auto at = g_watch.cursor == 0 ? region.start : g_watch.cursor;
        if (at >= region.end) {
            ++g_watch.index;
            g_watch.cursor = 0;
            continue;
        }
        const std::size_t bytes = std::min<std::size_t>(
            {budget, words.size() * sizeof(std::uintptr_t),
             static_cast<std::size_t>(region.end - at)});
        if (!mem::read(at, words.data(), bytes)) {
            ++g_watch.index;
            g_watch.cursor = 0;
            continue;
        }
        for (std::size_t i = 0; i < bytes / sizeof(std::uintptr_t); ++i) {
            if (words[i] != target) {
                continue;
            }
            const auto object = at + i * sizeof(std::uintptr_t);
            const std::string name = typeNameAt(object);
            if (name.empty() || !g_watch.seen.insert(name).second) {
                continue;
            }
            log::infof(kTag, "live screen controller: ", name, " at ", strings::hex(object));
        }
        budget -= bytes;
        g_watch.cursor = at + bytes;
    }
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
        bool known = false;
        for (std::size_t i = 0; i < requests.count; ++i) {
            if (entry.first == requests.keys[i].data()) {
                index = i;
                known = true;
                break;
            }
        }
        if (!known && requests.count < requests.keys.size()) {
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
