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

The companion is a foreground service that:

1. Reads the latest heart-rate sample from **Health Connect** (which Realme Fit writes to).
2. Opens a TCP server on `0.0.0.0:38217`.
3. Sends one line per sample: `bpm=<int>;ts=<unix_ms>\n`.

### Setup steps (one time, on the phone)

1. Install **Realme Fit** and pair your Realme Watch S100.
2. In **Realme Fit**, turn on continuous heart-rate monitoring, then enable
   Health Connect sync (Settings → Connected services / Health Connect).
3. Open **Health Connect** and confirm `Realme Fit` appears as a heart-rate data source.
4. Install `pulse-bridge-debug.apk` and open it. The app shows a status screen
   with three lines; work down the list until all three say `OK`:
   - `Health Connect installed` — if missing, the button installs it.
   - `heart rate permission granted` — the button opens Health Connect, where you
     grant `pulse-bridge` read access to heart rate. This is **not** a normal
     Android permission dialog, so it can only be granted from inside Health Connect.
   - `service listening on port 38217` — tap **Start service**.
5. Once running, the screen shows the last reading and the number of connected
   clients, which is the quickest way to tell whether the watch, the phone and
   the PC are each doing their part.

---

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
- **`Last reading: none yet`** — the watch is not pushing data. Open Realme Fit,
  force a sync, and confirm Health Connect shows recent heart-rate entries.
- **Sessions button not visible** — the mod first looks for the node IDs added by
  the `geode.node-ids` mod, then falls back to picking the outermost menu. Heavy
  UI mods can defeat both; check the Geode log for `no suitable menu found`.
