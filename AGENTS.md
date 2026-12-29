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

## UI gotchas found by testing in-game

- `GJ_edit_btn_001.png` and `GJ_heartOn_001.png` are **not** frames in the 2.2091
  sheets. `CCSprite::createWithSpriteFrameName` returns a node that silently
  renders nothing, so the button looks invisible. `GJ_statsBtn_001.png` works.
  Prefer `CircleButtonSprite` so the button also gets a visible base.
- Never build mod UI as a `CCLayer` pushed with `replaceScene`: popping it leaves
  a black screen because the original scene is gone. Subclass `geode::Popup` and
  call `show()`, which overlays the current layer.
- Node IDs (`right-button-menu`, `left-side-menu`) come from the separate
  `geode.node-ids` mod and are absent if it is not installed. Always keep a
  geometric fallback.
- `LevelInfoLayer::init(GJGameLevel*, bool)` is the hook for buttons on a level's
  info page; `m_level` is available there.

## Companion app structure

- `BpmBus` is the single source of truth: a source publishes, the TCP service and
  the UI both read. The transport never knows which source is active.
- Sources implement `BpmSource`: `BleHrSource` (standard GATT 0x180D),
  `HealthConnectSource`, `ManualSource`. Adding a source means adding one class.
- `PulseBridgeService` is transport only. It repeats the current value once a
  second even when unchanged, so a steady reading is distinguishable from a dead
  companion.
- `BleDiagnostics` scans all devices for 10 s and flags which advertise 0x180D.
  This is how to answer "can this watch be read at all?" empirically.

## Companion app gotchas

- Health Connect permissions are **not** Android runtime permissions.
  `ActivityCompat.requestPermissions` silently does nothing for them. The app
  must declare `android.permission.health.READ_HEART_RATE`, add an
  `androidx.health.ACTION_SHOW_PERMISSIONS_RATIONALE` intent-filter, and send the
  user to `HealthConnectClient.ACTION_HEALTH_CONNECT_SETTINGS`.
- `connect-client:1.1.0-alpha10` requires `compileSdk 35`, which in turn needs
  AGP >= 8.7 and Gradle >= 8.9, and the CI must install `platforms;android-35`.
- Declare the AGP version in **one** place (root `build.gradle`). Repeating it in
  `app/build.gradle` fails with "plugin is already on the classpath with a
  different version".
- An `Activity` that calls `finish()` in `onCreate` is indistinguishable from a
  crash to the user. Always leave a status screen on screen.

## UI placement and the black screen

- Buttons live in their own `CCMenu` pinned to a screen corner
  (`addSessionsButton` in main.cpp). Inserting into a game menu, whether found by
  node ID or by a geometric heuristic, put the button in the wrong container
  twice. Corners are deterministic.
- Never stack two popups. Every `FLAlertLayer` adds a full-screen dim layer, so
  two open at once look like a black screen. The session list and the graph are
  therefore one popup with a Back button.
- `SessionListLayer.cpp` carries `kBuildTag`; it is rendered at the bottom of the
  popup so a user report can be matched to a build.

## Hard limits worth remembering

- Realme watches use a proprietary, authenticated BLE protocol with no public
  documentation, and Gadgetbridge supports only Realme headphones
  (`devices/realme/RealmeBudsT110Coordinator.java`), not their watches. Do not
  promise direct watch support without evidence from the BLE scan.
- Health Connect is a passive store: it only has heart rate if some other app
  wrote it. Realme Fit's sync often covers steps and sleep only.
- A standard BLE chest strap works with `BleHrSource` unchanged, which makes it
  the reliable recommendation when a watch has no standard profile.
