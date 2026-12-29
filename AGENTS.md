# Repository notes

`gd-pulse-realme` = Geode mod (`mod/`, C++) + Android companion (`companion/`).

## CI

- `.github/workflows/build-mod.yml` — uses `geode-sdk/build-geode-mod@main` with `path: ./mod`,
  `sdk: given`, `configure-args: -DCMAKE_POLICY_VERSION_MINIMUM=3.5`. Produces
  artifact `gd-pulse-realme-mod` containing `gd.pulse.realme.geode`.
- `.github/workflows/build-apk.yml` — builds the companion APK.

## Targets

- Geode SDK **6.2.0**, GD **2.2091** (win). `mod/mod.json` `geode` must match the SDK minor
  version and `gd.win` must equal the SDK's `GEODE_GD_VERSION`, or configure fails.

## Gotchas that cost build cycles

- **`project()` must be called before `add_subdirectory($ENV{GEODE_SDK})`.** `Platform.cmake`
  only propagates `GEODE_TARGET_PLATFORM_JSON` / `_SHORT` to the parent scope when
  `PROJECT_NAME != CMAKE_PROJECT_NAME`. Wrong order → `string sub-command JSON member 'gd ' not found`.
- **`GEODE_DISABLE_PRECOMPILED_HEADERS ON`** is required: `PulseClient.cpp` includes
  `<winsock2.h>` before any Geode header. The PCH force-includes `<windows.h>` first, which makes
  winsock 1 and winsock 2 collide (`redefinition of 'sockaddr'`).
- Old SDKs (3.x) pull fmt 9/10, which does not compile with the runners' current clang
  (`call to consteval function ... is not a constant expression`). SDK 6.2.0 pins a newer fmt.
- `PlayLayer::init(GJGameLevel*, bool)`, `PauseLayer::init(bool)` — both take fewer args than 2.2.1-era mods.
- `PauseLayer::init` is `inline` in the 2.2091 bindings and **cannot be hooked**; hook
  `PauseLayer::customSetup()` for extra pause-menu buttons.
- `CCMenuItemSpriteExtra` lives in the global namespace in v6 bindings (not `cocos2d::`).
- `Mod::get()->getSettingValue<T>(key)` — no default-value overload; defaults live in `mod.json`.
- `Mod::get()->getSaveDir()` returns `asp::fs::Path`; use `.join(...)` or
  `#include <asp/fs/std.hpp>` + `.toStdPath().unwrapOrDefault()` to get `std::filesystem::path`.
- `$on_mod()` only accepts `Loaded` / `DataLoaded` / `DataSaved` (no `Unloaded`).
- `ccColor3B` literals take 3 components, `ccColor4F`/`ccColor4B` take 4.
