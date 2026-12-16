#pragma once

#include <string>

namespace caramel::platform {

/// Android-side actions the UI needs but cannot express as pure drawing.
struct AndroidActions {
    /// Sends a BACK key to the current activity so the game closes whatever
    /// screen it has open. Used by "Resume" on the pause screen.
    static bool sendBackKey();
    /// Absolute path of the app's private files directory, or empty.
    static std::string filesDirectory();
    /// True when the JNI bridge is usable.
    static bool available();
};

}  // namespace caramel::platform
