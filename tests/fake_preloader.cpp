// A stand-in for the client's preloader, used only by test_loader_api.
//
// It exports the four pl:: entry points under the exact names the mod dlsyms and
// keeps what it was handed, so the test can prove a resolved pointer really
// reaches a loader and that the callback it carries calls back into the mod.
#include <functional>

#include <pl/Input.hpp>
#include <pl/Render.hpp>

#include "LoaderSymbols.generated.hpp"

namespace {

std::function<void(const pl::render::RenderContext&)> g_render;
int g_renderCalls = 0;
bool g_touch = false;
bool g_key = false;
bool g_text = false;

}  // namespace

extern "C" bool caramelFakeRegisterRender(pl::render::RenderCallback callback)
    asm(CARAMEL_SYM_REGISTER_RENDER_CALLBACK);
extern "C" void caramelFakeRegisterTouch(pl::input::TouchCallback callback)
    asm(CARAMEL_SYM_REGISTER_TOUCH_CALLBACK);
extern "C" void caramelFakeRegisterKey(pl::input::KeyCallback callback)
    asm(CARAMEL_SYM_REGISTER_KEY_CALLBACK);
extern "C" void caramelFakeRegisterText(pl::input::TextInputCallback callback)
    asm(CARAMEL_SYM_REGISTER_TEXT_INPUT_CALLBACK);

extern "C" bool caramelFakeRegisterRender(pl::render::RenderCallback callback) {
    g_render = std::move(callback);
    return static_cast<bool>(g_render);
}

extern "C" void caramelFakeRegisterTouch(pl::input::TouchCallback callback) {
    g_touch = static_cast<bool>(callback);
}

extern "C" void caramelFakeRegisterKey(pl::input::KeyCallback callback) {
    g_key = static_cast<bool>(callback);
}

extern "C" void caramelFakeRegisterText(pl::input::TextInputCallback callback) {
    g_text = static_cast<bool>(callback);
}

extern "C" void caramelFakeRenderFrame() {
    ++g_renderCalls;
    if (g_render) {
        pl::render::RenderContext frame;
        frame.viewportWidth = 1280;
        frame.viewportHeight = 720;
        g_render(frame);
    }
}

extern "C" int caramelFakeRenderCalls() { return g_renderCalls; }
extern "C" int caramelFakeInputRegistered() {
    return static_cast<int>(g_touch) + static_cast<int>(g_key) + static_cast<int>(g_text);
}
