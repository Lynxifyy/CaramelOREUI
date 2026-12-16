#include "oreui/OreUiLocator.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <unordered_map>
#include <unordered_set>

namespace caramel::oreui {
namespace {

constexpr std::string_view kKeyPrefix = "OreUI::EntryPoints::";
constexpr std::string_view kFallbackPrefix = "OreUI::";
constexpr std::size_t kChunk = 1U << 20;
constexpr std::size_t kMaxStringLength = 96;
constexpr std::size_t kMaxBacktrack = 0x4000;  // 16 KiB is far more than any frame setup
constexpr std::size_t kMaxHits = 8;

// AArch64 helpers. Everything here reads little-endian instructions.
constexpr std::uint32_t kStpFpLr = 0xA9807BFDu;  // stp x29, x30, [sp, #-N]!
constexpr std::uint32_t kSubSp = 0xD10003FFu;    // sub sp, sp, #N
constexpr std::uint32_t kRet = 0xD65F03C0u;
constexpr std::uint32_t kNop = 0xD503201Fu;

bool isFramePush(std::uint32_t word) { return (word & 0xFFC07FFFu) == kStpFpLr; }
bool isStackAllocation(std::uint32_t word) { return (word & 0xFFC003FFu) == kSubSp; }

/// A function start is a frame push or a stack allocation whose predecessor ends
/// the previous function. Without the predecessor check every `sub sp` inside a
/// body would look like an entry point.
bool isTerminator(std::uint32_t word) {
    if (word == kRet || word == kNop || word == 0) {
        return true;
    }
    if ((word & 0xFC000000u) == 0x14000000u) {  // b
        return true;
    }
    return (word & 0xFFFFFC1Fu) == 0xD61F0000u;  // br
}

std::uint32_t loadWord(const image::Reader& reader, std::uintptr_t address, bool* ok) {
    std::uint32_t word = 0;
    *ok = reader.read(address, &word, sizeof(word));
    return word;
}

/// ADRP Xd, page — the page address, before the ADD supplies the offset.
bool adrpTarget(std::uint32_t word, std::uintptr_t pc, std::uintptr_t* target) {
    if ((word & 0x9F000000u) != 0x90000000u) {
        return false;
    }
    std::int64_t immediate = ((word >> 5) & 0x7FFFFu) << 2 | ((word >> 29) & 0x3u);
    if (immediate & (1 << 20)) {
        immediate -= 1 << 21;
    }
    *target = (pc & ~static_cast<std::uintptr_t>(0xFFF)) +
              (static_cast<std::uintptr_t>(immediate) << 12);
    return true;
}

/// ADD Xd, Xn, #imm — the half that turns a page into a string address.
bool addImmediate(std::uint32_t word, unsigned sourceRegister, std::uintptr_t page,
                  std::uintptr_t* target) {
    // 0xFFC00000 keeps sf/op/S/100010/sh, so the LSL#12 form is a separate match.
    const bool shifted = (word & 0xFFC00000u) == 0x91400000u;
    if (!shifted && (word & 0xFFC00000u) != 0x91000000u) {
        return false;
    }
    if (((word >> 5) & 0x1Fu) != sourceRegister) {
        return false;
    }
    const auto immediate = static_cast<std::uintptr_t>((word >> 10) & 0xFFFu);
    *target = page + (shifted ? immediate << 12 : immediate);
    return true;
}

/// A screen name is words: letters, digits, spaces and the separators a key
/// uses. Anything else is binary that happens to be printable.
bool looksLikeName(std::string_view text) {
    std::size_t letters = 0;
    for (const char c : text) {
        const auto byte = static_cast<unsigned char>(c);
        const bool alnum = (byte >= 'a' && byte <= 'z') || (byte >= 'A' && byte <= 'Z') ||
                           (byte >= '0' && byte <= '9');
        if (alnum) {
            ++letters;
            continue;
        }
        if (byte != ' ' && byte != '_' && byte != '-' && byte != '.' && byte != ':') {
            return false;
        }
    }
    // A run of lowercase letters is what separates a name from the printable
    // bytes of an address; pointer tables produced things like "X.YDu".
    std::size_t run = 0;
    std::size_t longest = 0;
    for (const char c : text) {
        if (c >= 'a' && c <= 'z') {
            longest = std::max(longest, ++run);
        } else {
            run = 0;
        }
    }
    return letters >= 3 && longest >= 3;
}

bool isPrintable(const std::string& text) {
    for (const char c : text) {
        const auto byte = static_cast<unsigned char>(c);
        if (byte < 0x20 || byte > 0x7E) {
            return false;
        }
    }
    return true;
}

/// Reads the C string at @p address, or returns an empty string when it does not
/// terminate within the limit or holds anything but printable ASCII.
std::string readCString(const image::Reader& reader, std::uintptr_t address) {
    std::array<char, kMaxStringLength> buffer{};
    if (!reader.read(address, buffer.data(), buffer.size())) {
        return {};
    }
    const auto* end = static_cast<const char*>(std::memchr(buffer.data(), '\0', buffer.size()));
    if (end == nullptr) {
        return {};
    }
    std::string text(buffer.data(), static_cast<std::size_t>(end - buffer.data()));
    if (text.empty() || !isPrintable(text)) {
        return {};
    }
    return text;
}

/// Every `OreUI::EntryPoints::…` literal in the image, by address. If a build
/// keys its screen map on something else, the shorter prefix is tried as well.
std::unordered_map<std::uintptr_t, std::string> collectKeys(
    const image::Reader& reader, const std::vector<image::Range>& ranges, std::string_view prefix) {
    std::unordered_map<std::uintptr_t, std::string> keys;
    std::vector<std::uint8_t> buffer(kChunk + prefix.size());
    for (const auto& range : ranges) {
        if (range.executable) {
            continue;
        }
        std::size_t cursor = 0;
        while (cursor < range.size) {
            const std::size_t length = std::min(buffer.size(), range.size - cursor);
            if (!reader.read(range.start + cursor, buffer.data(), length)) {
                break;
            }
            const std::uint8_t* base = buffer.data();
            const std::size_t limit = length >= prefix.size() ? length - prefix.size() : 0;
            for (std::size_t offset = 0; offset <= limit; ++offset) {
                if (std::memcmp(base + offset, prefix.data(), prefix.size()) != 0) {
                    continue;
                }
                const std::uintptr_t address = range.start + cursor + offset;
                if (keys.find(address) != keys.end()) {
                    continue;
                }
                std::string text = readCString(reader, address);
                if (text.empty()) {
                    continue;
                }
                keys.emplace(address, std::move(text));
            }
            if (length <= prefix.size()) {
                break;
            }
            cursor += length - prefix.size() + 1;
        }
    }
    return keys;
}

/// Function entry points in the executable ranges, ascending.
std::vector<std::uintptr_t> functionStarts(const image::Reader& reader,
                                          const std::vector<image::Range>& ranges) {
    std::vector<std::uintptr_t> starts;
    std::vector<std::uint8_t> buffer(kChunk);
    for (const auto& range : ranges) {
        if (!range.executable) {
            continue;
        }
        std::size_t cursor = 0;
        while (cursor < range.size) {
            const std::size_t length = std::min(buffer.size(), range.size - cursor);
            if (!reader.read(range.start + cursor, buffer.data(), length)) {
                break;
            }
            const std::size_t words = length / sizeof(std::uint32_t);
            for (std::size_t index = 0; index < words; ++index) {
                const std::uintptr_t address =
                    range.start + cursor + index * sizeof(std::uint32_t);
                std::uint32_t word = 0;
                std::memcpy(&word, buffer.data() + index * sizeof(std::uint32_t), sizeof(word));
                if (!isFramePush(word) && !isStackAllocation(word)) {
                    continue;
                }
                if (address == range.start) {
                    starts.push_back(address);
                    continue;
                }
                bool ok = false;
                const std::uint32_t previous = loadWord(reader, address - 4, &ok);
                if (ok && isTerminator(previous)) {
                    starts.push_back(address);
                }
            }
            if (length < buffer.size()) {
                break;
            }
            cursor += length - sizeof(std::uint32_t);
        }
    }
    std::sort(starts.begin(), starts.end());
    starts.erase(std::unique(starts.begin(), starts.end()), starts.end());
    return starts;
}

/// Every ADRP+ADD pair that computes the address of one of @p keys.
std::vector<std::pair<std::uintptr_t, std::uintptr_t>> scanReferences(
    const image::Reader& reader, const std::vector<image::Range>& ranges,
    const std::unordered_map<std::uintptr_t, std::string>& keys) {
    std::vector<std::pair<std::uintptr_t, std::uintptr_t>> references;
    std::vector<std::uint8_t> buffer(kChunk);
    for (const auto& range : ranges) {
        if (!range.executable) {
            continue;
        }
        std::size_t cursor = 0;
        while (cursor + 8 <= range.size) {
            const std::size_t length = std::min(buffer.size(), range.size - cursor);
            if (!reader.read(range.start + cursor, buffer.data(), length)) {
                break;
            }
            const std::size_t words = length / sizeof(std::uint32_t);
            for (std::size_t index = 0; index + 1 < words; ++index) {
                const std::uintptr_t pc = range.start + cursor + index * sizeof(std::uint32_t);
                std::uint32_t first = 0;
                std::uint32_t second = 0;
                std::memcpy(&first, buffer.data() + index * sizeof(std::uint32_t), sizeof(first));
                std::memcpy(&second, buffer.data() + (index + 1) * sizeof(std::uint32_t),
                            sizeof(second));
                std::uintptr_t page = 0;
                if (!adrpTarget(first, pc, &page)) {
                    continue;
                }
                std::uintptr_t target = 0;
                if (!addImmediate(second, first & 0x1Fu, page, &target)) {
                    continue;
                }
                if (keys.find(target) == keys.end()) {
                    continue;
                }
                references.emplace_back(pc, target);
            }
            if (length < buffer.size()) {
                break;
            }
            cursor += length - sizeof(std::uint32_t) * 2;
        }
    }
    return references;
}

/// Every printable literal of 4..64 bytes in the read-only ranges, by address.
/// Paths and format strings are skipped: a screen name is neither.
std::unordered_map<std::uintptr_t, std::string> collectLiterals(
    const image::Reader& reader, const std::vector<image::Range>& ranges, std::size_t limit) {
    std::unordered_map<std::uintptr_t, std::string> literals;
    std::vector<std::uint8_t> buffer(kChunk + 64);
    for (const auto& range : ranges) {
        if (range.executable || range.writable) {
            continue;
        }
        std::size_t cursor = 0;
        while (cursor < range.size && literals.size() < limit) {
            const std::size_t length = std::min(buffer.size(), range.size - cursor);
            if (!reader.read(range.start + cursor, buffer.data(), length)) {
                break;
            }
            std::size_t index = 0;
            while (index < length) {
                const auto byte = buffer[index];
                if (byte < 0x20 || byte > 0x7E) {
                    ++index;
                    continue;
                }
                std::size_t run = index;
                while (run < length && buffer[run] >= 0x20 && buffer[run] <= 0x7E) {
                    ++run;
                }
                const std::size_t size = run - index;
                const bool terminated = run < length && buffer[run] == 0;
                if (terminated && size >= 4 && size <= 64 && buffer[index] != '/' &&
                    literals.size() < limit) {
                    const std::string_view view(reinterpret_cast<const char*>(buffer.data() + index),
                                                size);
                    if (looksLikeName(view)) {
                        literals.emplace(range.start + cursor + index, std::string(view));
                    }
                }
                index = run + 1;
            }
            if (length < buffer.size()) {
                break;
            }
            cursor += length - 64;
        }
    }
    return literals;
}

}  // namespace

std::vector<VtableHit> rankByVtableFanout(
    const image::Reader& reader, const std::vector<image::Range>& ranges,
    const std::unordered_map<std::uintptr_t, std::string>& targets, std::size_t limit) {
    if (targets.empty()) {
        return {};
    }
    const auto references = scanReferences(reader, ranges, targets);
    if (references.empty()) {
        return {};
    }
    const auto starts = functionStarts(reader, ranges);

    struct Bucket {
        std::unordered_set<std::uintptr_t> targets;
        std::vector<std::string> samples;
    };
    std::unordered_map<std::uintptr_t, Bucket> buckets;
    for (const auto& [pc, target] : references) {
        const auto it = std::upper_bound(starts.begin(), starts.end(), pc);
        if (it == starts.begin()) {
            continue;
        }
        auto& bucket = buckets[*(it - 1)];
        if (bucket.targets.insert(target).second && bucket.samples.size() < 8) {
            bucket.samples.push_back(targets.at(target));
        }
    }

    std::vector<VtableHit> ranked;
    ranked.reserve(buckets.size());
    for (auto& [start, bucket] : buckets) {
        VtableHit hit;
        hit.start = start;
        hit.matches = bucket.targets.size();
        for (const auto& name : bucket.samples) {
            if (!hit.sample.empty()) {
                hit.sample += ", ";
            }
            hit.sample += name;
        }
        ranked.push_back(std::move(hit));
    }
    std::sort(ranked.begin(), ranked.end(),
              [](const VtableHit& a, const VtableHit& b) { return a.matches > b.matches; });
    if (ranked.size() > limit) {
        ranked.resize(limit);
    }
    return ranked;
}

std::vector<std::string> findStringsContaining(const image::Reader& reader,
                                               const std::vector<image::Range>& ranges,
                                               std::string_view needle, std::size_t limit) {
    std::vector<std::string> found;
    std::unordered_set<std::string> seen;
    std::vector<std::uint8_t> buffer(kChunk + 128);
    const auto lower = [](char c) {
        return static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    };
    for (const auto& range : ranges) {
        if (range.executable || range.writable || found.size() >= limit) {
            continue;
        }
        std::size_t cursor = 0;
        while (cursor < range.size && found.size() < limit) {
            const std::size_t length = std::min(buffer.size(), range.size - cursor);
            if (!reader.read(range.start + cursor, buffer.data(), length)) {
                break;
            }
            for (std::size_t index = 0; index + needle.size() < length; ++index) {
                bool hit = true;
                for (std::size_t i = 0; i < needle.size(); ++i) {
                    if (lower(static_cast<char>(buffer[index + i])) != lower(needle[i])) {
                        hit = false;
                        break;
                    }
                }
                if (!hit) {
                    continue;
                }
                // Widen to the enclosing printable run.
                std::size_t begin = index;
                while (begin > 0 && buffer[begin - 1] >= 0x20 && buffer[begin - 1] <= 0x7E) {
                    --begin;
                }
                std::size_t end = index + needle.size();
                while (end < length && buffer[end] >= 0x20 && buffer[end] <= 0x7E) {
                    ++end;
                }
                if (end - begin < 4 || end - begin > 64) {
                    continue;
                }
                std::string text(reinterpret_cast<const char*>(buffer.data() + begin),
                                 end - begin);
                if (seen.insert(text).second && found.size() < limit) {
                    found.push_back(std::move(text));
                }
            }
            if (length < buffer.size()) {
                break;
            }
            cursor += length - 128;
        }
    }
    return found;
}

std::vector<FunctionHit> rankByStringFanout(const image::Reader& reader,
                                            const std::vector<image::Range>& ranges,
                                            std::size_t limit) {
    const auto literals = collectLiterals(reader, ranges, 400000);
    if (literals.empty()) {
        return {};
    }
    const auto references = scanReferences(reader, ranges, literals);
    if (references.empty()) {
        return {};
    }
    const auto starts = functionStarts(reader, ranges);

    struct Bucket {
        std::unordered_set<std::string> literals;
        std::vector<std::string> samples;
    };
    std::unordered_map<std::uintptr_t, Bucket> buckets;
    for (const auto& [pc, target] : references) {
        const auto it = std::upper_bound(starts.begin(), starts.end(), pc);
        if (it == starts.begin()) {
            continue;
        }
        const std::uintptr_t start = *(it - 1);
        const auto found = literals.find(target);
        if (found == literals.end()) {
            continue;
        }
        auto& bucket = buckets[start];
        if (bucket.literals.insert(found->second).second && bucket.samples.size() < 8) {
            bucket.samples.push_back(found->second);
        }
    }

    std::vector<FunctionHit> ranked;
    ranked.reserve(buckets.size());
    for (auto& [start, bucket] : buckets) {
        FunctionHit hit;
        hit.start = start;
        hit.keys = bucket.literals.size();
        std::string sample;
        for (const auto& text : bucket.samples) {
            if (!sample.empty()) {
                sample += ", ";
            }
            sample += text;
        }
        hit.sample = std::move(sample);
        ranked.push_back(std::move(hit));
    }
    std::sort(ranked.begin(), ranked.end(), [](const FunctionHit& a, const FunctionHit& b) {
        return a.keys > b.keys;
    });
    if (ranked.size() > limit) {
        ranked.resize(limit);
    }
    return ranked;
}

std::uintptr_t enclosingFunction(const image::Reader& reader,
                                 const std::vector<image::Range>& ranges,
                                 std::uintptr_t address) {
    const std::vector<std::uintptr_t> starts = functionStarts(reader, ranges);
    if (starts.empty()) {
        return 0;
    }
    const auto it = std::upper_bound(starts.begin(), starts.end(), address);
    if (it == starts.begin()) {
        return 0;
    }
    const std::uintptr_t start = *(it - 1);
    if (address - start > kMaxBacktrack) {
        return 0;
    }
    return start;
}

Discovery discoverOreUiInit(const image::Reader& reader, const std::vector<image::Range>& ranges) {
    Discovery discovery;

    // The long prefix is what a screen map is keyed on. A build that keys it on
    // something else still names its screens in the same namespace, so the short
    // prefix is tried when the long one produces no reference at all.
    std::unordered_map<std::uintptr_t, std::string> keys;
    std::vector<std::pair<std::uintptr_t, std::uintptr_t>> references;
    for (const std::string_view prefix : {kKeyPrefix, kFallbackPrefix}) {
        keys = collectKeys(reader, ranges, prefix);
        discovery.strings = keys.size();
        if (keys.empty()) {
            continue;
        }
        references = scanReferences(reader, ranges, keys);
        if (!references.empty()) {
            break;
        }
    }
    if (keys.empty()) {
        discovery.reason = "no OreUI screen names in the image";
        discovery.mentions = findStringsContaining(reader, ranges, "oreui", 12);
        discovery.fanout = rankByStringFanout(reader, ranges, 5);
        return discovery;
    }
    discovery.references = references.size();
    if (references.empty()) {
        discovery.reason = "no code references those names";
        return discovery;
    }

    const std::vector<std::uintptr_t> starts = functionStarts(reader, ranges);
    if (starts.empty()) {
        discovery.reason = "no function prologues recognised";
        return discovery;
    }

    struct Bucket {
        std::unordered_set<std::uintptr_t> keys;
        std::string sample;
    };
    std::unordered_map<std::uintptr_t, Bucket> buckets;
    for (const auto& [pc, target] : references) {
        const auto it = std::upper_bound(starts.begin(), starts.end(), pc);
        if (it == starts.begin()) {
            continue;
        }
        const std::uintptr_t start = *(it - 1);
        if (pc - start > kMaxBacktrack) {
            continue;
        }
        auto& bucket = buckets[start];
        if (bucket.keys.insert(target).second && bucket.sample.empty()) {
            bucket.sample = keys[target];
        }
    }
    discovery.functions = buckets.size();
    if (buckets.empty()) {
        discovery.reason = "references are not inside a recognised function";
        return discovery;
    }

    for (const auto& [start, bucket] : buckets) {
        const auto it = std::upper_bound(starts.begin(), starts.end(), start);
        const std::uintptr_t end = it != starts.end() ? *it : start + kMaxBacktrack;
        discovery.hits.push_back(FunctionHit{start, end, bucket.keys.size(), bucket.sample});
    }
    std::sort(discovery.hits.begin(), discovery.hits.end(),
              [](const FunctionHit& left, const FunctionHit& right) {
                  if (left.keys != right.keys) {
                      return left.keys > right.keys;
                  }
                  return left.start < right.start;
              });
    if (discovery.hits.size() > kMaxHits) {
        discovery.hits.resize(kMaxHits);
    }
    if (discovery.hits.empty()) {
        discovery.reason = "no function references an OreUI screen name";
    }
    return discovery;
}

}  // namespace caramel::oreui
