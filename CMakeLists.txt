cmake_minimum_required(VERSION 3.22)

# The client APK ships libc++_shared.so and the mod is loaded into that process:
# std::string/std::function cross the boundary, so both sides must use one libc++.
set(ANDROID_STL c++_shared CACHE STRING "Android STL" FORCE)

project(CaramelOREUI VERSION 1.1.0 LANGUAGES C CXX)

option(CARAMEL_BUILD_TESTS "Build host unit tests" ON)
option(CARAMEL_BUILD_PREVIEW "Build the SVG UI preview tool (host only)" ON)
option(CARAMEL_USE_SYSTEM_DEPS "Use system Dear ImGui / nlohmann-json instead of FetchContent" OFF)
set(CARAMEL_SWEETLOADER_DIR "" CACHE PATH
    "Path to a SweetLoader checkout; its include/ directory provides pl/*.hpp")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
# Hidden by default: a mod .so must not export ImGui or its own UI internals into
# a process that already links them. PL_EXPORT marks the one entry point.
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_C_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
endif()

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(CompilerWarnings)

# ---------------------------------------------------------------------------
# Dependencies (pinned; FetchContent so a bare checkout builds)
# ---------------------------------------------------------------------------
if(CARAMEL_USE_SYSTEM_DEPS)
    find_package(nlohmann_json 3.11 REQUIRED)
    add_library(caramel_imgui INTERFACE)
    target_include_directories(caramel_imgui INTERFACE ${IMGUI_INCLUDE_DIR})
    target_sources(caramel_imgui INTERFACE ${IMGUI_SOURCES})
else()
    include(FetchContent)
    set(FETCHCONTENT_QUIET OFF)
    FetchContent_Declare(nlohmann_json
        GIT_REPOSITORY https://github.com/nlohmann/json.git
        GIT_TAG v3.11.3
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(nlohmann_json)

    # sweetloader's headers format through fmt, so the mod needs it too. Pinned
    # to the same revision sweetloader builds against.
    FetchContent_Declare(fmt
        GIT_REPOSITORY https://github.com/fmtlib/fmt.git
        GIT_TAG 40626af88bd7df9a5fb80be7b25ac85b122d6c21)
    set(FMT_DOC OFF CACHE BOOL "Disable fmt docs" FORCE)
    set(FMT_TEST OFF CACHE BOOL "Disable fmt tests" FORCE)
    set(FMT_INSTALL OFF CACHE BOOL "Disable fmt install rules" FORCE)
    FetchContent_MakeAvailable(fmt)

    # Pinned: CaramelUI is written against this ImGui (the canvas backend uses
    # ImDrawList primitives whose signatures changed in 1.92).
    FetchContent_Declare(imgui
        GIT_REPOSITORY https://github.com/ocornut/imgui.git
        GIT_TAG v1.91.9b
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
        IMGUI_DISABLE_OBSOLETE_FUNCTIONS)
    if(ANDROID)
        target_compile_definitions(caramel_imgui PUBLIC IMGUI_IMPL_OPENGL_ES3)
    endif()
endif()

# ---------------------------------------------------------------------------
# CaramelOREUI core: UI, OreUI removal, engine and hooks.
# No Android headers and no GL, so the host tests exercise exactly this code.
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
    src/hook/Detour.cpp
    src/oreui/ScreenGate.cpp
    src/oreui/OreUiRemover.cpp
    src/platform/Android.cpp
    src/platform/Graphics.cpp
    src/platform/Jni.cpp
    src/ui/Anim.cpp
    src/ui/App.cpp
    src/ui/Canvas.cpp
    src/ui/FrameGovernor.cpp
    src/ui/Icons.cpp
    src/ui/Layout.cpp
    src/ui/Router.cpp
    src/ui/Theme.cpp
    src/ui/Widgets.cpp
    src/ui/screens/Common.cpp
    src/ui/screens/DiagnosticsScreen.cpp
    src/ui/screens/HomeScreen.cpp
    src/ui/screens/ModsScreen.cpp
    src/ui/screens/PauseScreen.cpp
    src/ui/screens/Screens.cpp
    src/ui/screens/SettingsScreen.cpp
    src/ui/screens/WorldsScreen.cpp)
target_include_directories(caramel_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(caramel_core PUBLIC nlohmann_json::nlohmann_json)
target_compile_definitions(caramel_core PUBLIC
    CARAMEL_VERSION="${PROJECT_VERSION}")
caramel_set_warnings(caramel_core)

# ---------------------------------------------------------------------------
# Render backend: Canvas -> ImDrawList, plus the ImGui/GL ES host.
# Built on every platform so a host build still compile-checks it.
# ---------------------------------------------------------------------------
add_library(caramel_render STATIC
    src/render/ImguiCanvas.cpp
    src/render/ImguiHost.cpp)
target_link_libraries(caramel_render PUBLIC caramel_core caramel_imgui)
target_include_directories(caramel_render PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/src)
caramel_set_warnings(caramel_render)

# ---------------------------------------------------------------------------
# Shared object: libcarameloreui.so
#
# A sweetloader mod. Only the mod registration symbol is exported; everything
# else is hidden, so the mod cannot collide with the loader's own ImGui copy.
# The host has no sweetloader, so the mod target exists only for Android.
# ---------------------------------------------------------------------------
if(ANDROID)
    add_library(carameloreui SHARED src/mod/Mod.cpp)
    target_link_libraries(carameloreui PRIVATE caramel_render fmt::fmt)
    target_include_directories(carameloreui PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_compile_definitions(carameloreui PRIVATE
        CARAMEL_VERSION="${PROJECT_VERSION}")
    set_target_properties(carameloreui PROPERTIES OUTPUT_NAME "carameloreui")
    if(NOT CARAMEL_SWEETLOADER_DIR OR NOT EXISTS "${CARAMEL_SWEETLOADER_DIR}/include/pl/Mod.hpp")
        message(FATAL_ERROR
            "The Android build needs sweetloader's headers.\n"
            "  git clone --depth 1 https://github.com/ChimeraAnt-DEV/SweetLoader.git sweetloader\n"
            "  cmake ... -DCARAMEL_SWEETLOADER_DIR=\$PWD/sweetloader")
    endif()
    target_include_directories(carameloreui PRIVATE "${CARAMEL_SWEETLOADER_DIR}/include")
    target_link_libraries(carameloreui PRIVATE android log jnigraphics EGL GLESv3)
    # pl::* lives in the loader executable, not in a library this mod can link
    # against: the symbols stay undefined and dlopen binds them at load time.
    target_link_options(carameloreui PRIVATE
        -Wl,--unresolved-symbols=ignore-all
        -Wl,-z,max-page-size=16384)
    set_target_properties(carameloreui PROPERTIES ANDROID_ARM_MODE arm)
    caramel_set_warnings(carameloreui)
endif()

# ---------------------------------------------------------------------------
# Host tests
# ---------------------------------------------------------------------------
if(CARAMEL_BUILD_TESTS AND NOT ANDROID)
    enable_testing()
    add_executable(caramel_tests
        tests/main.cpp
        tests/test_anim.cpp
        tests/test_config.cpp
        tests/test_elf.cpp
        tests/test_frame_governor.cpp
        tests/test_layout.cpp
        tests/test_offsets.cpp
        tests/test_pattern.cpp
        tests/test_router.cpp
        tests/test_screen_gate.cpp
        tests/test_strings.cpp
        tests/test_theme.cpp
        tests/test_widgets.cpp)
    target_link_libraries(caramel_tests PRIVATE caramel_core)
    target_include_directories(caramel_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    add_test(NAME caramel_tests COMMAND caramel_tests)
endif()

# ---------------------------------------------------------------------------
# UI preview: renders the real screens to SVG on a workstation
# ---------------------------------------------------------------------------
if(CARAMEL_BUILD_PREVIEW AND NOT ANDROID)
    add_executable(caramel_uipreview tools/uipreview/main.cpp)
    target_link_libraries(caramel_uipreview PRIVATE caramel_core)
    target_include_directories(caramel_uipreview PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_SOURCE_DIR}/tools)
    caramel_set_warnings(caramel_uipreview)
endif()
