#pragma once

#include "core/PreloaderPath.h"
#include <pl/Input.hpp>
#include <pl/Render.hpp>

namespace caramel::loader {

/// The preloader entry points CaramelOREUI calls, resolved at runtime.
///
/// The client loads its preloader with System.loadLibrary, which is RTLD_LOCAL,
/// and it dlopens mods RTLD_LOCAL too. A mod's undefined pl:: symbol is therefore
/// looked up in the global scope and the mod's own dependencies — neither holds
/// the preloader — so the whole dlopen fails with "cannot locate symbol" before
/// any mod code runs. Every entry point is a pointer found with dlsym on the
/// already-mapped preloader instead, which is why the mod exports no undefined
/// pl:: symbol at all.
struct Api {
    bool (*registerRenderCallback)(pl::render::RenderCallback) = nullptr;
    void (*registerTouchCallback)(pl::input::TouchCallback) = nullptr;
    void (*registerKeyCallback)(pl::input::KeyCallback) = nullptr;
    void (*registerTextInputCallback)(pl::input::TextInputCallback) = nullptr;

    /// Where the pointers came from, for the log: "librustyloader.so" and so on.
    const char* source = nullptr;
    /// The first entry point the preloader did not export, or nullptr when all of them resolved.
    const char* missing = nullptr;

    [[nodiscard]] bool usable() const noexcept { return registerRenderCallback != nullptr; }
};

/// Resolves the preloader's entry points once, on first use.
const Api& api();

} // namespace caramel::loader
