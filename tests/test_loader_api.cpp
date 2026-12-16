#include <dlfcn.h>

#include "harness.h"
#include "mod/LoaderApi.h"

namespace {

void* loadFakePreloader() {
    // RTLD_LOCAL is what the client uses for its own preloader and for mods, so
    // the test proves the mod finds a preloader that is not in the global scope.
    return dlopen(CARAMEL_FAKE_PRELOADER, RTLD_NOW | RTLD_LOCAL);
}

}  // namespace

TEST(LoaderApiFindsALocalPreloader) {
    void* handle = loadFakePreloader();
    CHECK(handle != nullptr);
    if (handle == nullptr) {
        return;
    }
    const caramel::loader::Api& api = caramel::loader::api();
    CHECK(api.usable());
    CHECK(api.missing == nullptr);
    CHECK(api.source != nullptr);
    CHECK(api.registerTouchCallback != nullptr);
    CHECK(api.registerKeyCallback != nullptr);
    CHECK(api.registerTextInputCallback != nullptr);
}

TEST(LoaderApiCallbacksReachThePreloader) {
    void* handle = loadFakePreloader();
    CHECK(handle != nullptr);
    if (handle == nullptr) {
        return;
    }
    const caramel::loader::Api& api = caramel::loader::api();
    CHECK(api.usable());
    if (!api.usable()) {
        return;
    }

    bool drew = false;
    CHECK(api.registerRenderCallback(
        [&drew](const pl::render::RenderContext& frame) { drew = frame.viewportWidth == 1280; }));
    api.registerTouchCallback([](const pl::input::TouchEvent&) { return false; });
    api.registerKeyCallback([](const pl::input::KeyEvent&) { return false; });
    api.registerTextInputCallback([](const pl::input::TextInputEvent&) { return false; });

    auto renderFrame = reinterpret_cast<void (*)()>(dlsym(handle, "caramelFakeRenderFrame"));
    auto renderCalls = reinterpret_cast<int (*)()>(dlsym(handle, "caramelFakeRenderCalls"));
    auto inputs = reinterpret_cast<int (*)()>(dlsym(handle, "caramelFakeInputRegistered"));
    CHECK(renderFrame != nullptr);
    CHECK(renderCalls != nullptr);
    CHECK(inputs != nullptr);
    if (renderFrame == nullptr || renderCalls == nullptr || inputs == nullptr) {
        return;
    }

    renderFrame();
    CHECK_EQ(renderCalls(), 1);
    CHECK(drew);
    CHECK_EQ(inputs(), 3);
}
