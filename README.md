# CaramelOREUI

A native `arm64-v8a` `.so` for Minecraft Bedrock on Android that turns OreUI's
screens off and puts CaramelUI in their place: a hand-drawn, animated,
all-C++ interface with no HTML, no JSON layouts and no per-frame allocations.

Part of the Caramel stack — [CaramelClient](https://github.com/ChimeraAnt-DEV/CaramelClient)
is the client, [SweetLoader](https://github.com/ChimeraAnt-DEV/SweetLoader) is
the loader this mod runs inside, and the offsets come from the
[Bedrock offsets archive](https://github.com/Lynxifyy/Minecraft-bedrock-offsets-).

![Home](docs/preview/home.png)

| Worlds | Settings | Status | Pause |
|---|---|---|---|
| ![Worlds](docs/preview/worlds.png) | ![Settings](docs/preview/settings.png) | ![Status](docs/preview/status.png) | ![Pause](docs/preview/pause.png) |

The screenshots above are not mock-ups: `caramel_uipreview` renders the real
screen code through a recording canvas and writes SVG, and the PNGs are those
SVGs rasterised. What you see is what the ImGui/GL ES backend draws.

## What it does

1. **Removes OreUI.** It hooks the function that builds OreUI's per-screen
   switch map, lets it run, then replaces every screen's two
   `std::function<bool()>` gates with a lambda that returns `false`. The engine
   therefore never routes to an OreUI screen. Gameplay overlays (chat, death
   screen, safe-zone banner) keep their original gates unless you opt in.

   The function is **found at runtime, not from a byte pattern**. Every release
   recompiles `libminecraftpe.so`, so a prologue captured from one build stops
   matching the next; the screen names the map builder registers do not change.
   `src/oreui/OreUiLocator` reads the `OreUI::EntryPoints::…` literals out of
   `.rodata`, finds the code that computes their addresses, walks each hit back
   to its function, and picks the function that names the most screens. A
   matched prologue pattern is still tried afterwards as a fallback.
2. **Answers the same question.** A replaced gate returns `false` *and* records
   which screen asked. That single signal is how CaramelUI knows the game wanted
   to show a menu, so the right Caramel screen opens at the right moment without
   hooking the screen stack.
3. **Draws the replacement.** One `ImDrawList` per frame through
   `pl::render::RegisterRenderCallback`, fed by a backend-agnostic `Canvas`
   interface. Touch and key events are consumed while the overlay is up.

### How the builder is found on a pinned build

The offsets table lists every `OreUI::EntryPoints::*` class with its vtable. The
function that registers those entry points has to name each vtable, so the mod
ranks every function by how many of them it references and hooks the top one if
it touches at least six. Before any of that the table is checked against the
running library: every vtable slot must point into the module's own code. A
build id match plus that check is the only combination allowed to patch.

### 1.26.60: the map is keyed on strings, not classes

The pinned table verifies 41/41 entry-point vtables on 1.26.60 and nothing in the
image references any of them — no code, no data, no GOT slot. That rules out a
map of *classes*, and for a while the mod read it as "no map at all" and gave up.

It was half wrong. `OreUi::mConfigs` is an `unordered_map<std::string, Config>`
of feature gates, filled by a function with a stable prologue, which is how
ForceCloseOreUI reaches it. On a pinned build that prologue is now used, and the
most specific matching signature wins; several patterns landing on one address is
not a conflict, since the short signatures are prefixes of the long ones.

A prologue is a weak identifier, though. It matched a hot function on this build
once and killed the game, so the detour does not trust the object it is handed:

* one load reads the libc++ element count at `+8`; outside 4..4096 the object is
  left alone and the log says so. Walking a container that is not one segfaults
  mid-iteration, which is what the old code did.
* only then is the map validated, key by key, and rewritten.
* an empty map is skipped and retried on the next call, and the init is re-applied
  on every call: a resource or language reload re-inserts the original gates.

### When the scan finds no OreUI screen names

1.26.60 has no `OreUI::EntryPoints::` literals, so the discovery pass has nothing
to follow and the log lists `fanout` candidates instead: the functions that name
the most distinct short literals, with samples. The screen-map builder is always
first there — it is the only function that names dozens of screens.

### Why a pattern match is never hooked

A byte pattern from another build says "this might be the function". Patching a
guess is how 1.26.60 crashed on launch: the pattern matched, the detour ran, and
the game died seconds later. Patterns are now reported as candidates only. The
only thing installed is a function that names the screens it registers.

### When the hook says "could not stop other threads"

Android blocks `SIGUSR1` in threads the runtime created, so the freeze never
acknowledges. The patch is still applied, literal first and entry last, and the
log says `patching without a thread freeze`.

### When it says "game library not attached"

`mem::parseMapsLine` read the end address as a fixed eight hex digits, which is
the width a 32-bit process prints. Android prints twelve, so every line was
rejected, `maps()` came back empty and no module was ever found. Fixed in 1.3.0;
`tests/test_memory.cpp` now parses real lines at every width.

The search itself is also wider: a library is matched by path suffix, so
`/memfd:libminecraftpe.so` and `base.apk!/lib/arm64-v8a/libminecraftpe.so` both
count, and `findModuleByPhdr` asks the linker when the maps walk comes back empty.

### Where the log is

`caramel.log` sits in the mod's data directory under `/data/data/…`, which needs
root to read. The same lines are mirrored to
`/storage/emulated/0/Android/media/<minecraft package>/CaramelOREUI/caramel.log`
— `Android/media` is the one external place a file manager can open without root
— and to `/sdcard/Android/data/<package>/files/CaramelOREUI/caramel.log`. They
also go to logcat under the tag `CaramelOREUI`. The removal logs one line
per attempt:

```
oreui: scan (412 ms): 41 OreUI screen names, 63 code references, 9 functions
oreui: OreUI init hook installed by discovery at 0x7a1c3d20 (12 screen names)
oreui: OreUI switch map rewritten: 38/41 screens removed
```

On the first frame the mod also draws a panel for ten seconds: green when the
removal is live, amber with the reason when it is not, and a third line if the
loader never enabled the mod. If that panel never appears, the render seam is
dead and the log is the only channel.

Three fingers anywhere on the screen open CaramelUI even when the removal is
degraded, so the UI can be reached without waiting for an OreUI gate to fire.

If it degrades instead, the line says which step failed — no screen names in the
image, no code referencing them, the hook refusing the prologue, or the map
failing validation (with the entry count it saw).

### Why the loader's entry points are resolved, not linked

The client loads its preloader with `System.loadLibrary`, which is `RTLD_LOCAL`,
and the preloader dlopens every mod `RTLD_LOCAL` too. A mod's undefined `pl::`
symbol is therefore looked up in the global scope and the mod's own dependencies
— neither holds the preloader — so the mod dies with `dlopen failed: cannot
locate symbol` before a line of it runs. `src/mod/LoaderApi` resolves the four
entry points with `dlsym` on the already-mapped preloader instead, and the `.so`
ships with **zero** undefined `pl::` symbols; CI fails the build if one returns.
The mangled names are read back from the compiler at configure time
(`tools/gen_loader_symbols.py`), so a signature change breaks the build rather
than the mod at runtime.

## How the pieces fit

```
src/core      ELF reader, pattern scanner, RTTI walker, inline/vtable/GOT hooks, config, log
src/game      offset tables (26.60-26.66), engine attach, world/level reads
src/oreui     ScreenGate policy, OreUiRemover (the switch-map hook)
src/hook      Detour: sweetloader's hook backend in-game, in-tree fallback on host
src/ui        Canvas, Icons, Widgets, Router, App, Theme, Anim, FrameGovernor, screens/
src/render    ImguiCanvas (Canvas -> ImDrawList), ImguiHost (context, fonts, GL ES 3)
src/platform  JNI bridge, BACK key dispatch, JPEG -> GL texture
src/mod       the sweetloader mod: lifecycle, dlsym'd loader API, render seam, input bridge
tools/uipreview  renders every screen to SVG on a workstation
```

Nothing above `src/render` and `src/mod` knows the platform exists, which is why
103 host tests can drive the real UI code without a device — including a stand-in
preloader that the tests dlopen `RTLD_LOCAL` to exercise the `dlsym` path.

## Building

### The `.so` (what you ship)

CI does this on every push (`.github/workflows/build.yml`), and a `v*` tag
attaches `libcarameloreui.so` plus its SHA-256 to the release:

```bash
git clone --depth 1 https://github.com/ChimeraAnt-DEV/SweetLoader.git sweetloader

cmake -B build-android -S . \
  -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-24 \
  -DCARAMEL_BUILD_TESTS=OFF -DCARAMEL_BUILD_PREVIEW=OFF \
  -DCARAMEL_SWEETLOADER_DIR="$PWD/sweetloader"
cmake --build build-android --target carameloreui -j
```

Output: `build-android/libcarameloreui.so`. Only `PLGetModRegistration` is
exported; everything else is hidden so the mod cannot collide with the loader's
own ImGui copy. CMake pins `ANDROID_STL=c++_shared` because the client ships
`libc++_shared.so` and std types cross the mod boundary, and fetches fmt at the
revision sweetloader pins. CI checks the result: arm64, links `libc++_shared.so`,
exactly one exported symbol, 16 KiB-aligned load segments.

### Tests and preview (host)

```bash
cmake -B build -S . && cmake --build build -j
ctest --test-dir build --output-on-failure
./build/caramel_uipreview preview && ls preview/*.svg
```

## Installing

Copy `libcarameloreui.so` into the loader's mods directory as
`CaramelOREUI/libcarameloreui.so`, next to a manifest that names the library.
CaramelOREUI writes `caramel.json` and `caramel.log` into its own data directory.

## Configuration

`caramel.json`, created on first run:

| key | default | meaning |
|---|---|---|
| `removeOreUi` | `true` | master switch for the gate replacement |
| `removeGameplayOverlays` | `false` | also drop chat/death/safe-zone gates |
| `keepOreUiScreens` | `[]` | screen keys to leave alone, e.g. `["OreUI::EntryPoints::DeathScreen"]` |
| `showCaramelUi` | `true` | draw CaramelUI at all |
| `accent` | `"blue"` | `blue`, `caramel`, `violet`, `green`, `red` |
| `glass` | `true` | translucent panels instead of flat fills |
| `uiScale` | `1.0` | multiplier on top of the density fit |
| `showFps` | `false` | frame counter in the corner |
| `lastWorldId` | `""` | the world the Home card shows |

A corrupt config is moved aside as `caramel.json.corrupt-<stamp>` and replaced
with defaults, so a bad edit never leaves the mod unable to start.

## Status screen

`Status` is the honest one. It reports whether the engine attached, which
mechanism removed OreUI, how many screens were dropped, the frame budget the
governor settled on, and the last log lines — so a failed hook is visible in
game instead of being a silent no-op.

## Which builds are supported

Three native builds ship with a pinned table, selected by ELF build id:

| APK | build id |
| --- | --- |
| 1.26.60.4 (26.60) | `eb291b883dfdfaff70c4999c2eabd61885ae3e15` |
| 1.26.62.1 | `c60fa32908019eecae39ebfe7bac5755dc35cde2` |
| 1.26.66.1 | `e96ddd68541814923c35460f8b99f27a66c51232` |

A build id is matched, not the version string: two APKs can report the same
version and ship different native libraries.

On an unrecognised build the newest table is still used, but only for what can be
checked — slot signatures are scanned and the RTTI walker confirms the class
before use. Raw offsets are never trusted, because they shift between builds. If
nothing verifies, CaramelOREUI refuses the hook, reports `Degraded` with the
reason, and leaves the game untouched rather than half-patching.

Adding a build is one command:

```sh
python3 tools/gen_offsets.py \
  --offsets /tmp/o1.26.60.4 --offsets /tmp/o1.26.62.1 --offsets /tmp/o1.26.66.1 \
  --out src/game/OffsetsData.hpp --json-dir offsets
```

## Limits worth knowing

- **Resume** dispatches an Android `BACK` key to the current activity. SDL's
  Android backend only enqueues that event, so it is safe off the UI thread; if
  the activity cannot be found, the overlay closes and logs why.
- **Launching a world** is not wired in this build: there is no stable offset for
  the world-open path in the archive, so the Play button closes the overlay and
  leaves you in the game's own Play flow rather than pretending to start a world.
- Text is drawn with the system Roboto. Minecraft's own font is not redistributed
  with this mod.

## Credits

- Offsets: [Lynxifyy/Minecraft-bedrock-offsets-](https://github.com/Lynxifyy/Minecraft-bedrock-offsets-)
- Removal mechanism reference: [QYCottage/ForceCloseOreUI](https://github.com/QYCottage/ForceCloseOreUI)
- Renderer: [Dear ImGui](https://github.com/ocornut/imgui) v1.91.9b (MIT)
- JSON: [nlohmann/json](https://github.com/nlohmann/json) v3.11.3 (MIT)

CaramelOREUI is not affiliated with Mojang or Microsoft.
