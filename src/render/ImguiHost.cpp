#include "render/ImguiHost.h"

#include <algorithm>
#include <cstdio>

#include "core/Log.h"
#include "imgui.h"
#include "imgui_impl_opengl3.h"

namespace caramel::render {
namespace {

constexpr std::string_view kTag = "render";

ImFont* loadFont(const std::string& path, float size, ImFont* fallback) {
    if (path.empty()) {
        return fallback;
    }
    ImGuiIO& io = ImGui::GetIO();
    ImFont* font = io.Fonts->AddFontFromFileTTF(path.c_str(), size);
    if (font == nullptr) {
        log::warnf(kTag, "could not load font ", path);
        return fallback;
    }
    return font;
}

}  // namespace

bool ImguiHost::init(const HostConfig& config) {
    if (ready_) {
        return true;
    }
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;   // no imgui.ini next to the game's files
    io.LogFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    io.BackendPlatformName = "caramel";

    io.Fonts->AddFontDefault();
    body_ = loadFont(config.bodyFont, 18.0F, io.Fonts->Fonts[0]);
    display_ = loadFont(config.displayFont, 40.0F, body_);
    io.Fonts->Build();

    if (!ImGui_ImplOpenGL3_Init("#version 300 es")) {
        log::error(kTag, "OpenGL ES 3 backend failed to initialise");
        ImGui::DestroyContext();
        return false;
    }
    backendReady_ = true;
    ready_ = true;
    lastTime_ = 0.0;
    log::info(kTag, "ImGui ready");
    return true;
}

void ImguiHost::shutdown() {
    if (backendReady_) {
        ImGui_ImplOpenGL3_Shutdown();
        backendReady_ = false;
    }
    if (ready_) {
        ImGui::DestroyContext();
    }
    ready_ = false;
    body_ = nullptr;
    display_ = nullptr;
}

void ImguiHost::frame(float width, float height, float dt,
                      const std::function<void(ui::Canvas&)>& draw) {
    if (!ready_ || width <= 1.0F || height <= 1.0F) {
        return;
    }
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2{width, height};
    io.DeltaTime = std::clamp(dt, 1.0F / 1000.0F, 0.25F);

    ImGui::NewFrame();
    canvas_.begin(width, height, 1.0F, body_, display_);
    draw(canvas_);
    canvas_.end();
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    lastTime_ = ImGui::GetTime();
}

}  // namespace caramel::render
