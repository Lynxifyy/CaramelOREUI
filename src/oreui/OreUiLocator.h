#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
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
};

/// Finds the OreUI screen-map builder without a byte pattern from any one build:
/// it follows the screen-name literals the function registers. Mangled names,
/// prologues and offsets all change between releases; those strings do not.
Discovery discoverOreUiInit(const image::Reader& reader, const std::vector<image::Range>& ranges);

/// Address of the function containing @p address, or 0 when the image has no
/// recognisable prologue before it. Exposed so the walk can be tested directly.
std::uintptr_t enclosingFunction(const image::Reader& reader,
                                 const std::vector<image::Range>& ranges,
                                 std::uintptr_t address);

}  // namespace caramel::oreui
