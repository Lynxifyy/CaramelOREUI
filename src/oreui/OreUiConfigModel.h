#pragma once

#include <array>
#include <cstddef>
#include <functional>
#include <string>
#include <unordered_map>

/// The one piece of Minecraft's C++ ABI CaramelOREUI has to describe exactly.
///
/// OreUI keeps a `std::unordered_map<std::string, OreUIConfig>` of per-screen
/// switches. Each switch is two `std::function<bool()>` predicates; returning
/// false makes the engine fall back to the classic (non-OreUI) implementation of
/// that screen. Replacing the predicates is the only supported way to disable
/// OreUI without patching game code, and it is what ForceCloseOreUI does too.
///
/// The layout is libc++ specific (both the game and this mod are built with the
/// NDK's libc++). The static_asserts turn a future ABI change into a compile
/// error instead of heap corruption at runtime. Host tests build the same types
/// with libstdc++, where only the field order matters, so the asserts are
/// limited to libc++.
namespace caramel::oreui::abi {

using Gate = std::function<bool()>;

constexpr std::size_t kConfigHeaderSize = 0x10;

struct Config {
    std::array<std::byte, kConfigHeaderSize> header{};
    Gate gateA;  ///< 0x10 on libc++
    Gate gateB;  ///< 0x40 on libc++
};

struct OreUi {
    std::unordered_map<std::string, Config> configs;
};

#if defined(_LIBCPP_VERSION)
static_assert(sizeof(Gate) == 0x30, "libc++ std::function<bool()> must stay 48 bytes");
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Winvalid-offsetof"
#endif
static_assert(offsetof(Config, gateA) == 0x10);
static_assert(offsetof(Config, gateB) == 0x40);
static_assert(sizeof(Config) == 0x70);
#if defined(__clang__)
#pragma clang diagnostic pop
#endif
#endif

}  // namespace caramel::oreui::abi
