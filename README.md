# GD Pulse × Realme Watch S100

Geometry Dash (2.2091) mod that overlays your heart rate while playing, sourced from your **Realme Watch S100** through an Android companion app.

Realme Watch S100 uses a proprietary BLE protocol that no PC-side library supports, so we go via the phone: **Realme Fit → Health Connect → Companion service → TCP socket on `127.0.0.1` → Geode mod**.

---

## What's in the box

- `mod/` — the Geode mod (C++). HUD, per-attempt logging, per-level session history, graph.
- `companion/` — the Android companion app (Kotlin). Reads HR from Health Connect, pushes it to the GD PC over plain TCP.
- `companion/sample-bridge.py` — a tiny Python script you can run on your PC to **test the mod without the watch** — it just emits fake HR over TCP.

---

## 1. Build the Geode mod

Requires:
- Windows, Visual Studio 2022 with C++ Desktop workload
- Geode SDK 6.2.0 (GD 2.2091) (https://geode-sdk.org)
- CMake 3.21+
- The Geode mod build helper (`geode-cli` or follow the manual instructions in the SDK readme)

Steps:

```bat
git clone <this repo> gd-pulse-realme
cd gd-pulse-realme\mod
set GEODE_SDK=C:\path\to\geode-sdk   :: or export in your shell
mkdir build
cd build
cmake .. -G "Visual Studio 17 2022" -A x64
cmake --build . --config Release --target gd.pulse.realme
```

The output is `gd.pulse.realme.geode` in `mod/build/Release/`. Drop that into
`%LOCALAPPDATA%\GeometryDash\geode\mods\`.

Run Geometry Dash via Geode's launcher (the mod requires Geode injected).

---

## 2. Install the Android companion

The companion is a foreground service that turns *some* heart-rate reading into
a TCP stream. Where that reading comes from is selectable, because vendor apps
are unreliable about publishing it:

| Source | How it gets BPM | When to use it |
|---|---|---|
| **Watch (BLE)** | Reads the standard Bluetooth Heart Rate Service (`0x180D`) directly from the device | Any watch or chest strap that advertises the standard profile |
| **Health Connect** | Polls the newest sample another app wrote into Health Connect | Realme Fit (or similar) actually syncs heart rate there |
| **Manual** | Slider you drag | Verifying the whole chain without a device |

The app shows the live number large at the top, which is the "can I see my pulse
on the phone" part; the service forwards that same number to the PC.

### Which source will work with a Realme Watch S100?

Realme watches speak a proprietary, authenticated BLE protocol. There is no
public documentation for it and Gadgetbridge supports only Realme headphones,
not their watches, so talking to the watch directly is not an option. That
leaves two realistic outcomes:

1. **The watch exposes the standard heart-rate service** (many watches do while
   a workout/heart-rate screen is open). Install the app, tap **Scan nearby
   Bluetooth devices**, then **tap a device in the list**. Tapping connects to it
   and reports its real name plus whether it has a heart-rate service, because
   BLE advertisements usually carry no name at all — a list of bare MAC addresses
   is normal, not a bug.

   A `<- HEART RATE` marker, or `Heart-rate service: YES` after tapping, means the
   Watch (BLE) source will work.

   If the watch does not appear at all, it is almost certainly still connected to
   Realme Fit: a watch that holds a connection stops advertising. Force-stop
   Realme Fit (or unpair the watch there) and scan again.
2. **It does not.** Then no amount of software on the phone can read it. Health
   Connect only works if Realme Fit writes heart rate into it, which is a
   separate setting and is frequently absent. A cheap standard BLE chest strap
   (~15 EUR) solves it permanently and works with the same Watch (BLE) source.

Either way you can confirm the game-side plumbing immediately with the Manual
slider: if the HUD tracks the slider, the mod, the socket and `adb reverse` are
all correct, and only the sensor is missing.

### Setup

1. Install `pulse-bridge-debug.apk` and open it.
2. Grant the Bluetooth permissions it asks for.
3. Pick a source at the top, then tap **Start service**.
4. The status list should read `OK` for the permissions you need and
   `OK - service on port 38217`.
5. If you chose Health Connect, grant read access inside Health Connect itself
   (App permissions -> pulse-bridge). That permission cannot be granted from a
   normal Android dialog.

## 3. Connect phone to PC

The phone must be plugged in over USB with **USB debugging** enabled
(Settings → Developer options). Then, on the PC:

```bat
adb reverse tcp:38217 tcp:38217
```

This makes the phone's port 38217 answer on `127.0.0.1:38217` on the PC, which is
exactly where the mod dials. Re-run it after every reconnect or phone reboot.

`adb reverse` is not optional: the mod always connects to the loopback address,
and the `port` setting changes only the port number, never the host. Wi-Fi alone
will not work. If you do not have `adb`, install the Android platform-tools package.

To confirm the whole chain before launching the game:

```bat
adb reverse tcp:38217 tcp:38217
curl 127.0.0.1:38217
```

A line like `bpm=72;ts=1735450000000` means the watch, phone and PC are all set,
and the HUD will light up as soon as you start a level.

---

## 4. In-game

- Right-top HUD shows current BPM. On disconnect it shows `--` and the text `no signal`.
- During attempts, samples are recorded at each integer percent.
- When you exit to the main menu, the session is saved under `%LOCALAPPDATA%\GeometryDash\geode\mods\gd.pulse.realme\sessions\<levelID>.json` (last 20 sessions per level).
- On a level's info page (where you press Play) a pink stats button opens that
  level's session history.
- The same button is in the pause menu during a run.

Both open as popups over the current screen, so closing them returns you to
where you were.

Click any session in the list to open the **graph view**:

- X axis: 0–100 % of the level.
- Y axis: BPM (auto-scaled to the data range).
- Each attempt = one colored polyline.
- Legend at the bottom shows attempt #, max %, max BPM.

---

## 5. Testing without the watch

To verify the mod and graph work without your phone or watch:

```bash
python3 companion/sample-bridge.py
```

This opens a TCP server on `127.0.0.1:38217` and pushes synthetic heart-rate values that ramp up over time and dip when you press `d` (simulated death). Useful for tuning the graph layout.

---

## 6. Settings (in-game, Geode settings page for `gd.pulse.realme`)

| Key | Type | Default | Description |
|---|---|---|---|
| `port` | int | 38217 | TCP port to connect to |
| `fontSize` | float | 22 | HUD font size |
| `textColor` | hex string | `#FFFFFF` | HUD color |
| `showInPractice` | bool | false | Show HUD in Practice mode |
| `pollHz` | int | 2 | Companion poll rate (Android side) |

---

## 7. Troubleshooting

- **HUD says `no signal`** — open `companion/sample-bridge.py` to confirm the mod works at all. If the bridge lights up the HUD, the issue is on the phone/Health Connect side.
- **Health Connect shows no data** — open Realme Fit, open Health Connect on the watch, and trigger a manual HR reading. Realme's auto-sampling is sometimes off by default.
- **Build fails on `m_player1`** — your Geode binding may be for a different GD version. Re-generate the bindings against GD 2.2091.
- **App seems to do nothing when opened** — update to a build newer than
  `34925fd`. Earlier builds had no UI at all and closed themselves immediately.
- **Status screen never reaches `heart rate permission granted`** — the permission
  lives inside Health Connect, under App permissions → pulse-bridge. If
  `pulse-bridge` is not listed there, Health Connect has not picked up the app yet;
  reopen it after granting.
- **App shows `--` with the Watch (BLE) source** — the status line under the
  number says why: no permission, Bluetooth off, no device found, no heart-rate
  service, or connected but silent. "No heart-rate service" means the watch does
  not speak the standard profile and cannot be read without vendor support.
- **Scan lists the watch without `<- HEART RATE`** — confirmed: the watch has no
  standard profile. Use Health Connect or a standard BLE strap.
- **Health Connect source shows `no heart-rate data`** — Realme Fit is not writing
  heart rate there. Check Realme Fit's Health Connect sync setting and whether it
  covers heart rate, not just steps and sleep.
- **Sessions button not visible** — the mod first looks for the node IDs added by
  the `geode.node-ids` mod, then falls back to picking the outermost menu. Heavy
  UI mods can defeat both; check the Geode log for `no suitable menu found`.
