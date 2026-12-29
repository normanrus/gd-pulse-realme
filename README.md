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

### Required Android permissions

- `android.permission.INTERNET` (no, actually not — it's a server, no network access)
- `android.permission.FOREGROUND_SERVICE`
- `android.permission.FOREGROUND_SERVICE_HEALTH`
- `android.permission.POST_NOTIFICATIONS` (Android 13+)
- Health Connect: `android.permission.health.READ_HEART_RATE`
- Health Connect package must be installed: https://play.google.com/store/apps/details?id=com.google.android.apps.healthdata

### Setup steps (one time, on the phone)

1. Install **Realme Fit** and pair your Realme Watch S100.
2. Open **Realme Fit → Settings → Connected services / Health Connect** and enable sync.
3. Open **Health Connect** and confirm `Realme Fit` is listed as a data source for heart rate.
4. Open **Health Connect → Permissions → pulse-bridge** and grant `Read heart rate`.
5. Install and run `pulse-bridge.apk`. Tap **Start service** in the app once.
6. The service will keep running in the background; it auto-restarts on boot.

---

## 3. Connect phone ↔ PC

Both must be on the same network.

- The companion listens on port `38217` of the phone.
- On the PC, the mod expects to connect to `127.0.0.1:38217` (i.e. the phone must be reachable from the PC as `localhost`, which usually means **USB reverse tethering** or **adb port forwarding**):

  ```bat
  adb reverse tcp:38217 tcp:38217
  ```

  With this, the mod's connection to `127.0.0.1:38217` on the PC actually talks to the phone over the USB cable. This is the simplest setup and works without Wi-Fi.

- Alternatively, change the mod's setting `port` to the phone's LAN IP and run the mod without adb reverse (less reliable — phone's IP changes, latency increases).

---

## 4. In-game

- Right-top HUD shows current BPM. On disconnect it shows `--` and the text `no signal`.
- During attempts, samples are recorded at each integer percent.
- When you exit to the main menu, the session is saved under `%LOCALAPPDATA%\GeometryDash\geode\mods\gd.pulse.realme\sessions\<levelID>.json` (last 20 sessions per level).
- A small heart icon is on the main menu (top-right corner) — click it for the recent-sessions list.
- During a level, pause and click the new "Sessions" button on the right-side menu to jump directly to that level's history.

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
- **Sessions button not visible** — in PauseLayer, the right-side menu in some custom UI mods is relocated. The heuristic looks for the menu with the highest center.x.
