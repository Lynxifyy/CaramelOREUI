#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/Image.h"

namespace caramel::oreui {

/// A function that references OreUI's screen-name literals. The one that fills
/// the screen map references dozens of them; a lookup helper references none,
/// because it receives the name as an argument.
struct FunctionHit {
    std::uintptr_t start{};
    std::uintptr_t end{};
    std::size_t keys{};   ///< distinct OreUI screen strings referenced
    std::string sample;   ///< one of them, for the log
};

struct Discovery {
    std::size_t strings{};      ///< OreUI screen strings found in the image
    std::size_t references{};   ///< ADRP+ADD sites that point at one
    std::size_t functions{};    ///< functions those sites live in
    std::vector<FunctionHit> hits;  ///< most keys first
    std::string reason;             ///< set when nothing was found
    /// When no key prefix matches, the functions that name the most distinct
    /// short literals. The screen-map builder tops this list in every build, so
    /// a release that renames its keys can still be identified from the log.
    std::vector<FunctionHit> fanout;
    /// Literals that mention OreUI in any capitalisation. A build that renamed
    /// its keys still says "oreui" somewhere, and that names the new scheme.
    std::vector<std::string> mentions;
};

/// Finds the OreUI screen-map builder without a byte pattern from any one build:
/// it follows the screen-name literals the function registers. Mangled names,
/// prologues and offsets all change between releases; those strings do not.
Discovery discoverOreUiInit(const image::Reader& reader, const std::vector<image::Range>& ranges);

/// A function that references several known OreUI vtables. The registration
/// path touches the entry-point classes; a build that renamed every string still
/// keeps those vtables, and the pinned table gives their addresses.
struct VtableHit {
    std::uintptr_t start{};
    std::size_t matches{};  ///< distinct known vtables referenced
    std::string sample;     ///< their names, for the log
};

/// Ranks functions by how many of @p targets they reference. @p targets maps a
/// vtable address to the class name the pinned table gives it.
std::vector<VtableHit> rankByVtableFanout(const image::Reader& reader,
                                          const std::vector<image::Range>& ranges,
                                          const std::unordered_map<std::uintptr_t, std::string>& targets,
                                          std::size_t limit);

/// Distinct literals that contain @p needle, compared without case. Used only to
/// explain a failed discovery in the log.
std::vector<std::string> findStringsContaining(const image::Reader& reader,
                                               const std::vector<image::Range>& ranges,
                                               std::string_view needle, std::size_t limit);

/// Ranks functions by how many distinct short literals they reference. Used only
/// to explain a failed discovery in the log.
std::vector<FunctionHit> rankByStringFanout(const image::Reader& reader,
                                            const std::vector<image::Range>& ranges,
                                            std::size_t limit);

/// Address of the function containing @p address, or 0 when the image has no
/// recognisable prologue before it. Exposed so the walk can be tested directly.
std::uintptr_t enclosingFunction(const image::Reader& reader,
                                 const std::vector<image::Range>& ranges,
                                 std::uintptr_t address);

}  // namespace caramel::oreui
