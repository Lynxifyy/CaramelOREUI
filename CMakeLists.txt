cmake_minimum_required(VERSION 3.22)
project(CaramelOREUI VERSION 1.0.0 LANGUAGES C CXX)

option(CARAMEL_BUILD_TESTS "Build host unit tests" ON)
option(CARAMEL_USE_SYSTEM_DEPS "Use system Dear ImGui / nlohmann-json instead of FetchContent" OFF)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
endif()

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(CompilerWarnings)
include(EmbedAssets)

# ---------------------------------------------------------------------------
# Dependencies (pinned; FetchContent so a bare checkout builds)
# ---------------------------------------------------------------------------
if(CARAMEL_USE_SYSTEM_DEPS)
    find_package(nlohmann_json 3.11 REQUIRED)
    add_library(caramel_imgui INTERFACE)
    target_include_directories(caramel_imgui INTERFACE ${IMGUI_INCLUDE_DIR})
    target_sources(caramel_imgui INTERFACE ${IMGUI_SOURCES})
    target_compile_definitions(caramel_imgui INTERFACE IMGUI_DISABLE_OBSOLETE_FUNCTIONS)
else()
    include(FetchContent)
    set(FETCHCONTENT_QUIET OFF)
    FetchContent_Declare(nlohmann_json
        GIT_REPOSITORY https://github.com/nlohmann/json.git
        GIT_TAG v3.11.3
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(nlohmann_json)

    FetchContent_Declare(imgui
        GIT_REPOSITORY https://github.com/ocornut/imgui.git
        GIT_TAG v1.92.9b
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(imgui)

    add_library(caramel_imgui STATIC
        ${imgui_SOURCE_DIR}/imgui.cpp
        ${imgui_SOURCE_DIR}/imgui_draw.cpp
        ${imgui_SOURCE_DIR}/imgui_tables.cpp
        ${imgui_SOURCE_DIR}/imgui_widgets.cpp
        ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp)
    target_include_directories(caramel_imgui PUBLIC
        ${imgui_SOURCE_DIR}
        ${imgui_SOURCE_DIR}/backends)
    target_compile_definitions(caramel_imgui PUBLIC
        IMGUI_DISABLE_OBSOLETE_FUNCTIONS
        IMGUI_IMPL_OPENGL_ES3)
endif()

# ---------------------------------------------------------------------------
# CaramelOREUI core (pure logic, no Android or ImGui dependency)
# ---------------------------------------------------------------------------
add_library(caramel_core STATIC
    src/core/Log.cpp
    src/core/Config.cpp
    src/core/Pattern.cpp
    src/core/Elf.cpp
    src/core/Memory.cpp
    src/core/Hook.cpp
    src/core/Rtti.cpp
    src/core/Strings.cpp
    src/game/Offsets.cpp
    src/game/Engine.cpp
    src/game/GameCommands.cpp
    src/oreui/ScreenGate.cpp
    src/ui/Anim.cpp
    src/ui/Layout.cpp
    src/ui/FrameGovernor.cpp
    src/ui/Theme.cpp)
target_include_directories(caramel_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(caramel_core PUBLIC nlohmann_json::nlohmann_json)
target_compile_definitions(caramel_core PUBLIC
    CARAMEL_VERSION="${PROJECT_VERSION}")
caramel_set_warnings(caramel_core)

# ---------------------------------------------------------------------------
# Shared object: libcarameloreui.so
# ---------------------------------------------------------------------------
add_library(carameloreui SHARED
    src/mod/Entry.cpp
    src/mod/CaramelMod.cpp
    src/oreui/OreUiRemover.cpp
    src/game/ClientInstance.cpp
    src/render/EglHook.cpp
    src/render/Gl.cpp
    src/render/ImGuiBackend.cpp
    src/render/Overlay.cpp
    src/platform/Android.cpp
    src/platform/Assets.cpp
    src/ui/Fonts.cpp
    src/ui/Canvas.cpp
    src/ui/Icons.cpp
    src/ui/Widgets.cpp
    src/ui/Router.cpp
    src/ui/screens/Screens.cpp)
target_link_libraries(carameloreui PRIVATE caramel_core caramel_imgui)
target_include_directories(carameloreui PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_definitions(carameloreui PRIVATE
    CARAMEL_VERSION="${PROJECT_VERSION}")
caramel_embed_assets(carameloreui
    ${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/Inter-SemiBold.otf
    ${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/Inter-Medium.otf
    ${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/Poppins-SemiBold.ttf)
if(ANDROID)
    target_link_libraries(carameloreui PRIVATE android log)
    set_target_properties(carameloreui PROPERTIES
        OUTPUT_NAME "carameloreui"
        ANDROID_ARM_MODE arm)
else()
    # Desktop build is a smoke target: it links the pure core and the ImGui
    # backend against GL stubs, so CI can catch compile regressions cheaply.
    target_compile_definitions(carameloreui PRIVATE CARAMEL_DESKTOP_SMOKE=1)
endif()
caramel_set_warnings(carameloreui)

# ---------------------------------------------------------------------------
# Host tests
# ---------------------------------------------------------------------------
if(CARAMEL_BUILD_TESTS)
    enable_testing()
    add_executable(caramel_tests
        tests/main.cpp
        tests/test_pattern.cpp
        tests/test_elf.cpp
        tests/test_config.cpp
        tests/test_offsets.cpp
        tests/test_anim.cpp
        tests/test_layout.cpp
        tests/test_theme.cpp
        tests/test_frame_governor.cpp
        tests/test_screen_gate.cpp
        tests/test_strings.cpp)
    target_link_libraries(caramel_tests PRIVATE caramel_core)
    target_include_directories(caramel_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    add_test(NAME caramel_tests COMMAND caramel_tests)
endif()
